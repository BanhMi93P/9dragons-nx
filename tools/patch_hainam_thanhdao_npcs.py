#!/usr/bin/env python3
"""Fix HaiNam_Play zoneKey='non_pk' and populate functional NPC roles/shops/texts for HaiNam & ThanhDao."""
import copy
import hashlib
import json
import os
import struct
import sys

import UnityPy
from UnityPy.enums import ClassIDType

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cook_map_from_103 import save_unityfs_chunked_lz4hc  # noqa: E402

DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
HAINAM_BUNDLE = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "map_hainam_play.bundle")
THANHDAO_BUNDLE = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "map_thanhdao_play.bundle")
MAPS_JSON_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "maps.json")

GUIDS = {
    "non_pk_npc_roles": "cd9d4adb225decb4a8a5d1620e794392",
    "non_pk_npc_shop":  "be0abfd0fd0b9044c9f3028961996bd7",
    "non_pk_npc_texts": "11f2525857902cb4f88b89743071fd01",
    "gyodo_npc_roles":  "b47aeaa152c79db479faf06f9a810a7e",
    "gyodo_npc_shop":   "79cfcc3cfc3a0c443be2cf54ae26dda3",
    "gyodo_npc_texts":  "0bea6ea225ec7c64899608edd885e911",
    "nuran_npc_roles":  "6d5b537cd4bb3b749a854c1f8d6f0f7b",
    "nuran_npc_shop":   "b0c25fa031ba45e44b5926992b44be2f",
}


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


def extract_npcs_from_bundle(bundle_path: str) -> list:
    env = UnityPy.load(bundle_path)
    out = {}
    for o in env.objects:
        if o.type == ClassIDType.GameObject:
            tt = o.read_typetree()
            if tt.get("m_Name", "").startswith("NPC_"):
                for c in tt.get("m_Component", []):
                    co = o.assets_file.objects.get(c["component"]["m_PathID"])
                    if co and co.type == ClassIDType.MonoBehaviour:
                        ct = co.read_typetree()
                        if "uid" in ct:
                            uid = int(ct["uid"])
                            out[uid] = {
                                "uid": uid,
                                "name": str(ct.get("displayName", "")).strip(),
                                "title": str(ct.get("title", "")).strip(),
                            }
                            break
    return [out[k] for k in sorted(out.keys())]


def update_hainam_zonekey():
    env = UnityPy.load(HAINAM_BUNDLE)
    zs_updated = False
    p_pos = None
    for o in env.objects:
        if o.type == ClassIDType.GameObject:
            tt = o.read_typetree()
            nm = tt.get("m_Name", "")
            if nm == "9D_ZoneSettings":
                for c in tt.get("m_Component", []):
                    co = o.assets_file.objects.get(c["component"]["m_PathID"])
                    if co and co.type == ClassIDType.MonoBehaviour:
                        ct = co.read_typetree()
                        if "zoneKey" in ct:
                            ct["zoneKey"] = "non_pk"
                            co.save_typetree(ct)
                            zs_updated = True
                            break
            elif nm == "Player":
                d = o.read()
                lp = d.m_Transform.get_obj().read_typetree()["m_LocalPosition"]
                p_pos = (lp["x"], lp["y"], lp["z"])
    assert zs_updated, "9D_ZoneSettings not found in map_hainam_play.bundle"
    assert p_pos and 3.0 <= p_pos[1] <= 6.0, f"Unexpected HaiNam Player pos: {p_pos}"

    blocks, raw_len = save_unityfs_chunked_lz4hc(env.file, HAINAM_BUNDLE, chunk_size=131072)
    disk_sz = os.path.getsize(HAINAM_BUNDLE)
    md5 = hashlib.md5(open(HAINAM_BUNDLE, "rb").read()).hexdigest()

    # Verify reload
    venv = UnityPy.load(HAINAM_BUNDLE)
    found_zk = None
    for o in venv.objects:
        if o.type == ClassIDType.MonoBehaviour:
            try:
                ct = o.read_typetree()
                if "zoneKey" in ct and "displayName" in ct:
                    found_zk = ct["zoneKey"]
                    break
            except Exception:
                pass
    assert found_zk == "non_pk", f"zoneKey verification failed: {found_zk}"

    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    for p in mj.get("packs", []):
        if p.get("name") == "map_hainam_play":
            p["size"] = disk_sz
            p["md5"] = md5
            break
    with open(MAPS_JSON_PATH, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"Updated HaiNam_Play zoneKey='non_pk', size={disk_sz:,d} B, md5={md5}")


def build_npc_spec(uid: int, name: str, title: str, tpl_roles: dict, tpl_shops: dict):
    tl = (title or "").lower()
    nl = (name or "").lower()

    def mk_role(cidx, nkr, lists=None):
        return {
            "name_kr": nkr,
            "lists": copy.deepcopy(lists) if lists is not None else [],
            "class_idx": cidx,
        }

    # Determine role & shop template by NPC title
    if "đại phu" in tl or "chữa bệnh" in tl:
        job = 6
        roles = [copy.deepcopy(tpl_roles[22006][0]), mk_role(21, "치료 하기")]
        shop_entries = copy.deepcopy(tpl_shops[22006])
        greet_s = ["Sức khỏe là vốn quý nhất trên giang hồ."]
        greet_l = ["Các hạ bị thương hay trúng độc? Ta có đủ linh dược trị thương và giải độc cho người hữu duyên."]
    elif "thợ rèn" in tl or "sửa chữa" in tl:
        job = 8
        roles = [copy.deepcopy(tpl_roles[22001][0]), mk_role(1, "무기 수리"), mk_role(40, "무기 조합")]
        shop_entries = copy.deepcopy(tpl_shops[22001])
        greet_s = ["Lửa lò lúc nào cũng đỏ rực, binh khí cần rèn cứ đưa ta."]
        greet_l = ["Từ đao kiếm đến ám khí, hỏng hóc cỡ nào qua tay ta đều sắc bén như mới."]
    elif "y trang" in tl:
        job = 2
        roles = [copy.deepcopy(tpl_roles[22003][0]), mk_role(18, "의상 수선")]
        shop_entries = copy.deepcopy(tpl_shops[22003])
        greet_s = ["Y phục mới may vừa cập bến, mời khách quan xem qua."]
        greet_l = ["Đường xa gió bụi dễ sờn rách y phục, ta vừa có thể bán áo giáp mới vừa nhận vá sửa."]
    elif "tiêu cục" in tl:
        job = 5
        roles = [copy.deepcopy(tpl_roles[22008][0]), mk_role(10, "창고 사용"), mk_role(16, "창고 추가")]
        shop_entries = copy.deepcopy(tpl_shops[22008])
        greet_s = ["Tiêu cục làm ăn uy tín, ký gửi bảo vật hay hành lý cứ yên tâm."]
        greet_l = ["Ta phụ trách kho vận và dịch chuyển tiêu cục. Nếu rương hành trang chật quá có thể mở rộng tại đây."]
    elif "khách điếm" in tl or "chủ điếm" in tl:
        job = 4
        roles = [copy.deepcopy(tpl_roles[22008][0]), mk_role(19, "여장 풀기"), mk_role(10, "창고 사용")]
        shop_entries = copy.deepcopy(tpl_shops[22008])
        greet_s = ["Khách quan đường xa vất vả, mời ghé khách điếm nghỉ chân."]
        greet_l = ["Tại đây có lương thực, đan dược hồi phục và nơi nghỉ ngơi cất giữ hành trang."]
    elif "nguyên liệu" in tl or "tạp hóa" in tl:
        job = 20
        roles = [copy.deepcopy(tpl_roles[22005][0]), mk_role(31, "재료수집")]
        shop_entries = copy.deepcopy(tpl_shops[22005])
        greet_s = ["Đủ loại kỳ trân, đá khảm và nguyên liệu hiếm đều có tại sạp."]
        greet_l = ["Ngươi cần nguyên liệu chế tạo hay vật phẩm phụ trợ? Cứ lựa chọn thoải mái."]
    elif "ẩn" in tl or "cao thủ" in tl:
        job = 19
        roles = [mk_role(33, "점혈술")]
        shop_entries = None
        greet_s = ["Khí tức của ngươi còn khá lắm, nhưng cần điểm huyệt điều tức thêm."]
        greet_l = ["Lão phu ẩn cư nơi đây đã nhiều năm, có thể giúp ngươi đả thông kinh mạch tăng nội lực."]
    else:
        # Villagers, guards, elders: friendly conversation
        job = 1
        roles = []
        shop_entries = None
        if "trưởng lão" in tl or "trưởng lão" in nl:
            greet_s = ["Chào mừng thiếu hiệp ghé thăm hải đảo yên bình này."]
            greet_l = ["Dù sóng gió giang hồ nổi lên khắp nơi, dân làng nơi đây vẫn giữ vững nếp sống xưa."]
        elif "lính gác" in tl or "tuần tra" in tl:
            greet_s = ["Giữ gìn trật tự bến cảng là trách nhiệm của chúng ta."]
            greet_l = ["Ngoài kia hải tặc và quái vật hay rình rập, thiếu hiệp đi lại nhớ cẩn thận."]
        else:
            greet_s = ["Biển hôm nay lặng sóng, thích hợp để ra khơi hoặc luyện công."]
            greet_l = ["Dân chài quanh năm bám biển, nghe nói sâu trong đảo có nhiều cao thủ và bảo vật."]

    role_entry = None
    if roles:
        role_entry = {
            "id": uid,
            "name_kr": name,
            "name_vn": name,
            "role_count": len(roles),
            "job": job,
            "trade": 1,
            "npc_class": 1,
            "clan": 1,
            "roles": roles,
        }

    shop_item = None
    if shop_entries is not None:
        shop_item = {
            "uid": uid,
            "role": 0,
            "entries": shop_entries,
        }

    text_entry = {
        "name": name,
        "title": title,
        "greet_short": greet_s,
        "greet_long": greet_l,
        "bye": "Chúc thiếu hiệp thượng lộ bình an!",
        "job": job,
    }
    return role_entry, shop_item, text_entry


def patch_zone_npc_tables(
    zone_prefix: str,
    npcs: list,
    raws: dict,
    tpl_roles: dict,
    tpl_shops: dict,
):
    rk = f"{zone_prefix}_npc_roles"
    sk = f"{zone_prefix}_npc_shop"
    tk = f"{zone_prefix}_npc_texts"

    def load_ta(guid):
        env = UnityPy.load(raws[f"bin/Data/{guid}"])
        ta = next(o.read() for o in env.objects if o.type == ClassIDType.TextAsset)
        txt = ta.m_Script if isinstance(ta.m_Script, str) else bytes(ta.m_Script).decode("utf-8", "replace")
        return env, ta, json.loads(txt)

    env_r, ta_r, data_r = load_ta(GUIDS[rk])
    env_s, ta_s, data_s = load_ta(GUIDS[sk])
    env_t, ta_t, data_t = load_ta(GUIDS[tk])

    uid_set = {n["uid"] for n in npcs}
    roles_list = [x for x in data_r.get("npcs", []) if x.get("id") not in uid_set]
    shops_list = [x for x in data_s.get("lists", []) if x.get("uid") not in uid_set]

    added_roles = 0
    added_shops = 0
    for npc in npcs:
        r_ent, s_ent, t_ent = build_npc_spec(npc["uid"], npc["name"], npc["title"], tpl_roles, tpl_shops)
        if r_ent is not None:
            roles_list.append(r_ent)
            added_roles += 1
        if s_ent is not None:
            shops_list.append(s_ent)
            added_shops += 1
        data_t[str(npc["uid"])] = t_ent

    data_r["npcs"] = roles_list
    data_s["lists"] = shops_list

    for guid, env, ta, obj in (
        (GUIDS[rk], env_r, ta_r, data_r),
        (GUIDS[sk], env_s, ta_s, data_s),
        (GUIDS[tk], env_t, ta_t, data_t),
    ):
        ta.m_Script = json.dumps(obj, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        ta.save()
        out_p = os.path.join(DATA_DIR, guid)
        with open(out_p, "wb") as f:
            f.write(env.file.save())

        # Round-trip verify
        ve = UnityPy.load(out_p)
        vta = next(o.read() for o in ve.objects if o.type == ClassIDType.TextAsset)
        vtxt = vta.m_Script if isinstance(vta.m_Script, str) else bytes(vta.m_Script).decode("utf-8")
        vj = json.loads(vtxt)
        assert isinstance(vj, dict)

    print(
        f"Patched {zone_prefix}: {len(npcs)} NPCs -> roles={len(roles_list)} (+{added_roles}), "
        f"shops={len(shops_list)} (+{added_shops}), texts={len(data_t)}"
    )


def main():
    update_hainam_zonekey()

    targets = {f"bin/Data/{g}" for g in GUIDS.values()}
    raws = read_dpk_entries(DPK_PATH, targets)

    def load_dpk_json(guid):
        env = UnityPy.load(raws[f"bin/Data/{guid}"])
        ta = next(o.read() for o in env.objects if o.type == ClassIDType.TextAsset)
        txt = ta.m_Script if isinstance(ta.m_Script, str) else bytes(ta.m_Script).decode("utf-8", "replace")
        return json.loads(txt)

    nr = load_dpk_json(GUIDS["nuran_npc_roles"])
    ns = load_dpk_json(GUIDS["nuran_npc_shop"])
    tpl_roles = {npc["id"]: npc["roles"] for npc in nr["npcs"] if npc["id"] in (22001, 22003, 22005, 22006, 22008)}
    tpl_shops = {lst["uid"]: lst["entries"] for lst in ns["lists"] if lst["uid"] in (22001, 22003, 22005, 22006, 22008) and lst.get("role", 0) == 0}
    assert len(tpl_roles) == 5 and len(tpl_shops) == 5

    hn_npcs = extract_npcs_from_bundle(HAINAM_BUNDLE)
    td_npcs = extract_npcs_from_bundle(THANHDAO_BUNDLE)
    print(f"Extracted NPCs from bundles: HaiNam={len(hn_npcs)}, ThanhDao={len(td_npcs)}")

    patch_zone_npc_tables("non_pk", hn_npcs, raws, tpl_roles, tpl_shops)
    patch_zone_npc_tables("gyodo", td_npcs, raws, tpl_roles, tpl_shops)


if __name__ == "__main__":
    main()
