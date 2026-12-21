#!/usr/bin/env python3
"""
Fix missing icons, placeholder test descriptions, and missing stats for:
  - All 185 Awaken test outfits (Clothes:50038..55002, equip_rt.rec starting with "awk_"),
    including Diêm La y (50209/51209) and Huyết Tiên y (50187/51187)
  - All older Clothes missing from ItemIcons.asset (344 items)

Patches all 5 files cleanly & idempotently (NEVER overwrites existing valid ItemIcons
entries or existing non-empty equip_rt/item_extra stats):
  1. assets/bin/Data/735853279d2c8904dbd81bf05f3af7ac (ItemIcons.asset)
  2. assets/bin/Data/458aabecb6193e1469ae90a7f092bf6a (equip_rt)
  3. assets/bin/Data/ad534b2c11a33604d8d120f70bc022a5 (item_extra)
  4. assets/bin/Data/item_db_unity.tsv
  5. assets/packs/shared_text_0.bundle (+ update maps.json md5/size for shared_text_0)
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import struct
from collections import defaultdict

import UnityPy
from UnityPy.enums import ClassIDType

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BASE = os.path.join(ROOT, "output", "9dragons_nx")
PACKS = os.path.join(BASE, "assets", "packs")
DATA = os.path.join(BASE, "assets", "bin", "Data")

II_GUID = "735853279d2c8904dbd81bf05f3af7ac"
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
IEX_GUID = "ad534b2c11a33604d8d120f70bc022a5"
TSV_PATH = os.path.join(DATA, "item_db_unity.tsv")
SHARED_TEXT_BUNDLE = os.path.join(PACKS, "shared_text_0.bundle")
MAPS_JSON = os.path.join(PACKS, "maps.json")

# Verified non-zero ItemIcons.asset sprite pools for Awaken b1=8 themes
CRIMSON_F = [1440, 1464, 1468, 1500, 1439]
CRIMSON_M = [1439, 1444, 1464, 1468, 1440]
DARK_POOL = [1444, 1437, 1426]
WHITE_POOL = [1436, 1425, 1428]
BLUE_GREEN_POOL = [1441, 1435, 1427]
GOLD_IMPERIAL_POOL = [1438, 1442, 1443, 1454]

HAT_POOL = [1051, 785, 1114, 1152, 1162, 1209]
BAG_POOL = [1400, 1406, 793, 794, 692, 792]

OPT_FMT = {
    130: lambda v: f"Tăng {v} sinh mệnh tối đa.",
    131: lambda v: f"Tăng {v} nội công tối đa.",
    147: lambda v: f"Phòng thủ +{v}.",
    161: lambda v: f"Tăng {v}% tốc độ di chuyển",
    163: lambda v: f"Tất cả ngũ khí +{v}.",
}

AWK_SPECS = {
    8: {
        "dm": 20000,
        "df": 0,
        "opt": [130, 1200, 100, 131, 800, 100, 147, 200, 100, 161, 10, 100, 163, 8, 100],
        "eff": [
            "Tăng 1200 sinh mệnh tối đa.",
            "Tăng 800 nội công tối đa.",
            "Phòng thủ +200.",
            "Tăng 10% tốc độ di chuyển",
            "Tất cả ngũ khí +8.",
        ],
        "holes": 4,
        "dur": 200,
        "price_buy": 200000,
        "price_sell": 40000,
        "desc": "Ngoại trang bản Awaken tinh xảo, gia tăng sinh mệnh, nội công, phòng thủ và tốc độ di chuyển.",
    },
    4: {
        "dm": 15000,
        "df": 120,
        "opt": [130, 600, 100, 131, 400, 100, 147, 120, 100, 163, 5, 100],
        "eff": [
            "Tăng 600 sinh mệnh tối đa.",
            "Tăng 400 nội công tối đa.",
            "Phòng thủ +120.",
            "Tất cả ngũ khí +5.",
        ],
        "holes": 2,
        "dur": 150,
        "price_buy": 125000,
        "price_sell": 25000,
        "desc": "Mạo ngoại trang bản Awaken, gia tăng sinh mệnh, nội công và phòng thủ.",
    },
    7: {
        "dm": 15000,
        "df": 80,
        "opt": [130, 500, 100, 131, 500, 100, 161, 8, 100],
        "eff": [
            "Tăng 500 sinh mệnh tối đa.",
            "Tăng 500 nội công tối đa.",
            "Tăng 8% tốc độ di chuyển",
        ],
        "holes": 2,
        "dur": 150,
        "price_buy": 125000,
        "price_sell": 25000,
        "desc": "Hành nang kỷ niệm bản Awaken, gia tăng sinh mệnh, nội công và tốc độ di chuyển.",
    },
}


def ta_str(d) -> str:
    s = d.m_Script
    return s if isinstance(s, str) else bytes(s).decode("utf-8", "replace")


def load_dp_json(guid: str):
    p = os.path.join(DATA, guid)
    env = UnityPy.load(p)
    obj = next(o for o in env.objects if o.type.name == "TextAsset")
    d = obj.read()
    return env, d, json.loads(ta_str(d))


def save_dp_json(env, d, js: dict, guid: str):
    p = os.path.join(DATA, guid)
    raw = json.dumps(js, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    d.m_Script = raw
    d.save()
    out_bytes = env.file.save()
    with open(p, "wb") as f:
        f.write(out_bytes)
    tmp = p + ".tmp"
    if os.path.exists(tmp):
        os.remove(tmp)
    _, _, rt = load_dp_json(guid)
    assert len(rt["rows"]) == len(js["rows"]), f"Round-trip row mismatch for {guid}"
    print(f"  SAVED {guid} ({os.path.getsize(p):,} B, {len(js['rows'])} rows)")


def parse_item_icons(ii_bytes: bytes):
    env = UnityPy.load(ii_bytes)
    obj = next(o for o in env.objects if o.type == ClassIDType.MonoBehaviour)
    raw = bytes(obj.get_raw_data())
    p = 44
    n_spr = struct.unpack_from("<I", raw, p)[0]
    hdr_end = 44 + 4 + 12 * n_spr
    p = hdr_end
    n_keys = struct.unpack_from("<I", raw, p)[0]
    p += 4
    keys = []
    for _ in range(n_keys):
        sl = struct.unpack_from("<I", raw, p)[0]
        p += 4
        keys.append(raw[p : p + sl].decode("utf-8", "replace"))
        p += (sl + 3) & ~3
    n_vals = struct.unpack_from("<I", raw, p)[0]
    p += 4
    vals = list(struct.unpack_from(f"<{n_vals}i", raw, p))
    p += 4 * n_vals
    trailing = raw[p:]
    return env, obj, n_spr, raw[:hdr_end], keys, vals, trailing


def rebuild_item_icons(env, obj, prefix: bytes, keys: list[str], vals: list[int], trailing: bytes, out_path: str):
    out = bytearray(prefix)
    out.extend(struct.pack("<I", len(keys)))
    for k in keys:
        kb = k.encode("utf-8")
        out.extend(struct.pack("<I", len(kb)))
        out.extend(kb)
        pad = (-len(kb)) % 4
        if pad:
            out.extend(b"\x00" * pad)
    out.extend(struct.pack("<I", len(vals)))
    out.extend(struct.pack(f"<{len(vals)}i", *vals))
    out.extend(trailing)

    obj.set_raw_data(bytes(out))
    sf = obj.assets_file
    tmp = out_path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(sf.save())
    os.replace(tmp, out_path)


def choose_icon_idx(
    cid: int,
    name: str,
    b1: int,
    gender: int,
    is_awk: bool,
    pools_bg: dict[tuple[int, int], list[int]],
    pools_b: dict[int, list[int]],
    n_spr: int,
) -> int:
    nl = name.lower()
    is_f = gender == 2 or "(nữ" in nl or "nữ)" in nl
    # Distinct crimson/demon robe icons for the reported pairs
    if cid in (50209, 51209):  # Diêm La y
        return 1464 if is_f else 1439
    if cid in (50187, 51187):  # Huyết Tiên y
        return 1440 if is_f else 1444

    if is_awk or b1 == 8:
        if any(k in nl for k in ("diêm la", "huyết", "xích", "hồng", "ma", "hỏa", "thánh đản")):
            pool = CRIMSON_F if is_f else CRIMSON_M
            return pool[cid % len(pool)]
        if any(k in nl for k in ("hắc", "u minh", "tử")):
            return DARK_POOL[cid % len(DARK_POOL)]
        if any(k in nl for k in ("bạch", "băng", "tuyết")):
            return WHITE_POOL[cid % len(WHITE_POOL)]
        if any(k in nl for k in ("thanh", "bích", "lam", "lục", "ngọc")):
            return BLUE_GREEN_POOL[cid % len(BLUE_GREEN_POOL)]
        if any(k in nl for k in ("hoàng", "kim", "tử tiêu", "long")):
            return GOLD_IMPERIAL_POOL[cid % len(GOLD_IMPERIAL_POOL)]

    if b1 == 4:
        p = pools_bg.get((4, 2 if is_f else 1)) or HAT_POOL
        return p[cid % len(p)]
    if b1 == 7:
        p = pools_bg.get((7, 2 if is_f else 1)) or BAG_POOL
        return p[cid % len(p)]

    p = pools_bg.get((b1, 2 if is_f else 1)) or pools_b.get(b1) or pools_b.get(8) or [1439]
    idx = p[cid % len(p)]
    if not (0 < idx < n_spr):
        idx = 1439
    return idx


def decode_opt_triples(opt_list: list) -> list[str]:
    eff = []
    for i in range(0, len(opt_list) - 2, 3):
        sid, val = int(opt_list[i]), int(opt_list[i + 1])
        if sid in OPT_FMT and val != 0:
            eff.append(OPT_FMT[sid](val))
    return eff


def main():
    print("=== fix_awaken_test_clothes.py ===")

    # 1. Load TSV
    with open(TSV_PATH, "r", encoding="utf-8") as f:
        tsv_lines = [ln.rstrip("\r\n") for ln in f]
    tsv_hdr = tsv_lines[0]
    tsv_rows = [ln.split("\t") for ln in tsv_lines[1:]]
    n_cols = len(tsv_hdr.split("\t"))
    for r in tsv_rows:
        if len(r) < n_cols:
            r.extend([""] * (n_cols - len(r)))

    tsv_clothes_by_id = {int(r[1]): r for r in tsv_rows if r[0] == "Clothes" and r[1].isdigit()}
    print(f"Loaded {len(tsv_clothes_by_id)} Clothes from item_db_unity.tsv")

    # 2. Load equip_rt & item_extra
    ert_env, ert_obj, ert_js = load_dp_json(ERT_GUID)
    ert_by_id = {int(r["key"].split(":")[1]): r for r in ert_js["rows"] if r["key"].startswith("Clothes:")}

    iex_env, iex_obj, iex_js = load_dp_json(IEX_GUID)
    iex_by_id = {int(r["key"].split(":")[1]): r for r in iex_js["rows"] if r["key"].startswith("Clothes:")}

    # 3. Load ItemIcons.asset & build verified non-zero sprite pools by (b1, gender) and b1
    ii_path = os.path.join(DATA, II_GUID)
    ii_bytes = open(ii_path, "rb").read()
    ii_env, ii_obj, n_spr, ii_prefix, ii_keys, ii_vals, ii_trailing = parse_item_icons(ii_bytes)
    ii_map = dict(zip(ii_keys, ii_vals))
    assert len(ii_keys) == len(ii_vals)
    print(f"Loaded ItemIcons.asset: n_spr={n_spr}, n_keys={len(ii_keys)}")

    pools_bg: dict[tuple[int, int], list[int]] = defaultdict(list)
    pools_b: dict[int, list[int]] = defaultdict(list)
    for cid, er in sorted(ert_by_id.items()):
        if cid >= 50000:
            continue
        idx = ii_map.get(f"Clothes:{cid}", -1)
        if 0 < idx < n_spr:
            b1 = int(er.get("b1", -1))
            g = int(er.get("g", 0))
            if idx not in pools_b[b1]:
                pools_b[b1].append(idx)
            if g in (1, 2) and idx not in pools_bg[(b1, g)]:
                pools_bg[(b1, g)].append(idx)

    # 4. Patch ItemIcons.asset for ALL missing Clothes (185 awk_* + 344 older missing)
    added_ii = 0
    assigned_icons: dict[int, int] = {}
    awk_ids = sorted(cid for cid, er in ert_by_id.items() if str(er.get("rec", "")).startswith("awk_"))
    awk_set = set(awk_ids)
    for cid in sorted(tsv_clothes_by_id):
        key = f"Clothes:{cid}"
        cur = ii_map.get(key)
        if cur is not None and 0 < cur < n_spr:
            continue
        er = ert_by_id.get(cid, {})
        b1 = int(er.get("b1", -1))
        g = int(er.get("g", 0))
        nm = tsv_clothes_by_id[cid][2]
        if b1 < 0:
            st = tsv_clothes_by_id[cid][3].upper()
            if "PHUC" in st or "BO-PHUC" in st:
                b1 = 8
            elif "MAO" in st or "HAT" in st or "MASK" in st:
                b1 = 4
            elif "NANG" in st or "BAG" in st:
                b1 = 7
            elif "KHO" in st or "PANT" in st:
                b1 = 1
            elif "DAI" in st or "BELT" in st:
                b1 = 2
            elif "NGOA" in st or "SHOE" in st or "BOOT" in st:
                b1 = 3
            else:
                b1 = 0
        idx = choose_icon_idx(cid, nm, b1, g, cid in awk_set, pools_bg, pools_b, n_spr)
        assert 0 < idx < n_spr, f"Invalid sprite idx {idx} for Clothes:{cid}"
        if key in ii_map:
            pos = ii_keys.index(key)
            ii_vals[pos] = idx
        else:
            ii_keys.append(key)
            ii_vals.append(idx)
        ii_map[key] = idx
        assigned_icons[cid] = idx
        added_ii += 1

    # 5. Patch equip_rt + item_extra for all 185 awk_* Clothes (only when empty!)
    upd_ert = 0
    upd_iex = 0
    for cid in awk_ids:
        er = ert_by_id[cid]
        b1 = int(er.get("b1", 8))
        spec = AWK_SPECS.get(b1, AWK_SPECS[8])
        if not er.get("opt") and int(er.get("df", 0)) == 0:
            er["dm"] = spec["dm"]
            er["df"] = spec["df"]
            er["opt"] = list(spec["opt"])
            upd_ert += 1
        ir = iex_by_id.get(cid)
        if ir is not None and not ir.get("eff"):
            ir["eff"] = list(spec["eff"])
            ir["holes"] = max(int(ir.get("holes", 0)), spec["holes"])
            ir["dur"] = max(int(ir.get("dur", 0)), spec["dur"])
            if int(ir.get("ccost", 0)) == 0:
                ir["ccost"] = spec["price_sell"]
            ir["cidx"] = 5
            upd_iex += 1

    # Also backfill item_extra.eff[] for any other Clothes that has non-empty equip_rt.opt[]
    backfill_iex = 0
    for cid, ir in iex_by_id.items():
        if ir.get("eff"):
            continue
        er = ert_by_id.get(cid)
        if er and er.get("opt"):
            eff = decode_opt_triples(er["opt"])
            if eff:
                ir["eff"] = eff
                backfill_iex += 1

    # 6. Patch item_db_unity.tsv (desc, prices, sockets for awk_*; icon_index col 17 for newly iconed)
    upd_tsv_desc = 0
    upd_tsv_icon = 0
    for r in tsv_rows:
        if r[0] != "Clothes" or not r[1].isdigit():
            continue
        cid = int(r[1])
        if cid in awk_set:
            er = ert_by_id[cid]
            spec = AWK_SPECS.get(int(er.get("b1", 8)), AWK_SPECS[8])
            if "vật phẩm test" in r[20].lower() or not r[20].strip():
                r[20] = spec["desc"]
                upd_tsv_desc += 1
            if not r[5].strip() or r[5].strip() == "0":
                r[5] = str(spec["price_buy"])
            if not r[6].strip() or r[6].strip() == "0":
                r[6] = str(spec["price_sell"])
            if not r[23].strip() or r[23].strip() == "0":
                r[23] = str(spec["holes"])
        if (not r[17].strip() or r[17].strip() == "0") and f"Clothes:{cid}" in ii_map:
            idx = ii_map[f"Clothes:{cid}"]
            if 0 < idx < n_spr:
                r[17] = str(idx)
                upd_tsv_icon += 1

    print(
        f"Changes: ItemIcons=+{added_ii}, equip_rt={upd_ert}, item_extra={upd_iex} "
        f"(backfill={backfill_iex}), tsv_desc={upd_tsv_desc}, tsv_icon={upd_tsv_icon}"
    )

    # 7. Save all 5 files + update maps.json
    if added_ii > 0:
        rebuild_item_icons(ii_env, ii_obj, ii_prefix, ii_keys, ii_vals, ii_trailing, ii_path)
        # Round-trip check
        _, _, n_spr2, _, k2, v2, _ = parse_item_icons(open(ii_path, "rb").read())
        assert n_spr2 == n_spr and len(k2) == len(ii_keys) and len(v2) == len(ii_vals)
        chk_map = dict(zip(k2, v2))
        for probe in (50209, 51209, 50187, 51187):
            assert 0 < chk_map[f"Clothes:{probe}"] < n_spr2
        print(f"  SAVED {II_GUID} ({os.path.getsize(ii_path):,} B, {len(k2)} keys, round-trip OK)")
    else:
        print(f"  SKIP {II_GUID} (already up to date)")

    if upd_ert > 0:
        save_dp_json(ert_env, ert_obj, ert_js, ERT_GUID)
    else:
        print(f"  SKIP {ERT_GUID} (already up to date)")

    if upd_iex > 0 or backfill_iex > 0:
        save_dp_json(iex_env, iex_obj, iex_js, IEX_GUID)
    else:
        print(f"  SKIP {IEX_GUID} (already up to date)")

    if upd_tsv_desc > 0 or upd_tsv_icon > 0:
        new_tsv = "\n".join([tsv_hdr] + ["\t".join(r) for r in tsv_rows]) + "\n"
        with open(TSV_PATH, "w", encoding="utf-8") as f:
            f.write(new_tsv)
        print(f"  SAVED item_db_unity.tsv ({os.path.getsize(TSV_PATH):,} B)")

        st_env = UnityPy.load(SHARED_TEXT_BUNDLE)
        sf = next(v for k, v in st_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
        patched = False
        for o in st_env.objects:
            if o.type.name == "TextAsset":
                d = o.read()
                if "item_db" in d.m_Name.lower():
                    d.m_Script = new_tsv.encode("utf-8")
                    d.save()
                    patched = True
                    break
        assert patched, "item_db_unity not found in shared_text_0.bundle"
        sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
        st_bytes = st_env.file.save(packer="lz4")
        with open(SHARED_TEXT_BUNDLE, "wb") as f:
            f.write(st_bytes)
        md5 = hashlib.md5(st_bytes).hexdigest()
        mj = json.load(open(MAPS_JSON, "r", encoding="utf-8"))
        for pk in mj["packs"]:
            if pk["name"] == "shared_text_0":
                pk["md5"] = md5
                pk["size"] = len(st_bytes)
                break
        with open(MAPS_JSON, "w", encoding="utf-8") as f:
            json.dump(mj, f, ensure_ascii=False, separators=(",", ":"))
        # Round-trip verify shared_text_0.bundle
        chk_st = UnityPy.load(SHARED_TEXT_BUNDLE)
        chk_txt = next(
            ta_str(o.read())
            for o in chk_st.objects
            if o.type.name == "TextAsset" and "item_db" in o.read().m_Name.lower()
        )
        assert "vật phẩm test" not in chk_txt.lower(), "Found leftover placeholder test description!"
        print(f"  SAVED shared_text_0.bundle ({len(st_bytes):,} B, md5={md5}, round-trip OK)")
    else:
        print("  SKIP item_db_unity.tsv & shared_text_0.bundle (already up to date)")

    # 8. Print final probes
    print("\n=== Final Verification Probes ===")
    for probe in (50209, 51209, 50187, 51187):
        r = tsv_clothes_by_id[probe]
        print(f"Clothes:{probe} ({r[2]}): icon={ii_map[f'Clothes:{probe}']} tsv_icon={r[17]} desc={r[20]}")
        print(f"  equip_rt  : df={ert_by_id[probe].get('df')} opt={ert_by_id[probe].get('opt')}")
        print(f"  item_extra: holes={iex_by_id[probe].get('holes')} dur={iex_by_id[probe].get('dur')} ccost={iex_by_id[probe].get('ccost')} eff={iex_by_id[probe].get('eff')}")


if __name__ == "__main__":
    main()
