#!/usr/bin/env python3
"""
Extract 10 skill/weapon TextAssets from output/9dragons_nx/assets/bin/data_pack.bin,
integrate Thiên Công Khai Vật (9002, 9003, 9004, 9006) + 9009 (Độc Huyết Phiên Thiên Vũ)
+ 9011 (Kỳ Lân Phá Ảnh), bind them to matching weapons (including Ma Giáo Đao),
and write loose Unity TextAsset overrides to output/9dragons_nx/assets/bin/Data/<guid>.
"""
import io
import json
import os
import struct
import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
OUT_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")

GUIDS = {
    "weapon_skill":      "24f86939fc8e833429609a886e79c822",
    "common_skills.tsv": "282bd68b59cae774da0604f9fa52e6ff",
    "skill_runtime_v2":  "499fc8d2de1f2154cb11ff6ae93d3969",
    "skill_data.tsv":    "c066d690b27a6eb4b9a7f46cec732baa",
    "skill_tip.tsv":     "c21d28e07005dc8489445e8d1d6c9c81",
    "skill_tip_steps":   "63b6d2ca491403944826d23fb79f9fdf",
    "skill_target.tsv":  "d97719951bfc7244788ebf565eddd336",
    "skill_aoe_rt.tsv":  "e4de347f0e4d6ad4a949e3fbaa4467a0",
    "skill_weapon":      "0a11d6fe06373744fb5eb9b37402b25f",
    "states_all":        "b4b1cdaa9abeadf438406ad1242661a6",
}

# Exact values extracted from 9dTPL SKI2 + skill_table.bsk
S9003_CRIT  = [500, 600, 700, 800, 900, 1000, 1100, 1500, 1800, 2500, 3000, 4000]
S9003_BLOCK = [50, 70, 100, 150, 200, 250, 300, 400, 450, 500, 600, 750]
S9003_DUR   = [500, 600, 700, 800, 900, 1000, 1100, 1500, 1800, 2500, 3000, 4000]
S9003_CD_MS = [300000] * 7 + [420000] * 5

S9004_DMIN = [1299, 1617, 2010, 2498, 2892, 3308, 3720, 4630, 5708, 7002, 8338, 9842]
S9004_DMAX = [1616, 2010, 2418, 2888, 3300, 3718, 4570, 5697, 6890, 8250, 9761, 11440]
S9004_DUR  = [6, 6, 6, 6, 6, 6, 9, 9, 9, 12, 12, 12]

S9006_DMIN  = list(S9004_DMIN)
S9006_DMAX  = list(S9004_DMAX)
S9006_BLEED = [1500, 1800, 2100, 2400, 2700, 3000, 3300, 3600, 3900, 4200, 4500, 5000]
S9006_DUR   = [6, 6, 6, 6, 6, 6, 9, 9, 9, 12, 12, 12]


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


def patch_weapon_skill(txt: str) -> str:
    lines = txt.splitlines()
    # Keep non-empty lines while preserving header
    out = [ln for ln in lines if ln.strip() != ""]
    existing_r = set()
    existing_k = set()
    for ln in out:
        p = ln.split("\t")
        if p[0] == "R" and len(p) >= 3:
            existing_r.add((int(p[1]), int(p[2])))
        elif p[0] == "K" and len(p) >= 4:
            existing_k.add(p[1])

    # Add Rank 9 -> 9009 and Rank 10 -> 9011 R rows
    r_added = 0
    for rank, sid in [(9, 9009), (10, 9011)]:
        for ench in range(1, 18):
            if (rank, ench) in existing_r:
                continue
            slv = 0 if ench <= 6 else (ench - 6)
            out.append(f"R\t{rank}\t{ench}\t{sid}\t{slv}\t1")
            r_added += 1

    # Add K rows (K unity_key rec rank)
    bindings = []
    # Rank 2 (9001 Hỗn Thiên Kỳ Lân Công): Kỳ Lân lv210 (1774..1782, Đao=1775)
    for wid in range(1774, 1783):
        bindings.append((wid, 2))
    # Rank 6 (9005 [Ám Thiên] Kỳ Lân Thuật): Kỳ Lân Cương lv210 (1783), [Ám Thiên] Kỳ Lân Cương (2101)
    bindings.extend([(1783, 6), (2101, 6)])
    # Rank 3 (9002 Hấp Thiên Huyết — Huyết Phong): 1581..1590 (Đao=1582)
    for wid in range(1581, 1591):
        bindings.append((wid, 3))
    # Rank 4 (9003 Hắc Vũ Thượng Phi — Hắc Long): 1684..1693, 1794..1803, 1844..1853 (Đao=1685/1795/1845)
    for start in (1684, 1794, 1844):
        for wid in range(start, start + 10):
            bindings.append((wid, 4))
    # Rank 5 (9004 Thiên Hổ Xuất Thủ (Vật Lý) — Mãnh Hổ): 1694..1702, 1784..1792 (Đao=1695/1785)
    for start in (1694, 1784):
        for wid in range(start, start + 9):
            bindings.append((wid, 5))
    # Rank 7 (9006 Thiên Hổ Xuất Thủ (Khí Công) — Mãnh Hổ Cương/Luân): 1703, 1793
    bindings.extend([(1703, 7), (1793, 7)])
    # Rank 9 (9009 Độc Huyết Phiên Thiên Vũ — [Cố Nhân] Huyết Ma): 2072..2081 (Đao=2073)
    for wid in range(2072, 2082):
        bindings.append((wid, 9))
    # Rank 10 (9011 Kỳ Lân Phá Ảnh (Cận chiến) — [Ám Thiên] Kỳ Lân): 2092..2100 (Đao=2093)
    for wid in range(2092, 2101):
        bindings.append((wid, 10))

    k_added = 0
    for wid, rank in bindings:
        uk = f"Weapon:{wid}"
        if uk in existing_k:
            continue
        out.append(f"K\t{uk}\t0\t{rank}")
        existing_k.add(uk)
        k_added += 1

    print(f"weapon_skill: +{r_added} R rows, +{k_added} K rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_common_skills(txt: str) -> str:
    lines = txt.splitlines()
    out = []
    seen = set()
    for ln in lines:
        p = ln.split("\t")
        if p and p[0] == "9002":
            seen.add("9002")
            while len(p) < 19:
                p.append("")
            p[1] = "Hấp Thiên Huyết"
            p[18] = "Hấp thu sinh lực và gia tăng sức tấn công vũ khí."
            out.append("\t".join(p[:19]))
        elif p and p[0] == "9009":
            seen.add("9009")
            while len(p) < 19:
                p.append("")
            p[1] = "Độc Huyết Phiên Thiên Vũ"
            p[18] = "Gây sát thương diện rộng, bất tỉnh và xuất huyết cho kẻ địch xung quanh."
            out.append("\t".join(p[:19]))
        else:
            if p and p[0]:
                seen.add(p[0])
            out.append(ln)

    additions = [
        ("9003", "Hắc Vũ Thượng Phi", "흑무신법", "11", "", "Nhất khí công", "0",
         "Sử dụng hắc ám bộ pháp nâng cao chí mạng và phòng ngự."),
        ("9004", "Thiên Hổ Xuất Thủ (Vật Lý)", "천호출수(물장)", "5", "", "Nhất kích kỹ", "0",
         "Trận pháp từ sự cuồng nộ của thiên hổ, gây sát thương và trầm mặc."),
        ("9006", "Thiên Hổ Xuất Thủ (Khí Công)", "천호출수(기장)", "8", "", "Hoá khí công", "0",
         "Khí công thiên hổ tấn công từ xa, gây sát thương và xuất huyết."),
    ]
    added = 0
    for sid, vn, ko, stype, br, func, req, desc in additions:
        if sid in seen:
            continue
        row = [sid, vn, ko, stype, br, func, req] + [""] * 11 + [desc]
        assert len(row) == 19
        out.append("\t".join(row))
        added += 1
    print(f"common_skills.tsv: updated 9002/9009, +{added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_runtime_v2(txt: str) -> str:
    data = json.loads(txt)
    skills = data["skills"]
    # Exact distinct, full-rig (54-bone F / 58-bone M) animations + VFX + sounds for all 9 special skills
    special_specs = {
        9000: {
            "Male":   {"main": [{"clip": "me_c_x_jidun_e", "hasClip": True, "motion": 1702, "snd": ["1;Me_c_x_jidun_e.wav"], "vfx": ["0;3050"], "atk": [], "epos": ""}], "stateVfx": [223]},
            "Female": {"main": [{"clip": "we_c_x_jidun_e", "hasClip": True, "motion": 1693, "snd": ["1;Me_c_x_jidun_e.wav"], "vfx": ["0;3050"], "atk": [], "epos": ""}], "stateVfx": [223]},
        },
        9001: {
            "Male":   {"main": [{"clip": "Mf_b_c_hyulpungbc_a", "hasClip": True, "motion": 1703, "snd": ["1;Mf_b_c_hyulpungbc_a.wav"], "vfx": ["0;3057"], "atk": [40], "epos": ""}]},
            "Female": {"main": [{"clip": "Wf_b_c_hyulpungbc_a", "hasClip": True, "motion": 1694, "snd": ["1;Mf_b_c_hyulpungbc_a.wav"], "vfx": ["0;3057"], "atk": [40], "epos": ""}]},
        },
        9002: {
            "vn": "Hấp Thiên Huyết",
            "Male":   {"main": [{"clip": "mf_c_x_hkmashin_a", "hasClip": True, "motion": 1704, "snd": ["1;MA_6100_01.WAV"], "vfx": ["0;3056"], "atk": [], "epos": ""}]},
            "Female": {"main": [{"clip": "wf_c_x_hkmashin_a", "hasClip": True, "motion": 1695, "snd": ["1;MA_6100_01.WAV"], "vfx": ["0;3056"], "atk": [], "epos": ""}]},
        },
        9003: {
            "Male":   {"main": [{"clip": "mf_c_x_hulindb_a", "hasClip": True, "motion": 1708, "snd": ["1;MA_6117_01.WAV"], "vfx": ["0;18027"], "atk": [], "epos": ""}], "stateVfx": [223]},
            "Female": {"main": [{"clip": "wf_c_x_hulindb_a", "hasClip": True, "motion": 1699, "snd": ["1;MA_6117_01.WAV"], "vfx": ["0;18027"], "atk": [], "epos": ""}], "stateVfx": [223]},
        },
        9004: {
            "Male":   {"main": [{"clip": "Mf_b_c_mujmdjun3_a", "hasClip": True, "motion": 1709, "snd": ["1;Mf_b_c_mujmdjun3_a.wav"], "vfx": ["0;18101"], "atk": [22], "epos": ""}], "fx44": 6532},
            "Female": {"main": [{"clip": "Wf_b_c_mujmdjun3_a", "hasClip": True, "motion": 1700, "snd": ["1;Mf_b_c_mujmdjun3_a.wav"], "vfx": ["0;18101"], "atk": [22], "epos": ""}], "fx44": 6532},
        },
        9005: {
            "Male": {"main": [
                {"clip": "Mf_c_x_muyoung_d", "hasClip": True, "motion": 1705, "snd": ["1;ma_jangpung_01.wav"], "vfx": [], "atk": [], "epos": ""},
                {"clip": "Mf_c_x_muyoung_a", "hasClip": True, "motion": 1705, "snd": ["1;ma_jangpung_02.wav"], "vfx": ["1;18104"], "atk": [], "epos": ""},
                {"clip": "Mf_c_x_muyoung_e", "hasClip": True, "motion": 1705, "snd": ["1;ma_jangpung_03.wav"], "vfx": ["1;18105"], "atk": [7], "epos": ""},
            ]},
            "Female": {"main": [
                {"clip": "Wf_c_x_muyoung_d", "hasClip": True, "motion": 1696, "snd": ["1;ma_jangpung_01.wav"], "vfx": [], "atk": [], "epos": ""},
                {"clip": "Wf_c_x_muyoung_a", "hasClip": True, "motion": 1696, "snd": ["1;ma_jangpung_02.wav"], "vfx": ["1;18104"], "atk": [], "epos": ""},
                {"clip": "Wf_c_x_muyoung_e", "hasClip": True, "motion": 1696, "snd": ["1;ma_jangpung_03.wav"], "vfx": ["1;18105"], "atk": [7], "epos": ""},
            ]},
        },
        9006: {
            "Male": {"main": [
                {"clip": "Mf_c_x_heukma_d", "hasClip": True, "motion": 1710, "snd": ["1;Mf_c_x_heukma_d.wav"], "vfx": ["1;18093"], "atk": [], "epos": ""},
                {"clip": "Mf_c_x_heukma_a", "hasClip": True, "motion": 1710, "snd": ["1;Mf_c_x_heukma_a.wav"], "vfx": ["1;18094"], "atk": [], "epos": ""},
                {"clip": "Mf_c_x_heukma_e", "hasClip": True, "motion": 1710, "snd": ["1;Mf_c_x_heukma_e.wav"], "vfx": ["1;18095"], "atk": [3], "epos": ""},
            ]},
            "Female": {"main": [
                {"clip": "Wf_c_x_heukma_d", "hasClip": True, "motion": 1701, "snd": ["1;Mf_c_x_heukma_d.wav"], "vfx": ["1;18093"], "atk": [], "epos": ""},
                {"clip": "Wf_c_x_heukma_a", "hasClip": True, "motion": 1701, "snd": ["1;Mf_c_x_heukma_a.wav"], "vfx": ["1;18094"], "atk": [], "epos": ""},
                {"clip": "Wf_c_x_heukma_e", "hasClip": True, "motion": 1701, "snd": ["1;Mf_c_x_heukma_e.wav"], "vfx": ["1;18095"], "atk": [3], "epos": ""},
            ]},
        },
        9009: {
            "vn": "Độc Huyết Phiên Thiên Vũ",
            "Male":   {"main": [{"clip": "Mf_a_x_hyulkyunh_a", "hasClip": True, "motion": 1706, "snd": ["1;Mf_a_x_hyulkyunh_a.wav"], "vfx": ["0;47530", "45;47532"], "atk": [45], "epos": ""}], "fx44": 47531},
            "Female": {"main": [{"clip": "Wf_a_x_hyulkyunh_a", "hasClip": True, "motion": 1697, "snd": ["1;Mf_a_x_hyulkyunh_a.wav"], "vfx": ["0;47530", "45;47532"], "atk": [45], "epos": ""}], "fx44": 47531},
        },
        9011: {
            "Male":   {"main": [{"clip": "mf_b_c_chohoncham_a", "hasClip": True, "motion": 1707, "snd": ["1;Mf_b_c_chohoncham_a.wav"], "vfx": ["0;3121"], "atk": [18], "epos": ""}]},
            "Female": {"main": [{"clip": "wf_b_c_chohoncham_a", "hasClip": True, "motion": 1698, "snd": ["1;Mf_b_c_chohoncham_a.wav"], "vfx": ["0;3121"], "atk": [18], "epos": ""}]},
        },
    }

    existing = set()
    updated = 0
    for sk in skills:
        existing.add(sk.get("key"))
        sid = sk.get("skillId")
        g = sk.get("gender")
        spec = special_specs.get(sid)
        if spec and g in spec:
            if "vn" in spec:
                sk["vn"] = spec["vn"]
            sk["main"] = spec[g]["main"]
            if "fx44" in spec[g]:
                sk["fx44"] = spec[g]["fx44"]
            if "stateVfx" in spec[g]:
                sk["stateVfx"] = spec[g]["stateVfx"]
            updated += 1

    zeros12 = [0] * 12
    mp100 = [100] * 12
    new_entries = [
        {
            "key": "Male_9003", "gender": "Male", "skillId": 9003,
            "vn": "Hắc Vũ Thượng Phi", "ko": "흑무신법",
            "stypeId": 11, "stypeVn": "", "usageId": 8, "usageVn": "Nhất khí công",
            "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
            "distance": 0.0, "radius": 0.0, "fx44": 0, "stateVfx": [223],
            "lvDmgMin": zeros12, "lvDmgMax": zeros12, "lvMp": mp100,
            "lvCastMs": zeros12, "lvDelayMs": zeros12, "lvCooldownMs": S9003_CD_MS,
            "lvEffTimeS": S9003_DUR, "lvAtkRating": zeros12,
            "main": special_specs[9003]["Male"]["main"],
            "variant1": [], "variant2": [], "stance": [],
        },
        {
            "key": "Female_9003", "gender": "Female", "skillId": 9003,
            "vn": "Hắc Vũ Thượng Phi", "ko": "흑무신법",
            "stypeId": 11, "stypeVn": "", "usageId": 8, "usageVn": "Nhất khí công",
            "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
            "distance": 0.0, "radius": 0.0, "fx44": 0, "stateVfx": [223],
            "lvDmgMin": zeros12, "lvDmgMax": zeros12, "lvMp": mp100,
            "lvCastMs": zeros12, "lvDelayMs": zeros12, "lvCooldownMs": S9003_CD_MS,
            "lvEffTimeS": S9003_DUR, "lvAtkRating": zeros12,
            "main": special_specs[9003]["Female"]["main"],
            "variant1": [], "variant2": [], "stance": [],
        },
        {
            "key": "Male_9004", "gender": "Male", "skillId": 9004,
            "vn": "Thiên Hổ Xuất Thủ (Vật Lý)", "ko": "천호출수(물장)",
            "stypeId": 5, "stypeVn": "", "usageId": 10, "usageVn": "Nhất kích kỹ",
            "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
            "distance": 14.0, "radius": 0.0, "fx44": 6532, "stateVfx": [],
            "lvDmgMin": S9004_DMIN, "lvDmgMax": S9004_DMAX, "lvMp": mp100,
            "lvCastMs": zeros12, "lvDelayMs": zeros12, "lvCooldownMs": [50000] * 12,
            "lvEffTimeS": zeros12, "lvAtkRating": zeros12,
            "main": special_specs[9004]["Male"]["main"],
            "variant1": [], "variant2": [], "stance": [],
        },
        {
            "key": "Female_9004", "gender": "Female", "skillId": 9004,
            "vn": "Thiên Hổ Xuất Thủ (Vật Lý)", "ko": "천호출수(물장)",
            "stypeId": 5, "stypeVn": "", "usageId": 10, "usageVn": "Nhất kích kỹ",
            "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
            "distance": 14.0, "radius": 0.0, "fx44": 6532, "stateVfx": [],
            "lvDmgMin": S9004_DMIN, "lvDmgMax": S9004_DMAX, "lvMp": mp100,
            "lvCastMs": zeros12, "lvDelayMs": zeros12, "lvCooldownMs": [50000] * 12,
            "lvEffTimeS": zeros12, "lvAtkRating": zeros12,
            "main": special_specs[9004]["Female"]["main"],
            "variant1": [], "variant2": [], "stance": [],
        },
        {
            "key": "Male_9006", "gender": "Male", "skillId": 9006,
            "vn": "Thiên Hổ Xuất Thủ (Khí Công)", "ko": "천호출수(기장)",
            "stypeId": 8, "stypeVn": "", "usageId": 5, "usageVn": "Hoá khí công",
            "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
            "distance": 20.0, "radius": 0.0, "fx44": 0, "stateVfx": [],
            "lvDmgMin": S9006_DMIN, "lvDmgMax": S9006_DMAX, "lvMp": mp100,
            "lvCastMs": [500] * 12, "lvDelayMs": zeros12, "lvCooldownMs": [30000] * 12,
            "lvEffTimeS": zeros12, "lvAtkRating": zeros12,
            "main": special_specs[9006]["Male"]["main"],
            "variant1": [], "variant2": [], "stance": [],
        },
        {
            "key": "Female_9006", "gender": "Female", "skillId": 9006,
            "vn": "Thiên Hổ Xuất Thủ (Khí Công)", "ko": "천호출수(기장)",
            "stypeId": 8, "stypeVn": "", "usageId": 5, "usageVn": "Hoá khí công",
            "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
            "distance": 20.0, "radius": 0.0, "fx44": 0, "stateVfx": [],
            "lvDmgMin": S9006_DMIN, "lvDmgMax": S9006_DMAX, "lvMp": mp100,
            "lvCastMs": [500] * 12, "lvDelayMs": zeros12, "lvCooldownMs": [30000] * 12,
            "lvEffTimeS": zeros12, "lvAtkRating": zeros12,
            "main": special_specs[9006]["Female"]["main"],
            "variant1": [], "variant2": [], "stance": [],
        },
    ]
    added = 0
    for ent in new_entries:
        if ent["key"] not in existing:
            skills.append(ent)
            existing.add(ent["key"])
            added += 1
    print(f"skill_runtime_v2: updated {updated} special entries, +{added} entries (total {len(skills)})")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


def patch_skill_data(txt: str) -> str:
    lines = txt.splitlines()
    out = []
    seen = set()
    for ln in lines:
        p = ln.split("\t")
        if p and p[0] == "9002" and len(p) >= 28:
            p[2] = "Hấp Thiên Huyết"
            out.append("\t".join(p))
            seen.add((p[0], p[14]))
        elif p and p[0] == "9009" and len(p) >= 28:
            p[2] = "Độc Huyết Phiên Thiên Vũ"
            out.append("\t".join(p))
            seen.add((p[0], p[14]))
        else:
            if len(p) > 14:
                seen.add((p[0], p[14]))
            out.append(ln)

    added = 0
    for lv in range(12):
        if ("9003", str(lv)) not in seen:
            row = [
                "9003", "흑무신법", "Hắc Vũ Thượng Phi", "đặc biệt/sự kiện",
                "0", "0", "1", "0", "0.0", "1", "11", "88", "12",
                "eff_time|eff_value_1|eff_value_2",
                str(lv), "0", "0", "100", "0", "0", "0", "0",
                str(S9003_DUR[lv]), str(S9003_CRIT[lv]), "", str(S9003_BLOCK[lv]), "", ""
            ]
            assert len(row) == 28
            out.append("\t".join(row))
            added += 1
        if ("9004", str(lv)) not in seen:
            row = [
                "9004", "천호출수(물장)", "Thiên Hổ Xuất Thủ (Vật Lý)", "đặc biệt/sự kiện",
                "1", "0", "0", "0", "14.0", "2", "5", "76", "12",
                "min_attack_damage|max_attack_damage|add_count_1",
                str(lv), str(S9004_DMIN[lv]), str(S9004_DMAX[lv]), "100", "0", "0", "0", "0",
                "0", "", "", "", "", ""
            ]
            assert len(row) == 28
            out.append("\t".join(row))
            added += 1
        if ("9006", str(lv)) not in seen:
            row = [
                "9006", "천호출수(기장)", "Thiên Hổ Xuất Thủ (Khí Công)", "đặc biệt/sự kiện",
                "1", "0", "0", "0", "20.0", "2", "8", "76", "12",
                "min_attack_damage|max_attack_damage|add_count_1",
                str(lv), str(S9006_DMIN[lv]), str(S9006_DMAX[lv]), "100", "0", "0", "0", "0",
                "0", "", "", "", "", ""
            ]
            assert len(row) == 28
            out.append("\t".join(row))
            added += 1
    print(f"skill_data.tsv: updated 9002/9009, +{added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_tip(txt: str) -> str:
    lines = txt.splitlines()
    out = []
    seen = set()
    for ln in lines:
        p = ln.split("\t")
        if p and p[0] == "9002":
            while len(p) < 21:
                p.append("")
            p[1] = "Hấp Thiên Huyết"
            p[2] = "Hấp thu sinh lực và gia tăng sức tấn công vũ khí."
            out.append("\t".join(p[:21]))
            seen.add("9002")
        elif p and p[0] == "9009":
            while len(p) < 21:
                p.append("")
            p[1] = "Độc Huyết Phiên Thiên Vũ"
            p[2] = "Gây sát thương diện rộng, bất tỉnh và xuất huyết cho kẻ địch xung quanh."
            out.append("\t".join(p[:21]))
            seen.add("9009")
        else:
            if p and p[0]:
                seen.add(p[0])
            out.append(ln)

    rows = [
        ("9003", "Hắc Vũ Thượng Phi", "Sử dụng hắc ám bộ pháp nâng cao chí mạng và phòng ngự.",
         "8", "Chung", "Nhất khí công", "Tất cả vũ khí", "Tất cả vũ khí", "  (Võ)",
         "", "", "Cần tu luyện.(Nơi luyện khí công)", "853",
         "Yêu cầu Vô đạt 0 thành", "Yêu cầu tổng cộng 0", "Mức đóng góp 0", "", "", "", "", ""),
        ("9004", "Thiên Hổ Xuất Thủ (Vật Lý)", "Trận pháp từ sự cuồng nộ của thiên hổ, gây sát thương và trầm mặc.",
         "10", "Chung", "Nhất kích kỹ", "Tất cả vũ khí", "Tất cả vũ khí", "  (Võ)",
         "", "", "", "",
         "Yêu cầu Vô đạt 0 thành", "Yêu cầu tổng cộng 0", "Mức đóng góp 0", "", "", "", "", ""),
        ("9006", "Thiên Hổ Xuất Thủ (Khí Công)", "Khí công thiên hổ tấn công từ xa, gây sát thương và xuất huyết.",
         "5", "Chung", "Hoá khí công", "Tất cả vũ khí", "Tất cả vũ khí", "  (Võ)",
         "", "", "Cần tu luyện.(Nơi luyện khí công)", "853",
         "Yêu cầu Vô đạt 0 thành", "Yêu cầu tổng cộng 0", "Mức đóng góp 0", "", "", "", "", ""),
    ]
    added = 0
    for r in rows:
        if r[0] not in seen:
            assert len(r) == 21
            out.append("\t".join(r))
            added += 1
    print(f"skill_tip.tsv: updated 9002/9009, +{added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_tip_steps(txt: str) -> str:
    lines = txt.splitlines()
    out = list(lines)
    seen = set()
    for ln in lines:
        p = ln.split("\t")
        if len(p) >= 2:
            seen.add((p[0], p[1]))
    added = 0
    for lv in range(12):
        if ("9003", str(lv)) not in seen:
            cd_txt = "Có thể thi triển lại sau 5 phút" if lv < 7 else "Có thể thi triển lại sau 7 phút"
            desc = f"Tăng cơ hội ra đòn chí mạng {S9003_CRIT[lv]}/10000 trong {S9003_DUR[lv]} giây và {S9003_BLOCK[lv]} Hình thế - Ngự."
            out.append(f"9003\t{lv}\tNội công 100\tThi triển ngay\t{cd_txt}\t{cd_txt}\t\t\t{desc}")
            added += 1
        if ("9004", str(lv)) not in seen:
            cd_txt = "Thi triển lại sau 50.0 giây"
            desc = f"Gây {S9004_DMIN[lv]}~{S9004_DMAX[lv]} sát thương lên mục tiêu, và gây trạng thái trầm mặc trong {S9004_DUR[lv]} giây."
            out.append(f"9004\t{lv}\tNội công 100\tThi triển ngay\t{cd_txt}\t{cd_txt}\tCự ly hiệu quả 14.0\t\t{desc}")
            added += 1
        if ("9006", str(lv)) not in seen:
            cd_txt = "Thi triển lại sau 30.0 giây"
            desc = f"Gây {S9006_DMIN[lv]}~{S9006_DMAX[lv]} sát thương lên mục tiêu, và xuất huyết trong {S9006_DUR[lv]} giây."
            out.append(f"9006\t{lv}\tNội công 100\tThời gian thi triển 0.5 giây\t{cd_txt}\t{cd_txt}\tCự ly hiệu quả 20.0\t\t{desc}")
            added += 1
    print(f"skill_tip_steps.tsv: +{added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_target(txt: str) -> str:
    lines = txt.splitlines()
    seen = {ln.split("\t")[0] for ln in lines if ln and not ln.startswith("#")}
    out = list(lines)
    added = 0
    for sid, val in [("9003", "1"), ("9004", "2"), ("9006", "2")]:
        if sid not in seen:
            out.append(f"{sid}\t{val}")
            added += 1
    print(f"skill_target.tsv: +{added} rows")
    return "\n".join(out) + "\n"


def patch_skill_aoe(txt: str) -> str:
    lines = txt.splitlines()
    seen = {ln.split("\t")[0] for ln in lines if ln and not ln.startswith("#")}
    out = list(lines)
    added = 0
    for sid, row in [
        ("9003", "9003\t0\t1\t3\t0.00\t"),
        ("9004", "9004\t0\t2\t2\t0.00\t"),
        ("9006", "9006\t0\t2\t2\t0.00\t"),
    ]:
        if sid not in seen:
            out.append(row)
            added += 1
    print(f"skill_aoe_rt.tsv: +{added} rows")
    return "\n".join(out) + "\n"


def patch_skill_weapon(txt: str) -> str:
    data = json.loads(txt)
    existing = {s.get("id") for s in data["skills"]}
    added = 0
    for sid in (9003, 9004, 9006):
        if sid not in existing:
            data["skills"].append({"id": sid, "g": -1, "t": 0, "n": "Tất cả vũ khí"})
            added += 1
    print(f"skill_weapon: +{added} entries")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


def patch_states_all(txt: str) -> str:
    data = json.loads(txt)
    skills = data["skills"]
    stypes = data["skillTypes"]
    seen_sk = set()
    for sk in skills:
        sid = sk.get("id")
        seen_sk.add(sid)
        if sid == 9002:
            sk["vn"] = "Hấp Thiên Huyết"
        elif sid == 9009:
            sk["vn"] = "Độc Huyết Phiên Thiên Vũ"
    seen_st = set()
    for st in stypes:
        sid = st.get("id")
        seen_st.add(sid)
        if sid == 9002:
            st["vn"] = "Hấp Thiên Huyết"
        elif sid == 9009:
            st["vn"] = "Độc Huyết Phiên Thiên Vũ"

    sk_added = 0
    if 9003 not in seen_sk:
        skills.append({
            "id": 9003, "sect": "langnhan", "vn": "Hắc Vũ Thượng Phi",
            "usage": 8, "target": 1, "kind07": 3, "reqCond": 0,
            "levels": [
                {"lv": lv, "eff": S9003_DUR[lv],
                 "a": [{"s": 23, "p": 100, "v": S9003_CRIT[lv]},
                       {"s": 21, "p": 100, "v": S9003_BLOCK[lv]}],
                 "b": []}
                for lv in range(12)
            ],
        })
        sk_added += 1
    if 9004 not in seen_sk:
        skills.append({
            "id": 9004, "sect": "langnhan", "vn": "Thiên Hổ Xuất Thủ (Vật Lý)",
            "usage": 10, "target": 2, "kind07": 2, "reqCond": 0,
            "levels": [
                {"lv": lv, "eff": 0, "a": [],
                 "b": [{"s": 1502, "p": 100, "v": 0, "t": S9004_DUR[lv]}]}
                for lv in range(12)
            ],
        })
        sk_added += 1
    if 9006 not in seen_sk:
        skills.append({
            "id": 9006, "sect": "langnhan", "vn": "Thiên Hổ Xuất Thủ (Khí Công)",
            "usage": 5, "target": 2, "kind07": 2, "reqCond": 0,
            "levels": [
                {"lv": lv, "eff": 0, "a": [],
                 "b": [{"s": 1517, "p": 100, "v": S9006_BLEED[lv], "t": S9006_DUR[lv]}]}
                for lv in range(12)
            ],
        })
        sk_added += 1

    st_added = 0
    for sid, usage, stype, vn in [
        (9003, 8, 11, "Hắc Vũ Thượng Phi"),
        (9004, 10, 5, "Thiên Hổ Xuất Thủ (Vật Lý)"),
        (9006, 5, 8, "Thiên Hổ Xuất Thủ (Khí Công)"),
    ]:
        if sid not in seen_st:
            stypes.append({"id": sid, "usage": usage, "stype": stype, "vn": vn, "stypeVn": ""})
            st_added += 1

    print(f"states_all: updated 9002/9009, +{sk_added} skills, +{st_added} skillTypes")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


PATCHERS = {
    "weapon_skill":      patch_weapon_skill,
    "common_skills.tsv": patch_common_skills,
    "skill_runtime_v2":  patch_skill_runtime_v2,
    "skill_data.tsv":    patch_skill_data,
    "skill_tip.tsv":     patch_skill_tip,
    "skill_tip_steps":   patch_skill_tip_steps,
    "skill_target.tsv":  patch_skill_target,
    "skill_aoe_rt.tsv":  patch_skill_aoe,
    "skill_weapon":      patch_skill_weapon,
    "states_all":        patch_states_all,
}


def main():
    targets = {f"bin/Data/{g}" for g in GUIDS.values()}
    raw_map = read_dpk_entries(DPK_PATH, targets)
    for name, guid in GUIDS.items():
        rel = f"bin/Data/{guid}"
        env, d, txt = load_text_asset(raw_map[rel])
        new_txt = PATCHERS[name](txt)
        out_path = os.path.join(OUT_DIR, guid)
        save_text_asset(env, d, new_txt, out_path)
        # Round-trip verify
        with open(out_path, "rb") as f:
            raw_rt = f.read()
        _, _, rt_txt = load_text_asset(raw_rt)
        assert rt_txt == new_txt, f"Round-trip mismatch for {name} ({guid})"
        if name in ("skill_runtime_v2", "skill_weapon", "states_all"):
            json.loads(rt_txt)
        print(f"  OK {name:18s} -> {out_path} ({len(raw_rt):,} B)")
    print("ALL 10 ASSETS PATCHED & VERIFIED")


if __name__ == "__main__":
    main()
