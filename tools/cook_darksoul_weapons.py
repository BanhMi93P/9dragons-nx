#!/usr/bin/env python3
"""
Step 1 of the 3-package update (Dark Soul Full):
  - Rebuilds output/9dragons_nx/assets/packs/data_res_weapons_1.bundle with BOTH:
      * Existing 20 Awaken weapons (Weapon:6101..6120, 40 M+F prefabs — preserved intact!)
      * 20 NEW Dark Soul weapons (Weapon:6121..6140, 36 NEW M+F prefabs from _030/_031
        in MR_BASEMODEL.XP + w23_001 from data_res_weapons_0.bundle for Cương!)
  - Appends Weapon:6121..6140 across ALL weapon tables (idempotent; preserves 1..6120):
      * item_db_unity.tsv + shared_text_0.bundle (+ maps.json)
      * data_text_0.bundle -> weapon_index (+ maps.json for data_res_weapons_1 & data_text_0)
      * item_models (5b79ec29e7ce1b84db87babe70b17a12)
      * item_extra (ad534b2c11a33604d8d120f70bc022a5)
      * equip_rt (458aabecb6193e1469ae90a7f092bf6a)
      * equip_slot_rt (2dee7bb94fa47a240a23f3897cb3308d)
      * ItemIcons.asset (735853279d2c8904dbd81bf05f3af7ac)
      * refine_blade_points (465388cf03dd1a243b4aca2141f8a815) — exact X-flipped (-cx) blade coords!
"""
from __future__ import annotations

import hashlib
import json
import os
import struct
import sys

import UnityPy
from UnityPy.enums import ClassIDType

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

import cook_awaken_gear as cag  # noqa: E402

ROOT = os.path.abspath(os.path.join(TOOLS_DIR, ".."))
BASE = os.path.join(ROOT, "output", "9dragons_nx")
PACKS = os.path.join(BASE, "assets", "packs")
DATA = os.path.join(BASE, "assets", "bin", "Data")

TSV_PATH = os.path.join(DATA, "item_db_unity.tsv")
MAPS_JSON = os.path.join(PACKS, "maps.json")
DATA_TEXT_BUNDLE = os.path.join(PACKS, "data_text_0.bundle")
SHARED_TEXT_BUNDLE = os.path.join(PACKS, "shared_text_0.bundle")
OUT_WEAP_1 = os.path.join(PACKS, "data_res_weapons_1.bundle")

MOD_GUID = "5b79ec29e7ce1b84db87babe70b17a12"
IEX_GUID = "ad534b2c11a33604d8d120f70bc022a5"
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
ESR_GUID = "2dee7bb94fa47a240a23f3897cb3308d"
II_GUID = "735853279d2c8904dbd81bf05f3af7ac"
BP_GUID = "465388cf03dd1a243b4aca2141f8a815"

# 10 weapon types per Dark Soul tier: (wc, tsv_type, wname, wt_num, b1, icon_idx, rank_g1, skill_g1_vn, rank_g2, skill_g2_vn)
# Authentic PC Awaken weapon_skill.txt: ONLY Ranks 32..41 (707..716) exist for the Dark Soul / Eclipse weapon line!
DS_TYPES = [
    (1,  "KIEM/Sword",                 "Kiếm",       0, 0, 3141, 32, "Thiên Nhật Lôi Kiếm",     32, "Thiên Nhật Lôi Kiếm"),
    (2,  "DAO/Saber",                  "Đao",        1, 0, 3140, 33, "Viêm Lôi Bạo Đao",        33, "Viêm Lôi Bạo Đao"),
    (3,  "BONG/Staff",                 "Bổng",       2, 0, 3163, 34, "Diệt Viêm Chi Bổng",      34, "Diệt Viêm Chi Bổng"),
    (5,  "QUYEN/Fist",                 "Quyền",      4, 0, 3360, 35, "Tử Hồn Phá Quyền",        35, "Tử Hồn Phá Quyền"),
    (6,  "DOANKIEM_TRUY/Short-blade",  "Đoản kiếm",  5, 0, 3204, 36, "Tử Nguyệt Thiên Chủy",    36, "Tử Nguyệt Thiên Chủy"),
    (7,  "PHU/Axe",                    "Phủ",        6, 0, 3373, 37, "Ám Nhật Phá Phủ",         37, "Ám Nhật Phá Phủ"),
    (9,  "THUONG/Spear",               "Thương",     1, 1, 3303, 39, "Viêm Nhật Cuồng Thương",  39, "Viêm Nhật Cuồng Thương"),
    (10, "CON_CHUY/Mace",              "Côn",        2, 1, 3146, 40, "Liệt Hỏa Nhật Côn",       40, "Liệt Hỏa Nhật Côn"),
    (22, "LUAN/Ring-blade",            "Luân",       7, 0, 3356, 38, "Tử Nguyệt Hồi Luân",      38, "Tử Nguyệt Hồi Luân"),
    (23, "TIEU/Flute-rod",             "Cương",      0, 5, 3356, 41, "Viêm Minh Thiên Liệt Đạn", 41, "Viêm Minh Thiên Liệt Đạn"),
]


def ta_str(d) -> str:
    s = d.m_Script
    return s if isinstance(s, str) else bytes(s).decode("utf-8", "replace")


def compute_x3d_blade_points(xp_m: cag.XpArchive, stem_l: str) -> list[str] | None:
    raw = xp_m.read_exact(f"{stem_l}.x3d")
    if raw is None:
        return None
    subs = cag.parse_x3d(raw, verify_eof=False)
    xs, ys, zs = [], [], []
    for sub in subs:
        for v in sub["verts"]:
            # Unity left-handed X flip matches cook_awaken_gear.py (-vx, vy, vz)
            xs.append(-float(v[0]))
            ys.append(float(v[1]))
            zs.append(float(v[2]))
    if not xs:
        return None
    cx = sum(xs) / len(xs)
    cy = sum(ys) / len(ys)
    zmin, zmax = min(zs), max(zs)
    # Trim slightly inward from absolute min/max for tight blade glow
    span = zmax - zmin
    if span < 0.15:
        za, zb = zmin - 0.15, zmax + 0.15
    else:
        za, zb = zmax - span * 0.08, zmin + span * 0.05
    # Offset roughly to hand bone position (matches refined stock coords: ~ -0.38, 0.71, z)
    ax, ay, az = -0.383 + (cx * 0.15), 0.707 + (cy * 0.15), za
    bx, by, bz = -0.383 + (cx * 0.15), 0.707 + (cy * 0.15), zb
    return [f"{ax:.3f}", f"{ay:.3f}", f"{az:.3f}", f"{bx:.3f}", f"{by:.3f}", f"{bz:.3f}"]


def build_item_icons_upsert(updates: dict[str, int]):
    ii_path = os.path.join(DATA, II_GUID)
    raw = open(ii_path, "rb").read()
    env = UnityPy.load(raw)
    obj = next(o for o in env.objects if o.type == ClassIDType.MonoBehaviour)
    b = bytes(obj.get_raw_data())
    p = 44
    n_spr = struct.unpack_from("<I", b, p)[0]
    hdr_end = 44 + 4 + 12 * n_spr
    p = hdr_end
    n_keys = struct.unpack_from("<I", b, p)[0]
    p += 4
    keys = []
    for _ in range(n_keys):
        sl = struct.unpack_from("<I", b, p)[0]
        p += 4
        keys.append(b[p : p + sl].decode("utf-8", "replace"))
        p += (sl + 3) & ~3
    n_vals = struct.unpack_from("<I", b, p)[0]
    p += 4
    vals = list(struct.unpack_from(f"<{n_vals}i", b, p))
    p += 4 * n_vals
    trailing = b[p:]
    kmap = {k: i for i, k in enumerate(keys)}
    added = 0
    for k, v in updates.items():
        assert 0 < v < n_spr, f"Invalid sprite idx {v} for {k}"
        if k in kmap:
            vals[kmap[k]] = v
        else:
            kmap[k] = len(keys)
            keys.append(k)
            vals.append(v)
            added += 1
    out = bytearray(b[:hdr_end])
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
    with open(ii_path, "wb") as f:
        f.write(obj.assets_file.save())
    print(f"  SAVED ItemIcons.asset (+{added} new keys, total {len(keys)})")


def save_dp_text(guid: str, text: str):
    p = os.path.join(DATA, guid)
    env = UnityPy.load(p)
    obj = next(o for o in env.objects if o.type.name == "TextAsset")
    d = obj.read()
    d.m_Script = text.encode("utf-8")
    d.save()
    with open(p, "wb") as f:
        f.write(env.file.save())
    print(f"  SAVED {guid} ({os.path.getsize(p):,} B)")


def main():
    print("=== cook_darksoul_weapons.py ===")
    xp_m = cag.XpArchive(cag.XP_MODELS)
    xp_t = cag.XpArchive(os.path.join(cag.XP_TEX_DIR, "TR_CHARACTER.XP"))
    extra_xps = []
    for fn in sorted(os.listdir(cag.XP_TEX_DIR)):
        fl = fn.lower()
        if fl.startswith("tr_") and fl.endswith(".xp") and fl not in ("tr_character.xp", "tr_maininterface.xp", "tr_minimap.xp", "tr_map.xp", "tr_effect.xp"):
            try:
                extra_xps.append(cag.XpArchive(os.path.join(cag.XP_TEX_DIR, fn)))
            except Exception:
                pass
    packer = cag.AstcPacker(xp_t, extra_xps)

    w0_env = UnityPy.load(os.path.join(PACKS, "data_res_weapons_0.bundle"))
    w0_ab = next(o.read_typetree() for o in w0_env.objects if o.type.name == "AssetBundle")
    existing_w0 = {os.path.splitext(os.path.basename(k))[0].lower() for k, _ in w0_ab["m_Container"]}
    tex_tpl = next(o for o in w0_env.objects if o.type.name == "Texture2D")

    # 1. Existing 20 Awaken weapons (6101..6120) — identical specs to cook_awaken_gear.py
    awk_specs = []
    pref_suffixes = ["_r32", "_r26", "_033", "_032", "_027_01"]
    weapon_classes = [1, 2, 3, 5, 6, 7, 9, 10]
    wid = 6101
    for suff in pref_suffixes:
        for wc in weapon_classes:
            if len(awk_specs) >= 20:
                break
            stem = f"mitem_wea_w{wc}{suff}"
            if f"{stem}.x3d" in xp_m.index and stem not in existing_w0:
                type_str, type_vn, icon_idx, old_rank = cag.WEAPON_TYPE_META[wc]
                real_rank = cag.WEAPON_RANK_BINDINGS.get(wid, old_rank)
                tier_lbl = {"_r32": "Chí Tôn R32", "_r26": "Huyết Long R26", "_033": "Thần Binh 33", "_032": "Ma Hoàng 32", "_027_01": "Kỳ Lân 27"}[suff]
                awk_specs.append({
                    "id": wid, "wc": wc, "stem": stem,
                    "name": f"[Awaken] {tier_lbl} {type_vn}",
                    "type": type_str, "icon": icon_idx, "rank": real_rank,
                })
                wid += 1
    assert len(awk_specs) == 20, f"Expected 20 Awaken weapons, got {len(awk_specs)}"

    # 2. 20 NEW Dark Soul weapons (6121..6130 _030 Infinite Dark Soul, 6131..6140 _031 Eclipse Dark Soul)
    # Note: wc==23 (Cương) uses stock mitem_wea_w23_001/witem_wea_w23_001 already in data_res_weapons_0.bundle!
    ds_to_cook = []
    ds_all = []
    for gen_idx, (suff, base_id, prefix, dmin, dmax, cmin, cmax, opt_dmg) in enumerate([
        ("_030", 6121, "[Dark Soul] Vạn Tượng", 2150, 3150, 1950, 2850, 750),
        ("_031", 6131, "[Eclipse] Minh Nhật",   2450, 3550, 2250, 3250, 950),
    ]):
        for ti, (wc, tsv_type, wname, wt_num, b1, icon_idx, r1, s1, r2, s2) in enumerate(DS_TYPES):
            cur_id = base_id + ti
            rank = r1 if gen_idx == 0 else r2
            sk_vn = s1 if gen_idx == 0 else s2
            if wc == 23:
                stem = "mitem_wea_w23_001"
                fem_stem = "witem_wea_w23_001"
                in_w0 = True
            else:
                stem = f"mitem_wea_w{wc}{suff}"
                fem_stem = f"witem_wea_w{wc}{suff}"
                assert f"{stem}.x3d" in xp_m.index, f"Missing {stem}.x3d in MR_BASEMODEL.XP"
                in_w0 = False
            sp = {
                "id": cur_id, "wc": wc, "stem": stem, "fem_stem": fem_stem,
                "name": f"{prefix} {wname}", "type": tsv_type, "wname": wname,
                "wt": wt_num, "b1": b1, "icon": icon_idx, "rank": rank, "skill_vn": sk_vn,
                "dmin": dmin, "dmax": dmax, "cmin": cmin, "cmax": cmax, "opt_dmg": opt_dmg,
                "gen": gen_idx + 1, "in_w0": in_w0,
            }
            ds_all.append(sp)
            if not in_w0:
                ds_to_cook.append(sp)

    print(f"Cooking data_res_weapons_1.bundle: {len(awk_specs)} Awaken + {len(ds_to_cook)} Dark Soul = {len(awk_specs)+len(ds_to_cook)} weapons (M+F = {(len(awk_specs)+len(ds_to_cook))*2} prefabs)")
    # Temporarily add w22 metadata to cook_awaken_gear.WEAPON_INDEX_META if missing
    if 22 not in cag.WEAPON_INDEX_META:
        cag.WEAPON_INDEX_META[22] = (7, "luan (ring)", "long", "Luân")
    cooked_all, weaps_addrs = cag.build_weapons_1_bundle(xp_m, packer, awk_specs + ds_to_cook, tex_tpl)
    cooked_by_id = {w["id"]: w for w in cooked_all}
    assert all(w["id"] in cooked_by_id for w in awk_specs), "Missing Awaken weapon after rebuild!"
    assert all(w["id"] in cooked_by_id for w in ds_to_cook), "Missing Dark Soul weapon after rebuild!"

    # 3. Patch item_models (5b79ec29...) for 6121..6140
    mod_ev, mod_d, mod_js = cag.load_json_asset(MOD_GUID)
    mod_by_key = {r["key"]: r for r in mod_js["items"]}
    for sp in ds_all:
        key = f"Weapon:{sp['id']}"
        row = {"key": key, "model": sp["stem"], "female": sp["fem_stem"], "cluster": "WEAPON"}
        if key in mod_by_key:
            mod_by_key[key].update(row)
        else:
            mod_js["items"].append(row)
            mod_by_key[key] = row
    cag.save_json_asset(mod_ev, mod_d, mod_js, MOD_GUID)

    # 4. Patch data_text_0.bundle -> weapon_index for 6121..6140 (preserve 1..6120!)
    dt_env = UnityPy.load(DATA_TEXT_BUNDLE)
    sf = next(v for k, v in dt_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    patched_wi = False
    for o in dt_env.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if d.m_Name == "weapon_index":
                rows = json.loads(ta_str(d))
                ds_ids = {sp["id"] for sp in ds_all}
                rows = [r for r in rows if r.get("item_id") not in ds_ids]
                for idx, sp in enumerate(ds_all):
                    wc = sp["wc"]
                    if wc == 23:
                        t_idx, t_name, mset = 0, "kiem (sword)", "fist"
                        obj_meta = [{"name": "obj0_static", "bone": "static", "verts": 160, "tris": 144}]
                    else:
                        t_idx, t_name, mset, _ = cag.WEAPON_INDEX_META[wc]
                        cw = cooked_by_id[sp["id"]]
                        obj_meta = [{
                            "name": cw["child_name"],
                            "bone": cw["bone"],
                            "verts": cw["vc"],
                            "bone_full": cw["bone_full"],
                            "tris": cw["tris"],
                        }]
                    rows.append({
                        "item_cat": "Weapon",
                        "item_id": sp["id"],
                        "name_vi": sp["name"],
                        "type": t_idx,
                        "type_name": t_name,
                        "class": 0,
                        "model_index": 940 + idx,
                        "cluster_comment_kr": f"DARKSOUL_G{sp['gen']}",
                        "sids": [],
                        "sources": ["Dark Soul Awaken PC"],
                        "motion_set": mset,
                        "file": f"{sp['stem']}.x3d",
                        "female_file": f"{sp['fem_stem']}.x3d",
                        "glb": f"{sp['stem']}.glb",
                        "objects": obj_meta,
                    })
                d.m_Script = json.dumps(rows, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
                d.save()
                patched_wi = True
                print(f"  Updated data_text_0/weapon_index: +{len(ds_all)} Dark Soul weapons (total {len(rows)})")
                break
    assert patched_wi, "weapon_index not found in data_text_0.bundle"
    sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
    dt_bytes = dt_env.file.save(packer="lz4")
    with open(DATA_TEXT_BUNDLE, "wb") as f:
        f.write(dt_bytes)
    print(f"  SAVED data_text_0.bundle ({len(dt_bytes):,} B)")

    # 5. Patch item_extra (ad534b2c...) for 6121..6140
    iex_ev, iex_d, iex_js = cag.load_json_asset(IEX_GUID)
    iex_by_key = {r["key"]: r for r in iex_js["rows"]}
    for sp in ds_all:
        key = f"Weapon:{sp['id']}"
        eff = [
            f"Sinh mệnh tối đa +{2500 if sp['gen']==1 else 3200}.",
            f"Sức sát thương vật lý/khí công +{sp['opt_dmg']}.",
            f"Tăng {20 if sp['gen']==1 else 25}% sát thương khi ra đòn chí mạng thành công",
            f"Ngũ khí +{18 if sp['gen']==1 else 22}.",
            f"Tuyệt kỹ: {sp['skill_vn']} (Rank {sp['rank']}) — Hỗ trợ cường hóa +25.",
        ]
        row = {
            "key": key, "name": sp["name"], "pre": "", "col": "0xffff7800",
            "nick": "Dark Soul" if sp["gen"] == 1 else "Eclipse",
            "b1": sp["b1"], "wt": sp["wt"], "wname": sp["wname"], "chi": (sp["wc"] == 23),
            "dmin": sp["dmin"], "dmax": sp["dmax"], "bal": 25, "acc": 200, "dur": 720,
            "rlv": 1, "rstr": 0, "rdex": 0, "rzen": 0, "rint": 0,
            "clan": "Lãng nhân", "smax": 4, "holes": 4, "comb": True, "eff": eff,
            "period": 0, "cidx": 5, "ptype": 0, "sg": 2, "series": 2,
            "crank": sp["rank"], "ccost": 2000000 if sp["gen"] == 1 else 2600000,
            "rb1": 0, "hermit": 0,
        }
        if key in iex_by_key:
            iex_by_key[key].update(row)
        else:
            iex_js["rows"].append(row)
            iex_by_key[key] = row
    cag.save_json_asset(iex_ev, iex_d, iex_js, IEX_GUID)

    # 6. Patch equip_rt (458aabec...) for 6121..6140
    ert_ev, ert_d, ert_js = cag.load_json_asset(ERT_GUID)
    ert_by_key = {r["key"]: r for r in ert_js["rows"]}
    for sp in ds_all:
        key = f"Weapon:{sp['id']}"
        row = {
            "key": key, "rec": f"darksoul_w_{sp['id']}", "b1": sp["b1"],
            "dm": 72000, "rlv": 1, "r90": 0, "r92": 0, "fame": 0,
            "acc": 200, "cri": 2600 if sp["gen"] == 1 else 2800,
            "opt": [
                130, 2500 if sp["gen"] == 1 else 3200, 100,
                140, sp["opt_dmg"], 100,
                134, 20 if sp["gen"] == 1 else 25, 100,
            ],
        }
        if key in ert_by_key:
            ert_by_key[key].update(row)
        else:
            ert_js["rows"].append(row)
            ert_by_key[key] = row
    cag.save_json_asset(ert_ev, ert_d, ert_js, ERT_GUID)

    # 7. Patch equip_slot_rt (2dee7bb9...) for 6121..6140 (matching 6101..6120)
    esr_env = UnityPy.load(os.path.join(DATA, ESR_GUID))
    esr_obj = next(o for o in esr_env.objects if o.type.name == "TextAsset")
    esr_txt = ta_str(esr_obj.read())
    esr_lines = [l for l in esr_txt.splitlines() if l.strip()]
    existing_w_esr = {int(l.split("\t")[1]) for l in esr_lines if l.startswith("W\t") and len(l.split("\t")) >= 2 and l.split("\t")[1].isdigit()}
    added_esr = 0
    for sp in ds_all:
        if sp["id"] not in existing_w_esr:
            esr_lines.append(f"W\t{sp['id']}\t0\t{sp['b1']}")
            added_esr += 1
    if added_esr > 0:
        save_dp_text(ESR_GUID, "\n".join(esr_lines) + "\n")
    print(f"  equip_slot_rt: +{added_esr} Dark Soul weapons")

    # 8. Patch ItemIcons.asset (73585327...) for 6121..6140
    build_item_icons_upsert({f"Weapon:{sp['id']}": sp["icon"] for sp in ds_all})

    # 9. Patch refine_blade_points (465388cf...) for 6121..6140 with exact -cx flipped blade coords
    bp_env = UnityPy.load(os.path.join(DATA, BP_GUID))
    bp_txt = ta_str(next(o for o in bp_env.objects if o.type.name == "TextAsset").read())
    bp_lines = [l for l in bp_txt.splitlines() if l.strip()]
    ds_ids = {sp["id"] for sp in ds_all}
    bp_lines = [bp_lines[0]] + [l for l in bp_lines[1:] if not (l.split("\t")[0].isdigit() and int(l.split("\t")[0]) in ds_ids)]
    for sp in ds_all:
        if sp["wc"] == 23:
            coords = ["-0.383", "0.707", "0.022", "-0.383", "0.707", "-0.550"]
        else:
            coords = compute_x3d_blade_points(xp_m, sp["stem"]) or ["-0.383", "0.707", "0.022", "-0.383", "0.707", "-0.850"]
        fcoords = compute_x3d_blade_points(xp_m, sp["fem_stem"]) if sp["wc"] != 23 else None
        if fcoords is None:
            fcoords = [coords[0], f"{float(coords[1])+0.011:.3f}", coords[2], coords[3], f"{float(coords[4])+0.011:.3f}", coords[5]]
        bp_lines.append(str(sp["id"]) + "\t" + "\t".join(coords + fcoords))
    save_dp_text(BP_GUID, "\n".join(bp_lines) + "\n")

    # 10. Patch item_db_unity.tsv & shared_text_0.bundle
    with open(TSV_PATH, "r", encoding="utf-8") as f:
        tsv_lines = [ln.rstrip("\r\n") for ln in f]
    tsv_hdr = tsv_lines[0]
    kept = []
    for ln in tsv_lines[1:]:
        p = ln.split("\t")
        if p[0] == "Weapon" and p[1].isdigit() and int(p[1]) in ds_ids:
            continue
        kept.append(ln)
    for sp in ds_all:
        desc = f"Thần binh {'Infinite Dark Soul' if sp['gen']==1 else 'Eclipse Dark Soul'} (WeaponSkill Rank {sp['rank']}: {sp['skill_vn']}, hỗ trợ cường hóa +25)."
        price_buy = 10000000 if sp["gen"] == 1 else 13000000
        price_sell = 2000000 if sp["gen"] == 1 else 2600000
        cols = [
            "Weapon", str(sp["id"]), sp["name"], sp["type"], "1",
            str(price_buy), str(price_sell), "gold",
            str(sp["dmin"]), str(sp["dmax"]), str(sp["cmin"]), str(sp["cmax"]),
            "", "", "", "", "", str(sp["icon"]), "0", "0", desc, "", "", "4", "",
        ]
        kept.append("\t".join(cols))
    new_tsv = "\n".join([tsv_hdr] + kept) + "\n"
    with open(TSV_PATH, "w", encoding="utf-8") as f:
        f.write(new_tsv)
    print(f"  SAVED item_db_unity.tsv (+{len(ds_all)} Dark Soul weapons)")

    st_env = UnityPy.load(SHARED_TEXT_BUNDLE)
    st_sf = next(v for k, v in st_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    for o in st_env.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if "item_db" in d.m_Name.lower():
                d.m_Script = new_tsv.encode("utf-8")
                d.save()
                break
    st_sf.objects = dict(sorted(st_sf.objects.items(), key=lambda kv: kv[0]))
    st_bytes = st_env.file.save(packer="lz4")
    with open(SHARED_TEXT_BUNDLE, "wb") as f:
        f.write(st_bytes)
    print(f"  SAVED shared_text_0.bundle ({len(st_bytes):,} B)")

    # 11. Update maps.json for data_res_weapons_1, data_text_0, shared_text_0
    mj = json.load(open(MAPS_JSON, "r", encoding="utf-8"))
    for name, fpath, addrs in (
        ("data_res_weapons_1", OUT_WEAP_1, weaps_addrs),
        ("data_text_0", DATA_TEXT_BUNDLE, None),
        ("shared_text_0", SHARED_TEXT_BUNDLE, None),
    ):
        raw = open(fpath, "rb").read()
        md5 = hashlib.md5(raw).hexdigest()
        for pk in mj["packs"]:
            if pk["name"] == name:
                pk["md5"] = md5
                pk["size"] = len(raw)
                if addrs is not None:
                    pk["addr"] = addrs
                break
    with open(MAPS_JSON, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, separators=(",", ":"))
    print("  SAVED maps.json (data_res_weapons_1, data_text_0, shared_text_0)")

    xp_m.close()
    xp_t.close()
    for ex in extra_xps:
        ex.close()
    print("\nDARK SOUL WEAPONS (6121..6140) COMPLETE!")


def update_ds_meta_only():
    print("=== cook_darksoul_weapons.py --meta-only ===")
    ds_all = []
    for gen_idx, (suff, base_id, prefix, dmin, dmax, cmin, cmax, opt_dmg) in enumerate([
        ("_030", 6121, "[Dark Soul] Vạn Tượng", 2150, 3150, 1950, 2850, 750),
        ("_031", 6131, "[Eclipse] Minh Nhật",   2450, 3550, 2250, 3250, 950),
    ]):
        for ti, (wc, tsv_type, wname, wt_num, b1, icon_idx, r1, s1, r2, s2) in enumerate(DS_TYPES):
            cur_id = base_id + ti
            rank = r1 if gen_idx == 0 else r2
            sk_vn = s1 if gen_idx == 0 else s2
            ds_all.append({
                "id": cur_id, "wc": wc, "name": f"{prefix} {wname}", "type": tsv_type, "wname": wname,
                "wt": wt_num, "b1": b1, "icon": icon_idx, "rank": rank, "skill_vn": sk_vn,
                "dmin": dmin, "dmax": dmax, "cmin": cmin, "cmax": cmax, "opt_dmg": opt_dmg,
                "gen": gen_idx + 1,
            })
    ds_ids = {sp["id"] for sp in ds_all}

    # 1. Update item_extra descriptions & crank
    iex_ev, iex_d, iex_js = cag.load_json_asset(IEX_GUID)
    iex_by_key = {r["key"]: r for r in iex_js["rows"]}
    for sp in ds_all:
        key = f"Weapon:{sp['id']}"
        eff = [
            f"Sinh mệnh tối đa +{2500 if sp['gen']==1 else 3200}.",
            f"Sức sát thương vật lý/khí công +{sp['opt_dmg']}.",
            f"Tăng {20 if sp['gen']==1 else 25}% sát thương khi ra đòn chí mạng thành công",
            f"Ngũ khí +{18 if sp['gen']==1 else 22}.",
            f"Tuyệt kỹ: {sp['skill_vn']} (Rank {sp['rank']}) — Hỗ trợ cường hóa +25.",
        ]
        if key in iex_by_key:
            iex_by_key[key]["eff"] = eff
            iex_by_key[key]["crank"] = sp["rank"]
    cag.save_json_asset(iex_ev, iex_d, iex_js, IEX_GUID)

    # 2. Update item_db_unity.tsv & shared_text_0.bundle & maps.json
    with open(TSV_PATH, "r", encoding="utf-8") as f:
        tsv_lines = [ln.rstrip("\r\n") for ln in f]
    tsv_hdr = tsv_lines[0]
    ds_map = {sp["id"]: sp for sp in ds_all}
    kept = []
    for ln in tsv_lines[1:]:
        p = ln.split("\t")
        if p[0] == "Weapon" and p[1].isdigit() and int(p[1]) in ds_ids:
            sp = ds_map[int(p[1])]
            if len(p) > 20:
                p[20] = f"Thần binh {'Infinite Dark Soul' if sp['gen']==1 else 'Eclipse Dark Soul'} (WeaponSkill Rank {sp['rank']}: {sp['skill_vn']}, hỗ trợ cường hóa +25)."
            kept.append("\t".join(p))
        else:
            kept.append(ln)
    new_tsv = "\n".join([tsv_hdr] + kept) + "\n"
    with open(TSV_PATH, "w", encoding="utf-8") as f:
        f.write(new_tsv)
    print(f"  SAVED item_db_unity.tsv (updated {len(ds_all)} Dark Soul/Eclipse tooltips)")

    st_env = UnityPy.load(SHARED_TEXT_BUNDLE)
    st_sf = next(v for k, v in st_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    for o in st_env.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if "item_db" in d.m_Name.lower():
                d.m_Script = new_tsv.encode("utf-8")
                d.save()
                break
    st_sf.objects = dict(sorted(st_sf.objects.items(), key=lambda kv: kv[0]))
    st_bytes = st_env.file.save(packer="lz4")
    with open(SHARED_TEXT_BUNDLE, "wb") as f:
        f.write(st_bytes)
    print(f"  SAVED shared_text_0.bundle ({len(st_bytes):,} B)")

    mj = json.load(open(MAPS_JSON, "r", encoding="utf-8"))
    raw = open(SHARED_TEXT_BUNDLE, "rb").read()
    md5 = hashlib.md5(raw).hexdigest()
    for pk in mj["packs"]:
        if pk["name"] == "shared_text_0":
            pk["md5"] = md5
            pk["size"] = len(raw)
            break
    with open(MAPS_JSON, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, separators=(",", ":"))
    print(f"  SAVED maps.json (shared_text_0 md5={md5})")
    print("DARK SOUL META-ONLY UPDATE COMPLETE!")


if __name__ == "__main__":
    if "--meta-only" in sys.argv:
        update_ds_meta_only()
    else:
        main()
