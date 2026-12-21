#!/usr/bin/env python3
"""
Phase 2: Integrate 9 new 9D Awaken PC skills into our existing loose TextAsset
overrides in output/9dragons_nx/assets/bin/Data/<guid> (idempotent, reads from
override dir first so prior patch_weapon_skills / patch_ph_skills work is kept):
  - 9020: Vô Ảnh Hưởng Tiễn (Shadowless Rattling Arrow — Lightfoot Khinh Công)
  - 9014: Nhất Đại Tông Sư              (WeaponSkill Rank 15)
  - 9015: Bạch Long Khí                 (WeaponSkill Rank 16)
  - 9016: Vạn Tượng Minh Hồn            (WeaponSkill Rank 17)
  - 9017: Vạn Tượng Tỳ Sa Môn Thiên     (WeaponSkill Rank 18, Buff)
  - 9018: Vạn Tượng Chi Vương           (WeaponSkill Rank 19)
  - 8390: Lôi Thần Cương Khí            (WeaponSkill Rank 26)
  - 8391: Hắc Huyết Nghịch Lưu Cương Khí (WeaponSkill Rank 27)
  - 8395: Hắc Khí Hộ Thân               (WeaponSkill Rank 31, Buff)

Also appends 9 learnable Skill Books (Book:501..509 — Book 1..500 are untouched!)
to output/9dragons_nx/assets/bin/Data/item_db_unity.tsv.
"""
import io
import json
import os
import struct
import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
OUT_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
ITEM_DB_TSV = os.path.join(OUT_DIR, "item_db_unity.tsv")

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
    "khinh_speed":       "da2611121b7eccc4b90df574510a47bb",
}

# Verified unique full-rig M/F clip pairs & VFX from skill_runtime_v2 (zero reuse with 9000..9011)
DMG_HI_MIN = [1800, 2250, 2750, 3300, 3900, 4550, 5250, 6200, 7400, 8800, 10400, 12200]
DMG_HI_MAX = [2200, 2700, 3250, 3850, 4500, 5200, 6100, 7250, 8600, 10200, 12000, 14100]
DMG_MD_MIN = [1500, 1850, 2250, 2700, 3200, 3750, 4350, 5200, 6200, 7400, 8800, 10400]
DMG_MD_MAX = [1820, 2220, 2680, 3190, 3750, 4380, 5120, 6100, 7250, 8600, 10200, 12000]
BLEED_VAL  = [1600, 1900, 2200, 2600, 3000, 3400, 3900, 4400, 5000, 5600, 6300, 7200]
BUFF_DUR   = [300, 360, 420, 480, 540, 600, 660, 720, 780, 840, 900, 1200]
BUFF_CRIT  = [600, 750, 900, 1100, 1300, 1500, 1800, 2100, 2500, 3000, 3600, 4200]
BUFF_DEF   = [120, 160, 210, 270, 340, 420, 520, 640, 780, 950, 1150, 1400]
LF_SPEED   = [55, 60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110]  # % bonus speed in engine hook
LF_DUR     = [600, 660, 720, 780, 840, 900, 960, 1020, 1080, 1140, 1200, 1500]

LF_MS = [0.0155, 0.0165, 0.0175, 0.0185, 0.0195, 0.0205, 0.0215, 0.0225, 0.0235, 0.0245, 0.0255, 0.0265]
LF_CDS = [2000, 2000, 2500, 2500, 3000, 3000, 3500, 3500, 4000, 4000, 4500, 5000]
LF_MPS = [2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4]

# 6 Official PC Guardian (Pet) Buffs — displayed natively in HudBuffBar using state 18 (handler=none)
# so stats/rates are applied cleanly ONCE by nd_pet.c hooks with zero double-counting!
GUARDIAN_BUFFS = [
    {
        "id": 8273, "state_id": 18, "vn": "Hộ Vệ: Thuộc Tính", "ko": "수호령 속성",
        "desc": "Sinh lực tối đa +3000, Công vật lý/khí công +250, Phòng thủ +300 trong 30 phút.",
        "step": "Sinh lực +3000, Công +250, Phòng thủ +300 trong 1800 giây.",
    },
    {
        "id": 8271, "state_id": 22, "vn": "Hộ Vệ: Tỷ Thí", "ko": "수호령 비무",
        "desc": "Công vật lý/khí công +350, Chính xác +150, Chí mạng +10% trong 30 phút.",
        "step": "Công +350, Chính xác +150, Chí mạng +10% trong 1800 giây.",
    },
    {
        "id": 8272, "state_id": 45, "vn": "Hộ Vệ: Phòng Ngự", "ko": "수호령 방어",
        "desc": "Giảm 14% sát thương nhận vào, Phòng thủ +2000, Sinh lực tối đa +4000 trong 30 phút.",
        "step": "Giảm 14% sát thương, Thủ +2000, Sinh lực +4000 trong 1800 giây.",
    },
    {
        "id": 8275, "state_id": 70, "vn": "Hộ Vệ: Trưởng Thành", "ko": "수호령 성장",
        "desc": "x2 Kinh nghiệm nhân vật và x2 Kinh nghiệm võ công trong 30 phút.",
        "step": "x2 Kinh nghiệm nhân vật & x2 Võ công trong 1800 giây.",
    },
    {
        "id": 8274, "state_id": 71, "vn": "Hộ Vệ: Tốc Chiến", "ko": "수호령 속전",
        "desc": "Chí mạng +15%, Công +200, Tốc độ di chuyển +10% trong 30 phút.",
        "step": "Chí mạng +15%, Công +200, Tốc chạy +10% trong 1800 giây.",
    },
    {
        "id": 8276, "state_id": 78, "vn": "Hộ Vệ: Tài Lộc", "ko": "수호령 재복",
        "desc": "x2 Tỉ lệ rơi vật phẩm và Tốc độ di chuyển +15% trong 30 phút.",
        "step": "x2 Tỉ lệ rơi đồ & Tốc chạy +15% trong 1800 giây.",
    },
]

# Verified ZERO-calligraphy full-rig M/F clip pairs & pure weapon/energy VFX
# (reusing verified motion/VFX from 24, 9000..9011 with NO clan skill name billboards!)
NEW_SKILLS = [
    {
        "id": 9014, "rank": 15, "book_id": 501,
        "vn": "Nhất Đại Tông Sư", "ko": "일대종사",
        "kind": "aoe", "stype": 5, "usage": 10, "usage_vn": "Nhất kích kỹ",
        "target": 2, "dist": 16.0, "radius": 5.0, "cd_ms": 35000, "cast_ms": 0,
        "mp": 140, "dmin": DMG_HI_MIN, "dmax": DMG_HI_MAX,
        "desc": "Tuyệt kỹ Nhất Đại Tông Sư càn quét kẻ địch diện rộng, kèm choáng nhẹ.",
        "m_main": [{"clip": "mf_b_c_hyulpungbc_a", "hasClip": True, "motion": 1706, "snd": ["1;Mf_b_c_hyulpungbc_a.wav"], "vfx": ["0;15006", "21;47532"], "atk": [21], "epos": ""}],
        "f_main": [{"clip": "wf_b_c_hyulpungbc_a", "hasClip": True, "motion": 1697, "snd": ["1;Mf_b_c_hyulpungbc_a.wav"], "vfx": ["0;15006", "21;47532"], "atk": [21], "epos": ""}],
        "fx44": 0, "state_vfx": [],
        "bleed": False, "stun_s": 2, "icon": 330,
    },
    {
        "id": 9015, "rank": 16, "book_id": 502,
        "vn": "Bạch Long Khí", "ko": "백룡기",
        "kind": "dmg", "stype": 5, "usage": 10, "usage_vn": "Nhất kích kỹ",
        "target": 2, "dist": 14.0, "radius": 0.0, "cd_ms": 28000, "cast_ms": 0,
        "mp": 120, "dmin": DMG_HI_MIN, "dmax": DMG_HI_MAX,
        "desc": "Bạch Long Khí phá giáp mục tiêu, sát thương vật lý cực mạnh.",
        "m_main": [{"clip": "mf_b_c_julmyungma_c", "hasClip": True, "motion": 1703, "snd": ["1;MA_6035_03.WAV"], "vfx": ["0;15008"], "atk": [13], "epos": ""}],
        "f_main": [{"clip": "wf_b_c_julmyungma_c", "hasClip": True, "motion": 1694, "snd": ["1;MA_6035_03.WAV"], "vfx": ["0;15008"], "atk": [13], "epos": ""}],
        "fx44": 0, "state_vfx": [],
        "bleed": False, "stun_s": 0, "icon": 331,
    },
    {
        "id": 9016, "rank": 17, "book_id": 503,
        "vn": "Vạn Tượng Minh Hồn", "ko": "만상명혼",
        "kind": "chi", "stype": 8, "usage": 5, "usage_vn": "Hoá khí công",
        "target": 2, "dist": 22.0, "radius": 4.0, "cd_ms": 30000, "cast_ms": 400,
        "mp": 150, "dmin": DMG_HI_MIN, "dmax": DMG_HI_MAX,
        "desc": "Chiêu thức Vạn Tượng Minh Hồn tầm xa, gây sát thương khí công và xuất huyết nặng.",
        "m_main": [{"clip": "mf_c_x_suramyuljul_a", "hasClip": True, "motion": 1710, "snd": ["1;ma_j_jangpung_01.wav"], "vfx": ["0;18093", "12;18094"], "atk": [22], "epos": ""}],
        "f_main": [{"clip": "wf_c_x_suramyuljul_a", "hasClip": True, "motion": 1701, "snd": ["1;ma_j_jangpung_01.wav"], "vfx": ["0;18093", "12;18094"], "atk": [22], "epos": ""}],
        "fx44": 0, "state_vfx": [],
        "bleed": True, "stun_s": 0, "icon": 332,
    },
    {
        "id": 9017, "rank": 18, "book_id": 504,
        "vn": "Vạn Tượng Tỳ Sa Môn Thiên", "ko": "만상비사문천",
        "kind": "buff_atk", "stype": 11, "usage": 8, "usage_vn": "Nhất khí công",
        "target": 1, "dist": 0.0, "radius": 0.0, "cd_ms": 180000, "cast_ms": 0,
        "mp": 180, "dmin": [0]*12, "dmax": [0]*12,
        "desc": "Ấn ký Vạn Tượng Tỳ Sa Môn Thiên tăng mạnh tỷ lệ chí mạng và uy lực đòn đánh.",
        "m_main": [{"clip": "mf_c_x_hulindb_a", "hasClip": True, "motion": 1708, "snd": ["1;MA_6117_01.WAV"], "vfx": ["0;18000"], "atk": [], "epos": ""}],
        "f_main": [{"clip": "wf_c_x_hulindb_a", "hasClip": True, "motion": 1699, "snd": ["1;MA_6117_01.WAV"], "vfx": ["0;18000"], "atk": [], "epos": ""}],
        "fx44": 0, "state_vfx": [223],
        "bleed": False, "stun_s": 0, "icon": 330,
    },
    {
        "id": 9018, "rank": 19, "book_id": 505,
        "vn": "Vạn Tượng Chi Vương", "ko": "만상지왕",
        "kind": "chi", "stype": 8, "usage": 5, "usage_vn": "Hoá khí công",
        "target": 2, "dist": 20.0, "radius": 3.5, "cd_ms": 26000, "cast_ms": 300,
        "mp": 135, "dmin": DMG_MD_MIN, "dmax": DMG_MD_MAX,
        "desc": "Vạn Tượng Chi Vương bộc phát sát thương khí công xuyên thấu.",
        "m_main": [{"clip": "mf_b_c_sooraguryu_b", "hasClip": True, "motion": 1705, "snd": ["1;MA_6044_02.WAV"], "vfx": ["0;18007"], "atk": [9, 17, 29], "epos": ""}],
        "f_main": [{"clip": "wf_b_c_sooraguryu_b", "hasClip": True, "motion": 1696, "snd": ["1;MA_6044_02.WAV"], "vfx": ["0;18007"], "atk": [9, 17, 29], "epos": ""}],
        "fx44": 0, "state_vfx": [],
        "bleed": False, "stun_s": 0, "icon": 331,
    },
    {
        "id": 8390, "rank": 26, "book_id": 506,
        "vn": "Lôi Thần Cương Khí", "ko": "뇌신강기",
        "kind": "dmg", "stype": 5, "usage": 10, "usage_vn": "Nhất kích kỹ",
        "target": 2, "dist": 14.0, "radius": 0.0, "cd_ms": 24000, "cast_ms": 0,
        "mp": 110, "dmin": DMG_MD_MIN, "dmax": DMG_MD_MAX,
        "desc": "Lôi Thần Cương Khí giáng đòn với tốc độ sấm sét, uy lực xé toạc phòng tuyến địch.",
        "m_main": [{"clip": "mf_b_c_chunmasam_a", "hasClip": True, "motion": 1709, "snd": ["1;MA_6004_01.WAV"], "vfx": ["0;47534"], "atk": [16, 29], "epos": ""}],
        "f_main": [{"clip": "wf_b_c_chunmasam_a", "hasClip": True, "motion": 1700, "snd": ["1;MA_6004_01.WAV"], "vfx": ["0;47534"], "atk": [16, 29], "epos": ""}],
        "fx44": 0, "state_vfx": [],
        "bleed": False, "stun_s": 0, "icon": 332,
    },
    {
        "id": 8391, "rank": 27, "book_id": 507,
        "vn": "Hắc Huyết Nghịch Lưu Cương Khí", "ko": "흑혈역류강기",
        "kind": "chi", "stype": 8, "usage": 5, "usage_vn": "Hoá khí công",
        "target": 2, "dist": 20.0, "radius": 0.0, "cd_ms": 28000, "cast_ms": 350,
        "mp": 130, "dmin": DMG_MD_MIN, "dmax": DMG_MD_MAX,
        "desc": "Hắc Huyết Nghịch Lưu Cương Khí thiêu đốt kinh mạch, gây sát thương khí công kèm xuất huyết.",
        "m_main": [{"clip": "mf_b_c_chohoncham_a", "hasClip": True, "motion": 1707, "snd": ["1;Mf_b_c_chohoncham_a.wav"], "vfx": ["0;18028"], "atk": [18], "epos": ""}],
        "f_main": [{"clip": "wf_b_c_chohoncham_a", "hasClip": True, "motion": 1698, "snd": ["1;Mf_b_c_chohoncham_a.wav"], "vfx": ["0;18028"], "atk": [18], "epos": ""}],
        "fx44": 0, "state_vfx": [],
        "bleed": True, "stun_s": 0, "icon": 330,
    },
    {
        "id": 8395, "rank": 31, "book_id": 508,
        "vn": "Hắc Khí Hộ Thân", "ko": "흑기호신",
        "kind": "buff_def", "stype": 11, "usage": 8, "usage_vn": "Nhất khí công",
        "target": 1, "dist": 0.0, "radius": 0.0, "cd_ms": 180000, "cast_ms": 0,
        "mp": 160, "dmin": [0]*12, "dmax": [0]*12,
        "desc": "Hắc Khí Hộ Thân bảo hộ bản thân, gia tăng mạnh phòng ngự vật lý và khí công.",
        "m_main": [{"clip": "mf_c_x_hkmashin_a", "hasClip": True, "motion": 1704, "snd": ["1;MA_6100_01.WAV"], "vfx": ["0;3056"], "atk": [], "epos": ""}],
        "f_main": [{"clip": "wf_c_x_hkmashin_a", "hasClip": True, "motion": 1695, "snd": ["1;MA_6100_01.WAV"], "vfx": ["0;3056"], "atk": [], "epos": ""}],
        "fx44": 0, "state_vfx": [223],
        "bleed": False, "stun_s": 0, "icon": 331,
    },
    {
        "id": 9020, "rank": None, "book_id": 509,
        "vn": "Vô Ảnh Hưởng Tiễn", "ko": "무영향전",
        "kind": "lightfoot", "stype": 3, "usage": 6, "usage_vn": "Vận khí công",
        "target": 1, "dist": 0.0, "radius": 0.0, "cd_ms": 2000, "cast_ms": 0,
        "mp": 2, "dmin": [0]*12, "dmax": [0]*12,
        "desc": "Tuyệt thế khinh công Awaken (Shadowless Rattling Arrow): lướt nhanh như tiễn bay (15.5~26.5 m/s theo thành).",
        "m_main": [
            {"clip": "Mf_a_x_mahwa_d", "hasClip": True, "motion": 1687, "snd": ["1;MA_6031_01.wav"], "vfx": [], "atk": [], "epos": ""},
            {"clip": "Mf_a_x_mahwa_a", "hasClip": True, "motion": 1688, "snd": ["1;MA_6031_02.wav"], "vfx": ["0;18053"], "atk": [], "epos": ""},
            {"clip": "Mf_a_x_mahwa_e", "hasClip": True, "motion": 1689, "snd": ["1;MA_6031_03.wav"], "vfx": [], "atk": [], "epos": ""},
        ],
        "f_main": [
            {"clip": "Wf_a_x_mahwa_d", "hasClip": True, "motion": 1678, "snd": ["1;MA_6031_01.wav"], "vfx": [], "atk": [], "epos": ""},
            {"clip": "Wf_a_x_mahwa_a", "hasClip": True, "motion": 1679, "snd": ["1;MA_6031_02.wav"], "vfx": ["0;18053"], "atk": [], "epos": ""},
            {"clip": "Wf_a_x_mahwa_e", "hasClip": True, "motion": 1680, "snd": ["1;MA_6031_03.wav"], "vfx": [], "atk": [], "epos": ""},
        ],
        "fx44": 0, "state_vfx": [],
        "bleed": False, "stun_s": 0, "icon": 332,
    },
]

# Weapon bindings for the 20 new Awaken weapons (Weapon:6101..6120 created in Phase 3)
# 6101..6110 -> Ranks 15..19 (2 weapons each), 6111..6120 -> Ranks 26, 27, 31
WEAPON_RANK_BINDINGS = [
    (6101, 15), (6102, 15), (6103, 16), (6104, 16),
    (6105, 17), (6106, 17), (6107, 18), (6108, 18),
    (6109, 19), (6110, 19), (6111, 26), (6112, 26),
    (6113, 26), (6114, 27), (6115, 27), (6116, 27),
    (6117, 31), (6118, 31), (6119, 31), (6120, 15),
]


def read_dpk_entries(dpk_path: str, targets: set[str]) -> dict[str, bytes]:
    out = {}
    with open(dpk_path, "rb") as f:
        magic, count, pool_sz = struct.unpack("<8sII", f.read(16))
        assert magic == b"NDPK0001"
        entries = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        pool = f.read(pool_sz)
        for off, sz, noff, nlen in entries:
            name = pool[noff : noff + nlen].decode("utf-8")
            if name in targets:
                f.seek(off)
                out[name] = f.read(sz)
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
    out = [ln for ln in txt.splitlines() if ln.strip() != ""]
    existing_r = set()
    existing_k = set()
    for ln in out:
        p = ln.split("\t")
        if p[0] == "R" and len(p) >= 3:
            existing_r.add((int(p[1]), int(p[2])))
        elif p[0] == "K" and len(p) >= 4:
            existing_k.add(p[1])

    r_added = 0
    for sk in NEW_SKILLS:
        if sk["rank"] is None:
            continue
        rank, sid = sk["rank"], sk["id"]
        for ench in range(1, 21):
            if (rank, ench) in existing_r:
                continue
            slv = 0 if ench <= 6 else min(11, ench - 6)
            out.append(f"R\t{rank}\t{ench}\t{sid}\t{slv}\t1")
            existing_r.add((rank, ench))
            r_added += 1

    # Also extend existing ranks 1..10 to ench 18..20 cleanly
    rank_sid = {}
    for ln in list(out):
        p = ln.split("\t")
        if p[0] == "R" and len(p) >= 4:
            rank_sid[int(p[1])] = int(p[3])
    for rk, sid in sorted(rank_sid.items()):
        for ench in (18, 19, 20):
            if (rk, ench) not in existing_r:
                out.append(f"R\t{rk}\t{ench}\t{sid}\t11\t1")
                existing_r.add((rk, ench))
                r_added += 1

    k_added = 0
    for wid, rank in WEAPON_RANK_BINDINGS:
        uk = f"Weapon:{wid}"
        if uk in existing_k:
            continue
        out.append(f"K\t{uk}\t0\t{rank}")
        existing_k.add(uk)
        k_added += 1

    print(f"weapon_skill: +{r_added} R rows, +{k_added} K rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_common_skills(txt: str) -> str:
    replace_ids = {str(sk["id"]) for sk in NEW_SKILLS} | {str(g["id"]) for g in GUARDIAN_BUFFS}
    lines = txt.splitlines()
    out = [lines[0]]
    for ln in lines[1:]:
        if not ln.strip():
            continue
        if ln.split("\t")[0] in replace_ids:
            continue
        out.append(ln)
    added = 0
    for sk in NEW_SKILLS:
        branch = "Khinh công" if sk["kind"] == "lightfoot" else ""
        row = [str(sk["id"]), sk["vn"], sk["ko"], str(sk["stype"]), branch, sk["usage_vn"], "0"] + [""] * 11 + [sk["desc"]]
        assert len(row) == 19
        out.append("\t".join(row))
        added += 1
    for g in GUARDIAN_BUFFS:
        row = [str(g["id"]), g["vn"], g["ko"], "11", "", "Nhất khí công", "0"] + [""] * 11 + [g["desc"]]
        assert len(row) == 19
        out.append("\t".join(row))
        added += 1
    print(f"common_skills.tsv: upserted {added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_runtime_v2(txt: str) -> str:
    data = json.loads(txt)
    replace_ids = {sk["id"] for sk in NEW_SKILLS}
    skills = [sk for sk in data["skills"] if sk.get("skillId") not in replace_ids]
    zeros12 = [0] * 12
    added = 0
    for sk in NEW_SKILLS:
        for gender, main_list in [("Male", sk["m_main"]), ("Female", sk["f_main"])]:
            key = f"{gender}_{sk['id']}"
            is_lf = (sk["kind"] == "lightfoot")
            eff_s = BUFF_DUR if sk["kind"].startswith("buff") else zeros12
            cds = LF_CDS if is_lf else [sk["cd_ms"]] * 12
            mps = LF_MPS if is_lf else [sk["mp"]] * 12
            skills.append({
                "key": key, "gender": gender, "skillId": sk["id"],
                "vn": sk["vn"], "ko": sk["ko"],
                "stypeId": sk["stype"], "stypeVn": "Khinh công" if is_lf else "",
                "usageId": sk["usage"], "usageVn": sk["usage_vn"],
                "weaponGroup": -1, "weaponType": 0, "requiredLevel": 0,
                "distance": sk["dist"], "radius": sk["radius"], "fx44": sk["fx44"], "stateVfx": sk["state_vfx"],
                "lvDmgMin": sk["dmin"], "lvDmgMax": sk["dmax"], "lvMp": mps,
                "lvCastMs": [sk["cast_ms"]] * 12, "lvDelayMs": zeros12, "lvCooldownMs": cds,
                "lvEffTimeS": eff_s, "lvAtkRating": zeros12,
                "main": main_list,
                "variant1": [], "variant2": [], "stance": [],
            })
            added += 1
    data["skills"] = skills
    print(f"skill_runtime_v2: upserted {added} entries (total {len(skills)})")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


def patch_skill_data(txt: str) -> str:
    replace_ids = {str(sk["id"]) for sk in NEW_SKILLS} | {str(g["id"]) for g in GUARDIAN_BUFFS}
    lines = txt.splitlines()
    out = [lines[0]]
    for ln in lines[1:]:
        p = ln.split("\t")
        if p and p[0] in replace_ids:
            continue
        out.append(ln)
    added = 0
    for sk in NEW_SKILLS:
        sid = str(sk["id"])
        for lv in range(12):
            if sk["kind"] == "buff_atk":
                row = [sid, sk["ko"], sk["vn"], "đặc biệt/sự kiện",
                       "0", "0", "1", "0", "0.0", "1", str(sk["stype"]), "88", "12",
                       "eff_time|eff_value_1", str(lv), "0", "0", str(sk["mp"]), "0", "0", "0", "0",
                       str(BUFF_DUR[lv]), str(BUFF_CRIT[lv]), "", "", "", ""]
            elif sk["kind"] == "buff_def":
                row = [sid, sk["ko"], sk["vn"], "đặc biệt/sự kiện",
                       "0", "0", "1", "0", "0.0", "1", str(sk["stype"]), "88", "12",
                       "eff_time|eff_value_1|eff_value_2", str(lv), "0", "0", str(sk["mp"]), "0", "0", "0", "0",
                       str(BUFF_DUR[lv]), str(BUFF_DEF[lv]), "", str(BUFF_DEF[lv]), "", ""]
            elif sk["kind"] == "lightfoot":
                row = [sid, sk["ko"], sk["vn"], "đặc biệt/sự kiện",
                       "0", "0", "0", "0", "0.0", "1", "3", "68", "12",
                       "cost_force", str(lv), "0", "0", str(LF_MPS[lv]), "0", "0", "0", "0",
                       "18053", "", "", "", "", ""]
            else:
                row = [sid, sk["ko"], sk["vn"], "đặc biệt/sự kiện",
                       "1", "0", "0", "0", f"{sk['dist']:.1f}", "2", str(sk["stype"]), "76", "12",
                       "min_attack_damage|max_attack_damage|add_count_1",
                       str(lv), str(sk["dmin"][lv]), str(sk["dmax"][lv]), str(sk["mp"]), "0", "0", "0", "0",
                       "0", "", "", "", "", ""]
            assert len(row) == 28
            out.append("\t".join(row))
            added += 1
    for g in GUARDIAN_BUFFS:
        row = [str(g["id"]), g["ko"], g["vn"], "đặc biệt/sự kiện",
               "0", "0", "1", "0", "0.0", "1", "11", "88", "1",
               "eff_time", "0", "0", "0", "0", "0", "0", "0", "0",
               "1800", "", "", "", "", ""]
        assert len(row) == 28
        out.append("\t".join(row))
        added += 1
    print(f"skill_data.tsv: upserted {added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_tip(txt: str) -> str:
    replace_ids = {str(sk["id"]) for sk in NEW_SKILLS} | {str(g["id"]) for g in GUARDIAN_BUFFS}
    lines = txt.splitlines()
    out = [lines[0]]
    for ln in lines[1:]:
        if not ln.strip():
            continue
        if ln.split("\t")[0] in replace_ids:
            continue
        out.append(ln)
    added = 0
    for sk in NEW_SKILLS:
        sid = str(sk["id"])
        is_buff = sk["kind"].startswith("buff")
        r = (sid, sk["vn"], sk["desc"], str(sk["usage"]), "Chung", sk["usage_vn"],
             "Tất cả vũ khí", "Tất cả vũ khí", "  (Võ)", "", "",
             "Cần tu luyện.(Nơi luyện khí công)" if is_buff else "",
             "853" if (is_buff or sk["kind"] == "lightfoot") else "",
             "Yêu cầu Vô đạt 0 thành", "Yêu cầu tổng cộng 0", "Mức đóng góp 0", "", "", "", "", "")
        assert len(r) == 21
        out.append("\t".join(r))
        added += 1
    for g in GUARDIAN_BUFFS:
        r = (str(g["id"]), g["vn"], g["desc"], "8", "Linh Thú", "Kỹ năng Hộ vệ",
             "Tất cả vũ khí", "Tất cả vũ khí", "  (Hộ vệ)", "", "",
             "", "853",
             "Yêu cầu triệu hồi Linh Thú", "Yêu cầu tổng cộng 0", "Mức đóng góp 0", "", "", "", "", "")
        assert len(r) == 21
        out.append("\t".join(r))
        added += 1
    print(f"skill_tip.tsv: upserted {added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_tip_steps(txt: str) -> str:
    replace_ids = {str(sk["id"]) for sk in NEW_SKILLS} | {str(g["id"]) for g in GUARDIAN_BUFFS}
    lines = txt.splitlines()
    out = [lines[0]]
    for ln in lines[1:]:
        p = ln.split("\t")
        if p and p[0] in replace_ids:
            continue
        out.append(ln)
    added = 0
    for sk in NEW_SKILLS:
        sid = str(sk["id"])
        cd_s = sk["cd_ms"] / 1000.0
        cd_txt = f"Có thể thi triển lại sau {int(cd_s // 60)} phút" if cd_s >= 60 else f"Thi triển lại sau {cd_s:.1f} giây"
        cast_txt = "Thi triển ngay" if sk["cast_ms"] == 0 else f"Thời gian thi triển {sk['cast_ms']/1000.0:.1f} giây"
        for lv in range(12):
            if sk["kind"] == "buff_atk":
                desc = f"Tăng cơ hội ra đòn chí mạng {BUFF_CRIT[lv]}/10000 trong {BUFF_DUR[lv]} giây."
                rng = ""
            elif sk["kind"] == "buff_def":
                desc = f"Tăng {BUFF_DEF[lv]} Phòng thủ Vật lý & Khí công trong {BUFF_DUR[lv]} giây."
                rng = ""
            elif sk["kind"] == "lightfoot":
                spd_ms = LF_MS[lv] * 1000.0
                cd_l = LF_CDS[lv] / 1000.0
                cd_txt_l = f"Thi triển lại sau {cd_l:.1f} giây"
                desc = f"Khinh công Awaken: tốc độ lướt {spd_ms:.1f} m/s (dùng phím ZR hoặc ô kỹ năng)."
                out.append(f"{sid}\t{lv}\tNội công {LF_MPS[lv]}\tThi triển ngay\t{cd_txt_l}\t{cd_txt_l}\t\t\t{desc}")
                added += 1
                continue
            else:
                extra = " và xuất huyết." if sk["bleed"] else (" và choáng 2 giây." if sk["stun_s"] else ".")
                rng_txt = f" (bán kính {sk['radius']:.1f}m)" if sk["radius"] > 0 else ""
                desc = f"Gây {sk['dmin'][lv]}~{sk['dmax'][lv]} sát thương{rng_txt}{extra}"
                rng = f"Cự ly hiệu quả {sk['dist']:.1f}"
            out.append(f"{sid}\t{lv}\tNội công {sk['mp']}\t{cast_txt}\t{cd_txt}\t{cd_txt}\t{rng}\t\t{desc}")
            added += 1
    for g in GUARDIAN_BUFFS:
        out.append(f"{g['id']}\t0\tHồn năng 1\tHiệu lực 30 phút\t\t\t\t\t{g['step']}")
        added += 1
    print(f"skill_tip_steps.tsv: upserted {added} rows (total {len(out)} lines)")
    return "\n".join(out) + "\n"


def patch_skill_target(txt: str) -> str:
    lines = txt.splitlines()
    seen = {ln.split("\t")[0] for ln in lines if ln and not ln.startswith("#")}
    out = list(lines)
    added = 0
    for sk in NEW_SKILLS:
        sid = str(sk["id"])
        if sid not in seen:
            out.append(f"{sid}\t{sk['target']}")
            seen.add(sid)
            added += 1
    print(f"skill_target.tsv: +{added} rows")
    return "\n".join(out) + "\n"


def patch_skill_aoe(txt: str) -> str:
    lines = txt.splitlines()
    seen = {ln.split("\t")[0] for ln in lines if ln and not ln.startswith("#")}
    out = list(lines)
    added = 0
    for sk in NEW_SKILLS:
        sid = str(sk["id"])
        if sid not in seen:
            kind_n = 3 if sk["target"] == 1 else (1 if sk["radius"] > 0 else 2)
            out.append(f"{sid}\t0\t{sk['target']}\t{kind_n}\t{sk['radius']:.2f}\t")
            seen.add(sid)
            added += 1
    print(f"skill_aoe_rt.tsv: +{added} rows")
    return "\n".join(out) + "\n"


def patch_skill_weapon(txt: str) -> str:
    data = json.loads(txt)
    existing = {s.get("id") for s in data["skills"]}
    added = 0
    for sk in NEW_SKILLS:
        if sk["id"] not in existing:
            data["skills"].append({"id": sk["id"], "g": -1, "t": 0, "n": "Tất cả vũ khí"})
            existing.add(sk["id"])
            added += 1
    print(f"skill_weapon: +{added} entries")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


def patch_states_all(txt: str) -> str:
    data = json.loads(txt)
    replace_ids = {sk["id"] for sk in NEW_SKILLS} | {g["id"] for g in GUARDIAN_BUFFS}
    skills = [s for s in data["skills"] if s.get("id") not in replace_ids]
    stypes = [s for s in data["skillTypes"] if s.get("id") not in replace_ids]
    sk_added = st_added = 0
    for sk in NEW_SKILLS:
        sid = sk["id"]
        if sk["kind"] == "lightfoot":
            # True Khinh Cong (stype=3, usage=6) is NOT a timed buff in states_all!
            stypes.append({"id": sid, "usage": sk["usage"], "stype": sk["stype"], "vn": sk["vn"], "stypeVn": "Khinh công"})
            st_added += 1
            continue
        if sk["kind"] == "buff_atk":
            lvs = [{"lv": lv, "eff": BUFF_DUR[lv], "a": [{"s": 23, "p": 100, "v": BUFF_CRIT[lv]}], "b": []} for lv in range(12)]
        elif sk["kind"] == "buff_def":
            # Verified s=147 = all_defence (Phòng thủ vật lý/khí công +v)
            lvs = [{"lv": lv, "eff": BUFF_DUR[lv], "a": [{"s": 147, "p": 100, "v": BUFF_DEF[lv]}], "b": []} for lv in range(12)]
        elif sk["bleed"]:
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": [{"s": 1517, "p": 100, "v": BLEED_VAL[lv], "t": 9}]} for lv in range(12)]
        elif sk["stun_s"] > 0:
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": [{"s": 1502, "p": 100, "v": 0, "t": sk["stun_s"]}]} for lv in range(12)]
        else:
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": []} for lv in range(12)]
        skills.append({
            "id": sid, "sect": "langnhan", "vn": sk["vn"],
            "usage": sk["usage"], "target": sk["target"],
            "kind07": 3 if sk["target"] == 1 else 2, "reqCond": 0, "levels": lvs,
        })
        sk_added += 1
        stypes.append({"id": sid, "usage": sk["usage"], "stype": sk["stype"], "vn": sk["vn"], "stypeVn": ""})
        st_added += 1
    # 6 Guardian Buffs: 6 DISTINCT benign handler=none stateIds (18, 22, 45, 70, 71, 78)
    # so all 6 buffs coexist simultaneously inside native HudBuffBar with exact tooltips!
    g_by_sid = {g["state_id"]: g for g in GUARDIAN_BUFFS}
    for st in data.get("states", []):
        g = g_by_sid.get(st.get("id"))
        if g is not None:
            st["vn"] = g["vn"]
            st["info"] = g["desc"]
            st["handler"] = "none"
            st["hostile"] = 0
            st["vfx"] = 0
            st["cond"] = 0
    for g in GUARDIAN_BUFFS:
        skills.append({
            "id": g["id"], "sect": "langnhan", "vn": g["vn"],
            "usage": 8, "target": 1, "kind07": 3, "reqCond": 0,
            "levels": [{"lv": 0, "eff": 1800, "a": [{"s": g["state_id"], "p": 100, "v": 1}], "b": []}],
        })
        sk_added += 1
        stypes.append({"id": g["id"], "usage": 8, "stype": 11, "vn": g["vn"], "stypeVn": ""})
        st_added += 1
    data["skills"] = skills
    data["skillTypes"] = stypes
    print(f"states_all: upserted {sk_added} skills, {st_added} skillTypes")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


def patch_khinh_speed(txt: str) -> str:
    data = json.loads(txt)
    skills = [s for s in data.get("skills", []) if s.get("id") != 9020]
    skills.append({"id": 9020, "ms": LF_MS})
    data["skills"] = skills
    print(f"khinh_speed: upserted 9020 (ms={LF_MS[0]}..{LF_MS[-1]}, total {len(skills)} entries)")
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


OLD_TO_NEW_SKILL_NAMES = {
    "Hắc Long Bão Phong": "Nhất Đại Tông Sư",
    "Bích Ngọc Thanh Long Trảm": "Bạch Long Khí",
    "Tử Tiêu Ma Long Khiếu": "Vạn Tượng Minh Hồn",
    "Huyết Nhật Ma Hoàng Ấn": "Vạn Tượng Tỳ Sa Môn Thiên",
    "Ngũ Hành Thần Binh Quyết": "Vạn Tượng Chi Vương",
    "Lôi Đình Song Kiếm": "Lôi Thần Cương Khí",
    "Hắc Viêm Phá Hồn": "Hắc Huyết Nghịch Lưu Cương Khí",
    "Thiên Thuẫn Bất Diệt": "Hắc Khí Hộ Thân",
}


def patch_item_db_books():
    raw_lines = open(ITEM_DB_TSV, encoding="utf-8").read().splitlines()
    new_book_ids = {sk["book_id"] for sk in NEW_SKILLS}
    lines = []
    renamed_wep = 0
    for ln in raw_lines:
        p = ln.split("\t")
        if len(p) >= 2 and p[0] == "Book" and p[1].isdigit() and int(p[1]) in new_book_ids:
            continue
        if len(p) >= 2 and p[0] == "Weapon" and p[1].isdigit() and 6101 <= int(p[1]) <= 6120:
            for old_n, new_n in OLD_TO_NEW_SKILL_NAMES.items():
                if old_n in ln:
                    ln = ln.replace(old_n, new_n)
                    renamed_wep += 1
        lines.append(ln)
    added = 0
    for sk in NEW_SKILLS:
        bid = sk["book_id"]
        # 25 columns matching header
        name = f"Bí Kíp: {sk['vn']}"
        desc = f"Học tuyệt kỹ Awaken [{sk['vn']}] (ID {sk['id']}). {sk['desc']}"
        row = [
            "Book", str(bid), name, "", "", "50000", "10000", "gold",
            "", "", "", "", "", "", "", "", "", str(sk["icon"]), "0", "0",
            desc, "", "", "", ""
        ]
        assert len(row) == 25
        lines.append("\t".join(row))
        added += 1
    with open(ITEM_DB_TSV, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"item_db_unity.tsv: upserted {added} Book entries (501..509), renamed {renamed_wep} weapon descs, total {len(lines)} lines")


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
    "khinh_speed":       patch_khinh_speed,
}


def main():
    # Read from existing loose override FIRST so we keep prior patches!
    fallback_targets = {f"bin/Data/{g}" for g in GUIDS.values() if not os.path.exists(os.path.join(OUT_DIR, g))}
    dpk_map = read_dpk_entries(DPK_PATH, fallback_targets) if fallback_targets else {}
    for name, guid in GUIDS.items():
        out_path = os.path.join(OUT_DIR, guid)
        if os.path.exists(out_path):
            raw = open(out_path, "rb").read()
            src = "override"
        else:
            raw = dpk_map[f"bin/Data/{guid}"]
            src = "dpk"
        env, d, txt = load_text_asset(raw)
        new_txt = PATCHERS[name](txt)
        save_text_asset(env, d, new_txt, out_path)
        rt_raw = open(out_path, "rb").read()
        _, _, rt_txt = load_text_asset(rt_raw)
        assert rt_txt == new_txt, f"Round-trip mismatch for {name}"
        if name in ("skill_runtime_v2", "skill_weapon", "states_all"):
            json.loads(rt_txt)
        print(f"  OK {name:18s} ({src}) -> {len(rt_raw):,} B")
    patch_item_db_books()
    print("ALL PHASE 2 SKILL & BOOK PATCHES VERIFIED")


if __name__ == "__main__":
    main()
