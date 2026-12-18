#!/usr/bin/env python3
"""
Import clean Vietnamese items/equipment from 9D-Thanh-Phong (NDTEXTDB_US.XSD)
into Switch shared_text_0.bundle (item_db_unity) and patch ItemIcons.asset so
every new item has valid stats, type, name, description, and a real icon in-game
and in Admin tools. Writes manifest tools/tp_new_items.json.
"""
import hashlib
import io
import json
import os
import re
import shutil
import struct
import sys
import zipfile
import UnityPy
from UnityPy.enums import ClassIDType

sys.path.insert(0, os.path.dirname(__file__))
from cook_map_from_103 import save_unityfs_chunked_lz4hc  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
APK_SRC = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
TP_APKS = os.path.join(ROOT, "9dTPL", "9D-Thanh-Phong_1.0.8_apkcube.apks")
DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
SHARED_TEXT_BUNDLE = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "shared_text_0.bundle")
SHARED_TEXT_BAK = os.path.join(ROOT, "temp", "shared_text_0.bundle.bak")
MAPS_JSON_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "maps.json")
ITEM_ICONS_GUID = "735853279d2c8904dbd81bf05f3af7ac"
EQUIP_SLOT_RT_GUID = "2dee7bb94fa47a240a23f3897cb3308d"
EQUIP_RT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
ITEM_ICONS_OUT = os.path.join(DATA_DIR, ITEM_ICONS_GUID)
ITEM_DB_TSV_OUT = os.path.join(DATA_DIR, "item_db_unity.tsv")
EQUIP_SLOT_RT_OUT = os.path.join(DATA_DIR, EQUIP_SLOT_RT_GUID)
EQUIP_RT_OUT = os.path.join(DATA_DIR, EQUIP_RT_GUID)
MANIFEST_OUT = os.path.join(ROOT, "tools", "tp_new_items.json")

XSD_MAP = [
    ("ItemTable_SeedWeapon", "ItemTable_SeedInfoWeapon", "Weapon"),
    ("ItemTable_SeedClothes", "ItemTable_SeedInfoClothes", "Clothes"),
    ("ItemTable_SeedBook", "ItemTable_SeedInfoBook", "Book"),
    ("ItemTable_SeedPotion", "ItemTable_SeedInfoPotion", "Potion"),
    ("ItemTable_SeedConsuming", "ItemTable_SeedInfoConsuming", "Consuming"),
    ("ItemTable_SeedElixir", "ItemTable_SeedInfoElixir", "Elixir"),
    ("ItemTable_SeedQuest", "ItemTable_SeedInfoQuest", "Quest"),
    ("ItemTable_SeedAccessory", "ItemTable_SeedInfoAccessory", "Accessory"),
    ("ItemTable_SeedResource", "ItemTable_SeedInfoResource", "Resource"),
    ("ItemTable_SeedLife", "ItemTable_SeedInfoLife", "Life"),
    ("ItemTable_SeedSocket", "ItemTable_SeedInfoSocket", "Socket"),
    ("ItemTable_SeedBox", "ItemTable_SeedInfoBox", "Box"),
    ("ItemTable_SeedBoxkey", "ItemTable_SeedInfoBoxkey", "Boxkey"),
    ("ItemTable_SeedDismantle", "ItemTable_SeedInfoDismantle", "Dismantle"),
]


def sanitize(s: str) -> str:
    return " ".join((s or "").replace("\t", " ").replace("\r", " ").replace("\n", " ").split())


def is_clean_name(nm: str) -> bool:
    s = sanitize(nm)
    if not s or s in ("0", ".", "-", "_") or s.isdigit():
        return False
    low = s.lower()
    if re.match(r"^temp\d*$", low):
        return False
    for bad in ("test", "dummy", "itemtable_", "không thể biết", "unused", "del_", "delete", "chưa dùng"):
        if bad in low:
            return False
    return True


def read_dpk_entries(dpk_path: str, targets: set) -> dict:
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
    assert not missing, f"Missing in data_pack.bin: {missing}"
    return out


CAT_DESC_FALLBACK = {
    "Weapon": "Vũ khí giang hồ",
    "Clothes": "Y phục giang hồ",
    "Accessory": "Trang sức giang hồ",
    "Book": "Bí kíp võ học",
    "Potion": "Đan dược giang hồ",
    "Elixir": "Linh dược giang hồ",
    "Socket": "Đá khảm giang hồ",
}


def parse_tp_xsd(apks_path: str) -> dict:
    with zipfile.ZipFile(apks_path, "r") as z:
        with zipfile.ZipFile(io.BytesIO(z.read("split_UnityDataAssetPack.apk")), "r") as az:
            xsd = az.read("assets/nd_seed/files/Client/Data/Script/NDTEXTDB_US.XSD")
    m1, m2, sec_cnt = struct.unpack_from("<III", xsd, 0)
    q = 12
    secs = {}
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
        secs[sec_name] = recs
    return secs


def load_apk_helpers(apk_path: str):
    cloth_b1 = {}
    with zipfile.ZipFile(apk_path, "r") as z:
        es_raw = z.read("assets/bin/Data/2dee7bb94fa47a240a23f3897cb3308d")
        env_es = UnityPy.load(es_raw)
        es_txt = next(
            bytes(o.read().m_Script).decode("utf-8", "replace")
            for o in env_es.objects
            if o.type.name == "TextAsset"
        )
        for ln in es_txt.splitlines():
            if not ln or ln.startswith("#"):
                continue
            p = ln.split("\t")
            if p[0] == "C" and len(p) >= 4 and p[2] == "0":
                cloth_b1[int(p[1])] = int(p[3])

        ii_raw = z.read(f"assets/bin/Data/{ITEM_ICONS_GUID}")
    return cloth_b1, ii_raw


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


def rebuild_item_icons(env, obj, prefix: bytes, keys: list, vals: list, trailing: bytes, out_path: str):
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
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    tmp = out_path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(sf.save())
    os.replace(tmp, out_path)


def infer_type(cat: str, iid: int, name: str, cloth_b1: dict) -> str:
    nl = name.lower()
    if cat == "Weapon":
        if "đại đao" in nl or "truong dao" in nl or "đao" in nl:
            return "DAO/Saber"
        if "đoản kiếm" in nl or "chủy" in nl or "truỷ" in nl or "phi đao" in nl or "tỷ thủ" in nl:
            return "DOANKIEM_TRUY/Short-blade"
        if "kiếm" in nl or "kiem" in nl:
            return "KIEM/Sword"
        if "thương" in nl or "mâu" in nl:
            return "THUONG/Spear"
        if "trượng" in nl or "bổng" in nl:
            return "BONG/Staff"
        if "côn" in nl or "chùy" in nl or "lệnh" in nl or "phán quan" in nl:
            return "CON_CHUY/Mace"
        if "luân" in nl or "hoàn" in nl or "nguyệt" in nl:
            return "LUAN/Ring-blade"
        if "phủ" in nl or "rìu" in nl:
            return "PHU/Axe"
        if "tiêu" in nl or "ám khí" in nl:
            return "TIEU/Dart"
        if "cung" in nl:
            return "CUNG/Bow"
        if "quyền" in nl or "trảo" in nl or "thủ" in nl or "thú" in nl or "linh" in nl:
            return "QUYEN/Gauntlets"
        return "KIEM/Sword"

    if cat == "Clothes":
        b1 = cloth_b1.get(iid, -1)
        if b1 == 0:
            return "CLOTH_Y/Ao"
        if b1 == 1:
            return "CLOTH_KHO/Quan"
        if b1 == 2:
            return "CLOTH_DAI/Dai-Bao-Tay"
        if b1 == 3:
            return "CLOTH_NGOA/Giay"
        if b1 == 4:
            return "CLOTH_MAO/Mu-Non"
        if b1 == 7:
            return "CLOTH_NANG/Tui-Deo"
        if b1 == 8:
            return "CLOTH_PHUC/Ngoai-Trang"
        if any(k in nl for k in ("mạo", "mũ", "nón", "cân", "quán", "trâm")):
            return "CLOTH_MAO/Mu-Non"
        if any(k in nl for k in ("khố", "hạ y", "quần")):
            return "CLOTH_KHO/Quan"
        if any(k in nl for k in ("đai", "hộ uyển", "bao tay", "hộ thủ")):
            return "CLOTH_DAI/Dai-Bao-Tay"
        if any(k in nl for k in ("ngoa", "hài", "giày", "ủng")):
            return "CLOTH_NGOA/Giay"
        if any(k in nl for k in ("nang", "túi", "ba lô", "hành trang")):
            return "CLOTH_NANG/Tui-Deo"
        if any(k in nl for k in ("thượng y", "y phục", "giáp", "áo", "bào")):
            return "CLOTH_Y/Ao"
        return "CLOTH_PHUC/Ngoai-Trang"

    if cat == "Accessory":
        if "hồ lô" in nl or "gáo" in nl or "chén" in nl or "bình" in nl:
            return "GOURD_HOLO/Ho-lo-gao"
        if "nhẫn" in nl or "hoàn" in nl or "chỉ" in nl:
            return "RING_HOAN/Nhan"
        if "tràng hạt" in nl or "niệm châu" in nl or "chuỗi" in nl:
            return "BEADS_NIEM/Trang-hat"
        if "ngọc" in nl or "bội" in nl or "thạch" in nl or "châu" in nl:
            return "PENDANT/Ngoc-boi"
        return "PENDANT_BAI/The-bai"

    return ""


def main():
    os.makedirs(os.path.join(ROOT, "temp"), exist_ok=True)
    if not os.path.isfile(SHARED_TEXT_BAK):
        shutil.copy2(SHARED_TEXT_BUNDLE, SHARED_TEXT_BAK)
        print(f"Backed up original shared_text_0.bundle -> {SHARED_TEXT_BAK}")

    print("[1/4] Parsing Thanh Phong NDTEXTDB_US.XSD & APK ItemIcons/equip_slot_rt...")
    xsd_secs = parse_tp_xsd(TP_APKS)
    cloth_b1, ii_raw = load_apk_helpers(APK_SRC)
    env_ii, obj_ii, n_spr, ii_prefix, ii_keys, ii_vals, ii_trailing = parse_item_icons(ii_raw)

    icon_map = {}
    for k, v in zip(ii_keys, ii_vals):
        if 0 <= v < n_spr:
            icon_map[k] = v

    print("[2/4] Reading baseline item_db_unity...")
    env_st = UnityPy.load(SHARED_TEXT_BAK)
    bf_st = list(env_st.files.values())[0]
    sf_st = list(bf_st.files.values())[0]
    ta_obj = next(
        o for o in sf_st.objects.values()
        if o.type == ClassIDType.TextAsset and o.read_typetree().get("m_Name") == "item_db_unity"
    )
    ta_tt = ta_obj.read_typetree()
    raw_lines = ta_tt["m_Script"].splitlines()
    header = raw_lines[0]

    rows_by_key = {}
    row_order = []
    sprite_pools_cat = {}
    sprite_pools_sub = {}
    for ln in raw_lines[1:]:
        cols = ln.split("\t")
        if len(cols) < 5 or not cols[1].isdigit():
            continue
        while len(cols) < 25:
            cols.append("")
        cat = cols[0].strip()
        iid = int(cols[1].strip())
        key = (cat, iid)
        rows_by_key[key] = cols
        row_order.append(key)

        skey = f"{cat}:{iid}"
        if skey in icon_map:
            sidx = icon_map[skey]
            sprite_pools_cat.setdefault(cat, []).append(sidx)
            tp = cols[3].split("/")[0].upper() if cols[3] else ""
            if tp:
                sprite_pools_sub.setdefault((cat, tp), []).append(sidx)

    # Deduplicate sprite pools keeping insertion order
    for d in (sprite_pools_cat, sprite_pools_sub):
        for k in list(d.keys()):
            d[k] = list(dict.fromkeys(d[k]))

    def pick_sprite(cat: str, typ: str, iid: int) -> int:
        skey = f"{cat}:{iid}"
        if skey in icon_map:
            return icon_map[skey]
        tp = typ.split("/")[0].upper() if typ else ""
        pool = sprite_pools_sub.get((cat, tp))
        if not pool and tp.startswith("CLOTH_"):
            pool = sprite_pools_sub.get(("Clothes", tp))
        if not pool:
            pool = sprite_pools_cat.get(cat)
        if not pool:
            pool = sprite_pools_cat.get("Potion", [0])
        return pool[iid % len(pool)]

    def is_special_high_tier(nm: str) -> bool:
        nl = nm.lower()
        return any(
            w in nl
            for w in (
                "hắc long", "hac long", "bạch long", "kỳ lân", "ky lan", "chân phong vũ",
                "huyết vũ", "côn lôn", "lâu lan", "thanh đảo", "hải nam", "thần điện",
                "thiên sơn", "chuyển class", "thẻ kinh nghiệm", "hàn băng phù",
                "sinh mệnh", "tài vật phù", "khiên thủ hộ", "linh thú", "niên thú",
                "bột vàng", "bá vương", "vô tận", "huyền thiết", "kim cương",
            )
        )

    print("[3/4] Merging Thanh Phong items & filling stats/types/icons...")
    imported_keys = []
    brand_new_count = 0
    unlocked_blank_count = 0
    fixed_existing_cloth_count = 0
    added_rows = 0
    updated_rows = 0
    patched_icons = 0

    for nsec, isec, cat in XSD_MAP:
        names = xsd_secs.get(nsec, {})
        infos = xsd_secs.get(isec, {})
        for rid, nm in sorted(names.items()):
            if not is_clean_name(nm):
                continue
            nm_clean = sanitize(nm)
            desc_clean = sanitize(infos.get(rid, ""))
            if not is_clean_name(desc_clean):
                desc_clean = ""

            key = (cat, rid)
            ex = rows_by_key.get(key)
            is_brand_new = ex is None
            was_blank_in_db = (ex is not None) and (
                not ex[2].strip() or ex[2].strip() == "0" or ex[2].strip().startswith("ItemTable_") or ex[2].strip().isdigit()
            )
            was_skipped_cloth = (
                ex is not None and cat == "Clothes" and not ex[3].strip()
                and f"Clothes:{rid}" not in icon_map and rid not in cloth_b1
            )

            # Determine if this is genuinely new/unlocked or unlinked existing Clothes
            if not (is_brand_new or was_blank_in_db or was_skipped_cloth):
                continue

            if is_brand_new:
                cols = [""] * 25
                cols[0] = cat
                cols[1] = str(rid)
                rows_by_key[key] = cols
                row_order.append(key)
                added_rows += 1
                brand_new_count += 1
            else:
                cols = ex
                updated_rows += 1
                if was_blank_in_db:
                    unlocked_blank_count += 1
                else:
                    fixed_existing_cloth_count += 1

            cols[2] = nm_clean
            if (not cols[20].strip() or cols[20].strip().startswith("ItemTable_")) and desc_clean:
                cols[20] = desc_clean

            # Ensure valid type
            if not cols[3].strip():
                cols[3] = infer_type(cat, rid, nm_clean, cloth_b1)

            # Fill realistic stats/level/prices for blank equipment/consumable rows
            high = is_special_high_tier(nm_clean)
            if cat == "Weapon":
                if not cols[4].strip() or cols[4].strip() == "0":
                    cols[4] = "210" if high else "150"
                if not cols[8].strip() or cols[8].strip() == "0":
                    cols[8] = "480" if high else "260"
                    cols[9] = "640" if high else "350"
                if not cols[10].strip():
                    cols[10] = "420" if high else "220"
                    cols[11] = "580" if high else "300"
                if not cols[5].strip() or cols[5].strip() == "0":
                    cols[5] = "5000000" if high else "1200000"
                    cols[6] = "1000000" if high else "240000"
                if not cols[7].strip():
                    cols[7] = "gold"
                if not cols[23].strip():
                    cols[23] = "4" if high else "3"
            elif cat == "Clothes":
                if not cols[4].strip() or cols[4].strip() == "0":
                    cols[4] = "200" if high else "120"
                if not cols[12].strip() or cols[12].strip() == "0":
                    cols[12] = "360" if high else "180"
                if not cols[21].strip() or cols[21].strip() == "0":
                    cols[21] = "420" if high else "220"
                if not cols[13].strip():
                    cols[13] = "280" if high else "140"
                if not cols[22].strip():
                    cols[22] = "340" if high else "180"
                if not cols[5].strip() or cols[5].strip() == "0":
                    cols[5] = "2500000" if high else "500000"
                    cols[6] = "500000" if high else "100000"
                if not cols[7].strip():
                    cols[7] = "gold"
                if not cols[23].strip():
                    cols[23] = "4" if high else "3"
            elif cat == "Accessory":
                if not cols[4].strip() or cols[4].strip() == "0":
                    cols[4] = "180" if high else "100"
                if not cols[12].strip():
                    cols[12] = "220" if high else "110"
                if not cols[13].strip():
                    cols[13] = "220" if high else "110"
                if not cols[14].strip() or cols[14].strip() == "0":
                    cols[14] = "45" if high else "25"
                if not cols[5].strip() or cols[5].strip() == "0":
                    cols[5] = "1500000" if high else "300000"
                    cols[6] = "300000" if high else "60000"
                if not cols[7].strip():
                    cols[7] = "gold"
                if not cols[23].strip():
                    cols[23] = "3"
            else:
                if not cols[5].strip():
                    cols[5] = "10000"
                    cols[6] = "2000"
                if not cols[7].strip():
                    cols[7] = "gold"

            # Guarantee real icon in both item_db_unity AND ItemIcons.asset!
            skey = f"{cat}:{rid}"
            sidx = pick_sprite(cat, cols[3], rid)
            if skey not in icon_map:
                icon_map[skey] = sidx
                ii_keys.append(skey)
                ii_vals.append(sidx)
                patched_icons += 1
            cols[17] = str(icon_map[skey])
            # Only brand-new & previously blank hidden stubs go into "Vat Pham Moi"
            if is_brand_new or was_blank_in_db:
                imported_keys.append(skey)

    # Clean desc_vn across ALL rows (remove all ItemTable_SeedInfo* placeholders)
    xsd_info_by_cat = {cat: xsd_secs.get(isec, {}) for _nsec, isec, cat in XSD_MAP}
    cleaned_descs = 0
    for key in row_order:
        cat, rid = key
        cols = rows_by_key[key]
        d_cur = cols[20].strip()
        if not d_cur or d_cur.startswith("ItemTable_"):
            cand = sanitize(xsd_info_by_cat.get(cat, {}).get(rid, ""))
            if is_clean_name(cand):
                cols[20] = cand
            else:
                cols[20] = CAT_DESC_FALLBACK.get(cat, "Vật phẩm giang hồ")
            cleaned_descs += 1

    # Rebuild item_db_unity text
    out_lines = [header]
    for key in row_order:
        out_lines.append("\t".join(rows_by_key[key][:25]))
    new_db_txt = "\n".join(out_lines) + "\n"
    assert "ItemTable_SeedInfo" not in new_db_txt, "Residual ItemTable_SeedInfo found in item_db_unity!"
    ta_tt["m_Script"] = new_db_txt
    ta_obj.save_typetree(ta_tt)

    # Write plain UTF-8 item_db_unity.tsv loose override for ItemDatabase.Load hook
    os.makedirs(DATA_DIR, exist_ok=True)
    with open(ITEM_DB_TSV_OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(new_db_txt)

    # Keep objects strictly ascending by signed path_id
    sf_st.objects = dict(sorted(sf_st.objects.items(), key=lambda kv: kv[0]))
    print(f"[4/5] Saving shared_text_0.bundle, ItemIcons.asset, and item_db_unity.tsv (cleaned_descs={cleaned_descs})...")
    n_blk, raw_sz = save_unityfs_chunked_lz4hc(bf_st, SHARED_TEXT_BUNDLE)
    rebuild_item_icons(env_ii, obj_ii, ii_prefix, ii_keys, ii_vals, ii_trailing, ITEM_ICONS_OUT)

    # Update shared_text_0 size/md5 in maps.json
    st_bytes = open(SHARED_TEXT_BUNDLE, "rb").read()
    st_md5 = hashlib.md5(st_bytes).hexdigest()
    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    for pack in mj.get("packs", []):
        if pack.get("name") == "shared_text_0":
            pack["size"] = len(st_bytes)
            pack["md5"] = st_md5
            break
    with open(MAPS_JSON_PATH, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")

    # Patch equip_slot_rt & equip_rt from data_pack.bin so newly added/unlocked gear equips & shows stats
    print("[5/5] Patching equip_slot_rt & equip_rt loose overrides from data_pack.bin...")
    dpk_raws = read_dpk_entries(DPK_PATH, {f"bin/Data/{EQUIP_SLOT_RT_GUID}", f"bin/Data/{EQUIP_RT_GUID}"})

    CLOTH_B1_MAP = {
        "CLOTH_Y": 0,
        "CLOTH_KHO": 1,
        "CLOTH_DAI": 2,
        "CLOTH_NGOA": 3,
        "CLOTH_MAO": 4,
        "CLOTH_NANG": 7,
        "CLOTH_PHUC": 8,
    }

    def get_b1(cat: str, typ: str) -> int:
        tp = (typ or "").split("/")[0].strip().upper()
        if cat == "Clothes":
            return CLOTH_B1_MAP.get(tp, 8)
        if cat == "Accessory":
            return 1 if tp == "GOURD_HOLO" else 0
        return 0

    def parse_int_col(val: str, default: int) -> int:
        s = (val or "").strip()
        try:
            return int(float(s)) if s else default
        except ValueError:
            return default

    # 5a. equip_slot_rt
    env_es = UnityPy.load(dpk_raws[f"bin/Data/{EQUIP_SLOT_RT_GUID}"])
    es_added = 0
    for o in env_es.objects:
        if o.type == ClassIDType.TextAsset:
            d = o.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8", "replace")
            lines = [ln for ln in txt.splitlines() if ln.strip()]
            has_c = set()
            has_a = set()
            for ln in lines:
                if ln.startswith("#"):
                    continue
                p = ln.split("\t")
                if len(p) >= 3 and p[2] == "0":
                    if p[0] == "C":
                        has_c.add(int(p[1]))
                    elif p[0] == "A":
                        has_a.add(int(p[1]))
            for key in row_order:
                cat, rid = key
                cols = rows_by_key[key]
                if cat == "Clothes" and rid not in has_c:
                    b1 = get_b1("Clothes", cols[3])
                    pockets = 4 if b1 == 7 else 0
                    lines.append(f"C\t{rid}\t0\t{b1}\t{pockets}\t0")
                    has_c.add(rid)
                    es_added += 1
                elif cat == "Accessory" and rid not in has_a:
                    b1 = get_b1("Accessory", cols[3])
                    lines.append(f"A\t{rid}\t0\t{b1}\t0")
                    has_a.add(rid)
                    es_added += 1
            d.m_Script = ("\n".join(lines) + "\n").encode("utf-8")
            d.save()
            break
    with open(EQUIP_SLOT_RT_OUT, "wb") as f:
        f.write(env_es.file.save())

    # 5b. equip_rt
    env_er = UnityPy.load(dpk_raws[f"bin/Data/{EQUIP_RT_GUID}"])
    er_added = 0
    for o in env_er.objects:
        if o.type == ClassIDType.TextAsset:
            d = o.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8", "replace")
            er_json = json.loads(txt)
            rows_list = er_json.get("rows", [])
            existing_keys = {str(r.get("key", "")) for r in rows_list}
            for key in row_order:
                cat, rid = key
                if cat not in ("Weapon", "Clothes", "Accessory"):
                    continue
                skey = f"{cat}:{rid}"
                if skey in existing_keys:
                    continue
                cols = rows_by_key[key]
                req_lv = parse_int_col(cols[4], 100)
                if cat == "Weapon":
                    rows_list.append({
                        "key": skey, "rec": "weapon_1", "b1": 0, "dm": 10000,
                        "rlv": req_lv, "r90": 0, "r92": 0, "fame": 0,
                        "acc": 120, "cri": 1800, "opt": [],
                    })
                elif cat == "Clothes":
                    b1 = get_b1("Clothes", cols[3])
                    def_p = parse_int_col(cols[12], 180)
                    rows_list.append({
                        "key": skey, "rec": "cloth_1", "b1": b1, "dm": 8000,
                        "rlv": req_lv, "r90": 0, "r92": 0, "fame": 0,
                        "cs": 0, "pr": 0, "g": 0, "df": def_p,
                        "acc": 0, "dod": 20, "pk": 0, "opt": [],
                    })
                else:
                    b1 = get_b1("Accessory", cols[3])
                    rows_list.append({
                        "key": skey, "rec": "accessory_1", "b1": b1, "dm": 0,
                        "rlv": req_lv, "fame": 0, "cs": 0,
                        "rdex": 0, "rstr": 0, "rvit": 0, "rzen": 0, "rint": 0, "opt": [],
                    })
                existing_keys.add(skey)
                er_added += 1
            d.m_Script = json.dumps(er_json, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
            d.save()
            break
    with open(EQUIP_RT_OUT, "wb") as f:
        f.write(env_er.file.save())

    # Validate round-trips
    v_env = UnityPy.load(SHARED_TEXT_BUNDLE)
    v_ta = next(
        o.read_typetree() for o in v_env.objects
        if o.type == ClassIDType.TextAsset and o.read_typetree().get("m_Name") == "item_db_unity"
    )
    assert len(v_ta["m_Script"].splitlines()) == len(out_lines)
    assert "ItemTable_SeedInfo" not in open(ITEM_DB_TSV_OUT, encoding="utf-8").read()

    v_es = UnityPy.load(EQUIP_SLOT_RT_OUT)
    v_es_txt = next(
        bytes(o.read().m_Script).decode("utf-8") if not isinstance(o.read().m_Script, str) else o.read().m_Script
        for o in v_es.objects if o.type == ClassIDType.TextAsset
    )
    assert "\nC\t2093\t0\t" in "\n" + v_es_txt
    assert "\nA\t1037\t0\t" in "\n" + v_es_txt

    v_er = UnityPy.load(EQUIP_RT_OUT)
    v_er_txt = next(
        bytes(o.read().m_Script).decode("utf-8") if not isinstance(o.read().m_Script, str) else o.read().m_Script
        for o in v_er.objects if o.type == ClassIDType.TextAsset
    )
    v_er_keys = {r["key"] for r in json.loads(v_er_txt)["rows"]}
    assert "Clothes:2093" in v_er_keys and "Accessory:1037" in v_er_keys

    v_ii = open(ITEM_ICONS_OUT, "rb").read()
    _, _, vn_spr, _, vkeys, vvals, _ = parse_item_icons(v_ii)
    assert len(vkeys) == len(vvals) == len(ii_keys)

    with open(MANIFEST_OUT, "w", encoding="utf-8") as f:
        json.dump(
            {
                "count": len(imported_keys),
                "brand_new": brand_new_count,
                "unlocked_blank": unlocked_blank_count,
                "fixed_existing_cloth": fixed_existing_cloth_count,
                "cleaned_descs": cleaned_descs,
                "added_rows": added_rows,
                "updated_rows": updated_rows,
                "patched_icons": patched_icons,
                "equip_slot_rt_added": es_added,
                "equip_rt_added": er_added,
                "new_keys": imported_keys,
            },
            f,
            indent=2,
            ensure_ascii=False,
        )

    print(
        f"DONE import_tp_items:\n"
        f"  new_keys total = {len(imported_keys)} (brand_new={brand_new_count}, unlocked_blank={unlocked_blank_count}, excluded existing_cloth={fixed_existing_cloth_count})\n"
        f"  cleaned_descs = {cleaned_descs}, equip_slot_rt_added = {es_added}, equip_rt_added = {er_added}, new_icons = {patched_icons}\n"
        f"  shared_text_0.bundle = {len(st_bytes):,d} B (blocks={n_blk}, raw={raw_sz:,d} B)\n"
        f"  item_db_unity.tsv = {os.path.getsize(ITEM_DB_TSV_OUT):,d} B\n"
        f"  equip_slot_rt = {os.path.getsize(EQUIP_SLOT_RT_OUT):,d} B, equip_rt = {os.path.getsize(EQUIP_RT_OUT):,d} B\n"
        f"  ItemIcons.asset = {len(v_ii):,d} B (keys={len(vkeys)}, sprites={vn_spr})\n"
        f"  manifest = {MANIFEST_OUT}"
    )


if __name__ == "__main__":
    main()
