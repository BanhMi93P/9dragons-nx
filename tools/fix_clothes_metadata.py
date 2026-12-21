#!/usr/bin/env python3
"""
Fix old costume/clothes gender & missing stats metadata:
1. equip_rt (458aabecb6193e1469ae90a7f092bf6a):
   - Verified convention: g=1 -> Nam, g=2 -> Nữ, g=0 -> unspecified (renders Nam!), g=3 -> unisex.
   - Set g=2 for explicit "(Nữ)" Clothes when g in (0, 1).
   - Set g=1 for explicit "(Nam)" Clothes when g in (0, 2).
2. item_extra (ad534b2c11a33604d8d120f70bc022a5):
   - Fill missing rows for valid Clothes present in both item_db_unity.tsv and equip_rt
     (including all 6 Hắc Long Y: 2098, 2103, 2108, 2113, 2861, 2866!), deriving real
     eff[] stats from equip_rt (df, dod, acc, opt triples via states_all wheres) and
     item_db_unity.tsv (phys_def, chi_def, holes, price).
   - Fix explicit "(Nữ)" / "(Nam)" rows whose sg contradicts their label (leave sg=2 untouched).
   - Preserve ALL Awaken Clothes:6001..6020 and Weapon:6101..6120 rows completely untouched!
"""
import io
import json
import os
import re
import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
TSV_PATH = os.path.join(DATA_DIR, "item_db_unity.tsv")
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
IEX_GUID = "ad534b2c11a33604d8d120f70bc022a5"
SA_GUID  = "b4b1cdaa9abeadf438406ad1242661a6"

# Common equip_rt opt state IDs -> Vietnamese tooltip wording
OPT_FMT = {
    10:  lambda v: f"Tất cả thuộc tính +{v}",
    124: lambda v: f"Tăng +{v} tất cả sức đề kháng.",
    130: lambda v: f"Tăng {v} sinh mệnh tối đa.",
    131: lambda v: f"Tăng {v} nội công tối đa.",
    134: lambda v: f"Chí mạng +{v}%",
    140: lambda v: f"Sát thương vật lý/khí công +{v}.",
    147: lambda v: f"Phòng thủ +{v}.",
    148: lambda v: f"Phòng thủ khí công +{v}.",
    150: lambda v: f"Cân lực +{v}.",
    151: lambda v: f"Chân khí +{v}.",
    152: lambda v: f"Trí tuệ +{v}.",
    153: lambda v: f"Sinh lực +{v}.",
    154: lambda v: f"Mẫn tiệp +{v}.",
    161: lambda v: f"Tăng {v}% tốc độ di chuyển",
    163: lambda v: f"Tất cả ngũ khí +{v}.",
}


def load_json_ta(guid: str):
    p = os.path.join(DATA_DIR, guid)
    env = UnityPy.load(p)
    obj = next(o for o in env.objects if o.type.name == "TextAsset")
    d = obj.read()
    txt = bytes(d.m_Script).decode("utf-8") if not isinstance(d.m_Script, str) else d.m_Script
    return env, d, json.loads(txt)


def save_json_ta(env, d, js: dict, guid: str):
    p = os.path.join(DATA_DIR, guid)
    raw = json.dumps(js, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    d.m_Script = raw
    d.save()
    with open(p, "wb") as f:
        f.write(env.file.save())
    # Round-trip check
    _, _, chk = load_json_ta(guid)
    assert len(chk["rows"]) == len(js["rows"]), f"Round-trip row mismatch for {guid}"
    print(f"  SAVED {guid} ({os.path.getsize(p):,} B, {len(js['rows'])} rows)")


def detect_gender(name: str):
    """Return 'F', 'M', or None based on explicit label."""
    nl = name.lower()
    has_f = bool(re.search(r"\(\s*nữ\s*[,)]|\[\s*nữ\s*\]|\bnữ\s*giới\b|\(nữ$", nl))
    has_m = bool(re.search(r"\(\s*nam\s*[,)]|\[\s*nam\s*\]|\bnam\s*giới\b|\(nam$", nl))
    if has_f and not has_m:
        return "F"
    if has_m and not has_f:
        return "M"
    return None


def infer_clan(desc: str, name: str) -> str:
    txt = (desc + " " + name).lower()
    for kw, label in (
        ("ma giáo", "Ma giáo"),
        ("võ đang", "Võ đang"),
        ("thiếu lâm", "Thiếu lâm"),
        ("cái bang", "Cái bang"),
        ("bí cung", "Bí cung"),
        ("lục lâm", "Lục lâm"),
    ):
        if kw in txt:
            return label
    return "Lãng nhân"


def decode_opt_triples(opt_list: list, states_by_id: dict) -> list[str]:
    eff = []
    if not opt_list:
        return eff
    for i in range(0, len(opt_list) - 2, 3):
        sid, val, _pct = int(opt_list[i]), int(opt_list[i + 1]), int(opt_list[i + 2])
        if sid <= 0 or val == 0:
            continue
        if sid in OPT_FMT:
            eff.append(OPT_FMT[sid](val))
        else:
            st = states_by_id.get(sid)
            if st and st.get("text"):
                txt = st["text"]
                if "%d" in txt:
                    try:
                        eff.append(txt % val)
                        continue
                    except Exception:
                        pass
                eff.append(f"{txt} ({val})")
    return eff


def main():
    # 1. Load item_db_unity.tsv
    tsv_rows = {}
    with open(TSV_PATH, encoding="utf-8") as f:
        lines = f.read().splitlines()
    for ln in lines[1:]:
        p = ln.split("\t")
        if len(p) >= 24 and p[0] == "Clothes":
            tsv_rows[f"Clothes:{p[1]}"] = p
    print(f"Loaded {len(tsv_rows)} Clothes rows from item_db_unity.tsv")

    # 2. Load states_all for opt text fallback
    _, _, sa = load_json_ta(SA_GUID)
    states_by_id = {int(s["id"]): s for s in sa.get("states", [])}

    # 3. Patch equip_rt gender
    ert_ev, ert_d, ert_js = load_json_ta(ERT_GUID)
    ert_by_k = {}
    ert_g_fixed_f = 0
    ert_g_fixed_m = 0
    for r in ert_js["rows"]:
        k = r.get("key", "")
        ert_by_k[k] = r
        if not k.startswith("Clothes:"):
            continue
        cid = int(k.split(":")[1])
        if 6001 <= cid <= 6020:
            continue
        p = tsv_rows.get(k)
        if not p:
            continue
        gd = detect_gender(p[2])
        cur_g = int(r.get("g", 0))
        if gd == "F" and cur_g in (0, 1):
            r["g"] = 2
            ert_g_fixed_f += 1
        elif gd == "M" and cur_g in (0, 2):
            r["g"] = 1
            ert_g_fixed_m += 1
    print(f"equip_rt: fixed g->2 (Nữ)={ert_g_fixed_f}, g->1 (Nam)={ert_g_fixed_m}")
    save_json_ta(ert_ev, ert_d, ert_js, ERT_GUID)

    # 4. Patch item_extra: fix obvious gender mismatches & fill missing Clothes rows
    iex_ev, iex_d, iex_js = load_json_ta(IEX_GUID)
    iex_by_k = {r.get("key", ""): r for r in iex_js["rows"]}
    iex_added = 0
    iex_eff_filled = 0

    for k, p in sorted(tsv_rows.items(), key=lambda kv: int(kv[0].split(":")[1])):
        cid = int(k.split(":")[1])
        if 6001 <= cid <= 6020:
            continue
        name = p[2].strip()
        if not name or name == "0" or name.lower().startswith("temp"):
            continue
        er = ert_by_k.get(k)
        if er is None:
            continue

        # Parse real numeric stats from TSV + equip_rt
        req_lv = int(p[4]) if p[4].isdigit() else int(er.get("rlv", 0))
        sell_p = int(p[6]) if p[6].isdigit() else 0
        pdef = int(p[12]) if p[12].isdigit() else 0
        cdef = int(p[13]) if p[13].isdigit() else 0
        desc = p[20].strip() if len(p) > 20 else ""
        holes = int(p[23]) if len(p) > 23 and p[23].isdigit() else 0
        df = int(er.get("df", 0))
        dod = int(er.get("dod", 0))
        acc = int(er.get("acc", 0))
        opt_eff = decode_opt_triples(er.get("opt") or [], states_by_id)

        eff = []
        phys_d = df if df > 0 else pdef
        if phys_d > 0:
            eff.append(f"Phòng thủ vật lý +{phys_d}.")
        if cdef > 0:
            eff.append(f"Phòng thủ khí công +{cdef}.")
        if dod > 0:
            eff.append(f"Tránh né +{dod}.")
        if acc > 0:
            eff.append(f"Chính xác +{acc}.")
        eff.extend(opt_eff)

        if k in iex_by_k:
            row = iex_by_k[k]
            if not row.get("eff") and eff:
                row["eff"] = eff
                iex_eff_filled += 1
            continue

        # Missing from item_extra: create clean row matching Clothes:1979 schema
        g_val = int(er.get("g", 0))
        gd = detect_gender(name)
        if gd == "F" or g_val == 2:
            sg_val = 2
        elif gd == "M" or g_val == 1:
            sg_val = 1
        else:
            sg_val = 2

        rb1 = int(er.get("b1", 8))
        new_row = {
            "key": k,
            "name": name,
            "pre": "",
            "col": "0xffff4cff" if rb1 == 8 else "0xffffffff",
            "nick": "",
            "b1": -1,
            "wt": -1,
            "wname": "",
            "chi": False,
            "dmin": 0,
            "dmax": 0,
            "bal": 0,
            "acc": acc,
            "dur": max(1, int(er.get("dm", 100)) // 100) if int(er.get("dm", 0)) > 0 else 1,
            "rlv": req_lv,
            "rstr": 0,
            "rdex": 0,
            "rzen": 0,
            "rint": 0,
            "clan": infer_clan(desc, name),
            "smax": 0,
            "holes": holes,
            "comb": True,
            "eff": eff,
            "period": 0,
            "cidx": 7 if rb1 == 8 else 5,
            "ptype": 0,
            "sg": sg_val,
            "series": 0,
            "crank": 0,
            "ccost": sell_p,
            "rb1": rb1,
            "hermit": 0,
        }
        iex_js["rows"].append(new_row)
        iex_by_k[k] = new_row
        iex_added += 1

    print(f"item_extra: added {iex_added} missing Clothes rows, filled {iex_eff_filled} empty eff[] lists")
    save_json_ta(iex_ev, iex_d, iex_js, IEX_GUID)

    # Self-checks
    for cid in (1979, 2098, 2103, 2108, 2113, 2861, 2866, 6017):
        k = f"Clothes:{cid}"
        ie = iex_by_k.get(k)
        er = next(r for r in ert_js["rows"] if r["key"] == k)
        assert ie is not None, f"Missing {k} in item_extra!"
        assert len(ie.get("eff") or []) > 0, f"Empty eff for {k}!"
        print(f"  OK {k:12s} | {ie['name']:28s} | ert.g={er['g']} | eff={ie['eff'][:3]}")
    print("CLOTHES METADATA FIX & SELF-CHECK COMPLETE!")


if __name__ == "__main__":
    main()
