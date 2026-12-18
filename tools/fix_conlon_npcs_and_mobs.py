#!/usr/bin/env python3
"""
Fix Côn Lôn Sơn (ConLon_Play, zoneKey="ox"):
  1. Clean NPC names, titles, icons (job), non-empty greetings, and dialogue
     fields in BOTH ox_npc_texts (804d531ee94c39d43a8087c9f2380bab) and
     map_conlon_play.bundle.
  2. Write ox_npc_texts, ox_npc_shop (bc898108ca23494499817c3eafda048d), and
     ox_npc_roles.json with indent=1 + CRLF so NineD.Npc.NpcData.LoadTexts()
     regex `"(\d+)":\s*\{(.*?)\n \}` matches all 102 NPCs, AND set
     ox_npc_roles.json `job = texts.job + 1` (1-based).
  3. Graft authentic native URP TPL_* 3D visuals from shared_chars_0..7.bundle +
     shared_env_0..7.bundle (and map_huyetsabinh_play.bundle for 9-tail fox)
     by monsterId while preserving root GO/Transform/MonoBehaviour PathIDs.
"""
import copy
import glob
import hashlib
import json
import os
import re
import struct
import sys

import UnityPy
from UnityPy.enums import ClassIDType

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cook_map_from_103 import (  # noqa: E402
    IdAllocator,
    collect_subtree_ids,
    find_subfiles,
    make_pptr,
    save_tree_live,
    save_unityfs_chunked_lz4hc,
)

DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
PACKS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
CONLON_BUNDLE = os.path.join(PACKS_DIR, "map_conlon_play.bundle")
MAPS_JSON_PATH = os.path.join(PACKS_DIR, "maps.json")

GUID_OX_SHOP = "bc898108ca23494499817c3eafda048d"
GUID_OX_TEXTS = "804d531ee94c39d43a8087c9f2380bab"
GUID_NURAN_ROLES = "6d5b537cd4bb3b749a854c1f8d6f0f7b"
GUID_NURAN_SHOP = "b0c25fa031ba45e44b5926992b44be2f"

# Exact NPC name / title / icon-job / greet / bye cleanup across Côn Lôn Sơn
NPC_CLEANUP = {
    # Thảo Dược Thôn
    26003: {"name": "Dương Nhân Hy", "title": "Tửu điếm Thảo Dược Thôn", "job": 0},
    26004: {"name": "Phong Danh Thạch", "title": "Khách điếm Thảo Dược Thôn", "job": 3},
    26005: {"name": "Danh Phúc Tinh", "title": "Chủ nhân Thiết điếm Thảo Dược Thôn", "job": 7},
    26006: {"name": "Kim Thái Lôi", "title": "Tiêu cục tổng quản Thảo Dược Thôn", "job": 4},
    26007: {"name": "Sinh Đáng Huy", "title": "Chủ nhân Thương phòng Thảo Dược Thôn", "job": 6},
    26008: {"name": "Tiên Bộ Linh", "title": "Chủ nhân Y trang Thảo Dược Thôn", "job": 1},
    26009: {"name": "Hồ Tử Vương", "title": "Dược thương Thảo Dược Thôn", "job": 5},
    26010: {"name": "Vô Danh Lão Nhân", "title": "Ẩn cư cao thủ Thảo Dược Thôn", "job": 18},
    26011: {
        "name": "Hân Nghiên Đình",
        "title": "Thương nhân chế luyện nguyên liệu Thảo Dược Thôn",
        "job": 19,
        "bye": "Hẹn gặp lại đại hiệp.",
    },
    # Đường / Đỉnh & non-empty greet_short fixes
    26012: {"greet_short": ["Chuyện ở đây thật khiến người ta đau đầu..."]},
    26015: {
        "name": "Biển chỉ đường cũ",
        "title": "Bia đá cổ",
        "job": 8,
        "greet_short": ["Tấm bia gỗ đã mục nát theo năm tháng..."],
    },
    # Đảng Đạo Tiên Thôn
    26020: {"name": "Nhiêu Quang", "title": "Tửu điếm Đảng Đạo Tiên Thôn", "job": 0},
    26021: {"name": "Hổ Minh Liên", "title": "Khách điếm Đảng Đạo Tiên Thôn", "job": 3},
    26022: {"name": "Văn Sinh Lôi", "title": "Thiết điếm Đảng Đạo Tiên Thôn", "job": 7},
    26023: {"name": "Thạch Nam Gia", "title": "Tiêu cục tổng quản Đảng Đạo Tiên Thôn", "job": 4},
    26024: {"name": "Di Kha Đông", "title": "Chủ nhân Thương phòng Đảng Đạo Tiên Thôn", "job": 6},
    26025: {"name": "Liêu Sơn Nhung", "title": "Chủ nhân Y trang Đảng Đạo Tiên Thôn", "job": 1},
    26026: {"name": "Giang Lôi Hồng", "title": "Thầy thuốc Đảng Đạo Tiên Thôn", "job": 5},
    26027: {"name": "Vô Danh Lão Nhân", "title": "Ẩn cư cao thủ Đảng Đạo Tiên Thôn", "job": 18},
    26028: {"name": "Trân Nhã Tịnh", "title": "Thương nhân chế luyện nguyên liệu Đảng Đạo Tiên Thôn", "job": 19},
    26031: {"greet_short": ["Bức tượng Phật cổ trầm mặc giữa núi rừng Côn Lôn."]},
    # Đông Đạo Thiên Đường
    26038: {"name": "Hoàng Kim Khắc", "title": "Thiết điếm Đông Đạo Thiên Đường", "job": 7},
    26039: {"name": "Vi Liên Diệp", "title": "Khách điếm Đông Đạo Thiên Đường", "job": 3},
    26040: {"name": "Phạm Lực", "title": "Tiêu cục tổng quản Đông Đạo Thiên Đường", "job": 4},
    26041: {"name": "Linh Tử Kỳ", "title": "Y trang Đông Đạo Thiên Đường", "job": 1},
    26042: {"name": "Cao Bá Lỗ", "title": "Thương phòng Đông Đạo Thiên Đường", "job": 6},
    26043: {"name": "Nguyệt Nữ Kim Thi", "title": "Tửu điếm Đông Đạo Thiên Đường", "job": 0},
    26044: {"name": "Sa Vũ Hoắc Nguyên", "title": "Y phòng Đông Đạo Thiên Đường", "job": 5},
    26051: {"title": "Hỏa Hộ Pháp Đông Đạo Thiên Đường"},
    26060: {"title": "Đông Đạo Thiên Đường cao thủ"},
    # Thiên Đường Thiên Môn
    26084: {"title": "Thiên Đường Thiên Môn cao thủ"},
    26085: {"name": "Ngụy Anh Kiệt", "title": "Thiết điếm Thiên Đường Thiên Môn", "job": 7},
    26086: {"name": "Mộng Sa", "title": "Khách điếm Thiên Đường Thiên Môn", "job": 3},
    26087: {"name": "Việt Bân Giai Thụy", "title": "Thương phòng Thiên Đường Thiên Môn", "job": 6},
    26088: {"name": "Tịnh Kỳ Tú Ảnh", "title": "Tiêu cục tổng quản Thiên Đường Thiên Môn", "job": 4},
    26102: {"name": "Vô Danh Lão Nhân", "title": "Ẩn cư cao thủ Thiên Đường Thiên Môn", "job": 18},
    26103: {"name": "Lãnh Cơ Uyển", "title": "Thương nhân chế luyện nguyên liệu Thiên Đường Thiên Môn", "job": 19},
    # Bến Thuyền
    26096: {"name": "Hồ Thiên Dã", "title": "Tiêu cục tổng quản Bến Thuyền", "job": 4},
    26097: {"name": "Hoàng Phi Tâm", "title": "Thiết điếm Bến Thuyền", "job": 7},
    26098: {"name": "Từ Thạch Hãn", "title": "Thương phòng Bến Thuyền", "job": 6},
    26099: {"name": "Vương Thất Sĩ", "title": "Thầy thuốc Bến Thuyền", "job": 5},
    26100: {"name": "Vô Danh Lão Nhân", "title": "Ẩn cư cao thủ Bến Thuyền", "job": 18},
    26101: {"name": "Cát Chiêu Sa", "title": "Thương nhân chế luyện nguyên liệu Bến Thuyền", "job": 19},
}

# Functional role assignment -> (kind, nuran_shop_template_uid_or_None, texts_job_0based)
FUNCTIONAL_NPCS = {
    # Thiết điếm (Weapon shop + Repair + Combine)
    26005: ("blacksmith", 22001, 7),
    26022: ("blacksmith", 22001, 7),
    26038: ("blacksmith", 22001, 7),
    26085: ("blacksmith", 22001, 7),
    26097: ("blacksmith", 22001, 7),
    # Y trang (Clothes shop + Clothes repair)
    26008: ("drapery", 22003, 1),
    26025: ("drapery", 22003, 1),
    26041: ("drapery", 22003, 1),
    # Y phòng / Dược thương / Thầy thuốc (Clinic potions + Cure)
    26009: ("clinic", 22006, 5),
    26026: ("clinic", 22006, 5),
    26044: ("clinic", 22006, 5),
    26099: ("clinic", 22006, 5),
    # Khách điếm (Inn rest/respawn + Food/recovery shop)
    26004: ("inn", 22008, 3),
    26021: ("inn", 22008, 3),
    26039: ("inn", 22008, 3),
    26086: ("inn", 22008, 3),
    # Tửu điếm (Tavern food & wine shop)
    26003: ("tavern", 22008, 0),
    26020: ("tavern", 22008, 0),
    26043: ("tavern", 22008, 0),
    # Tiêu cục tổng quản (Storage + Expand)
    26006: ("storage", None, 4),
    26023: ("storage", None, 4),
    26040: ("storage", None, 4),
    26088: ("storage", None, 4),
    26096: ("storage", None, 4),
    # Thương phòng (General store)
    26007: ("general", 22005, 6),
    26024: ("general", 22005, 6),
    26042: ("general", 22005, 6),
    26087: ("general", 22005, 6),
    26098: ("general", 22005, 6),
    # Vô Danh Lão Nhân (Hermit acupoint buff)
    26010: ("hermit", None, 18),
    26027: ("hermit", None, 18),
    26100: ("hermit", None, 18),
    26102: ("hermit", None, 18),
    # Thương nhân chế luyện nguyên liệu (Material collect + general materials shop)
    26011: ("material", 22005, 19),
    26028: ("material", 22005, 19),
    26101: ("material", 22005, 19),
    26103: ("material", 22005, 19),
}

# Monster ID -> ("shared", model_base_key) OR ("scene", donor_bundle, donor_tpl_name, new_tpl_base)
MOB_VISUAL_SPECS = {
    # Exact shared_chars_0..7 matches (32)
    8068: ("shared", "halloweenghost"),
    8092: ("shared", "mob_c12_013"),
    8093: ("shared", "mob_ugly_001_a"),
    8094: ("shared", "mob_ugly_004_b"),
    8095: ("shared", "mob_etc_001_j"),   # Nga độc xà -> real venomous snake!
    8097: ("shared", "mob_c12_032_c1"),
    8099: ("shared", "mob_c12_025_c2"),
    8100: ("shared", "mob_c13_001"),
    8105: ("shared", "mob_ugly_003_d"),
    8106: ("shared", "mob_ugly_002_a"),
    8107: ("shared", "mob_etc_001_e"),
    8108: ("shared", "mob_etc_001_e"),
    8109: ("shared", "mob_c3_015_02"),
    8110: ("shared", "mob_c3_015_01"),
    8111: ("shared", "mob_c12_024"),
    8113: ("shared", "mob_ugly_005_b"),
    8114: ("shared", "mob_ugly_006_b"),
    8115: ("shared", "lps_pile_003"),
    8116: ("shared", "lps_pile_003"),
    8119: ("shared", "lps_plant_002"),
    8120: ("shared", "lps_jar_001"),     # Nồi vỡ -> real cracked jar!
    8121: ("shared", "lps_jar_001"),
    8126: ("shared", "lps_jar_001"),
    8122: ("shared", "lps_hp_001"),
    8123: ("shared", "lps_hp_001"),
    8124: ("shared", "mob_etc_001_h"),   # Côn Lôn tri chu -> real spider!
    8125: ("shared", "lps_pile_002"),
    8128: ("shared", "lps_plant_001"),
    8129: ("shared", "lps_plant_001"),
    8130: ("shared", "lps_plant_001"),
    8131: ("shared", "npc_a_65"),
    8137: ("shared", "npc_a_65"),
    # Species-accurate shared_chars_0..7 upgrades for Kunlun exclusives
    8069: ("shared", "mob_etc_001_h"),   # Hắc tằm tri chu -> spider
    8070: ("shared", "mob_etc_001_h"),
    8071: ("shared", "mob_etc_001_h"),
    8073: ("shared", "halloweenghost"),  # Nịch thủy hồn -> ghost
    8074: ("shared", "mob_etc_001_h"),   # Thiết diện tri chu -> spider
    8075: ("shared", "mob_etc_001_h"),
    8080: ("shared", "mob_etc_001_a"),   # Khuyển ác hồn -> wolf/dog
    8081: ("shared", "mob_etc_001_k"),   # Đại nga thử -> small creature
    8082: ("shared", "mob_etc_001_k"),   # Điền kê độc -> small creature
    8088: ("shared", "mob_raid_001_b"),  # Tứ ngân hổ -> White Tiger
    8090: ("shared", "mob_etc_001_h"),   # Thiết diện tri chu hoàng -> spider
    8103: ("shared", "mob_etc_001_g"),   # Huyết cáo -> fox
    8104: ("shared", "mob_etc_001_g"),
    8112: ("shared", "mob_cham_001_c"),  # Độc kim vương -> high demon
    8117: ("shared", "mob_etc_001_k"),   # Dược nga thôn -> small creature
    8118: ("shared", "mob_etc_001_k"),   # Cựu dược nga thôn -> small creature
    # Scene donor bundle for Kunlun Nine-Tailed Fox (mob_kun_r1009_01)
    8085: ("scene", "map_huyetsabinh_play.bundle", "TPL_mob_kun_r1009_01_7486", "mob_kun_r1009_01"),
    8087: ("scene", "map_huyetsabinh_play.bundle", "TPL_mob_kun_r1009_01_7486", "mob_kun_r1009_01"),
    8091: ("scene", "map_huyetsabinh_play.bundle", "TPL_mob_kun_r1009_01_7486", "mob_kun_r1009_01"),
}

# NPC UID -> authentic shared_chars model_base (PickBox child preserved)
NPC_MODEL_OVERRIDES = {
    # 4 Vô Danh Lão Nhân (Ẩn cư cao thủ) -> npc_buff_01
    26010: "npc_buff_01",
    26027: "npc_buff_01",
    26100: "npc_buff_01",
    26102: "npc_buff_01",
    # 4 Thương nhân chế luyện nguyên liệu -> npc_resource_09
    26011: "npc_resource_09",
    26028: "npc_resource_09",
    26101: "npc_resource_09",
    26103: "npc_resource_09",
    # 12 exact 103 matches in shared_chars_0..7
    26003: "npc_a_26",
    26004: "npc_a_05",
    26009: "npc_a_13",
    26013: "npc_a_37",
    26015: "lps_hp_001",
    26021: "npc_a_05",
    26026: "npc_a_13",
    26029: "npc_a_23",
    26031: "npc_a_56",
    26037: "npc_q_113",
    26097: "npc_a_25",
    26099: "npc_a_13",
    # 14 mismatched palace maids / princess / guards
    26047: "npc_a_37",
    26048: "npc_a_37",
    26057: "npc_b_05",
    26081: "npc_b_05",
    26071: "npc_b_06",
    26072: "npc_b_06",
    26080: "npc_b_06",
    26054: "npc_a_08",
    26067: "npc_a_08",
    26077: "npc_a_08",
    26078: "npc_a_08",
    26068: "npc_a_26",
    26075: "npc_a_26",
    26079: "npc_a_26",
}


def dumps_unity_json(obj) -> str:
    """NineD.Npc.NpcData.LoadTexts() requires indent=1 (`\\n }`) with CRLF."""
    return json.dumps(obj, ensure_ascii=False, indent=1).replace("\n", "\r\n") + "\r\n"


def read_dpk_entries(dpk_path: str, targets: set) -> dict:
    out = {}
    with open(dpk_path, "rb") as f:
        magic, count, pool_sz = struct.unpack("<8sII", f.read(16))
        assert magic == b"NDPK0001", f"Unexpected magic: {magic!r}"
        entries = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        pool = f.read(pool_sz)
        for off, sz, noff, nlen in entries:
            nm = pool[noff : noff + nlen].decode("utf-8")
            if nm in targets:
                f.seek(off)
                out[nm] = f.read(sz)
    missing = targets - set(out.keys())
    assert not missing, f"Missing in DPK: {missing}"
    return out


def build_npc_files(raws: dict):
    def load_ta(guid):
        env = UnityPy.load(raws[f"bin/Data/{guid}"])
        ta = next(o.read() for o in env.objects if o.type == ClassIDType.TextAsset)
        txt = ta.m_Script if isinstance(ta.m_Script, str) else bytes(ta.m_Script).decode("utf-8", "replace")
        return env, ta, json.loads(txt)

    _, _, nr_data = load_ta(GUID_NURAN_ROLES)
    _, _, ns_data = load_ta(GUID_NURAN_SHOP)
    env_t, ta_t, ox_texts = load_ta(GUID_OX_TEXTS)
    env_s, ta_s, ox_shop = load_ta(GUID_OX_SHOP)

    tpl_roles0 = {}
    for npc in nr_data["npcs"]:
        uid = int(npc["id"])
        if uid in (22001, 22003, 22005, 22006, 22008):
            tpl_roles0[uid] = next(r for r in npc["roles"] if r["class_idx"] == 0)

    tpl_shops = {
        int(lst["uid"]): lst["entries"]
        for lst in ns_data["lists"]
        if int(lst["uid"]) in (22001, 22003, 22005, 22006, 22008) and lst.get("role", 0) == 0
    }
    assert len(tpl_roles0) == 5 and len(tpl_shops) == 5

    # 1. Clean ox_npc_texts
    for uid, patch in NPC_CLEANUP.items():
        k = str(uid)
        assert k in ox_texts, f"Missing {k} in ox_npc_texts"
        for fk, fv in patch.items():
            ox_texts[k][fk] = fv

    # Ensure functional NPCs also carry exact 0-based texts.job
    for uid, (_, _, job0) in FUNCTIONAL_NPCS.items():
        ox_texts[str(uid)]["job"] = job0

    def mk_role(cidx, nkr):
        return {"name_kr": nkr, "lists": [], "class_idx": cidx}

    roles_npcs = []
    shop_lists = []
    for k in sorted(ox_texts.keys(), key=int):
        uid = int(k)
        rec = ox_texts[k]
        name = rec["name"]
        job0 = int(rec.get("job", 8))
        job1 = job0 + 1  # 1-based in npc_roles (matching nuran_npc_roles)

        if uid in FUNCTIONAL_NPCS:
            kind, donor_uid, _ = FUNCTIONAL_NPCS[uid]
            if kind == "blacksmith":
                roles = [copy.deepcopy(tpl_roles0[donor_uid]), mk_role(1, "무기 수리"), mk_role(40, "무기 조합")]
            elif kind == "drapery":
                roles = [copy.deepcopy(tpl_roles0[donor_uid]), mk_role(18, "의상 수선")]
            elif kind == "clinic":
                roles = [copy.deepcopy(tpl_roles0[donor_uid]), mk_role(21, "치료 하기")]
            elif kind == "inn":
                roles = [mk_role(19, "여장 풀기"), copy.deepcopy(tpl_roles0[donor_uid])]
            elif kind == "tavern":
                roles = [copy.deepcopy(tpl_roles0[donor_uid])]
            elif kind == "storage":
                roles = [mk_role(10, "창고 사용"), mk_role(16, "창고 추가")]
            elif kind == "general":
                roles = [copy.deepcopy(tpl_roles0[donor_uid])]
            elif kind == "hermit":
                roles = [mk_role(33, "점혈술")]
            elif kind == "material":
                roles = [mk_role(31, "재료수집"), copy.deepcopy(tpl_roles0[donor_uid])]
            else:
                raise ValueError(kind)

            if donor_uid is not None:
                shop_lists.append({
                    "uid": uid,
                    "role": 0,
                    "entries": copy.deepcopy(tpl_shops[donor_uid]),
                })
        else:
            roles = []

        roles_npcs.append({
            "id": uid,
            "name_kr": name,
            "name_vn": name,
            "role_count": len(roles),
            "job": job1,
            "trade": 1 if roles else 0,
            "npc_class": 1,
            "clan": 1,
            "roles": roles,
        })

    roles_json = {
        "source": "9dragons_nx ConLon (ox) synthesized from cleaned ox_npc_texts & nuran shop templates",
        "npcs": roles_npcs,
    }
    ox_shop["source"] = "9dragons_nx ConLon (ox) shop lists mapped from nuran high-level pools"
    ox_shop["lists"] = shop_lists

    os.makedirs(DATA_DIR, exist_ok=True)
    roles_out = os.path.join(DATA_DIR, "ox_npc_roles.json")
    with open(roles_out, "w", encoding="utf-8", newline="") as f:
        f.write(dumps_unity_json(roles_json))

    texts_str = dumps_unity_json(ox_texts)
    shop_str = dumps_unity_json(ox_shop)

    # Validate C# NpcData regexes right away
    m_texts = re.findall(r'"(\d+)":\s*\{(.*?)\n \}', texts_str, re.DOTALL)
    m_shops = re.findall(r'"uid":\s*(\d+),\s*"role":\s*(\d+),\s*"entries":\s*\[', shop_str, re.DOTALL)
    assert len(m_texts) == len(ox_texts) == 102, f"NpcData.LoadTexts regex matched {len(m_texts)} != 102"
    assert len(m_shops) == len(shop_lists) == 28, f"NpcData.LoadShop regex matched {len(m_shops)} != 28"

    for guid, env, ta, s in (
        (GUID_OX_SHOP, env_s, ta_s, shop_str),
        (GUID_OX_TEXTS, env_t, ta_t, texts_str),
    ):
        ta.m_Script = s.encode("utf-8")
        ta.save()
        out_p = os.path.join(DATA_DIR, guid)
        with open(out_p, "wb") as f:
            f.write(env.file.save())

    print(
        f"[NPC Data] Wrote ox_npc_roles.json ({len(roles_npcs)} NPCs), "
        f"ox_npc_shop ({len(shop_lists)} lists), ox_npc_texts ({len(ox_texts)} NPCs, regex={len(m_texts)})"
    )


def ensure_cab_external(dst_sf, cab_name: str, tpl_ext) -> int:
    path = f"archive:/{cab_name}/{cab_name}"
    for idx, ext in enumerate(dst_sf.externals, 1):
        if ext.path == path:
            return idx
    new_ext = copy.copy(tpl_ext)
    new_ext.guid = b"\x00" * 16
    new_ext.type = 0
    new_ext.path = path
    dst_sf.externals.append(new_ext)
    return len(dst_sf.externals)


def ensure_external_map_scene(src_sf, dst_sf, is_scene_donor: bool):
    """Map 1-based m_FileID in src_sf -> 1-based m_FileID in dst_sf."""
    fmap = {0: 0}
    by_path = {e.path: idx for idx, e in enumerate(dst_sf.externals, 1)}
    for s_idx, ext in enumerate(src_sf.externals, 1):
        ep = ext.path
        if is_scene_donor and ep.endswith(".sharedAssets"):
            fmap[s_idx] = 1
            continue
        if ep in by_path:
            fmap[s_idx] = by_path[ep]
        else:
            new_ext = copy.copy(ext)
            new_ext.guid = bytes(ext.guid)
            dst_sf.externals.append(new_ext)
            new_idx = len(dst_sf.externals)
            by_path[ep] = new_idx
            fmap[s_idx] = new_idx
    return fmap


def remap_scene_pptrs(tree, sc_fmap, sc_pid_map, clone_shared_fn):
    if isinstance(tree, dict):
        if "m_FileID" in tree and "m_PathID" in tree:
            fid, pid = tree["m_FileID"], tree["m_PathID"]
            if pid == 0:
                return {"m_FileID": 0, "m_PathID": 0}
            if fid == 0:
                return make_pptr(0, sc_pid_map.get(pid, pid))
            if fid == 1:
                return make_pptr(1, clone_shared_fn(pid))
            return make_pptr(sc_fmap[fid], pid)
        return {k: remap_scene_pptrs(v, sc_fmap, sc_pid_map, clone_shared_fn) for k, v in tree.items()}
    if isinstance(tree, list):
        return [remap_scene_pptrs(v, sc_fmap, sc_pid_map, clone_shared_fn) for v in tree]
    return tree


def remap_sh_pptrs(tree, sh_fmap, clone_shared_fn):
    if isinstance(tree, dict):
        if "m_FileID" in tree and "m_PathID" in tree:
            fid, pid = tree["m_FileID"], tree["m_PathID"]
            if pid == 0:
                return {"m_FileID": 0, "m_PathID": 0}
            if fid == 0:
                return make_pptr(0, clone_shared_fn(pid))
            return make_pptr(sh_fmap[fid], pid)
        return {k: remap_sh_pptrs(v, sh_fmap, clone_shared_fn) for k, v in tree.items()}
    if isinstance(tree, list):
        return [remap_sh_pptrs(v, sh_fmap, clone_shared_fn) for v in tree]
    return tree


def remap_shared_prefab_pptrs(tree, sc_fmap, sc_pid_map, self_cab_fid: int):
    """
    Remap PPtrs when cloning a child GO subtree from shared_chars_0..7 into scene sc_sf:
      - fid==0 & pid in sc_pid_map -> make_pptr(0, sc_pid_map[pid]) (bone/GO inside cloned subtree)
      - fid==0 & pid not in sc_pid_map -> make_pptr(self_cab_fid, pid) (Mesh/Material in shared_chars CAB)
      - fid>=1 -> make_pptr(sc_fmap[fid], pid) (textures/shaders/mats in other shared_* CABs)
    """
    if isinstance(tree, dict):
        if "m_FileID" in tree and "m_PathID" in tree:
            fid, pid = tree["m_FileID"], tree["m_PathID"]
            if pid == 0:
                return {"m_FileID": 0, "m_PathID": 0}
            if fid == 0:
                if pid in sc_pid_map:
                    return make_pptr(0, sc_pid_map[pid])
                return make_pptr(self_cab_fid, pid)
            return make_pptr(sc_fmap[fid], pid)
        return {k: remap_shared_prefab_pptrs(v, sc_fmap, sc_pid_map, self_cab_fid) for k, v in tree.items()}
    if isinstance(tree, list):
        return [remap_shared_prefab_pptrs(v, sc_fmap, sc_pid_map, self_cab_fid) for v in tree]
    return tree


def build_shared_indexes():
    """Index root GameObjects in shared_chars_0..7 and AnimatorControllers in shared_env_0..7."""
    prefabs = {}
    loaded_chars = {}
    for bp in sorted(glob.glob(os.path.join(PACKS_DIR, "shared_chars_*.bundle"))):
        bn = os.path.basename(bp)
        env = UnityPy.load(bp)
        loaded_chars[bn] = env
        bf = list(env.files.values())[0]
        for cab, sf in bf.files.items():
            if not hasattr(sf, "objects"):
                continue
            for o in sf.objects.values():
                if o.type == ClassIDType.GameObject:
                    tt = o.read_typetree()
                    nm = tt.get("m_Name", "")
                    if not nm or nm.startswith("Bip01") or nm.endswith("_mesh"):
                        continue
                    is_root = False
                    for c in tt.get("m_Component", []):
                        co = sf.objects.get(c["component"]["m_PathID"])
                        if co and co.type == ClassIDType.Transform:
                            if co.read_typetree()["m_Father"]["m_PathID"] == 0:
                                is_root = True
                            break
                    if is_root:
                        prefabs[nm.lower()] = (bn, cab, sf, o.path_id, nm)

    ctrls = {}
    for bp in sorted(glob.glob(os.path.join(PACKS_DIR, "shared_env_*.bundle"))):
        bn = os.path.basename(bp)
        env = UnityPy.load(bp)
        bf = list(env.files.values())[0]
        for cab, sf in bf.files.items():
            if not hasattr(sf, "objects"):
                continue
            for o in sf.objects.values():
                if o.type == ClassIDType.AnimatorController:
                    nm = o.read().m_Name
                    ctrls[nm.lower()] = (bn, cab, o.path_id, nm)

    print(f"[SharedIndex] {len(prefabs)} shared_chars root prefabs, {len(ctrls)} shared_env controllers")
    return prefabs, ctrls, loaded_chars


def patch_conlon_bundle():
    env = UnityPy.load(CONLON_BUNDLE)
    bf = list(env.files.values())[0]
    _, sh_sf, _, sc_sf = find_subfiles(bf)

    # 1. Clean NpcInteractable names & titles and index NPC root GOs by uid
    npc_patched = 0
    npc_go_by_uid = {}
    for o in sc_sf.objects.values():
        if o.type == ClassIDType.MonoBehaviour:
            tt = o.read_typetree()
            if "uid" in tt and "displayName" in tt:
                uid = int(tt["uid"])
                npc_go_by_uid[uid] = tt["m_GameObject"]["m_PathID"]
                if uid in NPC_CLEANUP:
                    p = NPC_CLEANUP[uid]
                    changed = False
                    if "name" in p:
                        tt["displayName"] = p["name"]
                        changed = True
                    if "title" in p:
                        tt["title"] = p["title"]
                        changed = True
                    if changed:
                        save_tree_live(o, tt)
                        npc_patched += 1
    print(f"[Bundle] Patched {npc_patched} NpcInteractable components in map_conlon_play.bundle")

    # 2. Index ALL TPL_* roots by monsterId suffix (idempotent!)
    tpl_go_by_mid = {}
    for o in sc_sf.objects.values():
        if o.type == ClassIDType.GameObject:
            nm = o.read_typetree().get("m_Name", "")
            if nm.startswith("TPL_"):
                parts = nm.rsplit("_", 1)
                if len(parts) == 2 and parts[1].isdigit():
                    tpl_go_by_mid[int(parts[1])] = o.path_id

    missing_mids = set(MOB_VISUAL_SPECS.keys()) - set(tpl_go_by_mid.keys())
    assert not missing_mids, f"Missing monsterId TPLs in ConLon: {sorted(missing_mids)}"
    missing_npcs = set(NPC_MODEL_OVERRIDES.keys()) - set(npc_go_by_uid.keys())
    assert not missing_npcs, f"Missing NPC uids in ConLon: {sorted(missing_npcs)}"

    shared_prefabs, shared_ctrls, _loaded_chars = build_shared_indexes()
    alloc_sc = IdAllocator(sc_sf)
    alloc_sh = IdAllocator(sh_sf)
    tpl_ext = sc_sf.externals[1]  # valid Archive FileIdentifier template

    # Verify all requested shared models & controllers exist upfront
    for mid, spec in MOB_VISUAL_SPECS.items():
        if spec[0] == "shared":
            key = spec[1].lower()
            assert key in shared_prefabs, f"Missing shared prefab for mob {mid}: {spec[1]}"
            assert key in shared_ctrls, f"Missing shared AnimatorController for mob {mid}: {spec[1]}"
    for uid, mkey in NPC_MODEL_OVERRIDES.items():
        key = mkey.lower()
        assert key in shared_prefabs, f"Missing shared prefab for NPC {uid}: {mkey}"
        assert key in shared_ctrls, f"Missing shared AnimatorController for NPC {uid}: {mkey}"

    donor_cache = {}
    sh_clone_cache = {}

    def get_scene_donor(donor_fn):
        if donor_fn not in donor_cache:
            denv = UnityPy.load(os.path.join(PACKS_DIR, donor_fn))
            dbf = list(denv.files.values())[0]
            _, dsh, _, dsc = find_subfiles(dbf)
            d_gos = {
                o.read_typetree().get("m_Name", ""): o.path_id
                for o in dsc.objects.values()
                if o.type == ClassIDType.GameObject
            }
            sc_fmap = ensure_external_map_scene(dsc, sc_sf, is_scene_donor=True)
            sh_fmap = ensure_external_map_scene(dsh, sh_sf, is_scene_donor=False)
            donor_cache[donor_fn] = (denv, dsh, dsc, d_gos, sc_fmap, sh_fmap)
        return donor_cache[donor_fn]

    def make_shared_cloner(donor_fn, dsh, sh_fmap):
        def clone_shared(src_pid: int) -> int:
            key = (donor_fn, src_pid)
            if key in sh_clone_cache:
                return sh_clone_cache[key]
            sobj = dsh.objects[src_pid]
            dst_pid = alloc_sh.alloc_id()
            sh_clone_cache[key] = dst_pid
            tree = sobj.read_typetree()
            remapped = remap_sh_pptrs(tree, sh_fmap, clone_shared)
            if sobj.type in alloc_sh.templates:
                alloc_sh.clone_object_tree(sobj.type, remapped, forced_pid=dst_pid)
            else:
                alloc_sh.clone_from_reader(sobj, remapped, forced_pid=dst_pid)
            return dst_pid
        return clone_shared

    def get_dst_root_parts(dst_go_pid, keep_child_names=()):
        dst_go_obj = sc_sf.objects[dst_go_pid]
        dst_go_tt = copy.deepcopy(dst_go_obj.read_typetree())
        dst_tf_pid = dst_anim_pid = None
        for comp in dst_go_tt["m_Component"]:
            cpid = comp["component"]["m_PathID"]
            co = sc_sf.objects[cpid]
            if co.type == ClassIDType.Transform:
                dst_tf_pid = cpid
            elif co.type == ClassIDType.Animator:
                dst_anim_pid = cpid
        assert dst_tf_pid is not None and dst_anim_pid is not None
        dst_tf_obj = sc_sf.objects[dst_tf_pid]
        dst_tf_tt = copy.deepcopy(dst_tf_obj.read_typetree())
        kept_children = []
        old_child_ids = set()
        for ch in dst_tf_tt["m_Children"]:
            ch_tf_pid = ch["m_PathID"]
            if keep_child_names and ch_tf_pid in sc_sf.objects:
                ch_tf = sc_sf.objects[ch_tf_pid].read_typetree()
                ch_go = sc_sf.objects[ch_tf["m_GameObject"]["m_PathID"]].read_typetree()
                if ch_go.get("m_Name", "") in keep_child_names:
                    kept_children.append(ch)
                    continue
            collect_subtree_ids(sc_sf, ch_tf_pid, old_child_ids)
        for pid in old_child_ids:
            sc_sf.objects.pop(pid, None)
        dst_tf_tt["m_Children"] = []
        return dst_go_obj, dst_go_tt, dst_tf_pid, dst_tf_obj, dst_tf_tt, dst_anim_pid, kept_children

    replaced_shared = 0
    replaced_scene = 0
    replaced_npcs = 0
    sc_ext_maps = {}  # id(src_sf) -> fmap

    def replace_via_shared(dst_go_pid, name_fmt, mkey, keep_child_names=()):
        dst_go_obj, dst_go_tt, dst_tf_pid, dst_tf_obj, dst_tf_tt, dst_anim_pid, kept_children = get_dst_root_parts(
            dst_go_pid, keep_child_names=keep_child_names
        )
        _, sc_cab, src_sf, src_go_pid, orig_name = shared_prefabs[mkey.lower()]
        _, env_cab, ctrl_pid, _ = shared_ctrls[mkey.lower()]

        self_cab_fid = ensure_cab_external(sc_sf, sc_cab, tpl_ext)
        env_cab_fid = ensure_cab_external(sc_sf, env_cab, tpl_ext)
        if id(src_sf) not in sc_ext_maps:
            sc_ext_maps[id(src_sf)] = ensure_external_map_scene(src_sf, sc_sf, is_scene_donor=False)
        src_fmap = sc_ext_maps[id(src_sf)]

        src_go = src_sf.objects[src_go_pid].read_typetree()
        src_tf_pid = src_anim_obj = None
        for comp in src_go["m_Component"]:
            co = src_sf.objects[comp["component"]["m_PathID"]]
            if co.type == ClassIDType.Transform:
                src_tf_pid = co.path_id
            elif co.type == ClassIDType.Animator:
                src_anim_obj = co
        src_tf = src_sf.objects[src_tf_pid].read_typetree()

        d_sub_ids = set()
        for ch in src_tf["m_Children"]:
            collect_subtree_ids(src_sf, ch["m_PathID"], d_sub_ids)
        sc_pid_map = {src_go_pid: dst_go_pid, src_tf_pid: dst_tf_pid}
        for spid in sorted(d_sub_ids):
            sc_pid_map[spid] = alloc_sc.alloc_id()

        for spid in sorted(d_sub_ids):
            sobj = src_sf.objects[spid]
            assert sobj.type in alloc_sc.templates, f"Missing scene template for {sobj.type} ({orig_name})"
            tt = sobj.read_typetree()
            remapped = remap_shared_prefab_pptrs(tt, src_fmap, sc_pid_map, self_cab_fid)
            alloc_sc.clone_object_tree(sobj.type, remapped, forced_pid=sc_pid_map[spid])

        dst_tf_tt["m_Children"] = [make_pptr(0, sc_pid_map[ch["m_PathID"]]) for ch in src_tf["m_Children"]] + kept_children
        save_tree_live(dst_tf_obj, dst_tf_tt)

        anim_tt = (
            copy.deepcopy(src_anim_obj.read_typetree())
            if src_anim_obj is not None
            else copy.deepcopy(sc_sf.objects[dst_anim_pid].read_typetree())
        )
        anim_tt = remap_shared_prefab_pptrs(anim_tt, src_fmap, sc_pid_map, self_cab_fid)
        anim_tt["m_GameObject"] = make_pptr(0, dst_go_pid)
        anim_tt["m_Controller"] = make_pptr(env_cab_fid, ctrl_pid)
        save_tree_live(sc_sf.objects[dst_anim_pid], anim_tt)

        dst_go_tt["m_Name"] = name_fmt.format(orig=orig_name)
        save_tree_live(dst_go_obj, dst_go_tt)

    for mid in sorted(MOB_VISUAL_SPECS.keys()):
        spec = MOB_VISUAL_SPECS[mid]
        dst_go_pid = tpl_go_by_mid[mid]
        if spec[0] == "shared":
            replace_via_shared(dst_go_pid, f"TPL_{{orig}}_{mid}", spec[1])
            replaced_shared += 1
        else:
            dst_go_obj, dst_go_tt, dst_tf_pid, dst_tf_obj, dst_tf_tt, dst_anim_pid, _ = get_dst_root_parts(dst_go_pid)
            _, donor_fn, donor_tpl, new_base = spec
            _, dsh, dsc, d_gos, sc_fmap, sh_fmap = get_scene_donor(donor_fn)
            d_root_go_pid = d_gos[donor_tpl]
            d_root_go = dsc.objects[d_root_go_pid].read_typetree()

            d_root_tf_pid = d_root_anim_obj = None
            for comp in d_root_go["m_Component"]:
                co = dsc.objects[comp["component"]["m_PathID"]]
                if co.type == ClassIDType.Transform:
                    d_root_tf_pid = co.path_id
                elif co.type == ClassIDType.Animator:
                    d_root_anim_obj = co
            d_root_tf = dsc.objects[d_root_tf_pid].read_typetree()

            d_sub_ids = set()
            for ch in d_root_tf["m_Children"]:
                collect_subtree_ids(dsc, ch["m_PathID"], d_sub_ids)
            sc_pid_map = {d_root_go_pid: dst_go_pid, d_root_tf_pid: dst_tf_pid}
            for spid in sorted(d_sub_ids):
                sc_pid_map[spid] = alloc_sc.alloc_id()

            clone_shared = make_shared_cloner(donor_fn, dsh, sh_fmap)
            for spid in sorted(d_sub_ids):
                sobj = dsc.objects[spid]
                assert sobj.type in alloc_sc.templates, f"Missing scene template for {sobj.type} ({donor_tpl})"
                tt = sobj.read_typetree()
                remapped = remap_scene_pptrs(tt, sc_fmap, sc_pid_map, clone_shared)
                alloc_sc.clone_object_tree(sobj.type, remapped, forced_pid=sc_pid_map[spid])

            dst_tf_tt["m_Children"] = [make_pptr(0, sc_pid_map[ch["m_PathID"]]) for ch in d_root_tf["m_Children"]]
            save_tree_live(dst_tf_obj, dst_tf_tt)

            if d_root_anim_obj is not None:
                anim_tt = remap_scene_pptrs(d_root_anim_obj.read_typetree(), sc_fmap, sc_pid_map, clone_shared)
                anim_tt["m_GameObject"] = make_pptr(0, dst_go_pid)
                save_tree_live(sc_sf.objects[dst_anim_pid], anim_tt)

            dst_go_tt["m_Name"] = f"TPL_{new_base}_{mid}"
            save_tree_live(dst_go_obj, dst_go_tt)
            replaced_scene += 1

    # 3. Replace mismatched NPC 3D visuals while preserving PickBox
    for uid in sorted(NPC_MODEL_OVERRIDES.keys()):
        replace_via_shared(
            npc_go_by_uid[uid],
            f"NPC_{uid}_{{orig}}",
            NPC_MODEL_OVERRIDES[uid],
            keep_child_names=("PickBox",),
        )
        replaced_npcs += 1

    # Purge any leftover orphan/corrupt objects (e.g. GameObject without Transform or NaN BoxCollider)
    from audit_all_map_bundles import BLOB_SKIP_TYPES, audit_serialized_file, has_nonfinite_float, iter_internal_pptrs

    for sfn, sf in (("sharedAssets", sh_sf), ("scene", sc_sf)):
        orphan_pids = set()
        for pid, o in list(sf.objects.items()):
            if o.type not in (ClassIDType.GameObject, ClassIDType.BoxCollider):
                continue
            tt = o.read_typetree()
            if o.type == ClassIDType.GameObject:
                has_tf = any(
                    cp.get("component", {}).get("m_FileID") == 0
                    and sf.objects.get(cp["component"]["m_PathID"]) is not None
                    and sf.objects[cp["component"]["m_PathID"]].type
                    in (ClassIDType.Transform, ClassIDType.RectTransform)
                    for cp in tt.get("m_Component", [])
                )
                if not has_tf:
                    orphan_pids.add(pid)
            elif o.type == ClassIDType.BoxCollider:
                gp = tt.get("m_GameObject", {})
                if (gp.get("m_FileID") == 0 and gp.get("m_PathID", 0) not in sf.objects) or (
                    has_nonfinite_float(tt.get("m_Size")) or has_nonfinite_float(tt.get("m_Center"))
                ):
                    orphan_pids.add(pid)
        for pid in orphan_pids:
            # Remove only if unreferenced outside orphan_pids
            if not any(
                fid == 0 and tpid == pid
                for opid, oo in sf.objects.items()
                if opid not in orphan_pids and oo.type not in BLOB_SKIP_TYPES
                for fid, tpid in iter_internal_pptrs(oo.read_typetree())
            ):
                sf.objects.pop(pid, None)

    # Maintain ascending int64 PathID order
    sh_sf.objects = dict(sorted(sh_sf.objects.items(), key=lambda kv: kv[0]))
    sc_sf.objects = dict(sorted(sc_sf.objects.items(), key=lambda kv: kv[0]))

    post_errs = audit_serialized_file("sharedAssets", sh_sf) + audit_serialized_file("scene", sc_sf)
    assert not post_errs, f"Post-edit bundle integrity check failed: {post_errs[:10]}"

    n_blocks, _ = save_unityfs_chunked_lz4hc(bf, CONLON_BUNDLE, chunk_size=131072)
    disk_sz = os.path.getsize(CONLON_BUNDLE)
    md5 = hashlib.md5(open(CONLON_BUNDLE, "rb").read()).hexdigest()
    print(
        f"[Bundle] Replaced {replaced_shared} mobs (shared) + {replaced_scene} mobs (scene) + "
        f"{replaced_npcs} NPCs (PickBox preserved) ({len(sh_clone_cache)} sharedAssets objs) -> "
        f"size={disk_sz:,d} B, blocks={n_blocks}, md5={md5}"
    )

    # Update maps.json (size, md5, and ensure all external CAB packs are in deps)
    cab_to_pack = {}
    for fn in os.listdir(PACKS_DIR):
        if not fn.endswith(".bundle") or fn.startswith("map_"):
            continue
        pk = fn[:-7]
        be = UnityPy.load(os.path.join(PACKS_DIR, fn))
        for k in be.file.files:
            if k.startswith("CAB-"):
                cab_to_pack[k] = pk
    ext_packs = set()
    for sf in (sc_sf, sh_sf):
        for ext in sf.externals:
            if ext.path.startswith("archive:/CAB-"):
                pk = cab_to_pack.get(ext.path.split("/")[-1])
                if pk:
                    ext_packs.add(pk)

    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    for p in mj.get("packs", []):
        if p.get("name") == "map_conlon_play":
            p["size"] = disk_sz
            p["md5"] = md5
            p["deps"] = sorted(set(p.get("deps", [])) | ext_packs)
            break
    with open(MAPS_JSON_PATH, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")


def main():
    targets = {f"bin/Data/{g}" for g in (GUID_OX_SHOP, GUID_OX_TEXTS, GUID_NURAN_ROLES, GUID_NURAN_SHOP)}
    raws = read_dpk_entries(DPK_PATH, targets)
    build_npc_files(raws)
    patch_conlon_bundle()


if __name__ == "__main__":
    main()
