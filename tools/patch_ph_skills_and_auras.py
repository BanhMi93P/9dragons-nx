#!/usr/bin/env python3
"""
Phase 1 + Phase 2 patcher:
1. Unlock all 180 high-tier 6-clan PH skills (already shipped in skill_runtime_v2_ph,
   states_all_ph, skill_exp_ph, skill_tip_ph.tsv, skill_tip_steps_ph.tsv with 180/180 native
   skill icons) across:
     - skill_data.tsv          (c066d690b27a6eb4b9a7f46cec732baa)
     - skill_tip.tsv           (c21d28e07005dc8489445e8d1d6c9c81)
     - skill_tip_steps.tsv     (63b6d2ca491403944826d23fb79f9fdf)
     - skill_target.tsv        (d97719951bfc7244788ebf565eddd336)
     - skill_aoe_rt.tsv        (e4de347f0e4d6ad4a949e3fbaa4467a0)
     - skill_exp               (08f3f9f79854b4e4fa6b17527166f0f9)
     - skill_learn_rt          (98243c2995165b549a749f4b32333f13)
     - 6 clan *_npc_roles      (NPC Sư phụ class_idx == 17, 무공 전수)
2. Wire authentic verified Costume Aura VFX (fx_3000..3156) into set_rt
   (da7ace46e8c2f8d469a6d6bd27dc4ce6) for qualifying unassigned outfits (Cách B).

Reads existing loose overrides first (preserving tools/patch_weapon_skills.py changes
for 9000..9011), falling back to output/9dragons_nx/assets/bin/data_pack.bin.
"""
import io
import json
import os
import struct
import zipfile
import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
ITEM_DB_PATH = os.path.join(DATA_DIR, "item_db_unity.tsv")
TPL_APKS = os.path.join(ROOT, "9dTPL", "9D-Thanh-Phong_1.0.8_apkcube.apks")

GUIDS = {
    # Existing overrides from patch_weapon_skills.py (read loose if present!)
    "skill_data.tsv":      "c066d690b27a6eb4b9a7f46cec732baa",
    "skill_tip.tsv":       "c21d28e07005dc8489445e8d1d6c9c81",
    "skill_tip_steps.tsv": "63b6d2ca491403944826d23fb79f9fdf",
    "skill_target.tsv":    "d97719951bfc7244788ebf565eddd336",
    "skill_aoe_rt.tsv":    "e4de347f0e4d6ad4a949e3fbaa4467a0",
    # Newly overridden assets
    "skill_exp":           "08f3f9f79854b4e4fa6b17527166f0f9",
    "skill_learn_rt":      "98243c2995165b549a749f4b32333f13",
    "states_all":          "b4b1cdaa9abeadf438406ad1242661a6",
    "set_rt":              "da7ace46e8c2f8d469a6d6bd27dc4ce6",
    "gaebang_npc_roles":   "1d1b8f71777ea314f93f4f35307c0552",
    "beegoong_npc_roles":  "c3be8dd0718f7804f872a5dd7c1694f5",
    "sorim_npc_roles":     "6835be56d6381684a8dbde9001b9ab0a",
    "noklim_npc_roles":    "07a8da0f83441dd4ea6d2e88ccd62497",
    "vodang_npc_roles":    "2906c040d38e6d24895b11c5fb775b24",
    "magyo_npc_roles":     "ec26da945ef83c7459bd22406a478eb8",
    # 6 clan *_npc_shop (ACTUALLY read by NpcDialogWindow.OpenSkillTeach!)
    "gaebang_npc_shop":    "5ac7dd0da05584a40bca23082a472e86",
    "beegoong_npc_shop":   "7c993d4e108fabe4b95c4c15ee3805d3",
    "sorim_npc_shop":      "225ce74be831b7d4cbe7cc690c778e78",
    "noklim_npc_shop":     "a135a5ebd854bd1418b86e6a9f154538",
    "vodang_npc_shop":     "6aae59afdd4081a44afa11de50bfee26",
    "magyo_npc_shop":      "7c6a3a701214aad46b2fa3d73b361fe0",
    # Read-only PH sources in data_pack.bin
    "ph_skills_test":      "75582e65154cd2d468add1079be93084",
    "skill_runtime_v2_ph": "75ba3eda5dcb7f84d8350338a46e00b4",
    "skill_tip_ph.tsv":    "fd204648d1802ca47aceb4eaf8862950",
    "skill_tip_steps_ph":  "1e1bedc405bc5b7489c869face4bf26a",
    "skill_exp_ph":        "b3ba623b9c3d6c8469701ab5c31e78bf",
    "states_all_ph":       "cf0c2db9bcdf7e041a67a49c779ad3e1",
}

CLAN_NAME = {
    1: "Cái Bang",
    2: "Bí Cung",
    3: "Thiếu Lâm",
    4: "Lục Lâm",
    5: "Võ Đang",
    6: "Ma Giáo",
}

# Exact (npc_id, role_list_idx) for each (clan, class_id) teacher NPC (class_idx == 17)
CLAN_TEACHERS = {
    1: ("gaebang_npc_roles",  {1: (1113, 2),  2: (1114, 3),  3: (1115, 4),  4: (1116, 5)}),
    2: ("beegoong_npc_roles", {1: (2113, 2),  2: (2114, 3),  3: (2115, 4),  7: (2116, 8)}),
    3: ("sorim_npc_roles",    {1: (3115, 2),  2: (3116, 3),  3: (3117, 4),  4: (3118, 5)}),
    4: ("noklim_npc_roles",   {1: (4111, 2),  2: (4112, 3),  3: (4113, 4),  8: (4114, 9)}),
    5: ("vodang_npc_roles",   {1: (12010, 2), 2: (12011, 3), 3: (12012, 4), 4: (12013, 5)}),
    6: ("magyo_npc_roles",    {1: (14010, 2), 2: (14011, 3), 3: (14012, 4), 4: (14013, 5)}),
}


def read_dpk_entries(dpk_path: str, targets: set[str]) -> dict[str, bytes]:
    out = {}
    with open(dpk_path, "rb") as f:
        magic, count, pool_sz = struct.unpack("<8sII", f.read(16))
        assert magic == b"NDPK0001", f"Unexpected magic: {magic!r}"
        entries = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        pool = f.read(pool_sz)
        for off, sz, noff, nlen in entries:
            name = pool[noff : noff + nlen].decode("utf-8")
            if name in targets:
                f.seek(off)
                out[name] = f.read(sz)
    missing = targets - set(out.keys())
    assert not missing, f"Missing entries in data_pack.bin: {missing}"
    return out


def load_text_asset(raw: bytes):
    env = UnityPy.load(io.BytesIO(raw))
    for obj in env.objects:
        if obj.type.name == "TextAsset":
            d = obj.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8")
            return env, d, txt
    raise RuntimeError("No TextAsset found")


def save_text_asset(env, d, new_txt: str, out_path: str):
    d.m_Script = new_txt.encode("utf-8")
    d.save()
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(env.file.save())
    # Round-trip verify
    raw2 = open(out_path, "rb").read()
    _, d2, txt2 = load_text_asset(raw2)
    assert len(txt2) == len(new_txt), f"Round-trip length mismatch for {out_path}"


def read_tpl_class_skills() -> dict[int, dict[int, set[int]]]:
    """Return {skill_id: {clan: {class_id, ...}}} from 9dTPL SCR_BASE.XP/class_skill.txt."""
    with zipfile.ZipFile(TPL_APKS) as z:
        with zipfile.ZipFile(io.BytesIO(z.read("split_UnityDataAssetPack.apk"))) as az:
            raw = az.read("assets/nd_seed/files/Client/Data/Script/SCR_BASE.XP")
            _, cnt = struct.unpack_from("<II", raw, 0)
            pos = 8
            names = []
            for _ in range(cnt):
                nlen = struct.unpack_from("<H", raw, pos)[0]
                pos += 2
                names.append(bytes(b ^ 0xEF for b in raw[pos : pos + nlen]).decode("cp949", "replace"))
                pos += nlen
            offs = list(struct.unpack_from(f"<{cnt}I", raw, pos)) + [len(raw)]
            cs_bytes = None
            for i, nm in enumerate(names):
                if nm.lower() == "class_skill.txt":
                    cs_bytes = raw[offs[i] : offs[i + 1]]
                    break
            assert cs_bytes is not None, "class_skill.txt not found in SCR_BASE.XP"
            cs_txt = bytes(b ^ 0xA5 for b in cs_bytes).decode("cp949", "replace")

    out: dict[int, dict[int, set[int]]] = {}
    for ln in cs_txt.splitlines()[1:]:
        p = ln.split("\t")
        if len(p) >= 4 and p[0].isdigit() and p[1].isdigit() and p[2].isdigit():
            cl, cid, sid = int(p[0]), int(p[1]), int(p[2])
            out.setdefault(sid, {}).setdefault(cl, set()).add(cid)
    return out


def classify_outfit_aura(name: str) -> int:
    """Map unassigned b1=8/Ngoai-Trang outfit names to verified fx_3000..3156 prefab IDs."""
    nl = name.lower()
    is_fem = any(k in nl for k in ("(nữ", "(nu", "[nữ", "[nu", " nữ", " nu)", "tân nương", "ma hậu"))
    is_male = any(k in nl for k in ("(nam", "[nam", " nam", "tân lang", "lôi đế"))

    # Specific mythic/costume themes first (all verified in data_fxv4_*.bundle)
    if "kỳ lân" in nl:
        return 3065 if is_fem else 3062
    if any(k in nl for k in ("hoàng long", "linh long", "long vũ", "thủy bích")):
        return 3129
    if "thanh long" in nl:
        return 3129
    if any(k in nl for k in ("chu tước", "lôi đế", "kim phụng")):
        return 3109
    if any(k in nl for k in ("bạch hổ", "tề thiên", "hiệp khách")):
        return 3156
    if any(k in nl for k in ("huyền vũ", "hắc bạch", "vô thường", "sát thủ")):
        return 3104
    if any(k in nl for k in ("giáng sinh", "tân lang", "tân nương", "hồng la", "tử ảnh", "lăng la", "cẩm y")):
        if "cẩm y" in nl:
            return 3006
        return 3001 if (is_fem and not is_male) else 3000
    # 6-clan high-tier costumes
    if "võ đang" in nl:
        return 3068
    if "thiếu lâm" in nl:
        return 3069
    if "cái bang" in nl:
        return 3070
    if "lục lâm" in nl:
        return 3071
    if "bí cung" in nl:
        return 3072
    if "ma giáo" in nl or "huyết" in nl or "tu la" in nl:
        return 3073
    return 0


def patch_set_rt(txt: str) -> str:
    # Strip any previously generated synthetic aura sets (sid >= 273) so reruns are idempotent
    lines = []
    for ln in txt.splitlines():
        if ln.strip() == "":
            continue
        p = ln.split("\t")
        if p[0] in ("S", "M", "W") and len(p) >= 2 and p[1].isdigit() and int(p[1]) >= 273:
            continue
        if p[0] == "K" and len(p) >= 4 and p[3].isdigit() and int(p[3]) >= 273:
            continue
        lines.append(ln)

    existing_clothes = set()
    max_sid = 0
    for ln in lines:
        p = ln.split("\t")
        if p[0] == "S" and len(p) >= 4 and p[1].isdigit():
            max_sid = max(max_sid, int(p[1]))
        elif p[0] in ("K", "W") and len(p) >= 4 and p[1] == "Clothes" and p[2].isdigit():
            existing_clothes.add(int(p[2]))

    # Collect matching unassigned outfits grouped by aura fxId
    by_fx: dict[int, list[tuple[int, str]]] = {}
    with open(ITEM_DB_PATH, encoding="utf-8") as f:
        for ln in f:
            p = ln.rstrip("\n").split("\t")
            if len(p) < 6 or p[0] != "Clothes" or not p[1].isdigit():
                continue
            cid = int(p[1])
            if cid in existing_clothes:
                continue
            # Only outfits (b1=8 / Ngoai-Trang) so regular gear pieces keep their native sets
            if "b1=8" not in p[3] and "Ngoai-Trang" not in p[3]:
                continue
            fx_id = classify_outfit_aura(p[2])
            if fx_id:
                by_fx.setdefault(fx_id, []).append((cid, p[2]))

    if not by_fx:
        print("set_rt: no new outfits to add")
        return "\n".join(lines) + "\n"

    # Emit one unique 1-member setId per outfit (matching stock APK convention) so tooltips stay clean
    next_sid = max(max_sid + 1, 273)
    s_added = 0
    k_added = 0
    for fx_id in sorted(by_fx):
        items = sorted(by_fx[fx_id], key=lambda x: x[0])
        for cid, cname in items:
            sid = next_sid
            next_sid += 1
            lines.append(f"S\t{sid}\t1\t{fx_id}\t\t")
            lines.append(f"K\tClothes\t{cid}\t{sid}")
            lines.append(f"M\t{sid}\tClothes\t{cid}\t{cname}")
            existing_clothes.add(cid)
            s_added += 1
            k_added += 1

    print(f"set_rt: +{s_added} unique 1-member aura sets (fx={sorted(by_fx.keys())}), +{k_added} outfits mapped")
    return "\n".join(lines) + "\n"


def main():
    # Read from data_pack.bin for all keys, override raw bytes with loose file if already patched
    dpk_targets = {f"bin/Data/{g}" for g in GUIDS.values()}
    dpk_raw = read_dpk_entries(DPK_PATH, dpk_targets)

    def get_raw(key: str) -> bytes:
        guid = GUIDS[key]
        loose = os.path.join(DATA_DIR, guid)
        if os.path.isfile(loose):
            return open(loose, "rb").read()
        return dpk_raw[f"bin/Data/{guid}"]

    # Load PH read-only sources from data_pack.bin
    _, _, ph_test_txt = load_text_asset(dpk_raw[f"bin/Data/{GUIDS['ph_skills_test']}"])
    _, _, ph_rt_txt = load_text_asset(dpk_raw[f"bin/Data/{GUIDS['skill_runtime_v2_ph']}"])
    _, _, ph_tip_txt = load_text_asset(dpk_raw[f"bin/Data/{GUIDS['skill_tip_ph.tsv']}"])
    _, _, ph_steps_txt = load_text_asset(dpk_raw[f"bin/Data/{GUIDS['skill_tip_steps_ph']}"])
    _, _, ph_exp_txt = load_text_asset(dpk_raw[f"bin/Data/{GUIDS['skill_exp_ph']}"])
    _, _, ph_states_txt = load_text_asset(dpk_raw[f"bin/Data/{GUIDS['states_all_ph']}"])

    ph_list = json.loads(ph_test_txt)["skills"]
    ph_clan_by_id = {int(s["id"]): int(s["clan"]) for s in ph_list}
    ph_ids = sorted(ph_clan_by_id.keys())
    assert len(ph_ids) == 180, f"Expected 180 PH skills, got {len(ph_ids)}"

    ph_rt_by_id = {}
    for sk in json.loads(ph_rt_txt)["skills"]:
        sid = int(sk["skillId"])
        if sid not in ph_rt_by_id:
            ph_rt_by_id[sid] = sk

    ph_states_j = json.loads(ph_states_txt)
    ph_target_by_id = {}
    for sk in ph_states_j.get("skills", []):
        ph_target_by_id[int(sk["id"])] = int(sk.get("target", 1))
    ph_stype_by_id = {int(x["id"]): int(x.get("stype", 0)) for x in ph_states_j.get("skillTypes", [])}

    cs_map = read_tpl_class_skills()
    ph_classes_by_id: dict[int, list[int]] = {}
    for sid in ph_ids:
        cl = ph_clan_by_id[sid]
        cids = sorted(cs_map.get(sid, {}).get(cl, set()))
        assert cids, f"No class_skill.txt entry for PH skill {sid} (clan={cl})"
        ph_classes_by_id[sid] = cids

    # 1. skill_data.tsv (fix col 10 stype on existing PH rows & append missing (id, lv) rows)
    ph_id_set = set(ph_ids)
    env, d, txt = load_text_asset(get_raw("skill_data.tsv"))
    lines = [ln for ln in txt.splitlines() if ln.strip() != ""]
    seen_data = set()
    sd_fixed = 0
    for i in range(1, len(lines)):
        p = lines[i].split("\t")
        if len(p) > 14 and p[0].isdigit() and p[14].isdigit():
            sid_i = int(p[0])
            lv_i = int(p[14])
            if sid_i in ph_id_set:
                want_stype = str(ph_stype_by_id.get(sid_i, 0))
                if p[10] != want_stype:
                    p[10] = want_stype
                    lines[i] = "\t".join(p)
                    sd_fixed += 1
            seen_data.add((sid_i, lv_i))
    sd_added = 0
    for sid in ph_ids:
        sk = ph_rt_by_id[sid]
        cl = ph_clan_by_id[sid]
        clan_str = CLAN_NAME.get(cl, "")
        dmin_arr = sk.get("lvDmgMin") or [0] * 12
        dmax_arr = sk.get("lvDmgMax") or [0] * 12
        mp_arr = sk.get("lvMp") or [0] * 12
        eff_arr = sk.get("lvEffTimeS") or [0] * 12
        ar_arr = sk.get("lvAtkRating") or [0] * 12
        is_dmg = "1" if any(x > 0 for x in dmax_arr) else "0"
        tgt = str(ph_target_by_id.get(sid, 2 if is_dmg == "1" else 1))
        dist = f"{float(sk.get('distance', 0.0)):.1f}"
        req_lv = str(int(sk.get("requiredLevel", 0)))
        wcode = str(ph_stype_by_id.get(sid, 0))
        ko = sk.get("ko", "")
        vn = sk.get("vn", "")
        params = "min_attack_damage|max_attack_damage" if is_dmg == "1" else "eff_time"
        for lv in range(12):
            if (sid, lv) in seen_data:
                continue
            dmin = str(int(dmin_arr[lv])) if lv < len(dmin_arr) else "0"
            dmax = str(int(dmax_arr[lv])) if lv < len(dmax_arr) else "0"
            mp = str(int(mp_arr[lv])) if lv < len(mp_arr) else "0"
            ar = str(int(ar_arr[lv])) if lv < len(ar_arr) else "0"
            ef = str(int(eff_arr[lv])) if lv < len(eff_arr) else "0"
            row = [
                str(sid), ko, vn, clan_str, is_dmg, "0", "0", req_lv, dist, tgt, wcode,
                "76" if is_dmg == "1" else "88", "12", params,
                str(lv), dmin, dmax, mp, ar, "0", "0", "0", ef, "", "", "", "", "",
            ]
            assert len(row) == 28
            lines.append("\t".join(row))
            seen_data.add((sid, lv))
            sd_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_data.tsv"])
    save_text_asset(env, d, "\n".join(lines) + "\n", out_p)
    print(f"skill_data.tsv: +{sd_added} rows, fixed col10 stype on {sd_fixed} rows -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 2. skill_tip.tsv (merge skill_tip_ph.tsv)
    env, d, txt = load_text_asset(get_raw("skill_tip.tsv"))
    lines = [ln for ln in txt.splitlines() if ln.strip() != ""]
    seen_tip = {ln.split("\t")[0] for ln in lines if ln.split("\t")[0].isdigit()}
    tip_added = 0
    for ln in ph_tip_txt.splitlines():
        if not ln.strip() or ln.startswith("#") or ln.startswith("id\t"):
            continue
        sid_s = ln.split("\t")[0]
        if sid_s.isdigit() and sid_s not in seen_tip:
            lines.append(ln)
            seen_tip.add(sid_s)
            tip_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_tip.tsv"])
    save_text_asset(env, d, "\n".join(lines) + "\n", out_p)
    print(f"skill_tip.tsv: +{tip_added} rows -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 3. skill_tip_steps.tsv (merge skill_tip_steps_ph.tsv)
    env, d, txt = load_text_asset(get_raw("skill_tip_steps.tsv"))
    lines = [ln for ln in txt.splitlines() if ln.strip() != ""]
    seen_st = set()
    for ln in lines:
        p = ln.split("\t")
        if len(p) >= 2 and p[0].isdigit() and p[1].isdigit():
            seen_st.add((p[0], p[1]))
    st_added = 0
    for ln in ph_steps_txt.splitlines():
        if not ln.strip() or ln.startswith("#") or ln.startswith("id\t"):
            continue
        p = ln.split("\t")
        if len(p) >= 2 and p[0].isdigit() and p[1].isdigit() and (p[0], p[1]) not in seen_st:
            lines.append(ln)
            seen_st.add((p[0], p[1]))
            st_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_tip_steps.tsv"])
    save_text_asset(env, d, "\n".join(lines) + "\n", out_p)
    print(f"skill_tip_steps.tsv: +{st_added} rows -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 4. skill_target.tsv
    env, d, txt = load_text_asset(get_raw("skill_target.tsv"))
    lines = [ln for ln in txt.splitlines() if ln.strip() != ""]
    seen_tgt = {int(ln.split("\t")[0]) for ln in lines if ln.split("\t")[0].isdigit()}
    tgt_added = 0
    for sid in ph_ids:
        if sid in seen_tgt:
            continue
        sk = ph_rt_by_id[sid]
        is_dmg = any(x > 0 for x in (sk.get("lvDmgMax") or []))
        tv = ph_target_by_id.get(sid, 2 if is_dmg else 1)
        lines.append(f"{sid}\t{tv}")
        seen_tgt.add(sid)
        tgt_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_target.tsv"])
    save_text_asset(env, d, "\n".join(lines) + "\n", out_p)
    print(f"skill_target.tsv: +{tgt_added} rows -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 5. skill_aoe_rt.tsv
    env, d, txt = load_text_asset(get_raw("skill_aoe_rt.tsv"))
    lines = [ln for ln in txt.splitlines() if ln.strip() != ""]
    seen_aoe = {int(ln.split("\t")[0]) for ln in lines if ln.split("\t")[0].isdigit()}
    aoe_added = 0
    for sid in ph_ids:
        if sid in seen_aoe:
            continue
        sk = ph_rt_by_id[sid]
        rad = float(sk.get("radius", 0.0))
        is_dmg = any(x > 0 for x in (sk.get("lvDmgMax") or []))
        rtype = 2 if rad > 0 else 0
        rkind = 2 if is_dmg else 1
        ecls = 2 if int(sk.get("usageId", 0)) == 10 else 3
        lines.append(f"{sid}\t{rtype}\t{rkind}\t{ecls}\t{rad:.2f}\t")
        seen_aoe.add(sid)
        aoe_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_aoe_rt.tsv"])
    save_text_asset(env, d, "\n".join(lines) + "\n", out_p)
    print(f"skill_aoe_rt.tsv: +{aoe_added} rows -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 6. skill_exp (merge skill_exp_ph)
    env, d, txt = load_text_asset(get_raw("skill_exp"))
    exp_js = json.loads(txt)
    exp_ph = json.loads(ph_exp_txt)["skills"]
    seen_exp = {int(s["id"]) for s in exp_js["skills"]}
    exp_added = 0
    for s in exp_ph:
        sid = int(s["id"])
        if sid not in seen_exp:
            exp_js["skills"].append(s)
            seen_exp.add(sid)
            exp_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_exp"])
    save_text_asset(env, d, json.dumps(exp_js, ensure_ascii=False, separators=(",", ":")), out_p)
    print(f"skill_exp: +{exp_added} skills (total {len(exp_js['skills'])}) -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 7. skill_learn_rt (exact (clan, classes) from TPL class_skill.txt, grade=0)
    env, d, txt = load_text_asset(get_raw("skill_learn_rt"))
    lines = [ln for ln in txt.splitlines() if ln.strip() != ""]
    seen_lr = {int(ln.split("\t")[0]) for ln in lines if ln.split("\t")[0].isdigit()}
    lr_added = 0
    for sid in ph_ids:
        if sid in seen_lr:
            continue
        cl = ph_clan_by_id[sid]
        cls_str = ";".join(str(c) for c in ph_classes_by_id[sid])
        lines.append(f"{sid}\t{cl}\t{cls_str}\t0")
        seen_lr.add(sid)
        lr_added += 1
    out_p = os.path.join(DATA_DIR, GUIDS["skill_learn_rt"])
    save_text_asset(env, d, "\n".join(lines) + "\n", out_p)
    print(f"skill_learn_rt: +{lr_added} rows -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 8. All 6 clan *_npc_roles (add [0, sid] directly to matching NPC Sư phụ class_idx == 17)
    for cl in range(1, 7):
        role_key, tmap = CLAN_TEACHERS[cl]
        env, d, txt = load_text_asset(get_raw(role_key))
        js = json.loads(txt)
        by_npc = {npc["id"]: npc for npc in js.get("npcs", [])}
        npc_added = 0
        for sid in ph_ids:
            if ph_clan_by_id[sid] != cl:
                continue
            for cid in ph_classes_by_id[sid]:
                if cid not in tmap:
                    continue
                nid, lidx = tmap[cid]
                npc = by_npc.get(nid)
                assert npc is not None, f"Teacher NPC {nid} missing in {role_key}"
                teach_role = next((r for r in npc.get("roles", []) if r.get("class_idx") == 17), None)
                assert teach_role is not None, f"NPC {nid} missing class_idx==17 in {role_key}"
                lst = teach_role["lists"][lidx]["entries"]
                if not any(len(e) >= 2 and e[1] == sid for e in lst):
                    lst.append([0, sid])
                    npc_added += 1
        out_p = os.path.join(DATA_DIR, GUIDS[role_key])
        save_text_asset(env, d, json.dumps(js, ensure_ascii=False, indent=1), out_p)
        print(f"{role_key}: +{npc_added} teach entries -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 8b. All 6 clan *_npc_shop (ACTUALLY read by NpcDialogWindow.OpenSkillTeach!)
    SHOP_KEYS = {
        1: "gaebang_npc_shop",
        2: "beegoong_npc_shop",
        3: "sorim_npc_shop",
        4: "noklim_npc_shop",
        5: "vodang_npc_shop",
        6: "magyo_npc_shop",
    }
    total_shop_added = 0
    for cl in range(1, 7):
        _, tmap = CLAN_TEACHERS[cl]
        shop_key = SHOP_KEYS[cl]
        env, d, txt = load_text_asset(get_raw(shop_key))
        sjs = json.loads(txt)
        lists_by_uid = {}
        for lst in sjs.get("lists", []):
            if int(lst.get("role", -1)) == 17:
                lists_by_uid[int(lst["uid"])] = lst
        shop_added = 0
        for sid in ph_ids:
            if ph_clan_by_id[sid] != cl:
                continue
            sk = ph_rt_by_id[sid]
            req = int(sk.get("requiredLevel", 0))
            vn = str(sk.get("vn", "")).strip()
            ko = str(sk.get("ko", "")).strip()
            price = max(1000, req * 50)
            for cid in ph_classes_by_id[sid]:
                if cid not in tmap:
                    continue
                nid, _ = tmap[cid]
                lst = lists_by_uid.get(nid)
                assert lst is not None, f"Teacher uid={nid} role=17 missing in {shop_key}"
                ents = lst.setdefault("entries", [])
                if any(e.get("kind") == "skill" and int(e.get("id", 0)) == sid for e in ents):
                    continue
                last = ents[-1] if ents else {}
                branch = last.get("branch", "")
                list_lbl = last.get("list", "")
                ents.append({
                    "kind": "skill",
                    "id": sid,
                    "name": vn,
                    "name_kr": ko,
                    "req": req,
                    "price": price,
                    "pre1": 0,
                    "pre2": 0,
                    "branch": branch,
                    "list": list_lbl,
                })
                shop_added += 1
        out_p = os.path.join(DATA_DIR, GUIDS[shop_key])
        save_text_asset(env, d, json.dumps(sjs, ensure_ascii=False, indent=1), out_p)
        total_shop_added += shop_added
        print(f"{shop_key}: +{shop_added} skill shop entries -> {out_p} ({os.path.getsize(out_p):,} B)")
    print(f"Total *_npc_shop entries added across 6 clans: +{total_shop_added}")

    # 9. set_rt (Costume Auras — Cách B)
    env, d, txt = load_text_asset(get_raw("set_rt"))
    new_set_txt = patch_set_rt(txt)
    out_p = os.path.join(DATA_DIR, GUIDS["set_rt"])
    save_text_asset(env, d, new_set_txt, out_p)
    print(f"set_rt: -> {out_p} ({os.path.getsize(out_p):,} B)")

    # 10. states_all (merge 180 skillTypes + 120 skills from states_all_ph, preserving Awaken & Guardian Buffs!)
    env, d, txt = load_text_asset(get_raw("states_all"))
    sa_js = json.loads(txt)
    prev_states_n = len(sa_js.get("states", []))
    sa_st_list = sa_js.setdefault("skillTypes", [])
    sa_sk_list = sa_js.setdefault("skills", [])
    seen_st_ids = {int(x["id"]) for x in sa_st_list}
    seen_sk_ids = {int(x["id"]) for x in sa_sk_list}
    st_added = 0
    for item in ph_states_j.get("skillTypes", []):
        sid_i = int(item["id"])
        if sid_i not in seen_st_ids:
            clean = dict(item)
            if isinstance(clean.get("vn"), str):
                clean["vn"] = clean["vn"].strip()
            if isinstance(clean.get("stypeVn"), str):
                clean["stypeVn"] = clean["stypeVn"].strip()
            sa_st_list.append(clean)
            seen_st_ids.add(sid_i)
            st_added += 1
    sk_added = 0
    for item in ph_states_j.get("skills", []):
        sid_i = int(item["id"])
        if sid_i not in seen_sk_ids:
            clean = dict(item)
            if isinstance(clean.get("vn"), str):
                clean["vn"] = clean["vn"].strip()
            sa_sk_list.append(clean)
            seen_sk_ids.add(sid_i)
            sk_added += 1
    # 10b. Give all 6 Guardian Buff states (18, 22, 45, 70, 71, 78) propFlags=1 ("general")
    # so StateSystem.ApplySkill passes `tst w8, #0x17` and creates a timed HudBuffBar entry!
    # Also ensure 70/71/78 have distinct verified Condition_Icon_02 icons.
    guard_icon_map = {
        70: (65, "Condition_Icon_02", 0, 0),    # Trưởng Thành (Tập trung)
        71: (69, "Condition_Icon_02", 128, 0),  # Tốc Chiến (Tất - Âm)
        78: (74, "Condition_Icon_02", 32, 32),  # Tài Lộc (Phá - Khí công)
    }
    guard_all_ids = {18, 22, 45, 70, 71, 78}
    for st_obj in sa_js.get("states", []):
        gid = int(st_obj.get("id", -1))
        if gid in guard_all_ids:
            st_obj["prop"] = "general"
            st_obj["propFlags"] = 1
        if gid in guard_icon_map:
            ic, atl, ix, iy = guard_icon_map[gid]
            st_obj["icon"] = ic
            st_obj["atlas"] = atl
            st_obj["ix"] = ix
            st_obj["iy"] = iy
    assert len(sa_js.get("states", [])) == prev_states_n, "states count changed unexpectedly!"
    for guard_id in (8271, 8276, 8390, 8391, 8395, 9014, 9018, 9020, 6181, 6192):
        assert guard_id in seen_st_ids, f"Missing skillTypes entry for {guard_id} in states_all!"
    for guard_sk in (8271, 8276, 8390, 8391, 8395, 9014, 9018, 6192):
        assert guard_sk in seen_sk_ids, f"Missing skills entry for {guard_sk} in states_all!"
    out_p = os.path.join(DATA_DIR, GUIDS["states_all"])
    save_text_asset(env, d, json.dumps(sa_js, ensure_ascii=False, separators=(",", ":")), out_p)
    print(f"states_all: +{st_added} skillTypes (total {len(sa_st_list)}), +{sk_added} skills (total {len(sa_sk_list)}), states={prev_states_n} -> {out_p} ({os.path.getsize(out_p):,} B)")

    print("ALL PHASE 1 + PHASE 2 ASSETS PATCHED & VERIFIED")


if __name__ == "__main__":
    main()
