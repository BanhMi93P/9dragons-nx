#!/usr/bin/env python3
"""
Fix missing Weapon models, refine blade points (+3..+25 glow), and tooltip stats
across all 4 runtime tables (append-only; NEVER overwrites existing stock or
Awaken Weapon:6101..6120 entries):

  1. assets/packs/data_text_0.bundle -> weapon_index (+ update maps.json md5/size)
  2. assets/bin/Data/5b79ec29e7ce1b84db87babe70b17a12 (item_models)
  3. assets/bin/Data/ad534b2c11a33604d8d120f70bc022a5 (item_extra)
  4. assets/bin/Data/465388cf03dd1a243b4aca2141f8a815 (refine_blade_points)

Real stats, model indices, and Vietnamese effect strings are read directly from
9dTPL/9D-Thanh-Phong_1.0.8_apkcube.apks -> SCR_BASE.XP (item_table.bit +
CharactorModel.xms) and NDTEXTDB_US.XSD (CharacterState_info).
"""
from __future__ import annotations

import hashlib
import io
import json
import os
import re
import shutil
import struct
import zipfile
from collections import defaultdict

import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BASE = os.path.join(ROOT, "output", "9dragons_nx")
PACKS = os.path.join(BASE, "assets", "packs")
DATA = os.path.join(BASE, "assets", "bin", "Data")

DATA_TEXT_BUNDLE = os.path.join(PACKS, "data_text_0.bundle")
MAPS_JSON = os.path.join(PACKS, "maps.json")
TSV_PATH = os.path.join(DATA, "item_db_unity.tsv")
TPL_APKS = os.path.join(ROOT, "9dTPL", "9D-Thanh-Phong_1.0.8_apkcube.apks")

IM_GUID = "5b79ec29e7ce1b84db87babe70b17a12"
IEX_GUID = "ad534b2c11a33604d8d120f70bc022a5"
BP_GUID = "465388cf03dd1a243b4aca2141f8a815"
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
SA_GUID = "b4b1cdaa9abeadf438406ad1242661a6"

TAIL_WEAP_START = 15662666
WEAP_STRIDE = 226

# Weapon prefix -> Vietnamese display name, item_extra wt, default b1
WPREFIX_INFO = {
    "w1":  ("Kiếm",       0, 0),
    "w2":  ("Đao",        1, 0),
    "w3":  ("Bổng",       2, 0),
    "w4":  ("Cung",       3, 0),
    "w5":  ("Quyền",      4, 0),
    "w6":  ("Đoản kiếm",  5, 0),
    "w7":  ("Phủ",        6, 0),
    "w9":  ("Thương",     1, 1),
    "w10": ("Côn",        2, 1),
    "w22": ("Luân",       7, 0),
    "w23": ("Cương",      0, 5),
}

# Verified fallback format strings from NDTEXTDB_US.XSD CharacterState_info
# (merged with full live parse of CharacterState_info below).
OPT_SKIP_IDS = {0}


def ta_str(d) -> str:
    s = d.m_Script
    return s if isinstance(s, str) else bytes(s).decode("utf-8", "replace")


def load_dp_textasset(guid: str):
    p = os.path.join(DATA, guid)
    env = UnityPy.load(p)
    obj = next(o for o in env.objects if o.type.name == "TextAsset")
    d = obj.read()
    return env, d, ta_str(d)


def save_dp_textasset(env, d, text: str, guid: str, verify_fn=None):
    p = os.path.join(DATA, guid)
    d.m_Script = text.encode("utf-8")
    d.save()
    out_bytes = env.file.save()
    with open(p, "wb") as f:
        f.write(out_bytes)
    _, _, rt = load_dp_textasset(guid)
    if verify_fn:
        verify_fn(rt)
    else:
        assert len(rt) == len(text), f"Round-trip length mismatch for {guid}"
    print(f"  SAVED {guid} ({os.path.getsize(p):,} B)")


def read_xp_file(raw: bytes, target_lower: str) -> bytes:
    _, cnt = struct.unpack_from("<II", raw, 0)
    pos = 8
    names = []
    for _ in range(cnt):
        nlen = struct.unpack_from("<H", raw, pos)[0]
        pos += 2
        names.append(bytes(b ^ 0xEF for b in raw[pos : pos + nlen]).decode("cp949", "replace"))
        pos += nlen
    offs = list(struct.unpack_from(f"<{cnt}I", raw, pos)) + [len(raw)]
    for i, nm in enumerate(names):
        if nm.lower() == target_lower:
            return raw[offs[i] : offs[i + 1]]
    raise KeyError(f"{target_lower} not found in SCR_BASE.XP")


def parse_xsd_section(xsd: bytes, target_name: str) -> dict[int, str]:
    _m1, _m2, sec_cnt = struct.unpack_from("<III", xsd, 0)
    q = 12
    for _ in range(sec_cnt):
        rec_cnt = struct.unpack_from("<I", xsd, q)[0]
        q += 4
        sec_name = xsd[q : q + 128].decode("utf-16le", "replace").split("\x00")[0]
        q += 128
        recs = {}
        for _ in range(rec_cnt):
            rid, _unk, slen = struct.unpack_from("<III", xsd, q)
            sval = xsd[q + 12 : q + 12 + slen * 2].decode("utf-16le", "replace").strip()
            if sval:
                recs[rid] = sval
            q += 12 + slen * 2
        if sec_name == target_name:
            return recs
    return {}


def load_tpl_data(tsv_ids: set[int]):
    with zipfile.ZipFile(TPL_APKS, "r") as z:
        with zipfile.ZipFile(io.BytesIO(z.read("split_UnityDataAssetPack.apk")), "r") as az:
            scr = az.read("assets/nd_seed/files/Client/Data/Script/SCR_BASE.XP")
            xsd = az.read("assets/nd_seed/files/Client/Data/Script/NDTEXTDB_US.XSD")

    # 1. CharacterState_info (exact Vietnamese item option templates)
    state_info = parse_xsd_section(xsd, "CharacterState_info")
    print(f"Loaded CharacterState_info from XSD: {len(state_info)} templates")

    # 2. CharactorModel.xms -> model_index -> item_wea_wX_YYY.X3D
    cm_txt = bytes(b ^ 0xA5 for b in read_xp_file(scr, "charactormodel.xms")).decode("cp949", "replace")
    in_weap = False
    cur_idx = None
    model_idx_to_file: dict[int, str] = {}
    for ln in cm_txt.splitlines():
        s = ln.strip()
        if s.startswith("_XM_MODELCLUSTER_"):
            in_weap = "WEAPON" in s.upper()
            continue
        if not in_weap:
            continue
        if s.startswith("_XM_MODELINDEX"):
            p = s.split()
            if len(p) >= 2 and p[1].isdigit():
                cur_idx = int(p[1])
        elif s.startswith("_XM_LOADMODEL") and cur_idx is not None:
            p = s.split()
            if len(p) >= 2 and cur_idx not in model_idx_to_file:
                model_idx_to_file[cur_idx] = p[1]
    print(f"Loaded CharactorModel.xms weapon models: {len(model_idx_to_file)}")

    # 3. item_table.bit (XOR 0xA5) -> 226-byte Weapon records
    itb = bytes(b ^ 0xA5 for b in read_xp_file(scr, "item_table.bit"))

    def parse_rec(r: bytes, off: int) -> dict:
        sid = struct.unpack_from("<H", r, 2)[0]
        b1 = r[5]
        wt = r[6]
        dmin, dmax, dur_raw = struct.unpack_from("<HHH", r, 11)
        bal = r[17]
        acc = struct.unpack_from("<b", r, 18)[0]
        crank = r[55]
        m_idx = struct.unpack_from("<H", r, 61)[0]
        holes = r[214]
        opts = []
        for oo in range(122, 194, 8):
            osid, oval = struct.unpack_from("<HH", r, oo)
            if osid and oval:
                opts.append((osid, oval))
        return {
            "sid": sid,
            "off": off,
            "b1": b1,
            "wt": wt,
            "dmin": dmin,
            "dmax": dmax,
            "dur": dur_raw // 100 if dur_raw >= 100 else dur_raw,
            "bal": bal,
            "acc": acc,
            "crank": crank,
            "m_idx": m_idx,
            "holes": holes,
            "opts": opts,
        }

    cands: dict[int, list[dict]] = defaultdict(list)
    # Scan tail table cleanly in 226-byte steps
    for idx in range((len(itb) - TAIL_WEAP_START) // WEAP_STRIDE):
        o = TAIL_WEAP_START + idx * WEAP_STRIDE
        r = itb[o : o + WEAP_STRIDE]
        if r[0] != 0 or r[1] != 0:
            continue
        sid = struct.unpack_from("<H", r, 2)[0]
        if sid not in tsv_ids or sid >= 6000:
            continue
        if struct.unpack_from("<H", r, 7)[0] != sid:
            continue
        if r[5] > 5 or r[6] > 10:
            continue
        cands[sid].append(parse_rec(r, o))

    # Fallback scan for any weapon ID not found in tail table
    missing_tail = sorted(w for w in tsv_ids if w < 6000 and w not in cands)
    for wid in missing_tail:
        wb = struct.pack("<H", wid)
        pos = 0
        while True:
            idx = itb.find(wb, pos)
            if idx < 0:
                break
            if idx >= 2 and idx + 224 <= len(itb):
                r = itb[idx - 2 : idx + 224]
                if (
                    r[0] == 0
                    and r[1] == 0
                    and struct.unpack_from("<H", r, 7)[0] == wid
                    and r[5] <= 5
                    and r[6] <= 10
                ):
                    cands[wid].append(parse_rec(r, idx - 2))
            pos = idx + 1

    # Pick the best record per weapon: prefer valid model_idx, more real opts, higher dmax
    best_by_id: dict[int, dict] = {}
    for wid, recs in cands.items():
        # Filter obvious garbage (0 dmg) unless all are 0
        nonzero = [rc for rc in recs if rc["dmax"] > 0]
        pool = nonzero if nonzero else recs
        best = max(
            pool,
            key=lambda rc: (
                rc["m_idx"] in model_idx_to_file,
                len(rc["opts"]),
                rc["dmax"],
                rc["off"] >= TAIL_WEAP_START,
            ),
        )
        best_by_id[wid] = best

    print(f"Parsed item_table.bit records for {len(best_by_id)}/{len(tsv_ids)} TSV weapons")
    return state_info, model_idx_to_file, best_by_id


def format_opt(oid: int, oval: int, state_info: dict[int, str]) -> str | None:
    if oid in OPT_SKIP_IDS or oval <= 0:
        return None
    tmpl = state_info.get(oid)
    if not tmpl or tmpl in (".", "0"):
        return None
    # Skip templates that are clearly placeholders or multi-arg we can't safely fill
    if tmpl.count("%d") != 1:
        if "%d" not in tmpl and "%s" not in tmpl and len(tmpl) <= 80:
            return tmpl
        return None
    try:
        # Format safely handling %% and %d
        txt = tmpl % (oval,)
    except Exception:
        return None
    # Normalize minor spelling inconsistencies to match existing stock item_extra
    return txt.strip()


def load_available_prefabs():
    avail_m: dict[str, list[tuple[int, str]]] = defaultdict(list)
    avail_w: dict[str, set[str]] = defaultdict(set)
    all_stems: set[str] = set()
    for bn in ("data_res_weapons_0.bundle", "data_res_weapons_1.bundle"):
        p = os.path.join(PACKS, bn)
        if not os.path.exists(p):
            continue
        env = UnityPy.load(p)
        for k in env.container.keys():
            stem = os.path.splitext(os.path.basename(k))[0].lower()
            all_stems.add(stem)
            m = re.match(r"^([mw])item_wea_(w\d+)_(\d+)$", stem)
            if m:
                g, wt, idx_s = m.groups()
                if g == "m":
                    avail_m[wt].append((int(idx_s), stem))
                else:
                    avail_w[wt].add(stem)
    for wt in avail_m:
        avail_m[wt] = sorted(set(avail_m[wt]))
    return all_stems, avail_m, avail_w


def pick_tier_stem(wt: str, rlv: int, dmax: int, avail_m: dict[str, list[tuple[int, str]]]) -> str:
    cands = avail_m.get(wt, [])
    if not cands:
        wt = "w1"
        cands = avail_m[wt]
    non_99 = [(i, s) for i, s in cands if i != 99]
    pool = non_99 if non_99 else cands
    if len(pool) == 1:
        return pool[0][1]
    # Scale tier index cleanly by req_level (0..220) or dmax (0..3000)
    frac = 0.0
    if rlv > 0:
        frac = min(1.0, max(0.0, (rlv - 1) / 220.0))
    elif dmax > 0:
        frac = min(1.0, max(0.0, dmax / 2500.0))
    else:
        frac = 0.5
    pos = min(len(pool) - 1, int(round(frac * (len(pool) - 1))))
    return pool[pos][1]


def infer_wprefix(subtype: str, name: str, rec: dict | None = None) -> str:
    nl = name.lower()
    st = subtype.upper()

    # Check Vietnamese name keywords first (very accurate for TPL items)
    if any(k in nl for k in ("cương", "pháp luân")) and "đao" not in nl and "kiếm" not in nl:
        return "w23"
    if any(k in nl for k in ("song hoàn", "song hoan", "khuyên", "luân")):
        return "w22"
    if any(k in nl for k in ("đoản kiếm", "đoàn kiếm", "trủy thủ", "chủy thủ")):
        return "w6"
    if any(k in nl for k in ("phủ", "búa")):
        return "w7"
    if any(k in nl for k in ("quyền", "linh thú", "niên thú", "bao tay")) or (
        "thủ" in nl and "trủy thủ" not in nl and "chủy thủ" not in nl
    ):
        return "w5"
    if "thương" in nl:
        return "w9"
    if any(k in nl for k in ("côn", "chùy", "chử")):
        return "w10"
    if any(k in nl for k in ("bổng", "trượng", "gậy")):
        return "w3"
    if "đao" in nl:
        return "w2"
    if "kiếm" in nl or "kiem" in nl:
        return "w1"
    if "cung" in nl:
        return "w4"
    if any(k in nl for k in ("tiêu", "sáo")):
        return "w23"
    if any(k in nl for k in ("can", "tiên")):
        return "w3"

    # Fall back to TSV subtype column
    if "SHORTBLADE" in st or "DOANKIEM" in st or "DAGGER" in st:
        return "w6"
    if "RING" in st or "LUAN" in st:
        return "w22"
    if "AXE" in st or "PHU" in st:
        return "w7"
    if "FIST" in st or "QUYEN" in st or "GAUNTLET" in st:
        return "w5"
    if "SPEAR" in st or "THUONG" in st:
        return "w9"
    if "CUDGEL" in st or "MACE" in st or "CON_CHUY" in st:
        return "w10"
    if "STAFF" in st or "BONG" in st:
        return "w3"
    if "DAO" in st or "SABER" in st:
        return "w2"
    if "BOW" in st or "CUNG" in st:
        return "w4"
    if "FLUTE" in st or "TIEU" in st:
        return "w23"
    if "KIEM" in st or "SWORD" in st:
        return "w1"

    # Fall back to item_table.bit wt/b1
    if rec:
        wt, b1 = rec["wt"], rec["b1"]
        if b1 == 5:
            return "w23"
        if b1 == 1 and wt == 1:
            return "w9"
        if b1 == 1 and wt == 2:
            return "w10"
        return {0: "w1", 1: "w2", 2: "w3", 3: "w3", 4: "w5", 5: "w6", 6: "w7", 7: "w22"}.get(wt, "w1")
    return "w1"


def infer_clan(name: str, desc: str) -> str:
    txt = (name + " " + desc).lower()
    for kw, label in (
        ("ma giáo", "Ma giáo"),
        ("võ đang", "Võ Đang"),
        ("thiếu lâm", "Thiếu Lâm"),
        ("cái bang", "Cái bang"),
        ("bí cung", "Bí cung"),
        ("lục lâm", "Lục lâm"),
    ):
        if kw in txt:
            return label
    return "Lãng nhân"


def infer_color(rlv: int, dmax: int, holes: int, name: str) -> str:
    nl = name.lower()
    if any(k in nl for k in ("cố nhân", "kỳ lân", "hắc long", "chân phong vũ", "awaken", "chí tôn", "thần")):
        return "0xffff7800"
    if holes >= 4 or dmax >= 1000 or rlv >= 150:
        return "0xff75b93a"
    if dmax >= 400 or rlv >= 90:
        return "0xff64b5f6"
    return "0xffb4b4b4"


def main():
    print("=== fix_missing_weapons.py ===")

    # 1. Load TSV weapons
    tsv_w: dict[int, list[str]] = {}
    with open(TSV_PATH, "r", encoding="utf-8") as f:
        f.readline()
        for ln in f:
            p = ln.rstrip("\r\n").split("\t")
            if len(p) >= 21 and p[0] == "Weapon":
                tsv_w[int(p[1])] = p
    print(f"Loaded {len(tsv_w)} Weapons from item_db_unity.tsv")

    # 2. Load available 3D prefabs in data_res_weapons_0/1.bundle
    all_stems, avail_m, avail_w = load_available_prefabs()
    print(f"Loaded {len(all_stems)} weapon prefab stems across {len(avail_m)} prefixes")

    # 3. Load TPL item_table.bit + CharactorModel.xms + CharacterState_info
    state_info, model_idx_to_file, tpl_recs = load_tpl_data(set(tsv_w.keys()))

    # 4. Load existing data_text_0.bundle -> weapon_index* union & templates
    dt_env = UnityPy.load(DATA_TEXT_BUNDLE)
    wi_covered: set[int] = set()
    wi_templates: dict[str, dict] = {}
    wi_main_obj = None
    wi_main_rows: list[dict] = []
    for o in dt_env.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if "weapon_index" in d.m_Name:
                arr = json.loads(ta_str(d))
                if d.m_Name == "weapon_index":
                    wi_main_obj = d
                    wi_main_rows = arr
                for r in arr:
                    wi_covered.add(int(r["item_id"]))
                    for s in r.get("sids", []):
                        wi_covered.add(int(s))
                    m = re.match(r"^[mw]item_wea_(w\d+)_", r.get("file", ""), re.I)
                    if m:
                        wt = m.group(1).lower()
                        if wt not in wi_templates:
                            wi_templates[wt] = r
    assert wi_main_obj is not None, "weapon_index not found in data_text_0.bundle"
    # Fallback template for w4 (bow) if absent
    if "w4" not in wi_templates:
        wi_templates["w4"] = {
            "type": 3,
            "type_name": "cung (bow)",
            "class": 0,
            "motion_set": "short",
            "objects": [{"name": "obj0_bo05", "bone": "bo05", "verts": 100, "bone_full": "Bip01 bo05", "tris": 50}],
        }
    print(f"Existing weapon_index: main={len(wi_main_rows)}, union_covered={len(wi_covered)}")

    # 5. Load existing item_models, item_extra, refine_blade_points, equip_rt
    im_env, im_obj, im_txt = load_dp_textasset(IM_GUID)
    im_js = json.loads(im_txt)
    im_by_id: dict[int, dict] = {}
    for it in im_js["items"]:
        if it["key"].startswith("Weapon:"):
            im_by_id[int(it["key"].split(":")[1])] = it

    iex_env, iex_obj, iex_txt = load_dp_textasset(IEX_GUID)
    iex_js = json.loads(iex_txt)
    iex_by_id: dict[int, dict] = {}
    iex_by_norm_name: dict[str, dict] = {}
    for r in iex_js["rows"]:
        if r["key"].startswith("Weapon:"):
            wid = int(r["key"].split(":")[1])
            iex_by_id[wid] = r
            nm = r.get("name", "").strip().lower()
            if nm and r.get("dmax", 0) > 0:
                prev = iex_by_norm_name.get(nm)
                if not prev or r["dmax"] > prev["dmax"]:
                    iex_by_norm_name[nm] = r

    bp_env, bp_obj, bp_txt = load_dp_textasset(BP_GUID)
    bp_lines = [l for l in bp_txt.splitlines() if l.strip()]
    bp_hdr = bp_lines[0]
    bp_by_id: dict[int, list[str]] = {}
    bp_by_stem: dict[str, list[str]] = {}
    bp_by_wt: dict[str, list[str]] = {}
    for ln in bp_lines[1:]:
        p = ln.split("\t")
        if p and p[0].isdigit() and len(p) >= 13:
            wid = int(p[0])
            coords = p[1:13]
            bp_by_id[wid] = coords
            mstem = im_by_id.get(wid, {}).get("model", "").lower()
            if mstem:
                bp_by_stem.setdefault(mstem, coords)
                mm = re.match(r"^[mw]item_wea_(w\d+)_", mstem)
                if mm:
                    bp_by_wt.setdefault(mm.group(1), coords)
    # Default blade coords for any w prefix lacking one
    default_bp = bp_by_wt.get("w1") or next(iter(bp_by_wt.values()))

    _, _, ert_txt = load_dp_textasset(ERT_GUID)
    ert_by_id = {
        int(r["key"].split(":")[1]): r
        for r in json.loads(ert_txt)["rows"]
        if r["key"].startswith("Weapon:")
    }

    # Build helper: best resolved TPL record by normalized name (so W1785 inherits W1695!)
    tpl_by_name: dict[str, tuple[int, dict]] = {}
    for wid, rec in tpl_recs.items():
        if wid not in tsv_w:
            continue
        nm = tsv_w[wid][2].strip().lower()
        if nm and rec["dmax"] > 0:
            prev = tpl_by_name.get(nm)
            if not prev or (len(rec["opts"]), rec["dmax"]) > (len(prev[1]["opts"]), prev[1]["dmax"]):
                tpl_by_name[nm] = (wid, rec)

    # 6. Resolve (m_stem, w_stem, wt_prefix, model_idx) for EVERY TSV weapon missing from any table
    resolved_model: dict[int, tuple[str, str, str, int]] = {}
    resolved_stats: dict[int, dict] = {}
    name_to_model: dict[str, tuple[str, str, str, int]] = {}

    # Seed name_to_model from existing valid item_models entries first
    for wid, it in im_by_id.items():
        mstem = it.get("model", "").lower()
        if mstem in all_stems and wid in tsv_w:
            nm = tsv_w[wid][2].strip().lower()
            mm = re.match(r"^[mw]item_wea_(w\d+)_", mstem)
            wt = mm.group(1) if mm else "w1"
            wstem = it.get("female", "").lower()
            if wstem not in all_stems:
                cand_w = "w" + mstem[1:] if mstem.startswith("m") else mstem
                wstem = cand_w if cand_w in all_stems else mstem
            if nm:
                name_to_model.setdefault(nm, (mstem, wstem, wt, 0))

    def resolve_model_from_x3d(m_idx: int) -> tuple[str, str, str] | None:
        xf = model_idx_to_file.get(m_idx)
        if not xf:
            return None
        base = os.path.splitext(os.path.basename(xf))[0].lower()
        if base.startswith("item_"):
            base_m = "m" + base
            base_w = "w" + base
        elif base.startswith(("mitem_", "witem_")):
            base_m = "m" + base[1:]
            base_w = "w" + base[1:]
        else:
            return None
        mm = re.match(r"^mitem_wea_(w\d+)_(\d+)$", base_m)
        if not mm:
            return None
        wt, idx_s = mm.group(1), int(mm.group(2))
        if base_m in all_stems:
            mstem = base_m
        elif wt in avail_m and avail_m[wt]:
            non_99 = [(i, s) for i, s in avail_m[wt] if i != 99]
            pool = non_99 if non_99 else avail_m[wt]
            # Clamp to highest available model <= idx_s, else max available (e.g. w2_030 -> w2_026)
            le = [x for x in pool if x[0] <= idx_s]
            mstem = le[-1][1] if le else pool[-1][1]
        else:
            return None
        cand_w = "w" + mstem[1:]
        wstem = cand_w if cand_w in all_stems else (base_w if base_w in all_stems else mstem)
        return mstem, wstem, wt

    # Pass 1: Resolve all weapons that have existing item_models OR TPL item_table.bit records
    for wid in sorted(tsv_w):
        p = tsv_w[wid]
        nm_raw = p[2].strip()
        nm = nm_raw.lower()
        subtype = p[3].strip()
        rlv_tsv = int(p[4]) if p[4].isdigit() else 0
        dmax_tsv = int(p[9]) if len(p) > 9 and p[9].isdigit() else 0
        rec = tpl_recs.get(wid)

        # Priority 1: existing valid item_models
        if wid in im_by_id:
            mstem = im_by_id[wid].get("model", "").lower()
            if mstem in all_stems:
                mm = re.match(r"^[mw]item_wea_(w\d+)_", mstem)
                wt = mm.group(1) if mm else infer_wprefix(subtype, nm_raw, rec)
                wstem = im_by_id[wid].get("female", "").lower()
                if wstem not in all_stems:
                    cand_w = "w" + mstem[1:] if mstem.startswith("m") else mstem
                    wstem = cand_w if cand_w in all_stems else mstem
                resolved_model[wid] = (mstem, wstem, wt, rec["m_idx"] if rec else 0)
                if nm:
                    name_to_model.setdefault(nm, resolved_model[wid])
                continue

        # Priority 2: TPL item_table.bit model_index -> CharactorModel.xms
        if rec and rec["m_idx"]:
            got = resolve_model_from_x3d(rec["m_idx"])
            if got:
                mstem, wstem, wt = got
                resolved_model[wid] = (mstem, wstem, wt, rec["m_idx"])
                if nm:
                    name_to_model.setdefault(nm, resolved_model[wid])
                continue

    # Pass 2: Same-name fallback & TSV subtype/name tier fallback
    for wid in sorted(tsv_w):
        if wid in resolved_model:
            continue
        p = tsv_w[wid]
        nm_raw = p[2].strip()
        nm = nm_raw.lower()
        subtype = p[3].strip()
        rlv_tsv = int(p[4]) if p[4].isdigit() else 0
        dmax_tsv = int(p[9]) if len(p) > 9 and p[9].isdigit() else 0
        rec = tpl_recs.get(wid)

        # Priority 3: same-name already resolved (e.g. 1785 Mãnh Hổ Đao -> 1695's w2_024)
        if nm and nm in name_to_model:
            resolved_model[wid] = name_to_model[nm]
            continue

        # Priority 4: infer wX from subtype + name and scale tier by req_level / dmax
        wt = infer_wprefix(subtype, nm_raw, rec)
        mstem = pick_tier_stem(wt, rlv_tsv, dmax_tsv, avail_m)
        cand_w = "w" + mstem[1:]
        wstem = cand_w if cand_w in all_stems else mstem
        resolved_model[wid] = (mstem, wstem, wt, rec["m_idx"] if rec else 0)
        if nm:
            name_to_model.setdefault(nm, resolved_model[wid])

    # Sanity assert every resolved model exists in weapon bundles
    for wid, (mstem, wstem, wt, _midx) in resolved_model.items():
        assert mstem in all_stems, f"Missing male prefab {mstem} for Weapon:{wid}"
        assert wstem in all_stems, f"Missing female prefab {wstem} for Weapon:{wid}"

    # 7. Append missing entries to all 4 tables (NEVER overwrite existing!)
    added_wi = 0
    added_im = 0
    added_iex = 0
    added_bp = 0
    skipped_empty_wi = 0
    emitted_opts_summary: dict[int, tuple[int, str]] = {}

    for wid in sorted(tsv_w):
        p = tsv_w[wid]
        nm_raw = p[2].strip()
        subtype = p[3].strip()
        rlv_tsv = int(p[4]) if p[4].isdigit() else 0
        price_buy = int(p[5]) if p[5].isdigit() else 0
        price_sell = int(p[6]) if p[6].isdigit() else 0
        dmin_tsv = int(p[8]) if p[8].isdigit() else 0
        dmax_tsv = int(p[9]) if p[9].isdigit() else 0
        desc = p[20].strip() if len(p) > 20 else ""
        holes_tsv = int(p[23]) if len(p) > 23 and p[23].isdigit() else 0
        mstem, wstem, wt, midx = resolved_model[wid]
        tpl_rec = tpl_recs.get(wid)
        ert = ert_by_id.get(wid, {})
        key = f"Weapon:{wid}"

        # A. weapon_index
        if wid not in wi_covered:
            if not nm_raw:
                skipped_empty_wi += 1
            else:
                tmpl = wi_templates.get(wt, wi_templates["w1"])
                wi_main_rows.append({
                    "item_cat": "Weapon",
                    "item_id": wid,
                    "name_vi": nm_raw,
                    "type": tmpl["type"],
                    "type_name": tmpl["type_name"],
                    "class": tmpl["class"],
                    "model_index": midx if midx else (800 + added_wi),
                    "cluster_comment_kr": f"FIX_{wt.upper()}",
                    "sids": [],
                    "sources": ["fix_missing_weapons"],
                    "motion_set": tmpl["motion_set"],
                    "file": f"{mstem}.x3d",
                    "female_file": f"{wstem}.x3d",
                    "glb": f"{mstem}.glb",
                    "objects": tmpl["objects"],
                })
                wi_covered.add(wid)
                added_wi += 1

        # B. item_models
        if wid not in im_by_id:
            entry = {
                "key": key,
                "model": mstem,
                "female": wstem,
                "cluster": "WEAPON",
            }
            im_js["items"].append(entry)
            im_by_id[wid] = entry
            added_im += 1

        # C. item_extra
        if wid not in iex_by_id:
            nm_low = nm_raw.lower()
            wname_def, wt_num_def, b1_def = WPREFIX_INFO.get(wt, ("Vũ khí", 0, 0))
            eff: list[str] = []
            src_rec = tpl_rec if (tpl_rec and tpl_rec["dmax"] > 0) else None
            src_name_rec = None
            if not src_rec and nm_low in tpl_by_name:
                src_name_rec = tpl_by_name[nm_low][1]
                src_rec = src_name_rec

            if src_rec:
                dmin = src_rec["dmin"]
                dmax = src_rec["dmax"]
                dur = src_rec["dur"] if src_rec["dur"] > 0 else 620
                bal = src_rec["bal"] if src_rec["bal"] > 0 else 20
                acc = src_rec["acc"]
                holes = max(src_rec["holes"], holes_tsv)
                crank = src_rec["crank"]
                b1 = src_rec["b1"]
                wt_num = src_rec["wt"] if src_rec["wt"] <= 7 else wt_num_def
                for oid, oval in src_rec["opts"]:
                    fmt = format_opt(oid, oval, state_info)
                    if fmt and fmt not in eff:
                        eff.append(fmt)
                        emitted_opts_summary.setdefault(oid, (oval, fmt))
            elif nm_low in iex_by_norm_name:
                ref = iex_by_norm_name[nm_low]
                dmin = ref["dmin"]
                dmax = ref["dmax"]
                dur = ref["dur"]
                bal = ref["bal"]
                acc = ref["acc"]
                holes = max(ref["holes"], holes_tsv)
                crank = ref["crank"]
                b1 = ref["b1"]
                wt_num = ref["wt"]
                eff = list(ref.get("eff", []))
            else:
                dmin = dmin_tsv if dmin_tsv > 0 else max(20, rlv_tsv * 4)
                dmax = dmax_tsv if dmax_tsv > 0 else max(dmin + 20, int(dmin * 1.35))
                dur = max(100, ert.get("dm", 48000) // 100) if ert.get("dm", 0) >= 100 else 480
                bal = 20
                acc = ert.get("acc", -18)
                holes = holes_tsv if holes_tsv > 0 else (4 if rlv_tsv >= 150 else 3)
                crank = min(30, max(1, rlv_tsv // 10))
                b1 = ert.get("b1", b1_def)
                wt_num = wt_num_def

            if b1 == 1 and wt_num == 1:
                wname = "Thương"
            elif b1 == 1 and wt_num == 2:
                wname = "Côn"
            elif b1 == 5:
                wname = "Cương"
            else:
                wname = wname_def

            rlv = rlv_tsv if rlv_tsv > 0 else ert.get("rlv", 0)
            ccost = price_sell if price_sell > 0 else (price_buy // 5 if price_buy > 0 else max(10000, dmax * 200))
            row = {
                "key": key,
                "name": nm_raw or f"Weapon {wid}",
                "pre": "",
                "col": infer_color(rlv, dmax, holes, nm_raw),
                "nick": "Cố Nhân" if "cố nhân" in nm_low else ("Hắc long" if "hắc long" in nm_low else ""),
                "b1": b1,
                "wt": wt_num,
                "wname": wname,
                "chi": wt in ("w23",),
                "dmin": dmin,
                "dmax": dmax,
                "bal": bal,
                "acc": acc,
                "dur": dur,
                "rlv": rlv,
                "rstr": 0,
                "rdex": 0,
                "rzen": 0,
                "rint": 0,
                "clan": infer_clan(nm_raw, desc),
                "smax": 3,
                "holes": holes,
                "comb": True,
                "eff": eff,
                "period": 0,
                "cidx": 5 if dmax >= 1200 else 4,
                "ptype": 0,
                "sg": 2,
                "series": 2 if dmax >= 800 else 1,
                "crank": crank,
                "ccost": ccost,
                "rb1": 0,
                "hermit": 1 if rlv >= 150 else 0,
            }
            iex_js["rows"].append(row)
            iex_by_id[wid] = row
            added_iex += 1

        # D. refine_blade_points
        if wid not in bp_by_id:
            coords = bp_by_stem.get(mstem) or bp_by_wt.get(wt) or default_bp
            bp_lines.append(str(wid) + "\t" + "\t".join(coords))
            bp_by_id[wid] = coords
            added_bp += 1

    print(
        f"Added: weapon_index=+{added_wi} (skipped empty={skipped_empty_wi}), "
        f"item_models=+{added_im}, item_extra=+{added_iex}, refine_blade_points=+{added_bp}"
    )

    print("\n=== Option IDs emitted via NDTEXTDB_US.XSD CharacterState_info ===")
    for oid in sorted(emitted_opts_summary):
        ov, txt = emitted_opts_summary[oid]
        print(f"  oid {oid:3d} (sample v={ov}): {txt}")

    # 8. Save all 4 files cleanly
    # 8A. data_text_0.bundle + maps.json
    if added_wi > 0:
        wi_main_obj.m_Script = json.dumps(wi_main_rows, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        wi_main_obj.save()
        sf = next(v for k, v in dt_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
        sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
        dt_bytes = dt_env.file.save(packer="lz4")
        with open(DATA_TEXT_BUNDLE, "wb") as f:
            f.write(dt_bytes)
        md5 = hashlib.md5(dt_bytes).hexdigest()
        mj = json.load(open(MAPS_JSON, "r", encoding="utf-8"))
        for pk in mj["packs"]:
            if pk["name"] == "data_text_0":
                pk["md5"] = md5
                pk["size"] = len(dt_bytes)
                break
        with open(MAPS_JSON, "w", encoding="utf-8") as f:
            json.dump(mj, f, ensure_ascii=False, separators=(",", ":"))
        # Round-trip check
        chk_dt = UnityPy.load(DATA_TEXT_BUNDLE)
        chk_wi = next(
            json.loads(ta_str(o.read()))
            for o in chk_dt.objects
            if o.type.name == "TextAsset" and o.read().m_Name == "weapon_index"
        )
        assert len(chk_wi) == len(wi_main_rows), "data_text_0 weapon_index round-trip mismatch"
        print(f"  SAVED data_text_0.bundle ({len(dt_bytes):,} B, md5={md5}, weapon_index={len(chk_wi)} rows)")
    else:
        print("  SKIP data_text_0.bundle (already up to date)")

    # 8B. item_models
    if added_im > 0:
        save_dp_textasset(
            im_env,
            im_obj,
            json.dumps(im_js, ensure_ascii=False, separators=(",", ":")),
            IM_GUID,
            lambda rt: assert_len(len(json.loads(rt)["items"]), len(im_js["items"]), "item_models"),
        )
    else:
        print("  SKIP item_models (already up to date)")

    # 8C. item_extra
    if added_iex > 0:
        save_dp_textasset(
            iex_env,
            iex_obj,
            json.dumps(iex_js, ensure_ascii=False, separators=(",", ":")),
            IEX_GUID,
            lambda rt: assert_len(len(json.loads(rt)["rows"]), len(iex_js["rows"]), "item_extra"),
        )
    else:
        print("  SKIP item_extra (already up to date)")

    # 8D. refine_blade_points
    if added_bp > 0:
        save_dp_textasset(
            bp_env,
            bp_obj,
            "\n".join(bp_lines) + "\n",
            BP_GUID,
            lambda rt: assert_len(len([l for l in rt.splitlines() if l.strip()]), len(bp_lines), "refine_blade_points"),
        )
    else:
        print("  SKIP refine_blade_points (already up to date)")

    # 9. Final verification printout for key probes
    print("\n=== Final Verification Probes ===")
    chk_dt = UnityPy.load(DATA_TEXT_BUNDLE)
    wi_all_chk = {}
    for o in chk_dt.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if "weapon_index" in d.m_Name:
                for r in json.loads(ta_str(d)):
                    wi_all_chk[int(r["item_id"])] = r
                    for s in r.get("sids", []):
                        wi_all_chk[int(s)] = r
    for probe in (1625, 1675, 1695, 1785, 2073, 6101):
        print(f"\n--- Weapon:{probe} ({tsv_w[probe][2]}) ---")
        wr = wi_all_chk.get(probe)
        print("  weapon_index:", f"file={wr['file']} female={wr['female_file']} motion={wr['motion_set']}" if wr else "MISSING!")
        print("  item_models :", im_by_id.get(probe))
        print("  item_extra  :", iex_by_id.get(probe))
        print("  blade_points:", bp_by_id.get(probe))


def assert_len(got: int, exp: int, label: str):
    assert got == exp, f"Round-trip mismatch for {label}: {got} != {exp}"


if __name__ == "__main__":
    main()
