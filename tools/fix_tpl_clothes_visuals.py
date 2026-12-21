#!/usr/bin/env python3
"""
Fix missing item_visual_rt, item_models, equip_rt.b1, and equip_slot_rt.b1 entries
for TPL-imported Clothes items (tools/tp_new_items.json), including Hoàng Long Y
and Hắc Long Y, strictly using authentic TPL item_table.bit + CharactorModel.xms data.
"""
from __future__ import annotations

import io
import json
import os
import struct
import sys
import tempfile
import zipfile
import UnityPy

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

import cook_awaken_gear as cag  # noqa: E402

ROOT = os.path.abspath(os.path.join(TOOLS_DIR, ".."))
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
PACKS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
TP_APKS = os.path.join(ROOT, "9dTPL", "9D-Thanh-Phong_1.0.8_apkcube.apks")
TP_MANIFEST = os.path.join(TOOLS_DIR, "tp_new_items.json")

VIS_GUID = "8380fff4a1afdc24098db7b906603a38"   # item_visual_rt
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"   # equip_rt
ES_GUID  = "2dee7bb94fa47a240a23f3897cb3308d"   # equip_slot_rt
MOD_GUID = "5b79ec29e7ce1b84db87babe70b17a12"   # item_models

B1_INFO = {
    0: ("upper",    "_XM_MODELCLUSTER_UPPERBODY", "UPPERBODY"),
    1: ("lower",    "_XM_MODELCLUSTER_LOWERBODY", "LOWERBODY"),
    2: ("hands",    "_XM_MODELCLUSTER_LHAND",     "LHAND"),
    3: ("feet",     "_XM_MODELCLUSTER_LFOOT",     "LFOOT"),
    4: ("cap",      "_XM_MODELCLUSTER_CAP",       "CAP"),
    5: ("backpack", "_XM_MODELCLUSTER_BACKPACK",  "BACKPACK"),
    8: ("costume",  "_XM_MODELCLUSTER_MASK",      "MASK"),
}

PROTECTED_CIDS = set(range(1942, 1950)) | set(range(6001, 6021)) | {3111}


def stem_of(fn: str | None) -> str:
    if not fn:
        return ""
    return os.path.splitext(os.path.basename(fn.strip()))[0].lower()


def swap_sex_stem(stem: str) -> str:
    if "_m_" in stem:
        return stem.replace("_m_", "_w_", 1)
    if "_w_" in stem:
        return stem.replace("_w_", "_m_", 1)
    return ""


def load_tp_clothes_and_cm() -> tuple[dict[int, list[tuple[int, int]]], dict[str, dict[int, str]]]:
    tpl_scr_bytes = None
    with zipfile.ZipFile(TP_APKS, "r") as zout:
        with zipfile.ZipFile(io.BytesIO(zout.read("split_UnityDataAssetPack.apk")), "r") as zin:
            tpl_scr_bytes = zin.read("assets/nd_seed/files/Client/Data/Script/SCR_BASE.XP")
    with tempfile.NamedTemporaryFile(suffix=".xp", delete=False) as tf:
        tf.write(tpl_scr_bytes)
        tfp = tf.name
    try:
        scr = cag.XpArchive(tfp)
        itb = bytes(b ^ 0xA5 for b in scr.read_exact("item_table.bit"))
        cm_txt = bytes(b ^ 0xA5 for b in scr.read_exact("charactormodel.xms")).decode("cp949", "replace")
        del scr
    finally:
        try:
            os.unlink(tfp)
        except OSError:
            pass

    # Parse all _XM_MODELCLUSTER_* sections
    clusters: dict[str, dict[int, str]] = {}
    cur_c = None
    base = 0
    off = 0
    for ln in cm_txt.splitlines():
        s = ln.strip()
        if s.startswith("_XM_MODELCLUSTER_"):
            cur_c = s
            clusters[cur_c] = {}
            base = 0
            off = 0
        elif cur_c and s.startswith("_XM_MODELINDEX"):
            p = s.split()
            if len(p) >= 2 and p[1].isdigit():
                base = int(p[1])
                off = 0
        elif cur_c and s.startswith("_XM_LOADMODEL"):
            p = s.split()
            if len(p) >= 2:
                clusters[cur_c][base + off] = p[1]
                off += 1

    # Parse 185-byte Clothes table (verified offsets: rec[10]==1, rec[11]=b1, u16@14=m_idx, u16@50=10000+cid)
    tpl_c: dict[int, list[tuple[int, int]]] = {}
    for pos in range(5554966, min(8366781, len(itb) - 184), 185):
        rec = itb[pos : pos + 185]
        if rec[10] != 1:
            continue
        b1 = rec[11]
        cid_raw = struct.unpack_from("<H", rec, 50)[0]
        if cid_raw >= 10000:
            cid = cid_raw - 10000
            m_idx = struct.unpack_from("<H", rec, 14)[0]
            tpl_c.setdefault(cid, []).append((b1, m_idx))

    return tpl_c, clusters


def load_all_part_stems() -> set[str]:
    parts: set[str] = set()
    for bfn in ("data_parts_0.bundle", "data_parts_1.bundle", "data_parts_2.bundle"):
        bp = os.path.join(PACKS_DIR, bfn)
        env = UnityPy.load(bp)
        ab = next(o.read() for o in env.objects if o.type.name == "AssetBundle")
        for k in ab.m_Container.keys():
            parts.add(os.path.splitext(os.path.basename(k))[0].lower())
    return parts


def load_ta(guid: str):
    p = os.path.join(DATA_DIR, guid)
    env = UnityPy.load(p)
    obj = next(o for o in env.objects if o.type.name == "TextAsset")
    tt = obj.read_typetree()
    return env, obj, tt, p


def save_ta(env, obj, tt: dict, path: str):
    obj.save_typetree(tt)
    raw = env.file.save()
    with open(path, "wb") as f:
        f.write(raw)
    return len(raw)


def main():
    print("=== fix_tpl_clothes_visuals.py ===")
    tp_raw = json.load(open(TP_MANIFEST, encoding="utf-8"))
    tp_cids: list[int] = []
    if isinstance(tp_raw, dict):
        for v in tp_raw.values():
            if isinstance(v, list):
                tp_cids.extend(int(x.split(":")[1]) for x in v if isinstance(x, str) and x.startswith("Clothes:"))
    elif isinstance(tp_raw, list):
        tp_cids = [int(x.split(":")[1]) for x in tp_raw if isinstance(x, str) and x.startswith("Clothes:")]
    tp_cids = sorted(set(c for c in tp_cids if c not in PROTECTED_CIDS))
    print(f"Loaded {len(tp_cids)} TPL Clothes IDs from manifest (excluding protected IDs)")

    tpl_c, clusters = load_tp_clothes_and_cm()
    all_parts = load_all_part_stems()
    print(f"Indexed {len(tpl_c)} TPL Clothes records, {len(all_parts)} existing part meshes in data_parts_0/1/2")

    vis_env, vis_obj, vis_tt, vis_path = load_ta(VIS_GUID)
    vis_js = json.loads(vis_tt["m_Script"])
    vis_by = {r["key"]: r for r in vis_js["rows"]}

    ert_env, ert_obj, ert_tt, ert_path = load_ta(ERT_GUID)
    ert_js = json.loads(ert_tt["m_Script"])
    ert_by = {r["key"]: r for r in ert_js["rows"]}

    cloth1_cids = [
        int(r["key"].split(":")[1])
        for r in ert_js["rows"]
        if r["key"].startswith("Clothes:") and r.get("rec") == "cloth_1"
    ]
    tp_cids = sorted(set(c for c in (tp_cids + cloth1_cids) if c not in PROTECTED_CIDS))
    print(f"Expanded target set with equip_rt rec='cloth_1' ({len(cloth1_cids)}): total {len(tp_cids)} unique TPL Clothes IDs")

    es_env, es_obj, es_tt, es_path = load_ta(ES_GUID)
    es_lines = es_tt["m_Script"].splitlines()

    mod_env, mod_obj, mod_tt, mod_path = load_ta(MOD_GUID)
    mod_js = json.loads(mod_tt["m_Script"])
    mod_by = {it["key"]: it for it in mod_js["items"]}

    added_vis = 0
    added_mod = 0
    fixed_ert_b1: dict[int, int] = {}
    skipped_unmapped = 0
    skipped_missing_mesh = 0
    skipped_unsupported_b1 = 0
    skipped_missing_details = []

    dragon_check_ids = sorted(
        list(range(2003, 2008))
        + list(range(2077, 2117))
        + list(range(2782, 2802))
        + list(range(2840, 2850))
        + list(range(2860, 2870))
    )
    dragon_report = {}

    for cid in tp_cids:
        key = f"Clothes:{cid}"
        if key in vis_by:
            continue
        recs = tpl_c.get(cid)
        if not recs:
            skipped_unmapped += 1
            continue
        b1, m_idx = recs[0]
        if b1 not in B1_INFO:
            skipped_unsupported_b1 += 1
            continue
        part_name, cm_sec, im_cluster = B1_INFO[b1]
        cm = clusters.get(cm_sec, {})
        m_stem = stem_of(cm.get(m_idx))
        w_stem = stem_of(cm.get(m_idx + 300))

        # Normalize Mobile merged hands/feet (_c1 -> _c, _e1 -> _e) when single-side PC mesh is absent
        if b1 == 2:
            if m_stem.endswith("_c1") and m_stem not in all_parts and m_stem[:-1] in all_parts:
                m_stem = m_stem[:-1]
            if w_stem.endswith("_c1") and w_stem not in all_parts and w_stem[:-1] in all_parts:
                w_stem = w_stem[:-1]
        elif b1 == 3:
            if m_stem.endswith("_e1") and m_stem not in all_parts and m_stem[:-1] in all_parts:
                m_stem = m_stem[:-1]
            if w_stem.endswith("_e1") and w_stem not in all_parts and w_stem[:-1] in all_parts:
                w_stem = w_stem[:-1]

        # Check mesh existence in data_parts_0/1/2 (allow _m_ <-> _w_ swap ONLY if counterpart is absent)
        if m_stem and m_stem not in all_parts:
            m_stem = ""
        if w_stem and w_stem not in all_parts:
            w_stem = ""
        if m_stem and not w_stem:
            sw = swap_sex_stem(m_stem)
            if sw and sw in all_parts:
                w_stem = sw
        elif w_stem and not m_stem:
            sw = swap_sex_stem(w_stem)
            if sw and sw in all_parts:
                m_stem = sw

        if not m_stem and not w_stem:
            skipped_missing_mesh += 1
            if cid in dragon_check_ids:
                skipped_missing_details.append((cid, b1, m_idx, cm.get(m_idx), cm.get(m_idx + 300)))
            continue

        # Build authentic item_visual_rt row (cap uses 3-slot list matching stock Clothes:1973)
        if b1 == 4:
            m_list = [m_stem, m_stem, m_stem] if m_stem else []
            w_list = [w_stem, w_stem, w_stem] if w_stem else []
        else:
            m_list = [m_stem] if m_stem else []
            w_list = [w_stem] if w_stem else []

        vis_row = {
            "key": key,
            "part": part_name,
            "b1": b1,
            "m": m_list,
            "mOk": bool(m_stem),
            "w": w_list,
            "wOk": bool(w_stem),
            "mShaolin": "",
        }
        vis_js["rows"].append(vis_row)
        vis_by[key] = vis_row
        added_vis += 1

        # Fix misclassified equip_rt.b1 (e.g. b1=8 costume slot instead of authentic TPL b1=0/4)
        erow = ert_by.get(key)
        if erow is not None and erow.get("b1") != b1:
            old_b1 = erow.get("b1")
            erow["b1"] = b1
            fixed_ert_b1[cid] = b1
            if cid in dragon_check_ids:
                dragon_report[cid] = (old_b1, b1, m_stem, w_stem)
        elif cid in dragon_check_ids:
            dragon_report[cid] = (erow.get("b1") if erow else None, b1, m_stem, w_stem)

        # Append item_models entry if missing
        if key not in mod_by:
            im_item = {
                "key": key,
                "model": m_stem or w_stem,
                "female": w_stem if (m_stem and w_stem) else "",
                "cluster": im_cluster,
            }
            mod_js["items"].append(im_item)
            mod_by[key] = im_item
            added_mod += 1

    # Also update matching equip_slot_rt lines: C\t<cid>\t0\t<b1>
    fixed_es = 0
    new_es_lines = []
    for ln in es_lines:
        p = ln.split("\t")
        if len(p) >= 4 and p[0] == "C" and p[1].isdigit() and p[2] == "0":
            cid = int(p[1])
            if cid in fixed_ert_b1:
                new_b1 = str(fixed_ert_b1[cid])
                if p[3] != new_b1:
                    p[3] = new_b1
                    ln = "\t".join(p)
                    fixed_es += 1
        new_es_lines.append(ln)

    # Save all 4 files
    vis_tt["m_Script"] = json.dumps(vis_js, ensure_ascii=False, separators=(",", ":"))
    vis_sz = save_ta(vis_env, vis_obj, vis_tt, vis_path)

    ert_tt["m_Script"] = json.dumps(ert_js, ensure_ascii=False, separators=(",", ":"))
    ert_sz = save_ta(ert_env, ert_obj, ert_tt, ert_path)

    es_tt["m_Script"] = "\n".join(new_es_lines) + "\n"
    es_sz = save_ta(es_env, es_obj, es_tt, es_path)

    mod_tt["m_Script"] = json.dumps(mod_js, ensure_ascii=False, separators=(",", ":"))
    mod_sz = save_ta(mod_env, mod_obj, mod_tt, mod_path)

    # Round-trip checks
    _, _, vis_c, _ = load_ta(VIS_GUID)
    vis_c_by = {r["key"]: r for r in json.loads(vis_c["m_Script"])["rows"]}
    _, _, ert_c, _ = load_ta(ERT_GUID)
    ert_c_by = {r["key"]: r for r in json.loads(ert_c["m_Script"])["rows"]}
    _, _, es_c, _ = load_ta(ES_GUID)
    es_c_map = {}
    for ln in es_c["m_Script"].splitlines():
        p = ln.split("\t")
        if len(p) >= 4 and p[0] == "C" and p[1].isdigit() and p[2] == "0":
            es_c_map[int(p[1])] = int(p[3])
    _, _, mod_c, _ = load_ta(MOD_GUID)
    assert len(json.loads(mod_c["m_Script"])["items"]) == len(mod_js["items"])

    # Verify Hoàng Long Y & Hắc Long Y (16 upper b1=0), caps (12 cap b1=4), and 2004 (authentic TPL b1=1)
    must_ok_upper = [2078, 2083, 2088, 2093, 2098, 2103, 2108, 2113, 2782, 2787, 2792, 2797, 2841, 2846, 2861, 2866]
    must_ok_caps = [2077, 2082, 2087, 2092, 2097, 2102, 2107, 2112, 2840, 2845, 2860, 2865]
    print(f"\nAdded item_visual_rt=+{added_vis}, item_models=+{added_mod}, fixed equip_rt.b1={len(fixed_ert_b1)}, fixed equip_slot_rt={fixed_es}")
    print(f"Skipped: unmapped={skipped_unmapped}, unsupported_b1={skipped_unsupported_b1}, missing_mesh={skipped_missing_mesh}")
    if skipped_missing_details:
        print("  Missing dragon details:", skipped_missing_details)
    print(f"Saved sizes: vis={vis_sz:,} B, ert={ert_sz:,} B, es={es_sz:,} B, mod={mod_sz:,} B")

    print("\nHoàng Long Y / Hắc Long Y (16 upper b1=0) check:")
    for cid in must_ok_upper:
        vr = vis_c_by.get(f"Clothes:{cid}")
        er = ert_c_by.get(f"Clothes:{cid}")
        esb = es_c_map.get(cid)
        print(f"  Clothes:{cid}: vis={vr} ert.b1={er.get('b1') if er else None} es.b1={esb}")
        assert vr is not None and vr["b1"] == 0 and vr["mOk"] and vr["wOk"], f"Bad item_visual_rt for Clothes:{cid}: {vr}"
        assert er is not None and er["b1"] == 0 and esb == 0, f"Bad b1 for Clothes:{cid}: ert={er}, es={esb}"

    print("\nHoàng Long / Hắc Long Mão (12 cap b1=4) check:")
    for cid in must_ok_caps:
        vr = vis_c_by.get(f"Clothes:{cid}")
        er = ert_c_by.get(f"Clothes:{cid}")
        esb = es_c_map.get(cid)
        print(f"  Clothes:{cid}: vis={vr} ert.b1={er.get('b1') if er else None} es.b1={esb}")
        assert vr is not None and vr["b1"] == 4 and vr["mOk"] and vr["wOk"], f"Bad item_visual_rt for Clothes:{cid}: {vr}"
        assert er is not None and er["b1"] == 4 and esb == 4, f"Bad b1 for Clothes:{cid}: ert={er}, es={esb}"

    vr2004 = vis_c_by.get("Clothes:2004")
    er2004 = ert_c_by.get("Clothes:2004")
    es2004 = es_c_map.get(2004)
    print(f"\nClothes:2004 (authentic TPL b1=1 lower): vis={vr2004} ert.b1={er2004.get('b1') if er2004 else None} es.b1={es2004}")
    assert vr2004 is not None and vr2004["b1"] == 1 and vr2004["mOk"] and vr2004["wOk"], f"Bad 2004: {vr2004}"
    assert vr2004["m"] == ["a_m_031_d"] and vr2004["w"] == ["a_w_031_d"], f"Unexpected 2004 meshes: {vr2004}"
    assert er2004 is not None and er2004["b1"] == 1 and es2004 == 1

    # Verify protected IDs intact
    assert "Clothes:3111" in vis_c_by and vis_c_by["Clothes:3111"]["b1"] == 8
    for cid in range(6001, 6021):
        assert f"Clothes:{cid}" in vis_c_by
    print("ALL CHECKS PASSED!")


if __name__ == "__main__":
    main()
