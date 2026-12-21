#!/usr/bin/env python3
"""
Steps 2 of the 3-package update (idempotent; preserves all existing stock, PH,
Awaken, weapon, and clothes patches):
  1. Gói 2 (Khinh Công chuẩn gốc 9020 Vô Ảnh Hưởng Tiễn):
       Update Male_9020 & Female_9020 in skill_runtime_v2 to use the REAL
       hs_w_mv_arrow_{m,w}_sh_02/03/04 clips ALREADY in data_skills_*.bundle!
  2. Gói 1 (Dark Soul + Hắc Long + Buff-Strip — 15 NEW skills):
       - Hắc Long Rank 28..30: 8392, 8393, 8394
       - Eclipse Dark Soul Rank 32..41: 707..716 (10 weapon-specific skills)
       - 2 Đại chiêu AoE xóa buff: 717, 718
       - Bind Weapon:6121..6130 -> Ranks 28,29,30,17; Weapon:6131..6140 -> Ranks 32..41
  3. Gói 3 (22 Võ công môn phái mới + 11 Tuyệt kỹ giang hồ — 33 NEW skills):
       - 6 Thần Chưởng (class=3): 1216, 2227, 3220, 4220, 5209, 6209
       - 12 Võ công tầng cao/Hộ thể: 1088, 1089, 2047, 2111, 2112, 3104, 3105, 4105, 5107, 5108, 6107, 6108
       - 4 Thân pháp môn phái (class=0, all 4 trainers + khinh_speed): 1006, 2006, 3006, 4006
       - 11 Tuyệt kỹ giang hồ: 101, 201, 301, 401, 501, 701..706
  4. 26 Learnable Skill Books (Book:510..535):
       - Book:510..524 -> 8392..8394, 707..718
       - Book:525..535 -> 101, 201, 301, 401, 501, 701..706
  5. Writes complete audit of ALL new clan skills (both earlier PH skills & these 22!)
     to temp/all_new_skills_list.txt.
"""
from __future__ import annotations

import hashlib
import json
import os
import struct
from collections import defaultdict

import UnityPy
from UnityPy.enums import ClassIDType

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BASE = os.path.join(ROOT, "output", "9dragons_nx")
PACKS = os.path.join(BASE, "assets", "packs")
DATA = os.path.join(BASE, "assets", "bin", "Data")

MAPS_JSON = os.path.join(PACKS, "maps.json")
SHARED_TEXT_BUNDLE = os.path.join(PACKS, "shared_text_0.bundle")
ITEM_DB_TSV = os.path.join(DATA, "item_db_unity.tsv")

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
    "skill_learn_rt":    "98243c2995165b549a749f4b32333f13",
    "skill_exp":         "08f3f9f79854b4e4fa6b17527166f0f9",
    "item_icons":        "735853279d2c8904dbd81bf05f3af7ac",
}

CLAN_TEACHERS = {
    1: ("gaebang_npc_roles",  "1d1b8f71777ea314f93f4f35307c0552", "gaebang_npc_shop",  "5ac7dd0da05584a40bca23082a472e86", {1: (1113, 2),  2: (1114, 3),  3: (1115, 4),  4: (1116, 5)}),
    2: ("beegoong_npc_roles", "c3be8dd0718f7804f872a5dd7c1694f5", "beegoong_npc_shop", "7c993d4e108fabe4b95c4c15ee3805d3", {1: (2113, 2),  2: (2114, 3),  3: (2115, 4),  7: (2116, 8)}),
    3: ("sorim_npc_roles",    "6835be56d6381684a8dbde9001b9ab0a", "sorim_npc_shop",    "225ce74be831b7d4cbe7cc690c778e78", {1: (3115, 2),  2: (3116, 3),  3: (3117, 4),  4: (3118, 5)}),
    4: ("noklim_npc_roles",   "07a8da0f83441dd4ea6d2e88ccd62497", "noklim_npc_shop",   "a135a5ebd854bd1418b86e6a9f154538", {1: (4111, 2),  2: (4112, 3),  3: (4113, 4),  8: (4114, 9)}),
    5: ("vodang_npc_roles",   "2906c040d38e6d24895b11c5fb775b24", "vodang_npc_shop",   "6aae59afdd4081a44afa11de50bfee26", {1: (12010, 2), 2: (12011, 3), 3: (12012, 4), 4: (12013, 5)}),
    6: ("magyo_npc_roles",    "ec26da945ef83c7459bd22406a478eb8", "magyo_npc_shop",    "7c6a3a701214aad46b2fa3d73b361fe0", {1: (14010, 2), 2: (14011, 3), 3: (14012, 4), 4: (14013, 5)}),
}

CLAN_INFO = {
    0: ("langnhan", "Chung"),
    1: ("caibang",  "Cái Bang"),
    2: ("bicung",   "Bí Cung"),
    3: ("thieulam", "Thiếu Lâm"),
    4: ("luclam",   "Lục Lâm"),
    5: ("vodang",   "Võ Đang"),
    6: ("magiao",   "Ma Giáo"),
}

DMG_DS_MIN = [2600, 3200, 3900, 4700, 5600, 6600, 7700, 9000, 10500, 12200, 14100, 16200]
DMG_DS_MAX = [3150, 3850, 4650, 5550, 6550, 7650, 8950, 10450, 12150, 14100, 16250, 18700]
DMG_JH_MIN = [2100, 2600, 3150, 3800, 4500, 5300, 6200, 7300, 8600, 10100, 11800, 13700]
DMG_JH_MAX = [2550, 3120, 3780, 4520, 5350, 6280, 7380, 8650, 10150, 11900, 13850, 16000]
DMG_CL_MIN = [1850, 2300, 2800, 3350, 3950, 4600, 5400, 6350, 7500, 8800, 10300, 12000]
DMG_CL_MAX = [2250, 2760, 3340, 3980, 4680, 5460, 6380, 7500, 8820, 10350, 12100, 14100]
BUFF_DUR   = [300, 360, 420, 480, 540, 600, 660, 720, 780, 840, 900, 1200]
BUFF_DEF   = [160, 210, 270, 340, 420, 510, 620, 750, 900, 1080, 1290, 1540]
BUFF_CRIT  = [700, 850, 1050, 1250, 1500, 1750, 2050, 2400, 2800, 3300, 3900, 4600]
BLEED_VAL  = [2000, 2400, 2850, 3350, 3900, 4500, 5200, 6000, 6900, 7900, 9000, 10300]
LF_CL_MS   = [0.0115, 0.0123, 0.0131, 0.0139, 0.0147, 0.0155, 0.0163, 0.0171, 0.0179, 0.0187, 0.0196, 0.0205]
LF_CDS     = [2000, 2000, 2500, 2500, 3000, 3000, 3500, 3500, 4000, 4000, 4500, 5000]
LF_MPS     = [2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4]

# Reusable verified M+F clip presets (all confirmed in data_skills_0..7.bundle!)
def make_m(clips: list[str], vfx: list[str], atk: list[int], snd: str = "1;MA_6004_01.WAV"):
    return [
        {"clip": c, "hasClip": True, "motion": 0, "snd": [snd] if i == 0 else [], "vfx": vfx if i == 0 else [], "atk": atk if i == 0 else [], "epos": ""}
        for i, c in enumerate(clips)
    ]

def make_combo(
    clips: list[str],
    vfxs: list[list[str]],
    atks: list[list[int]],
    snds: list[str],
    epos: list[str] | None = None,
):
    ep = epos or ["1 1", "0 0", "2"]
    return [
        {
            "clip": c,
            "hasClip": True,
            "motion": 0,
            "snd": [snds[i]] if i < len(snds) and snds[i] else [],
            "vfx": vfxs[i] if i < len(vfxs) else [],
            "atk": atks[i] if i < len(atks) else [],
            "epos": ep[i] if i < len(ep) else "",
        }
        for i, c in enumerate(clips)
    ]


CLIP_PRESETS = {
    # === 100% VERBATIM PC AWAKEN Dark Soul / Eclipse (MaleBiped.xms & FemaleBiped.xms) ===
    # Exact 3 phases, exact _XM_ATTACKFRAME, exact _XM_SOUNDEFFECT, exact _XM_EPOSITION, exact _XM_SPECIALEFFECT (9632..9660, 18112, 18113)
    "ds_sword_3":  (make_combo(["Me_b_s_yanguimk_a", "Me_b_s_daelak_b", "Me_b_s_hekwang_a"],
                               [["1;9632"], ["1;9633"], ["1;9634"]],
                               [[14, 29], [16], [17]],
                               ["1;MOO_5048_01.WAV", "1;MOO_5045_02.WAV", "1;MOO_5051_01.wav"],
                               ["1 1", "1", "2"]),
                    make_combo(["we_b_s_yanguimk_a", "We_b_s_daelak_b", "We_b_s_hekwang_a"],
                               [["1;9632"], ["1;9633"], ["1;9634"]],
                               [[14, 29], [16], [17]],
                               ["1;MOO_5048_01.WAV", "1;MOO_5045_02.WAV", "1;MOO_5051_01.wav"],
                               ["1 1", "1", "2"])),
    "ds_saber_3":  (make_combo(["Mf_b_c_julmyungma_c", "Mf_b_c_sooraguryu_b", "Wi_b_c_nakildw_a"],
                               [["10;9635"], ["1;9636"], ["1;9637"]],
                               [[13], [9, 17, 29], [47]],
                               ["1;MA_6035_03.WAV", "1;MA_6044_02.WAV", "1;Mi_b_c_nakildw_a.wav"],
                               ["1", "0 0 1", ""]),
                    make_combo(["Wf_b_c_julmyungma_c", "Wf_b_c_sooraguryu_b", "Wi_b_c_nakildw_a"],
                               [["10;9635"], ["1;9636"], ["1;9637"]],
                               [[13], [9, 17, 29], [47]],
                               ["1;MA_6035_03.WAV", "1;MA_6044_02.WAV", "1;Mi_b_c_nakildw_a.wav"],
                               ["1", "0 0 1", ""])),
    "ds_staff_3":  (make_combo(["Me_b_s_ilgumkc_a", "Me_b_s_sasang_a", "Mi_b_c_fewang_e"],
                               [["1;9638"], ["1;9639"], ["1;9640"]],
                               [[38], [9, 17, 33], [15]],
                               ["1;Me_b_s_ilgumkc_a.wav", "1;MOO_5047_01.WAV", "1;nok_4037_03C.wav"],
                               ["", "2 1 1", "2"]),
                    make_combo(["We_b_s_ilgumkc_a", "We_b_s_sasang_a", "Wi_b_c_fewang_e"],
                               [["1;9638"], ["1;9639"], ["1;9640"]],
                               [[38], [9, 17, 33], [15]],
                               ["1;Me_b_s_ilgumkc_a.wav", "1;MOO_5047_01.WAV", "1;nok_4037_03C.wav"],
                               ["", "2 1 1", "2"])),
    "ds_fist_3":   (make_combo(["Mf_a_x_guiyoung_a", "Me_b_s_chunkangbm_e", "Mb_b_c_deungchun_a"],
                               [["1;9641"], ["0;9642"], ["21;9643"]],
                               [[8, 28], [18], [21]],
                               ["1;MA_6056_01.WAV", "1;MOO_5062_03C.WAV", "1;onslaught_gather_01.wav"],
                               ["2 1", "", "2"]),
                    make_combo(["Wf_a_x_guiyoung_a", "We_b_s_chunkangbm_e", "Wb_b_c_deungchun_a"],
                               [["1;9641"], ["0;9642"], ["21;9643"]],
                               [[8, 28], [18], [21]],
                               ["1;MA_6056_01.WAV", "1;MOO_5062_03C.WAV", "1;onslaught_gather_01.wav"],
                               ["2 1", "", "2"])),
    "ds_dagger_3": (make_combo(["Wd_b_c_am_d", "Wd_b_c_samchub_b", "Wd_b_c_chune_c"],
                               [["0;9644"], ["1;9645"], ["1;9646"]],
                               [[10, 15], [19, 28], [15, 18, 22]],
                               ["1;bee_2019_01C.wav", "1;bee_2014_02.wav", "1;bee_2018_03.wav"],
                               ["", "", ""]),
                    make_combo(["Wd_b_c_am_d", "Wd_b_c_samchub_b", "Wd_b_c_chune_c"],
                               [["0;9644"], ["1;9645"], ["1;9646"]],
                               [[10, 15], [19, 28], [15, 18, 22]],
                               ["1;bee_2019_01C.wav", "1;bee_2014_02.wav", "1;bee_2018_03.wav"],
                               ["", "", ""])),
    "ds_axe_3":    (make_combo(["Mi_b_c_beok_c", "Mi_b_c_jukun_a", "Mi_b_c_unsung_a"],
                               [["1;9647"], ["24;9648"], ["27;9649"]],
                               [[11, 23], [25], [27]],
                               ["1;nok_4031_03.wav", "1;onslaught_gather_01.wav", "1;onslaught_gather_01.wav"],
                               ["0 0", "1", "2"]),
                    make_combo(["Wi_b_c_beok_c", "Wi_b_c_jukun_a", "Wi_b_c_unsung_a"],
                               [["1;9647"], ["24;9648"], ["27;9649"]],
                               [[11, 23], [25], [27]],
                               ["1;nok_4031_03.wav", "1;onslaught_gather_01.wav", "1;onslaught_gather_01.wav"],
                               ["0 0", "1", "2"])),
    "ds_spear_3":  (make_combo(["Mi_b_b_sun_c", "Mi_b_b_whe_a", "Mi_b_b_hongyupmr_a"],
                               [["1;9653"], ["1;9654"], ["1;9655"]],
                               [[11, 18], [10, 21], [46]],
                               ["1;nok_4023_03.wav", "1;nok_4024_01.wav", "1;Mi_b_b_hongyupmr_a.wav"],
                               ["2 2", "2 2", ""]),
                    make_combo(["Wi_b_b_sun_c", "Wi_b_b_whe_a", "Wi_b_b_hongyupmr_a"],
                               [["1;9653"], ["1;9654"], ["1;9655"]],
                               [[11, 18], [10, 21], [46]],
                               ["1;nok_4023_03.wav", "1;nok_4024_01.wav", "1;Mi_b_b_hongyupmr_a.wav"],
                               ["2 2", "2 2", ""])),
    "ds_mace_3":   (make_combo(["Mh_b_b_hangma_b", "Mh_b_b_yukjun3_c", "Mh_b_b_chun_c"],
                               [["1;9656"], ["1;9657"], ["1;9658"]],
                               [[11, 22], [20], [17]],
                               ["1;sor_3045_02.wav", "1;Mh_b_b_yukjun3_c.wav", "1;sor_3044_03.wav"],
                               ["0 2", "", "0"]),
                    make_combo(["Mh_b_b_hangma_b", "Mh_b_b_yukjun3_c", "Mh_b_b_chun_c"],
                               [["1;9656"], ["1;9657"], ["1;9658"]],
                               [[11, 22], [20], [17]],
                               ["1;sor_3045_02.wav", "1;Mh_b_b_yukjun3_c.wav", "1;sor_3044_03.wav"],
                               ["0 2", "", "0"])),
    "ds_ring_3":   (make_combo(["Wd_b_c_pyopung_a", "Wd_b_c_yunssang_b", "Wd_b_c_backhwa_b"],
                               [["1;9650", "0;9660"], ["1;9651", "0;9660"], ["1;9652", "0;9660"]],
                               [[26], [10], [10, 17]],
                               ["1;bee_2021_01.wav", "1;bee_2022_02.wav", "1;bee_2064_02.wav"],
                               ["", "", ""]),
                    make_combo(["Wd_b_c_pyopung_a", "Wd_b_c_yunssang_b", "Wd_b_c_backhwa_b"],
                               [["1;9650", "0;9660"], ["1;9651", "0;9660"], ["1;9652", "0;9660"]],
                               [[26], [10], [10, 17]],
                               ["1;bee_2021_01.wav", "1;bee_2022_02.wav", "1;bee_2064_02.wav"],
                               ["", "", ""])),
    "ds_chi_1":    (make_combo(["Mf_c_x_suramyuljul_a"], [["0;9659"]], [[22]], ["1;ma_j_jangpung_01.wav"], ["1"]),
                    make_combo(["Wf_c_x_suramyuljul_a"], [["0;9659"]], [[22]], ["1;ma_j_jangpung_01.wav"], ["1"])),
    "ds_717_talhon": (make_combo(["Mh_b_b_dohae_a"], [["0;18113"]], [[15]], ["1;onslaught_gather_01.wav"], ["0"]),
                      make_combo(["Wd_b_c_nanhwamu_a"], [["0;18113"]], [[10, 16, 21]], ["1;bee_2026_01.wav"], ["2 2 2"])),
    "ds_718_cheonbeol": (make_combo(["Mformation_action_d"], [["0;18112"]], [[15]], ["1;ma_jangpung_01.wav"], [""]),
                         make_combo(["Wformation_action_d"], [["0;18112"]], [[15]], ["1;ma_jangpung_01.wav"], [""])),
    "sword_3":     (make_m(["Me_b_s_taechung_a", "Me_b_s_taechung_b", "Me_b_s_taechung_c"], ["0;15008"], [14]),
                    make_m(["We_b_s_taechung_a", "We_b_s_taechung_b", "We_b_s_taechung_c"], ["0;15008"], [14])),
    "sword_3b":    (make_m(["me_b_s_yanguimk_a", "me_b_s_yanguimk_b", "me_b_s_yanguimk_c"], ["1;17058"], [14]),
                    make_m(["we_b_s_yanguimk_a", "we_b_s_yanguimk_b", "we_b_s_yanguimk_c"], ["1;17058"], [14])),
    "saber_3":     (make_m(["Ma_b_c_guiroungs_a", "Ma_b_c_guiroungs_b", "Ma_b_c_guiroungs_c"], ["1;18069"], [15]),
                    make_m(["Wa_b_c_guiroungs_a", "Wa_b_c_guiroungs_b", "Wa_b_c_guiroungs_c"], ["1;18069"], [15])),
    "saber_1":     (make_m(["Ma_b_c_sumjunch_a"], ["0;18028"], [16]),
                    make_m(["Wa_b_c_sumjunch_a"], ["0;18028"], [16])),
    "staff_3":     (make_m(["Ma_b_c_palbang_a", "Ma_b_c_palbang_b", "Ma_b_c_palbang_c"], ["0;18007"], [15]),
                    make_m(["Wa_b_c_palbang_a", "Wa_b_c_palbang_b", "Wa_b_c_palbang_c"], ["0;18007"], [15])),
    "staff_1":     (make_m(["Ma_b_c_hoingso_a"], ["1;18069", "21;47532"], [18]),
                    make_m(["Wa_b_c_hoingso_a"], ["1;18069", "21;47532"], [18])),
    "fist_3":      (make_m(["Me_a_x_mukukhg_a", "Me_a_x_mukukhg_b", "Me_a_x_mukukhg_c"], ["1;18074"], [14]),
                    make_m(["We_a_x_mukukhg_a", "We_a_x_mukukhg_b", "We_a_x_mukukhg_c"], ["1;18074"], [14])),
    "fist_1":      (make_m(["Me_a_x_ilkukh_a"], ["0;15008"], [15]),
                    make_m(["We_a_x_ilkukh_a"], ["0;15008"], [15])),
    "axe_3":       (make_m(["Ma_b_c_taesan_a", "Ma_b_c_taesan_b", "Ma_b_c_taesan_c"], ["0;18028"], [16]),
                    make_m(["Wa_b_c_taesan_a", "Wa_b_c_taesan_b", "Wa_b_c_taesan_c"], ["0;18028"], [16])),
    "axe_1":       (make_m(["Ma_b_c_taktop_a"], ["1;16130"], [17]),
                    make_m(["Wa_b_c_taktop_a"], ["1;16130"], [17])),
    "spear_3":     (make_m(["Ma_b_b_10ja_a", "Ma_b_b_10ja_b", "Ma_b_b_10ja_c"], ["1;16125"], [15]),
                    make_m(["Wa_b_b_10ja_a", "Wa_b_b_10ja_b", "Wa_b_b_10ja_c"], ["1;16125"], [15])),
    "spear_1":     (make_m(["Ma_b_b_yeonhwan_a"], ["0;18007"], [16]),
                    make_m(["Wa_b_b_yeonhwan_a"], ["0;18007"], [16])),
    "palm_3":      (make_m(["Mi_c_x_chulsa_d", "Mi_c_x_chulsa_a", "Mi_c_x_chulsa_e"], ["0;18093"], [18], "1;ma_j_jangpung_01.wav"),
                    make_m(["Wi_c_x_chulsa_d", "Wi_c_x_chulsa_a", "Wi_c_x_chulsa_e"], ["0;18093"], [18], "1;ma_j_jangpung_01.wav")),
    "chi_blast":   (make_m(["mf_c_x_suramyuljul_a"], ["0;18093", "12;18094"], [20], "1;ma_j_jangpung_01.wav"),
                    make_m(["wf_c_x_suramyuljul_a"], ["0;18093", "12;18094"], [20], "1;ma_j_jangpung_01.wav")),
    "aoe_storm":   (make_combo(["mf_b_c_chohoncham_a", "mf_b_c_sooraguryu_b", "mf_b_c_hyulpungbc_a"],
                               [["0;18069", "0;18028", "14;47530"], ["0;18070", "10;18093", "20;47530"], ["0;18071", "12;18094", "20;47532", "20;3121"]],
                               [[16], [9, 17, 29], [14, 22]],
                               ["1;Mf_b_c_chohoncham_a.wav", "1;MA_6044_02.WAV", "1;Mf_b_c_hyulpungbc_a.wav"],
                               ["1", "1 1 0", "2 2"]),
                    make_combo(["wf_b_c_chohoncham_a", "wf_b_c_sooraguryu_b", "wf_b_c_hyulpungbc_a"],
                               [["0;18069", "0;18028", "14;47530"], ["0;18070", "10;18093", "20;47530"], ["0;18071", "12;18094", "20;47532", "20;3121"]],
                               [[16], [9, 17, 29], [14, 22]],
                               ["1;Mf_b_c_chohoncham_a.wav", "1;MA_6044_02.WAV", "1;Mf_b_c_hyulpungbc_a.wav"],
                               ["1", "1 1 0", "2 2"])),
    "saber_burst": (make_m(["mf_b_c_julmyungma_c"], ["0;15008"], [14], "1;MA_6035_03.WAV"),
                    make_m(["wf_b_c_julmyungma_c"], ["0;15008"], [14], "1;MA_6035_03.WAV")),
    "dark_slash":  (make_m(["mf_b_c_chohoncham_a"], ["0;18028"], [18], "1;Mf_b_c_chohoncham_a.wav"),
                    make_m(["wf_b_c_chohoncham_a"], ["0;18028"], [18], "1;Mf_b_c_chohoncham_a.wav")),
    "ring_burst":  (make_m(["mf_b_c_sooraguryu_b"], ["0;18007"], [9, 17], "1;MA_6044_02.WAV"),
                    make_m(["wf_b_c_sooraguryu_b"], ["0;18007"], [9, 17], "1;MA_6044_02.WAV")),
    "thunder_sw":  (make_combo(["Me_b_s_taechung_a", "mf_b_c_chunmasam_a", "Me_b_s_hekwang_a"],
                               [["0;17058", "0;18028", "16;47530"], ["0;17059", "14;18093", "24;47530"], ["0;17060", "16;47532", "16;3121"]],
                               [[14, 26], [16, 26], [17]],
                               ["1;Me_b_s_taechung_a.wav", "1;MA_6004_01.WAV", "1;MOO_5051_01.wav"],
                               ["1 1", "1 0", "2"]),
                    make_combo(["We_b_s_taechung_a", "wf_b_c_chunmasam_a", "We_b_s_hekwang_a"],
                               [["0;17058", "0;18028", "16;47530"], ["0;17059", "14;18093", "24;47530"], ["0;17060", "16;47532", "16;3121"]],
                               [[14, 26], [16, 26], [17]],
                               ["1;Me_b_s_taechung_a.wav", "1;MA_6004_01.WAV", "1;MOO_5051_01.wav"],
                               ["1 1", "1 0", "2"])),
    "buff_demon":  (make_m(["mf_f_x_chunmajg_d", "mf_f_x_chunmajg_a", "mf_f_x_chunmajg_e"], ["0;3056"], [], "1;MA_6100_01.WAV"),
                    make_m(["wf_f_x_chunmajg_d", "wf_f_x_chunmajg_a", "wf_f_x_chunmajg_e"], ["0;3056"], [], "1;MA_6100_01.WAV")),
    "buff_tao":    (make_m(["me_f_x_tcsimbub_d", "me_f_x_tcsimbub_a", "me_f_x_tcsimbub_e"], ["0;18000"], [], "1;MA_6117_01.WAV"),
                    make_m(["we_f_x_tcsimbub_d", "we_f_x_tcsimbub_a", "we_f_x_tcsimbub_e"], ["0;18000"], [], "1;MA_6117_01.WAV")),
    "buff_aura":   (make_m(["mf_c_x_hulindb_a"], ["0;18000"], [], "1;MA_6117_01.WAV"),
                    make_m(["wf_c_x_hulindb_a"], ["0;18000"], [], "1;MA_6117_01.WAV")),
    "buff_shield": (make_m(["mf_c_x_hkmashin_a"], ["0;3056"], [], "1;MA_6100_01.WAV"),
                    make_m(["wf_c_x_hkmashin_a"], ["0;3056"], [], "1;MA_6100_01.WAV")),
    "lf_arrow":    (
        [
            {"clip": "hs_w_mv_arrow_m_sh_02", "hasClip": True, "motion": 0, "snd": ["1;MA_6031_01.wav"], "vfx": [], "atk": [], "epos": ""},
            {"clip": "hs_w_mv_arrow_m_sh_03", "hasClip": True, "motion": 0, "snd": ["1;MA_6031_02.wav"], "vfx": ["0;18053"], "atk": [], "epos": ""},
            {"clip": "hs_w_mv_arrow_m_sh_04", "hasClip": True, "motion": 0, "snd": ["1;MA_6031_03.wav"], "vfx": [], "atk": [], "epos": ""},
        ],
        [
            {"clip": "hs_w_mv_arrow_w_sh_02", "hasClip": True, "motion": 0, "snd": ["1;MA_6031_01.wav"], "vfx": [], "atk": [], "epos": ""},
            {"clip": "hs_w_mv_arrow_w_sh_03", "hasClip": True, "motion": 0, "snd": ["1;MA_6031_02.wav"], "vfx": ["0;18053"], "atk": [], "epos": ""},
            {"clip": "hs_w_mv_arrow_w_sh_04", "hasClip": True, "motion": 0, "snd": ["1;MA_6031_03.wav"], "vfx": [], "atk": [], "epos": ""},
        ],
    ),
    "lf_overrun":  (make_m(["Mz_a_x_overrun_d", "Mz_a_x_overrun_a", "Mz_a_x_overrun_e"], ["0;18053"], [], "1;MA_6031_01.wav"),
                    make_m(["Wz_a_x_overrun_d", "Wz_a_x_overrun_a", "Wz_a_x_overrun_e"], ["0;18053"], [], "1;MA_6031_01.wav")),
    "lf_chungw":   (make_m(["Me_a_x_chungwoonsp_d", "Me_a_x_chungwoonsp_a", "Me_a_x_chungwoonsp_e"], ["0;18053"], [], "1;MA_6031_01.wav"),
                    make_m(["We_a_x_chungwoonsp_d", "We_a_x_chungwoonsp_a", "We_a_x_chungwoonsp_e"], ["0;18053"], [], "1;MA_6031_01.wav")),
}

def sk(
    sid, vn, ko, kind, preset, *,
    rank=None, book_id=None, clan=0, classes=None, req_lv=0,
    stype=5, usage=10, usage_vn="Nhất kích kỹ",
    target=2, dist=16.0, radius=0.0, cd_ms=24000, cast_ms=0, mp=130,
    dmg_tier="ds", state_kind=None, desc=""
):
    if dmg_tier == "ds":
        dmin, dmax = DMG_DS_MIN, DMG_DS_MAX
    elif dmg_tier == "jh":
        dmin, dmax = DMG_JH_MIN, DMG_JH_MAX
    elif dmg_tier == "cl":
        dmin, dmax = DMG_CL_MIN, DMG_CL_MAX
    else:
        dmin, dmax = [0]*12, [0]*12
    return {
        "id": sid, "vn": vn, "ko": ko, "kind": kind, "preset": preset,
        "rank": rank, "book_id": book_id, "clan": clan, "classes": classes or [], "req_lv": req_lv,
        "stype": stype, "usage": usage, "usage_vn": usage_vn,
        "target": target, "dist": dist, "radius": radius, "cd_ms": cd_ms, "cast_ms": cast_ms, "mp": mp,
        "dmin": dmin, "dmax": dmax, "state_kind": state_kind, "desc": desc,
    }

NEW_SKILLS = [
    # === Gói 1: 3 Hắc Long Huyết Lân (Rank 28..30) ===
    sk(8392, "Ám Đoạt Chân Khí", "암탈진기", "buff_atk", "buff_aura", rank=28, book_id=510,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=160, dmg_tier="none", state_kind="crit",
       desc="Kỹ năng Hắc Long (Rank 28): tăng chí mạng và áp chế chân khí đối thủ (tước hiệu ứng hỗ trợ)."),
    sk(8393, "Hắc Toả Toàn Sát", "흑쇄전살", "chi", "dark_slash", rank=29, book_id=511,
       stype=8, usage=5, usage_vn="Hoá khí công", target=2, dist=20.0, radius=4.0, cd_ms=26000, cast_ms=300, mp=150, dmg_tier="ds", state_kind="bleed",
       desc="Kỹ năng Hắc Long (Rank 29): phóng sát khí diện rộng gây xuất huyết và làm chậm kẻ địch."),
    sk(8394, "Ám Hắc Yên Vũ", "암흑연무", "buff_def", "buff_shield", rank=30, book_id=512,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=160, dmg_tier="none", state_kind="def",
       desc="Kỹ năng Hắc Long (Rank 30): màn sương hắc ám giảm sát thương nhận vào và tăng mạnh phòng thủ."),

    # === Gói 1: 10 Dark Soul Weapon Skills (Rank 32..41) ===
    # Ranks 32..40 (707..715) are authentic Chiêu thức kỹ (stype=4, usage=2, multi-hit PC Awaken combo, 0s CD, layered VFX)
    sk(707, "Thiên Nhật Lôi Kiếm", "천일뇌검", "dmg", "ds_sword_3", rank=32, book_id=513,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=3.5, radius=3.5, cd_ms=0, mp=25, dmg_tier="ds", state_kind="stun",
       desc="Tuyệt kỹ Dark Soul / Eclipse Kiếm (Rank 32, Chiêu thức kỹ 3 liên hoàn gốc Awaken): lôi kiếm kèm choáng."),
    sk(708, "Viêm Lôi Bạo Đao", "염뢰폭도", "dmg", "ds_saber_3", rank=33, book_id=514,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=3.5, radius=3.5, cd_ms=0, mp=25, dmg_tier="ds", state_kind="bleed",
       desc="Tuyệt kỹ Dark Soul / Eclipse Đao (Rank 33, Chiêu thức kỹ 3 liên hoàn gốc Awaken): viêm lôi gây xuất huyết nặng."),
    sk(709, "Diệt Viêm Chi Bổng", "멸염지봉", "dmg", "ds_staff_3", rank=34, book_id=515,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=3.5, radius=4.0, cd_ms=0, mp=25, dmg_tier="ds", state_kind="stun",
       desc="Tuyệt kỹ Dark Soul / Eclipse Bổng (Rank 34, Chiêu thức kỹ 3 liên hoàn gốc Awaken): quét hỏa diệm diện rộng."),
    sk(710, "Tử Hồn Phá Quyền", "자혼파권", "dmg", "ds_fist_3", rank=35, book_id=516,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=3.5, radius=3.0, cd_ms=0, mp=25, dmg_tier="ds", state_kind="silence",
       desc="Tuyệt kỹ Dark Soul / Eclipse Quyền (Rank 35, Chiêu thức kỹ 3 liên hoàn gốc Awaken): phá hồn kèm trầm mặc."),
    sk(711, "Tử Nguyệt Thiên Chủy", "자월천비", "dmg", "ds_dagger_3", rank=36, book_id=517,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=3.5, radius=3.0, cd_ms=0, mp=25, dmg_tier="ds", state_kind="bleed",
       desc="Tuyệt kỹ Dark Soul / Eclipse Đoản Kiếm (Rank 36, Chiêu thức kỹ 3 liên hoàn gốc Awaken): trảm kích chí mạng."),
    sk(712, "Ám Nhật Phá Phủ", "암일파부", "dmg", "ds_axe_3", rank=37, book_id=518,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=3.5, radius=4.0, cd_ms=0, mp=25, dmg_tier="ds", state_kind="stun",
       desc="Tuyệt kỹ Dark Soul / Eclipse Phủ (Rank 37, Chiêu thức kỹ 3 liên hoàn gốc Awaken): đập tan phòng tuyến địch."),
    sk(713, "Viêm Nhật Cuồng Thương", "염일광창", "dmg", "ds_spear_3", rank=39, book_id=519,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=4.5, radius=3.5, cd_ms=0, mp=25, dmg_tier="ds", state_kind="bleed",
       desc="Tuyệt kỹ Dark Soul / Eclipse Thương (Rank 39, Chiêu thức kỹ 3 liên hoàn gốc Awaken): xuyên thấu gây xuất huyết."),
    sk(714, "Liệt Hỏa Nhật Côn", "열화일곤", "dmg", "ds_mace_3", rank=40, book_id=520,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=4.5, radius=4.5, cd_ms=0, mp=25, dmg_tier="ds", state_kind="stun",
       desc="Tuyệt kỹ Dark Soul / Eclipse Côn (Rank 40, Chiêu thức kỹ 3 liên hoàn gốc Awaken): liệt hỏa càn quét diện rộng."),
    sk(715, "Tử Nguyệt Hồi Luân", "자월회륜", "dmg", "ds_ring_3", rank=38, book_id=521,
       stype=4, usage=2, usage_vn="Chiêu thức kỹ", dist=4.5, radius=4.0, cd_ms=0, mp=25, dmg_tier="ds", state_kind="bleed",
       desc="Tuyệt kỹ Dark Soul / Eclipse Luân (Rank 38, Chiêu thức kỹ 3 liên hoàn gốc Awaken): song hoàn xoáy diện rộng."),
    sk(716, "Viêm Minh Thiên Liệt Đạn", "염명천열탄", "chi", "ds_chi_1", rank=41, book_id=522,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=24.0, radius=4.5, cd_ms=2000, cast_ms=300, mp=40, dmg_tier="ds", state_kind="silence",
       desc="Tuyệt kỹ Dark Soul / Eclipse Cương (Rank 41, gốc Awaken): đạn khí công tầm xa hồi nhanh kèm trầm mặc."),

    # === Gói 1: 2 Đại chiêu AoE xóa buff (EXACT PC Awaken 18112 / 18113) ===
    sk(717, "Đoạt Hồn Tử Nguyệt Trảm", "탈혼자월참", "aoe", "ds_717_talhon", book_id=523,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=16.0, radius=6.0, cd_ms=28000, mp=160, dmg_tier="ds", state_kind="silence",
       desc="Đại chiêu trảm hồn diện rộng (gốc Awaken), gây sát thương lớn và phá giải hiệu ứng hỗ trợ đối thủ."),
    sk(718, "Thiên Phạt Kiếm Vũ", "천벌검우", "aoe", "ds_718_cheonbeol", book_id=524,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=18.0, radius=6.0, cd_ms=28000, mp=160, dmg_tier="ds", state_kind="stun",
       desc="Triệu hồi kiếm vũ thiên phạt càn quét kẻ địch diện rộng kèm choáng (gốc Awaken)."),

    # === Gói 3: 11 Tuyệt kỹ giang hồ (101..501, 701..706) ===
    sk(101, "Huyết Sát Phá Giáp Trảm", "혈살파갑참", "aoe", "saber_burst", book_id=525,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=16.0, radius=5.0, cd_ms=24000, mp=130, dmg_tier="jh", state_kind="bleed",
       desc="Tuyệt kỹ giang hồ: chém diện rộng gây xuất huyết và xuyên giáp."),
    sk(201, "Ám Ảnh Mê Hồn Chưởng", "암영미혼장", "chi", "palm_3", book_id=526,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=18.0, radius=5.0, cd_ms=24000, cast_ms=300, mp=135, dmg_tier="jh", state_kind="silence",
       desc="Tuyệt kỹ giang hồ: chưởng pháp mê hồn diện rộng kèm trầm mặc."),
    sk(301, "Thiên Lôi Phản Chấn Kích", "천뢰반진격", "aoe", "thunder_sw", book_id=527,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=16.0, radius=4.5, cd_ms=22000, mp=130, dmg_tier="jh", state_kind="stun",
       desc="Tuyệt kỹ giang hồ: đột kích thiên lôi gây choáng và sát thương lớn."),
    sk(401, "Lôi Đình Tê Liệt Quyết", "뇌정마비결", "chi", "chi_blast", book_id=528,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=5.0, cd_ms=26000, cast_ms=350, mp=145, dmg_tier="jh", state_kind="stun",
       desc="Tuyệt kỹ giang hồ: lôi đình diện rộng làm tê liệt kẻ địch."),
    sk(501, "Cửu Huyền Điểm Huyệt Trảm", "구현점혈참", "aoe", "dark_slash", book_id=529,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=16.0, radius=5.0, cd_ms=24000, mp=135, dmg_tier="jh", state_kind="stun",
       desc="Tuyệt kỹ giang hồ: kiếm ý điểm huyệt diện rộng kèm choáng."),
    sk(701, "Bá Vương Chấn Thiên Kích", "패왕진천격", "aoe", "axe_1", book_id=530,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=15.0, radius=5.5, cd_ms=26000, mp=140, dmg_tier="jh", state_kind="stun",
       desc="Vật lý AoE: chấn động bát phương gây choáng và suy giảm phòng thủ."),
    sk(702, "Bá Vương Chấn Thiên Quyết", "패왕진천결", "chi", "aoe_storm", book_id=531,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=5.5, cd_ms=26000, cast_ms=300, mp=150, dmg_tier="jh", state_kind="stun",
       desc="Khí công AoE: sóng khí bá vương gây choáng diện rộng."),
    sk(703, "Lăng Không Đoạt Mệnh Đột", "능공탈명돌", "dmg", "spear_1", book_id=532,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=18.0, radius=0.0, cd_ms=20000, mp=125, dmg_tier="jh", state_kind="bleed",
       desc="Vật lý đột kích: lao tới đoạt mệnh, gây xuất huyết và làm chậm."),
    sk(704, "Lăng Không Đoạt Mệnh Chỉ", "능공탈명지", "chi", "ring_burst", book_id=533,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=0.0, cd_ms=20000, cast_ms=250, mp=130, dmg_tier="jh", state_kind="silence",
       desc="Khí công đột kích: điểm huyệt tầm xa kèm trầm mặc."),
    sk(705, "Phá Ma Tịnh Hồn Trảm", "파마정혼참", "aoe", "sword_3b", book_id=534,
       stype=5, usage=10, usage_vn="Nhất kích kỹ", dist=16.0, radius=5.0, cd_ms=26000, mp=140, dmg_tier="jh", state_kind="silence",
       desc="Vật lý quét ngang: đánh bật kẻ địch phía trước và phá giải buff."),
    sk(706, "Phá Ma Tịnh Hồn Chưởng", "파마정혼장", "chi", "fist_1", book_id=535,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=18.0, radius=5.0, cd_ms=26000, cast_ms=300, mp=145, dmg_tier="jh", state_kind="silence",
       desc="Khí công quét ngang: chưởng lực tịnh hồn phá giải buff kẻ địch."),

    # === Gói 3: 6 Thần Chưởng Môn Phái (class=3, req Lv 145) ===
    sk(1216, "Ám Long Thần Chưởng", "암룡신장", "chi", "palm_3", clan=1, classes=[3], req_lv=145,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=4.0, cd_ms=24000, cast_ms=300, mp=150, dmg_tier="cl", state_kind="silence",
       desc="Thần chưởng Cái Bang: gây nội thương và trầm mặc kẻ địch."),
    sk(2227, "Tử Hà Thần Chưởng", "자하신장", "chi", "palm_3", clan=2, classes=[3], req_lv=145,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=4.0, cd_ms=24000, cast_ms=300, mp=150, dmg_tier="cl", state_kind="silence",
       desc="Thần chưởng Bí Cung: gây nội thương và trầm mặc kẻ địch."),
    sk(3220, "Thiên Phật Thần Chưởng", "천불신장", "chi", "palm_3", clan=3, classes=[3], req_lv=145,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=4.0, cd_ms=24000, cast_ms=300, mp=150, dmg_tier="cl", state_kind="silence",
       desc="Thần chưởng Thiếu Lâm: gây nội thương và trầm mặc kẻ địch."),
    sk(4220, "Lôi Lang Thần Chưởng", "뇌랑신장", "chi", "palm_3", clan=4, classes=[3], req_lv=145,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=4.0, cd_ms=24000, cast_ms=300, mp=150, dmg_tier="cl", state_kind="silence",
       desc="Thần chưởng Lục Lâm: gây nội thương và trầm mặc kẻ địch."),
    sk(5209, "Huyền Thiên Thần Chưởng", "현천신장", "chi", "palm_3", clan=5, classes=[3], req_lv=145,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=4.0, cd_ms=24000, cast_ms=300, mp=150, dmg_tier="cl", state_kind="silence",
       desc="Thần chưởng Võ Đang: gây nội thương và trầm mặc kẻ địch."),
    sk(6209, "Huyết Ma Thần Chưởng", "혈마신장", "chi", "palm_3", clan=6, classes=[3], req_lv=145,
       stype=8, usage=5, usage_vn="Hoá khí công", dist=20.0, radius=4.0, cd_ms=24000, cast_ms=300, mp=150, dmg_tier="cl", state_kind="silence",
       desc="Thần chưởng Ma Giáo: gây nội thương và trầm mặc kẻ địch."),

    # === Gói 3: 12 Võ công tầng cao / Hộ thể môn phái (req Lv 130..140) ===
    sk(1088, "Khai Đả Thần Công", "개타신공", "buff_def", "buff_tao", clan=1, classes=[4], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=140, dmg_tier="none", state_kind="def",
       desc="Hộ thể tầng cao Cái Bang: chuyển hóa sát thương, tăng mạnh phòng thủ."),
    sk(1089, "Quảng Khuyển Thần Công", "광견신공", "buff_atk", "buff_aura", clan=1, classes=[4], req_lv=140,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=145, dmg_tier="none", state_kind="crit",
       desc="Tuyệt học tầng cao Cái Bang: tăng vọt tỷ lệ chí mạng và uy lực."),
    sk(2047, "Thiên Nữ Hiện Thân", "천녀현신", "buff_atk", "buff_tao", clan=2, classes=[2], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=145, dmg_tier="none", state_kind="crit",
       desc="Tuyệt học tầng cao Bí Cung: uy nghi Thiên Nữ gia tăng chí mạng."),
    sk(2111, "Tang Quỷ Đại Pháp", "상귀대법", "buff_def", "buff_shield", clan=2, classes=[7], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=145, dmg_tier="none", state_kind="def",
       desc="Hộ thể tầng cao Bí Cung: triệu hồi âm khí gia tăng phòng thủ."),
    sk(2112, "Huyết Hồn Đại Pháp", "혈혼대법", "buff_atk", "buff_demon", clan=2, classes=[7], req_lv=140,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=150, dmg_tier="none", state_kind="crit",
       desc="Tuyệt học tầng cao Bí Cung: huyết hồn tăng mạnh chí mạng và công lực."),
    sk(3104, "Đa Văn Thiên Khí", "다문천기", "buff_def", "buff_tao", clan=3, classes=[4], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=145, dmg_tier="none", state_kind="def",
       desc="Hộ thể Thiếu Lâm: khí lực Đa Văn Thiên Vương tăng mạnh phòng thủ."),
    sk(3105, "Trì Quốc Thiên Khí", "지국천기", "buff_atk", "buff_aura", clan=3, classes=[4], req_lv=140,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=150, dmg_tier="none", state_kind="crit",
       desc="Hộ thể Thiếu Lâm: khí lực Trì Quốc Thiên Vương tăng chí mạng."),
    sk(4105, "Thanh Long Chi Thể", "청룡지체", "buff_def", "buff_shield", clan=4, classes=[8], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=150, dmg_tier="none", state_kind="def",
       desc="Hộ thể tầng cao Lục Lâm: thụy khí Thanh Long cường hóa thân thể."),
    sk(5107, "Thái Thanh Khí", "태청기", "buff_def", "buff_tao", clan=5, classes=[4], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=145, dmg_tier="none", state_kind="def",
       desc="Hộ thể tầng cao Võ Đang: khí tinh khiết Thái Thanh hộ thân."),
    sk(5108, "Đại La Cương Khí", "대라강기", "buff_atk", "buff_aura", clan=5, classes=[4], req_lv=140,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=150, dmg_tier="none", state_kind="crit",
       desc="Tuyệt học tầng cao Võ Đang: cương khí Đại La tăng mạnh uy lực."),
    sk(6107, "Bạch Ma Chi Thể", "백마지체", "buff_def", "buff_demon", clan=6, classes=[4], req_lv=135,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=150, dmg_tier="none", state_kind="def",
       desc="Hộ thể tầng cao Ma Giáo: hấp thu bạch ma khí gia tăng phòng thủ."),
    sk(6108, "Huyết Ma Chi Thể", "혈마지체", "buff_atk", "buff_demon", clan=6, classes=[4], req_lv=140,
       stype=11, usage=8, usage_vn="Nhất khí công", target=1, dist=0.0, cd_ms=180000, mp=155, dmg_tier="none", state_kind="crit",
       desc="Tuyệt học tầng cao Ma Giáo: hấp thu huyết ma khí tăng mạnh chí mạng."),

    # === Gói 3: 4 Thân pháp / Khinh công môn phái (class=0 -> ALL 4 trainers) ===
    sk(1006, "Vạn Lý Truy Phong Thân Pháp", "만리추풍신법", "lightfoot", "lf_arrow", clan=1, classes=[1, 2, 3, 4], req_lv=95,
       stype=3, usage=6, usage_vn="Vận khí công", target=1, dist=0.0, cd_ms=2000, mp=2, dmg_tier="none",
       desc="Khinh công cao cấp Cái Bang: chạy ngàn dặm như một cơn gió."),
    sk(2006, "Vô Ảnh Phiêu Hương Thân Pháp", "무영표향신법", "lightfoot", "lf_chungw", clan=2, classes=[1, 2, 3, 7], req_lv=95,
       stype=3, usage=6, usage_vn="Vận khí công", target=1, dist=0.0, cd_ms=2000, mp=2, dmg_tier="none",
       desc="Khinh công cao cấp Bí Cung: thân ảnh như hương thoảng qua gió."),
    sk(3006, "Kim Cương Bất Động", "금강부동", "lightfoot", "lf_overrun", clan=3, classes=[1, 2, 3, 4], req_lv=95,
       stype=3, usage=6, usage_vn="Vận khí công", target=1, dist=0.0, cd_ms=2000, mp=2, dmg_tier="none",
       desc="Thân pháp cao cấp Thiếu Lâm: bước đi vững như kim cương, tốc độ vượt trội."),
    sk(4006, "Côn Long Độ Hà", "곤룡도하", "lightfoot", "lf_arrow", clan=4, classes=[1, 2, 3, 8], req_lv=95,
       stype=3, usage=6, usage_vn="Vận khí công", target=1, dist=0.0, cd_ms=2000, mp=2, dmg_tier="none",
       desc="Khinh công cao cấp Lục Lâm: Côn Long vẫy đuôi, băng qua sông lớn."),
]

# Authentic PC Awaken weapon_skill.txt: BOTH [Dark Soul] Vạn Tượng (6121..6130) & [Eclipse] Minh Nhật (6131..6140)
# bind strictly to Ranks 32..41 (707..716) — NO invented Ranks 43..51!
DS_WEAPON_BINDINGS = [
    (6121, 32), (6122, 33), (6123, 34), (6124, 35), (6125, 36),
    (6126, 37), (6127, 39), (6128, 40), (6129, 38), (6130, 41),
    (6131, 32), (6132, 33), (6133, 34), (6134, 35), (6135, 36),
    (6136, 37), (6137, 39), (6138, 40), (6139, 38), (6140, 41),
]


def ta_str(d) -> str:
    s = d.m_Script
    return s if isinstance(s, str) else bytes(s).decode("utf-8", "replace")


def load_dp(guid: str) -> tuple:
    p = os.path.join(DATA, guid)
    env = UnityPy.load(p)
    obj = next(o for o in env.objects if o.type.name == "TextAsset")
    d = obj.read()
    return env, d, ta_str(d)


def save_dp(env, d, text: str, guid: str):
    p = os.path.join(DATA, guid)
    d.m_Script = text.encode("utf-8")
    d.save()
    with open(p, "wb") as f:
        f.write(env.file.save())
    print(f"  SAVED {guid} ({os.path.getsize(p):,} B)")


def upsert_item_icons(updates: dict[str, int]):
    ii_path = os.path.join(DATA, GUIDS["item_icons"])
    raw = open(ii_path, "rb").read()
    env = UnityPy.load(raw)
    obj = next(o for o in env.objects if o.type == ClassIDType.MonoBehaviour)
    b = bytes(obj.get_raw_data())
    p = 44
    n_spr = struct.unpack_from("<I", b, p)[0]
    hdr_end = 44 + 4 + 12 * n_spr
    p = hdr_end
    n_keys = struct.unpack_from("<I", b, p)[0]; p += 4
    keys = []
    for _ in range(n_keys):
        sl = struct.unpack_from("<I", b, p)[0]; p += 4
        keys.append(b[p : p + sl].decode("utf-8", "replace")); p += (sl + 3) & ~3
    n_vals = struct.unpack_from("<I", b, p)[0]; p += 4
    vals = list(struct.unpack_from(f"<{n_vals}i", b, p)); p += 4 * n_vals
    trailing = b[p:]
    kmap = {k: i for i, k in enumerate(keys)}
    added = 0
    for k, v in updates.items():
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
        if pad: out.extend(b"\x00" * pad)
    out.extend(struct.pack("<I", len(vals)))
    out.extend(struct.pack(f"<{len(vals)}i", *vals))
    out.extend(trailing)
    obj.set_raw_data(bytes(out))
    with open(ii_path, "wb") as f:
        f.write(obj.assets_file.save())
    print(f"  SAVED ItemIcons.asset (+{added} Book keys, total {len(keys)})")


def main():
    print("=== patch_3packs_skills.py ===")

    # 0. Load all valid clip names (with EXACT m_Name casing from bundles) AND VFX IDs from maps.json
    mj = json.load(open(MAPS_JSON, encoding="utf-8"))
    exact_clip_map: dict[str, str] = {}
    packs_dir = os.path.join(BASE, "assets", "packs")
    for fn in sorted(os.listdir(packs_dir)):
        if fn.startswith("data_skills") and fn.endswith(".bundle"):
            benv = UnityPy.load(os.path.join(packs_dir, fn))
            for o in benv.objects:
                if o.type.name == "AnimationClip":
                    nm = o.read_typetree()["m_Name"]
                    exact_clip_map[nm.lower()] = nm
    all_clips = set(exact_clip_map.keys())
    all_fx = set()
    for pk in mj["packs"]:
        nm = pk["name"]
        if "fx" in nm.lower() or "effect" in nm.lower():
            for a in pk.get("addr", []):
                all_fx.add(os.path.splitext(os.path.basename(a))[0].lower())
    print(f"Verified {len(all_clips)} AnimationClips (exact-case) in data_skills_0..7.bundle, {len(all_fx)} FX assets")

    # Verify every preset clip AND every fx_<id> exists!
    for pname, (ml, fl) in CLIP_PRESETS.items():
        for side, lst in (("M", ml), ("F", fl)):
            for e in lst:
                assert e["clip"].lower() in all_clips, f"Missing clip {e['clip']} in preset {pname} ({side})!"
                for v in e.get("vfx", []):
                    parts = v.split(";")
                    fid = parts[1] if len(parts) > 1 else parts[0]
                    assert f"fx_{fid}".lower() in all_fx, f"Missing fx_{fid} in preset {pname} ({side})!"
    print(f"Verified ALL {len(CLIP_PRESETS)} clip presets & VFX IDs exist in bundles!")

    new_ids = {s["id"] for s in NEW_SKILLS}
    new_ids_str = {str(i) for i in new_ids}

    # 1. weapon_skill (upsert K rows for 6121..6140 and R rows for ench=0..25 on custom ranks 15..41)
    env, d, txt = load_dp(GUIDS["weapon_skill"])
    ds_keys = {f"Weapon:{wid}" for wid, _ in DS_WEAPON_BINDINGS}
    lines = []
    existing_r = set()
    existing_k = set()
    rank_base_skill: dict[int, int] = {}
    for l in txt.splitlines():
        if not l.strip():
            continue
        p = l.split("\t")
        if p[0] == "K" and len(p) >= 4 and p[1] in ds_keys:
            continue
        # Rebuild Dark Soul Ranks 32..41 (slv=11 for ench=0..25), Rank 29 (exact PC 0..6), and drop invented Ranks >= 43!
        if p[0] == "R" and len(p) >= 4 and p[1].isdigit() and (32 <= int(p[1]) <= 41 or int(p[1]) == 29 or int(p[1]) > 42):
            continue
        lines.append(l)
        if p[0] == "R" and len(p) >= 4:
            rk_i, en_i = int(p[1]), int(p[2])
            existing_r.add((rk_i, en_i))
            if rk_i >= 15 and en_i == 1 and rk_i not in rank_base_skill:
                rank_base_skill[rk_i] = int(p[3])
        elif p[0] == "K" and len(p) >= 4:
            existing_k.add(p[1])
    r_add = k_add = 0
    for s in NEW_SKILLS:
        if s["rank"] is None:
            continue
        rk, sid = s["rank"], s["id"]
        rank_base_skill[rk] = sid
        for ench in range(0, 26):
            if (rk, ench) in existing_r:
                continue
            if 32 <= rk <= 41:
                slv = 11
            elif rk == 29:
                # Exact PC weapon_skill.txt Rank 29 (8393 흑쇄전살): 0..4->0, 5..9->1, 10..14->2, 15->3, 16->4, 17->5, 18+->6
                slv = 0 if ench <= 4 else (1 if ench <= 9 else (2 if ench <= 14 else (3 if ench == 15 else (4 if ench == 16 else (5 if ench == 17 else 6)))))
            else:
                slv = 0 if ench <= 6 else min(11, ench - 6)
            lines.append(f"R\t{rk}\t{ench}\t{sid}\t{slv}\t1")
            existing_r.add((rk, ench))
            r_add += 1
    # Also ensure ench=0 exists for earlier Awaken/custom ranks (15..41)
    for rk_i in range(15, 42):
        if (rk_i, 0) not in existing_r and rk_i in rank_base_skill:
            lines.append(f"R\t{rk_i}\t0\t{rank_base_skill[rk_i]}\t0\t1")
            existing_r.add((rk_i, 0))
            r_add += 1
    for wid, rk in DS_WEAPON_BINDINGS:
        uk = f"Weapon:{wid}"
        if uk in existing_k:
            continue
        lines.append(f"K\t{uk}\t0\t{rk}")
        existing_k.add(uk)
        k_add += 1
    save_dp(env, d, "\n".join(lines) + "\n", GUIDS["weapon_skill"])
    print(f"  weapon_skill: +{r_add} R rows, +{k_add} K rows")

    # 2. common_skills.tsv (15 Dark Soul/AoE + 11 Tuyệt kỹ giang hồ)
    env, d, txt = load_dp(GUIDS["common_skills.tsv"])
    cs_lines = txt.splitlines()
    out_cs = [cs_lines[0]] + [l for l in cs_lines[1:] if l.strip() and l.split("\t")[0] not in new_ids_str]
    cs_add = 0
    for s in NEW_SKILLS:
        if s["clan"] == 0:
            row = [str(s["id"]), s["vn"], s["ko"], str(s["stype"]), "", s["usage_vn"], "0"] + [""]*11 + [s["desc"]]
            assert len(row) == 19
            out_cs.append("\t".join(row))
            cs_add += 1
    save_dp(env, d, "\n".join(out_cs) + "\n", GUIDS["common_skills.tsv"])
    print(f"  common_skills.tsv: +{cs_add} rows")

    # 3. skill_runtime_v2 (48 new skills + FIX 9020 to REAL hs_w_mv_arrow_{m,w}_sh_02/03/04!)
    env, d, txt = load_dp(GUIDS["skill_runtime_v2"])
    sr2 = json.loads(txt)
    sr2_sk = [x for x in sr2["skills"] if x.get("skillId") not in new_ids]
    zeros12 = [0] * 12
    # Fix 9020 in-place
    fixed_9020 = 0
    for x in sr2_sk:
        if x.get("skillId") == 9020:
            x["main"] = CLIP_PRESETS["lf_arrow"][0 if x["gender"] == "Male" else 1]
            x["lvDmgMin"] = [2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5]
            fixed_9020 += 1
    assert fixed_9020 == 2, f"Expected 2 entries for 9020 in skill_runtime_v2, got {fixed_9020}"
    for s in NEW_SKILLS:
        m_main, f_main = CLIP_PRESETS[s["preset"]]
        is_lf = s["kind"] == "lightfoot"
        eff_s = BUFF_DUR if s["kind"].startswith("buff") else zeros12
        cds = LF_CDS if is_lf else [s["cd_ms"]] * 12
        mps = LF_MPS if is_lf else [s["mp"]] * 12
        for gender, main_list in (("Male", m_main), ("Female", f_main)):
            sr2_sk.append({
                "key": f"{gender}_{s['id']}", "gender": gender, "skillId": s["id"],
                "vn": s["vn"], "ko": s["ko"],
                "stypeId": s["stype"], "stypeVn": "Khinh công" if is_lf else "",
                "usageId": s["usage"], "usageVn": s["usage_vn"],
                "weaponGroup": -1, "weaponType": 0, "requiredLevel": s["req_lv"],
                "distance": s["dist"], "radius": s["radius"], "fx44": 0,
                "stateVfx": [223] if s["kind"].startswith("buff") else [],
                "lvDmgMin": s["dmin"], "lvDmgMax": s["dmax"], "lvMp": mps,
                "lvCastMs": [s["cast_ms"]] * 12,
                "lvDelayMs": [100, 100, 200, 200, 300, 300, 300, 300, 300, 300, 300, 300] if s["usage"] == 2 else zeros12,
                "lvCooldownMs": cds,
                "lvEffTimeS": eff_s, "lvAtkRating": zeros12,
                "main": main_list, "variant1": [], "variant2": [], "stance": [],
            })
    # Canonicalize ALL phase clip names across sr2_sk to exact bundle m_Name casing
    case_fixed = 0
    for x in sr2_sk:
        for grp in ("main", "variant1", "variant2", "stance"):
            for ph in x.get(grp, []):
                cn = ph.get("clip", "")
                if cn and cn.lower() in exact_clip_map:
                    canon = exact_clip_map[cn.lower()]
                    if canon != cn:
                        ph["clip"] = canon
                        case_fixed += 1
        if 707 <= int(x.get("skillId", 0)) <= 716:
            for ph in x.get("main", []):
                cn = ph.get("clip", "")
                assert cn in exact_clip_map.values(), f"Non-exact clip {cn} on DS skill {x.get('skillId')} ({x.get('gender')})!"
                assert "a1_a" not in cn.lower(), f"Placeholder clip {cn} on DS skill {x.get('skillId')} ({x.get('gender')})!"
    print(f"  skill_runtime_v2: canonicalized {case_fixed} clip names to exact bundle casing (0 DS placeholders/mismatches)")
    sr2["skills"] = sr2_sk
    save_dp(env, d, json.dumps(sr2, ensure_ascii=False, separators=(",", ":")), GUIDS["skill_runtime_v2"])
    print(f"  skill_runtime_v2: fixed 9020 (hs_w_mv_arrow_*) + added {len(NEW_SKILLS)*2} M+F entries (total {len(sr2_sk)})")

    # 4. skill_data.tsv
    env, d, txt = load_dp(GUIDS["skill_data.tsv"])
    sd_lines = txt.splitlines()
    out_sd = [sd_lines[0]] + [l for l in sd_lines[1:] if l.split("\t")[0] not in new_ids_str]
    sd_add = 0
    for s in NEW_SKILLS:
        sid = str(s["id"])
        clan_lbl = "đặc biệt/sự kiện" if s["clan"] == 0 else CLAN_INFO[s["clan"]][1]
        for lv in range(12):
            if s["kind"] == "buff_atk":
                row = [sid, s["ko"], s["vn"], clan_lbl, "0", "0", "1", "0", "0.0", "1", str(s["stype"]), "88", "12",
                       "eff_time|eff_value_1", str(lv), "0", "0", str(s["mp"]), "0", "0", "0", "0",
                       str(BUFF_DUR[lv]), str(BUFF_CRIT[lv]), "", "", "", ""]
            elif s["kind"] == "buff_def":
                row = [sid, s["ko"], s["vn"], clan_lbl, "0", "0", "1", "0", "0.0", "1", str(s["stype"]), "88", "12",
                       "eff_time|eff_value_1|eff_value_2", str(lv), "0", "0", str(s["mp"]), "0", "0", "0", "0",
                       str(BUFF_DUR[lv]), str(BUFF_DEF[lv]), "", str(BUFF_DEF[lv]), "", ""]
            elif s["kind"] == "lightfoot":
                row = [sid, s["ko"], s["vn"], clan_lbl, "0", "0", "0", "0", "0.0", "1", "3", "68", "12",
                       "cost_force", str(lv), "0", "0", str(LF_MPS[lv]), "0", "0", "0", "0",
                       "18053", "", "", "", "", ""]
            else:
                row = [sid, s["ko"], s["vn"], clan_lbl, "1", "0", "0", "0", f"{s['dist']:.1f}", "2", str(s["stype"]), "76", "12",
                       "min_attack_damage|max_attack_damage|add_count_1", str(lv), str(s["dmin"][lv]), str(s["dmax"][lv]), str(s["mp"]), "0", "0", "0", "0",
                       "0", "", "", "", "", ""]
            assert len(row) == 28
            out_sd.append("\t".join(row))
            sd_add += 1
    save_dp(env, d, "\n".join(out_sd) + "\n", GUIDS["skill_data.tsv"])
    print(f"  skill_data.tsv: +{sd_add} rows (48 skills x 12 lv)")

    # 5. skill_tip.tsv
    env, d, txt = load_dp(GUIDS["skill_tip.tsv"])
    st_lines = txt.splitlines()
    out_st = [st_lines[0]] + [l for l in st_lines[1:] if l.strip() and l.split("\t")[0] not in new_ids_str]
    for s in NEW_SKILLS:
        is_buff = s["kind"].startswith("buff")
        clan_lbl = CLAN_INFO[s["clan"]][1]
        r = (str(s["id"]), s["vn"], s["desc"], str(s["usage"]), clan_lbl, s["usage_vn"],
             "Tất cả vũ khí", "Tất cả vũ khí", "  (Võ)", "", "",
             "Cần tu luyện.(Nơi luyện khí công)" if is_buff else "",
             "853" if (is_buff or s["kind"] == "lightfoot") else "",
             f"Yêu cầu Cấp {s['req_lv']}" if s["req_lv"] else "Yêu cầu Vô đạt 0 thành",
             "Yêu cầu tổng cộng 0", "Mức đóng góp 0", "", "", "", "", "")
        assert len(r) == 21
        out_st.append("\t".join(r))
    save_dp(env, d, "\n".join(out_st) + "\n", GUIDS["skill_tip.tsv"])

    # 6. skill_tip_steps.tsv
    env, d, txt = load_dp(GUIDS["skill_tip_steps"])
    sts_lines = txt.splitlines()
    out_sts = [sts_lines[0]] + [l for l in sts_lines[1:] if l.split("\t")[0] not in new_ids_str]
    for s in NEW_SKILLS:
        sid = str(s["id"])
        cd_s = s["cd_ms"] / 1000.0
        cd_txt = "Thi triển ngay" if s["cd_ms"] == 0 else (f"Có thể thi triển lại sau {int(cd_s // 60)} phút" if cd_s >= 60 else f"Thi triển lại sau {cd_s:.1f} giây")
        cast_txt = "Thi triển ngay" if s["cast_ms"] == 0 else f"Thời gian thi triển {s['cast_ms']/1000.0:.1f} giây"
        for lv in range(12):
            if s["kind"] == "buff_atk":
                desc = f"Tăng cơ hội ra đòn chí mạng {BUFF_CRIT[lv]}/10000 trong {BUFF_DUR[lv]} giây."
                rng = ""
            elif s["kind"] == "buff_def":
                desc = f"Tăng {BUFF_DEF[lv]} Phòng thủ Vật lý & Khí công trong {BUFF_DUR[lv]} giây."
                rng = ""
            elif s["kind"] == "lightfoot":
                spd_ms = LF_CL_MS[lv] * 1000.0
                cd_l = LF_CDS[lv] / 1000.0
                out_sts.append(f"{sid}\t{lv}\tNội công {LF_MPS[lv]}\tThi triển ngay\tThi triển lại sau {cd_l:.1f} giây\tThi triển lại sau {cd_l:.1f} giây\t\t\tKhinh công cao cấp: tốc độ lướt {spd_ms:.1f} m/s.")
                continue
            else:
                fx_txt = {"bleed": " và xuất huyết.", "stun": " và choáng 2 giây.", "silence": " và trầm mặc."}.get(s["state_kind"], ".")
                rng_txt = f" (bán kính {s['radius']:.1f}m)" if s["radius"] > 0 else ""
                desc = f"Gây {s['dmin'][lv]}~{s['dmax'][lv]} sát thương{rng_txt}{fx_txt}"
                rng = f"Cự ly hiệu quả {s['dist']:.1f}"
            out_sts.append(f"{sid}\t{lv}\tNội công {s['mp']}\t{cast_txt}\t{cd_txt}\t{cd_txt}\t{rng}\t\t{desc}")
    save_dp(env, d, "\n".join(out_sts) + "\n", GUIDS["skill_tip_steps"])

    # 7. skill_target.tsv & skill_aoe_rt.tsv
    env, d, txt = load_dp(GUIDS["skill_target.tsv"])
    tl = txt.splitlines()
    seen_t = {l.split("\t")[0] for l in tl if l and not l.startswith("#")}
    for s in NEW_SKILLS:
        if str(s["id"]) not in seen_t:
            tl.append(f"{s['id']}\t{s['target']}")
            seen_t.add(str(s["id"]))
    save_dp(env, d, "\n".join(tl) + "\n", GUIDS["skill_target.tsv"])

    env, d, txt = load_dp(GUIDS["skill_aoe_rt.tsv"])
    al = txt.splitlines()
    seen_a = {l.split("\t")[0] for l in al if l and not l.startswith("#")}
    for s in NEW_SKILLS:
        if str(s["id"]) not in seen_a:
            kn = 3 if s["target"] == 1 else (1 if s["radius"] > 0 else 2)
            al.append(f"{s['id']}\t0\t{s['target']}\t{kn}\t{s['radius']:.2f}\t")
            seen_a.add(str(s["id"]))
    save_dp(env, d, "\n".join(al) + "\n", GUIDS["skill_aoe_rt.tsv"])

    # 8. skill_weapon
    env, d, txt = load_dp(GUIDS["skill_weapon"])
    sw = json.loads(txt)
    seen_sw = {x.get("id") for x in sw["skills"]}
    for s in NEW_SKILLS:
        if s["id"] not in seen_sw:
            sw["skills"].append({"id": s["id"], "g": -1, "t": 0, "n": "Tất cả vũ khí"})
            seen_sw.add(s["id"])
    save_dp(env, d, json.dumps(sw, ensure_ascii=False, separators=(",", ":")), GUIDS["skill_weapon"])

    # 9. states_all
    env, d, txt = load_dp(GUIDS["states_all"])
    sa = json.loads(txt)
    sa_sk = [x for x in sa["skills"] if x.get("id") not in new_ids]
    sa_st = [x for x in sa["skillTypes"] if x.get("id") not in new_ids]
    for s in NEW_SKILLS:
        sid = s["id"]
        sect = CLAN_INFO[s["clan"]][0]
        if s["kind"] == "lightfoot":
            sa_st.append({"id": sid, "usage": s["usage"], "stype": s["stype"], "vn": s["vn"], "stypeVn": "Khinh công"})
            continue
        if s["kind"] == "buff_atk":
            lvs = [{"lv": lv, "eff": BUFF_DUR[lv], "a": [{"s": 23, "p": 100, "v": BUFF_CRIT[lv]}], "b": []} for lv in range(12)]
        elif s["kind"] == "buff_def":
            lvs = [{"lv": lv, "eff": BUFF_DUR[lv], "a": [{"s": 147, "p": 100, "v": BUFF_DEF[lv]}], "b": []} for lv in range(12)]
        elif s["state_kind"] == "bleed":
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": [{"s": 1517, "p": 100, "v": BLEED_VAL[lv], "t": 9}]} for lv in range(12)]
        elif s["state_kind"] == "stun":
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": [{"s": 1502, "p": 100, "v": 0, "t": 2}]} for lv in range(12)]
        elif s["state_kind"] == "silence":
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": [{"s": 1502, "p": 100, "v": 0, "t": 3}]} for lv in range(12)]
        else:
            lvs = [{"lv": lv, "eff": 0, "a": [], "b": []} for lv in range(12)]
        sa_sk.append({
            "id": sid, "sect": sect, "vn": s["vn"],
            "usage": s["usage"], "target": s["target"],
            "kind07": 3 if s["target"] == 1 else 2, "reqCond": 0, "levels": lvs,
        })
        sa_st.append({"id": sid, "usage": s["usage"], "stype": s["stype"], "vn": s["vn"], "stypeVn": ""})
    sa["skills"] = sa_sk
    sa["skillTypes"] = sa_st
    save_dp(env, d, json.dumps(sa, ensure_ascii=False, separators=(",", ":")), GUIDS["states_all"])

    # 10. khinh_speed (4 new clan lightfoots: 1006, 2006, 3006, 4006)
    env, d, txt = load_dp(GUIDS["khinh_speed"])
    ks = json.loads(txt)
    lf_new_ids = {1006, 2006, 3006, 4006}
    ks["skills"] = [x for x in ks["skills"] if x.get("id") not in lf_new_ids]
    for lid in sorted(lf_new_ids):
        ks["skills"].append({"id": lid, "ms": LF_CL_MS})
    save_dp(env, d, json.dumps(ks, ensure_ascii=False, separators=(",", ":")), GUIDS["khinh_speed"])

    # 11. skill_learn_rt & skill_exp for 22 new clan skills
    clan_skills = [s for s in NEW_SKILLS if s["clan"] > 0]
    env, d, txt = load_dp(GUIDS["skill_learn_rt"])
    lr_lines = [l for l in txt.splitlines() if l.strip()]
    seen_lr = {int(l.split("\t")[0]) for l in lr_lines if l.split("\t")[0].isdigit()}
    for s in clan_skills:
        if s["id"] not in seen_lr:
            cls_str = ";".join(str(c) for c in s["classes"])
            lr_lines.append(f"{s['id']}\t{s['clan']}\t{cls_str}\t0")
            seen_lr.add(s["id"])
    save_dp(env, d, "\n".join(lr_lines) + "\n", GUIDS["skill_learn_rt"])

    # 11b. Patch skill_exp for ALL custom/special/Dark Soul/Tuyệt kỹ/Kỳ Lân/Khinh công + 22 clan skills
    NEED_ATK = [120, 220, 360, 550, 800, 1100, 1500, 2000, 2600, 3400, 4400, 0]
    NEED_BUF = [60, 110, 180, 270, 380, 520, 700, 920, 1200, 1550, 2000, 0]
    NEED_LF  = [40, 80, 130, 200, 290, 400, 540, 720, 950, 1250, 1600, 0]
    REQ_ZERO = [0] * 12

    def pick_need(usage_id: int) -> list[int]:
        if usage_id == 6:
            return list(NEED_LF)
        if usage_id == 8:
            return list(NEED_BUF)
        return list(NEED_ATK)

    # Gather usageId for all custom/special/older skills from skill_runtime_v2
    sr2_usage = {int(x["skillId"]): int(x.get("usageId", 10)) for x in sr2_sk}
    all_exp_targets = sorted(
        {s["id"] for s in NEW_SKILLS}
        | {8390, 8391, 8395}
        | {9000, 9001, 9002, 9003, 9004, 9005, 9006, 9009, 9011, 9014, 9015, 9016, 9017, 9018, 9020}
    )

    env, d, txt = load_dp(GUIDS["skill_exp"])
    se = json.loads(txt)
    se_by_id = {int(x["id"]): x for x in se["skills"]}
    se_upd = 0
    for sid in all_exp_targets:
        u = sr2_usage.get(sid, 10)
        entry = {
            "id": sid, "usage": u,
            "need": pick_need(u),
            "req": list(REQ_ZERO),
            "maxByExp": 11,
        }
        if sid in se_by_id:
            se_by_id[sid].update(entry)
        else:
            se["skills"].append(entry)
            se_by_id[sid] = entry
        se_upd += 1
    save_dp(env, d, json.dumps(se, ensure_ascii=False, separators=(",", ":")), GUIDS["skill_exp"])
    print(f"  skill_exp: upserted {se_upd} skills (maxByExp=11, req=0, 1..12 thành)")

    # Extract & patch the 3 clan skill_exp_* files whose stock entries had need=[0,..] / maxByExp=1
    dp_path = os.path.join(BASE, "assets", "bin", "data_pack.bin")
    with open(dp_path, "rb") as df:
        df.read(8)
        dp_cnt, dp_psz = struct.unpack("<II", df.read(8))
        dp_ents = df.read(dp_cnt * 24)
        dp_pool = df.read(dp_psz)
    dp_idx = {}
    for i in range(dp_cnt):
        off, sz, noff, nlen = struct.unpack_from("<QQII", dp_ents, i * 24)
        dp_idx[dp_pool[noff:noff+nlen].decode("utf-8", "replace")] = (off, sz)

    CLAN_EXP_FIX = [
        ("c84033247ed90dc42b165f5a9f81472c", "skill_exp_caibang",  {1006, 1088, 1089, 1216}),
        ("ce9e1bedf53248747a8018a926143742", "skill_exp_bicung",   {2006, 2047, 2111, 2112, 2227}),
        ("0c4904677712b2b43b5870293f5386de", "skill_exp_thieulam", {3006, 3104, 3105, 3220}),
    ]
    for cg, cname, target_ids in CLAN_EXP_FIX:
        cpath = os.path.join(DATA, cg)
        if not os.path.isfile(cpath):
            off, sz = dp_idx[f"bin/Data/{cg}"]
            with open(dp_path, "rb") as df:
                df.seek(off)
                with open(cpath, "wb") as out_f:
                    out_f.write(df.read(sz))
        c_env, c_d, c_txt = load_dp(cg)
        c_js = json.loads(c_txt)
        c_by = {int(x["id"]): x for x in c_js["skills"]}
        c_upd = 0
        for sid in sorted(target_ids):
            u = sr2_usage.get(sid, int(c_by[sid].get("usage", 8)) if sid in c_by else 8)
            entry = {
                "id": sid, "usage": u,
                "need": pick_need(u),
                "req": list(REQ_ZERO),
                "maxByExp": 11,
            }
            if sid in c_by:
                c_by[sid].update(entry)
            else:
                c_js["skills"].append(entry)
                c_by[sid] = entry
            c_upd += 1
        save_dp(c_env, c_d, json.dumps(c_js, ensure_ascii=False, separators=(",", ":")), cg)
        print(f"  {cname} ({cg}): fixed {c_upd} skills")

    # 12. All 6 clan *_npc_roles & *_npc_shop
    for cl, (rk, rg, sk_key, sg, tmap) in CLAN_TEACHERS.items():
        cl_list = [s for s in clan_skills if s["clan"] == cl]
        # roles
        env_r, d_r, txt_r = load_dp(rg)
        rjs = json.loads(txt_r)
        by_npc = {n["id"]: n for n in rjs.get("npcs", [])}
        r_add = 0
        for s in cl_list:
            for cid in s["classes"]:
                nid, lidx = tmap[cid]
                npc = by_npc[nid]
                tr = next(r for r in npc["roles"] if r.get("class_idx") == 17)
                lst = tr["lists"][lidx]["entries"]
                if not any(len(e) >= 2 and e[1] == s["id"] for e in lst):
                    lst.append([0, s["id"]])
                    r_add += 1
        save_dp(env_r, d_r, json.dumps(rjs, ensure_ascii=False, indent=1), rg)
        # shop (read by OpenSkillTeach!)
        env_s, d_s, txt_s = load_dp(sg)
        sjs = json.loads(txt_s)
        lists_by_uid = {int(l["uid"]): l for l in sjs.get("lists", []) if int(l.get("role", -1)) == 17}
        sh_add = 0
        for s in cl_list:
            for cid in s["classes"]:
                nid, _ = tmap[cid]
                lst = lists_by_uid[nid]
                ents = lst.setdefault("entries", [])
                if any(e.get("kind") == "skill" and int(e.get("id", 0)) == s["id"] for e in ents):
                    continue
                last = ents[-1] if ents else {}
                ents.append({
                    "kind": "skill", "id": s["id"], "name": s["vn"], "name_kr": s["ko"],
                    "req": s["req_lv"], "price": max(1000, s["req_lv"] * 50),
                    "pre1": 0, "pre2": 0,
                    "branch": last.get("branch", ""), "list": last.get("list", ""),
                })
                sh_add += 1
        save_dp(env_s, d_s, json.dumps(sjs, ensure_ascii=False, indent=1), sg)
        print(f"  {CLAN_INFO[cl][1]}: roles=+{r_add}, shop=+{sh_add}")

    # 13. Append 26 Learnable Skill Books (Book:510..535) to item_db_unity.tsv, shared_text_0.bundle, maps.json, ItemIcons.asset
    books = [s for s in NEW_SKILLS if s["book_id"] is not None]
    assert len(books) == 26
    book_ids = {s["book_id"] for s in books}
    tsv_lines = open(ITEM_DB_TSV, encoding="utf-8").read().splitlines()
    hdr = tsv_lines[0]
    kept = [l for l in tsv_lines[1:] if not (l.split("\t")[0] == "Book" and l.split("\t")[1].isdigit() and int(l.split("\t")[1]) in book_ids)]
    for s in sorted(books, key=lambda x: x["book_id"]):
        bid = s["book_id"]
        row = [
            "Book", str(bid), f"Bí Kíp: {s['vn']}", "", "", "80000", "16000", "gold",
            "", "", "", "", "", "", "", "", "", "348", "0", "0",
            f"Học tuyệt kỹ [{s['vn']}] (ID {s['id']}). {s['desc']}", "", "", "", "",
        ]
        assert len(row) == 25
        kept.append("\t".join(row))
    new_tsv = "\n".join([hdr] + kept) + "\n"
    with open(ITEM_DB_TSV, "w", encoding="utf-8") as f:
        f.write(new_tsv)
    print(f"  SAVED item_db_unity.tsv (+{len(books)} Books 510..535)")

    st_env = UnityPy.load(SHARED_TEXT_BUNDLE)
    st_sf = next(v for k, v in st_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    for o in st_env.objects:
        if o.type.name == "TextAsset":
            dd = o.read()
            if "item_db" in dd.m_Name.lower():
                dd.m_Script = new_tsv.encode("utf-8")
                dd.save()
                break
    st_sf.objects = dict(sorted(st_sf.objects.items(), key=lambda kv: kv[0]))
    st_bytes = st_env.file.save(packer="lz4")
    with open(SHARED_TEXT_BUNDLE, "wb") as f:
        f.write(st_bytes)
    mj = json.load(open(MAPS_JSON, encoding="utf-8"))
    md5 = hashlib.md5(st_bytes).hexdigest()
    for pk in mj["packs"]:
        if pk["name"] == "shared_text_0":
            pk["md5"] = md5
            pk["size"] = len(st_bytes)
            break
    with open(MAPS_JSON, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, separators=(",", ":"))
    print(f"  SAVED shared_text_0.bundle ({len(st_bytes):,} B, md5={md5}) & updated maps.json")

    upsert_item_icons({f"Book:{s['book_id']}": 348 for s in books})

    # 14. Dump complete list of ALL new clan skills (PH + Awaken 22!) from *_npc_shop for user testing
    out_txt = os.path.join(ROOT, "temp", "all_new_skills_list.txt")
    os.makedirs(os.path.dirname(out_txt), exist_ok=True)
    new_clan_ids = {s["id"] for s in clan_skills}
    with open(out_txt, "w", encoding="utf-8") as out:
        for cl, (_rk, _rg, _sk, sg, tmap) in CLAN_TEACHERS.items():
            out.write(f"\n=== {CLAN_INFO[cl][1]} (clan={cl}) ===\n")
            _, _, txt_s = load_dp(sg)
            sjs = json.loads(txt_s)
            lists_by_uid = {int(l["uid"]): l for l in sjs.get("lists", []) if int(l.get("role", -1)) == 17}
            inv_tmap = {nid: cid for cid, (nid, _) in tmap.items()}
            for nid, lst in sorted(lists_by_uid.items()):
                cid = inv_tmap.get(nid, -1)
                ents = [e for e in lst.get("entries", []) if e.get("kind") == "skill"]
                # PH skills + our 22 new Awaken skills have id in new_clan_ids OR >= 1000 with high req / x200+
                ph_or_new = [e for e in ents if int(e["id"]) in new_clan_ids or (int(e["id"]) % 1000 >= 140)]
                out.write(f"  Class {cid} (NPC {nid}): {len(ph_or_new)} new/high skills\n")
                for e in sorted(ph_or_new, key=lambda x: (int(x["req"]), int(x["id"]))):
                    tag = "NEW" if int(e["id"]) in new_clan_ids else "PH "
                    out.write(f"    [{tag}] id={e['id']} Lv.{e['req']:3d}  {e['name']}\n")
    print(f"  Wrote audit list -> {out_txt}")
    print("\nALL 48 NEW SKILLS + 9020 ARROW FIX + 26 BOOKS COMPLETE!")


if __name__ == "__main__":
    main()
