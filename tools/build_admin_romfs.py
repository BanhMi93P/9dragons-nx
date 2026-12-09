#!/usr/bin/env python3
"""
Build-time asset, font, icon, and Vietnamese database generator for 9d_admin.nro.
Outputs into work/savemod_nx/:
  - icon.jpg (256x256 baseline RGB JPEG from admin_tool.png)
  - romfs/font16.bin, romfs/font20.bin, romfs/font26.bin (NDF1 antialiased alpha atlases)
  - romfs/icons.bin    (NDIC 48x48 RGB565 zlib-compressed item icons from ItemIcons.asset)
  - romfs/items_vi.tsv (26-col enriched Vietnamese item/equipment DB w/ gender & clan)
  - romfs/titles_vi.tsv  (id\tslotFirst\tslotCount\tclan\tname\teffSummary)
  - romfs/fame_vi.tsv    (tier\tfame_need\tfame_vi\tinfamy_need\tinfamy_vi)
  - romfs/maps_vi.tsv    (scene\tname_vi\tx\tz)
"""
import json
import os
import re
import struct
import zipfile
import zlib
from PIL import Image, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(ROOT, "work", "savemod_nx")
ROMFS_DIR = os.path.join(OUT_DIR, "romfs")

SRC_ICON = os.path.join(ROOT, "admin_tool.png")
SRC_APK = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
SRC_FONT = os.path.join(ROOT, "output", "9dragons_nx", "fonts", "Roboto-Regular.ttf")
SRC_SHARED_TEXT = os.path.join(ROOT, "temp", "text_tables", "shared_text_0.bundle.unpacked")
SRC_DATA_TEXT = os.path.join(ROOT, "temp", "text_tables", "data_text_0.bundle.unpacked")

CARD_BG = (29, 36, 48, 255)
ICON_DIM = 48


def build_icon():
    os.makedirs(OUT_DIR, exist_ok=True)
    im = Image.open(SRC_ICON)
    if im.mode in ("RGBA", "LA") or ("transparency" in im.info):
        rgba = im.convert("RGBA")
        bg = Image.new("RGBA", rgba.size, (13, 17, 23, 255))
        im = Image.alpha_composite(bg, rgba).convert("RGB")
    else:
        im = im.convert("RGB")
    im = im.resize((256, 256), Image.Resampling.LANCZOS)
    out_path = os.path.join(OUT_DIR, "icon.jpg")
    im.save(out_path, format="JPEG", quality=92, subsampling=0, progressive=False, optimize=False)
    print(f"icon.jpg: {os.path.getsize(out_path)} B (256x256 RGB)")


def collect_codepoints():
    cps = set()
    for c in range(0x0020, 0x007F):
        cps.add(c)
    for c in range(0x00A0, 0x0100):
        cps.add(c)
    cps.update([0x0102, 0x0103, 0x0110, 0x0111, 0x0128, 0x0129,
                0x0168, 0x0169, 0x01A0, 0x01A1, 0x01AF, 0x01B0])
    for c in range(0x1EA0, 0x1EFA):
        cps.add(c)
    cps.update([
        0x2013, 0x2014, 0x2022, 0x2026,
        0x2190, 0x2191, 0x2192, 0x2193,
        0x25B2, 0x25BC, 0x25C0, 0x25B6, 0x25C4, 0x25BA,
        0x2605, 0x2713, 0x2717, 0x00B1, 0x00D7,
    ])
    return sorted(cps)


def build_font(px_size: int, out_name: str, codepoints):
    font = ImageFont.truetype(SRC_FONT, px_size)
    ascent, descent = font.getmetrics()
    line_height = ascent + descent

    entries = []
    bitmap_chunks = []
    data_off = 0

    for cp in codepoints:
        ch = chr(cp)
        try:
            adv = int(round(font.getlength(ch)))
        except Exception:
            adv = px_size // 2
        if adv < 1 and cp != 0x0020:
            adv = px_size // 2

        bbox = font.getbbox(ch, anchor="ls")
        if bbox is None or cp == 0x0020:
            w, h, xoff, yoff = 0, 0, 0, 0
            entries.append((cp, xoff, yoff, w, h, adv, 0, data_off))
            continue

        x0, y0, x1, y1 = bbox
        gw = max(0, x1 - x0)
        gh = max(0, y1 - y0)
        if gw == 0 or gh == 0:
            entries.append((cp, 0, 0, 0, 0, adv, 0, data_off))
            continue

        mask = font.getmask(ch, mode="L", anchor="ls")
        mw, mh = mask.size
        if mw <= 0 or mh <= 0:
            entries.append((cp, 0, 0, 0, 0, adv, 0, data_off))
            continue

        raw = bytes(mask)
        # x0, y0 relative to baseline-left ("ls"); offset relative to top of line = ascent + y0
        xoff = int(x0)
        yoff = int(ascent + y0)
        entries.append((cp, xoff, yoff, mw, mh, adv, 0, data_off))
        bitmap_chunks.append(raw)
        data_off += len(raw)

    bitmap_blob = b"".join(bitmap_chunks)
    header = struct.pack("<4sIIII", b"NDF1", len(entries), line_height, ascent, len(bitmap_blob))
    table = b"".join(struct.pack("<IhhHHHHI", *e) for e in entries)

    out_path = os.path.join(ROMFS_DIR, out_name)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(table)
        f.write(bitmap_blob)
    print(f"{out_name}: {len(entries)} glyphs, line_h={line_height}, ascent={ascent}, size={os.path.getsize(out_path)} B")


def sanitize_tsv(s: str) -> str:
    return " ".join(s.replace("\t", " ").replace("\r", " ").replace("\n", " ").split())


def extract_text_asset(buf: bytes, name_bytes: bytes) -> str:
    idx = 0
    while True:
        p = buf.find(name_bytes, idx)
        if p < 0:
            raise RuntimeError(f"TextAsset {name_bytes!r} not found")
        if p >= 4 and struct.unpack_from("<I", buf, p - 4)[0] == len(name_bytes):
            aligned = (len(name_bytes) + 3) & ~3
            tlen = struct.unpack_from("<I", buf, p + aligned)[0]
            if 10 <= tlen <= 10_000_000:
                return buf[p + aligned + 4 : p + aligned + 4 + tlen].decode("utf-8", "replace")
        idx = p + 1


def _rgba_to_rgb565_bytes(im: Image.Image) -> bytes:
    """Alpha-composite over card background, resize to ICON_DIM, and pack LE RGB565."""
    bg = Image.new("RGBA", im.size, CARD_BG)
    comp = Image.alpha_composite(bg, im).convert("RGB")
    if comp.size != (ICON_DIM, ICON_DIM):
        comp = comp.resize((ICON_DIM, ICON_DIM), Image.Resampling.LANCZOS)
    raw = comp.tobytes()
    out = bytearray(ICON_DIM * ICON_DIM * 2)
    j = 0
    for i in range(0, len(raw), 3):
        r, g, b = raw[i], raw[i + 1], raw[i + 2]
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out[j] = v & 0xFF
        out[j + 1] = (v >> 8) & 0xFF
        j += 2
    return bytes(out)


def build_icons_pack() -> dict:
    import UnityPy
    import texture2ddecoder

    with zipfile.ZipFile(SRC_APK) as z:
        ii = z.read("assets/bin/Data/735853279d2c8904dbd81bf05f3af7ac")
        env = UnityPy.load(ii)
        obj = next(o for o in env.objects if o.type.name == "MonoBehaviour")
        raw = bytes(obj.get_raw_data())
        exts = [e.path for e in obj.assets_file.externals]

        p = 44
        n_spr = struct.unpack_from("<I", raw, p)[0]
        p += 4
        sprites = [struct.unpack_from("<iq", raw, p + 12 * i) for i in range(n_spr)]
        p += 12 * n_spr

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
        vals = struct.unpack_from(f"<{n_vals}i", raw, p)

        icon_map = {}
        for k, v in zip(keys, vals):
            if 0 <= v < n_spr:
                icon_map[k] = v
                icon_map[k.lower()] = v

        blobs = []
        ok = 0
        for i in range(n_spr):
            fid, _ = sprites[i]
            ext_path = exts[fid - 1]
            tex_raw = z.read("assets/bin/Data/" + ext_path)
            tex_env = UnityPy.load(tex_raw)
            tobj = next(o for o in tex_env.objects if o.type.name == "Texture2D")
            tr = bytes(tobj.get_raw_data())
            nlen = struct.unpack_from("<I", tr, 0)[0]
            tp = 4 + ((nlen + 3) & ~3)
            w, h, _csz, _, fmt = struct.unpack_from("<IIIII", tr, tp + 4)
            img_sz = struct.unpack_from("<I", tr, tp + 88)[0]
            astc_bytes = tr[tp + 92 : tp + 92 + img_sz]
            if fmt != 50:
                raise RuntimeError(f"Unexpected icon Texture2D format {fmt} at sprite {i}")
            bgra = texture2ddecoder.decode_astc(astc_bytes, w, h, 6, 6)
            im = Image.frombytes("RGBA", (w, h), bgra, "raw", "BGRA").transpose(Image.FLIP_TOP_BOTTOM)
            rgb565 = _rgba_to_rgb565_bytes(im)
            blobs.append(zlib.compress(rgb565, level=6))
            ok += 1

    hdr_size = 12
    tbl_size = len(blobs) * 8
    cur_off = hdr_size + tbl_size
    tbl = []
    for b in blobs:
        tbl.append((cur_off, len(b)))
        cur_off += len(b)

    out_path = os.path.join(ROMFS_DIR, "icons.bin")
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sIHH", b"NDIC", len(blobs), ICON_DIM, ICON_DIM))
        for off, csz in tbl:
            f.write(struct.pack("<II", off, csz))
        for b in blobs:
            f.write(b)
    print(f"icons.bin: {ok} icons ({ICON_DIM}x{ICON_DIM} RGB565 zlib), size={os.path.getsize(out_path)} B, keys={len(vals)}")
    return icon_map


def _parse_int(s: str) -> int:
    s = s.strip()
    if not s:
        return 0
    try:
        return int(float(s))
    except Exception:
        return 0


def _classify_item(cat: str, typ: str):
    """Map game category+type -> (primary_group 1..9, subtype_vi)."""
    tp = typ.split("/")[0].upper() if typ else ""

    if cat == "Weapon":
        wmap = {
            "KIEM": "Kiếm", "SWORD_KIEM": "Kiếm",
            "DAO": "Đao", "DAO_THUONG": "Đao/Thương",
            "BONG": "Bổng", "CON_CHUY": "Côn Chùy",
            "QUYEN": "Quyền/Triển Thủ", "FIST_QUYEN": "Quyền/Triển Thủ",
            "PHU": "Phủ (Rìu)", "AXE_PHU": "Phủ (Rìu)",
            "THUONG": "Thương", "SPEAR_SABER_POLE": "Trường Binh",
            "LUAN": "Luân", "RINGBLADE_LUAN": "Luân",
            "DOANKIEM": "Đoản Kiếm", "DOANKIEM_TRUY": "Đoản Kiếm/Chùy",
            "SHORTBLADE_DOANKIEM": "Đoản Kiếm",
            "TIEU": "Ám Khí/Tiêu", "CUNG": "Cung",
        }
        return 1, wmap.get(tp, "Vũ Khí")

    if cat == "Clothes":
        if tp in ("CLOTH_Y", "BODY_THAN"):
            return 2, "Áo (Thượng Y)"
        if tp in ("CLOTH_KHO", "LEG_KHO"):
            return 3, "Quần (Hạ Khố)"
        if tp in ("CLOTH_NGOA", "FOOT_GIAY"):
            return 4, "Giày / Hài"
        if tp in ("CLOTH_MAO", "CLOTH_MU", "HEAD_MAO"):
            return 5, "Mũ / Nón (Phụ Kiện)"
        if tp in ("CLOTH_DAI", "WAIST_DAI"):
            return 5, "Đai Lưng (Phụ Kiện)"
        if tp == "CLOTH_NANG":
            return 5, "Túi Đeo (Phụ Kiện)"
        if tp == "CLOTH_PHUC":
            return 7, "Ngoại Trang (Bộ Phục)"
        return 7, "Ngoại Trang"

    if cat == "Accessory":
        amap = {
            "GOURD_HOLO": "Hồ Lô (Phụ Kiện)",
            "BEADS_NIEM": "Tràng Hạt (Phụ Kiện)",
            "PENDANT_BAI": "Thẻ Bài (Phụ Kiện)",
            "PENDANT": "Ngọc Bội (Phụ Kiện)",
            "RING_HOAN": "Nhẫn / Hoàn (Phụ Kiện)",
        }
        return 5, amap.get(tp, "Phụ Kiện")

    if cat == "CashShop":
        return 7, "Kỳ Trân Các / Ngoại Trang"

    if cat in ("Potion", "Elixir", "Book", "Consuming", "Box", "Quest", "Resource"):
        imap = {
            "Potion": "Linh Dược / Hồi Phục",
            "Elixir": "Đan Dược (Linh Đan)",
            "Book": "Bí Kíp / Võ Học",
            "Consuming": "Vật Phẩm Tiêu Hao",
            "Box": "Rương / Hộp Quà",
            "Quest": "Vật Phẩm Nhiệm Vụ",
            "Resource": "Nguyên Liệu",
        }
        return 8, imap.get(cat, "Vật Phẩm")

    tmap = {
        "Socket": "Đá Khảm / Bảo Thạch",
        "Boxkey": "Chìa Khóa Rương",
        "Life": "Công Cụ Sinh Hoạt",
        "Dismantle": "Công Cụ Phân Giải",
    }
    return 9, tmap.get(cat, "Công Cụ")


def load_equip_rules() -> dict:
    """Extract gender (1=Nam, 2=Nữ, 3=Nam&Nữ) & clan (0=Mọi phái, 1..6=clan) from equip_rt."""
    rules = {}
    txt = ""
    with zipfile.ZipFile(SRC_APK) as z:
        fast_name = "assets/bin/Data/458aabecb6193e1469ae90a7f092bf6a"
        if fast_name in z.namelist():
            raw = z.read(fast_name)
            if b"\x08\x00\x00\x00equip_rt" in raw:
                txt = extract_text_asset(raw, b"equip_rt")
        if not txt:
            for info in z.infolist():
                nm = info.filename
                if not nm.startswith("assets/bin/Data/") or not (10000 < info.file_size < 15000000):
                    continue
                base = nm[16:]
                if len(base) != 32 or not all(c in "0123456789abcdef" for c in base):
                    continue
                with z.open(info) as f:
                    if b"\x08\x00\x00\x00equip_rt" not in f.read(8192):
                        continue
                txt = extract_text_asset(z.read(info), b"equip_rt")
                break
    if not txt:
        raise RuntimeError("equip_rt TextAsset not found inside APK")
    obj = json.loads(txt)
    for r in obj.get("rows", []):
        k = str(r.get("key", ""))
        if not k:
            continue
        g_raw = int(r.get("g", 0) or 0)
        gender = g_raw if g_raw in (1, 2, 3) else 0
        cs_raw = int(r.get("cs", 0) or 0)
        clan = cs_raw if 1 <= cs_raw <= 6 else 0
        rules[k] = (gender, clan)
    return rules


def build_items_tsv(icon_map: dict):
    equip_rules = load_equip_rules()
    raw = open(SRC_SHARED_TEXT, "rb").read()
    txt = extract_text_asset(raw, b"item_db_unity")
    lines_out = []
    grp_counts = {}
    gender_counts = {0: 0, 1: 0, 2: 0, 3: 0}
    clan_restricted = 0
    with_icon = 0
    with_set = 0
    skipped = 0

    for line in txt.splitlines()[1:]:
        cols = line.split("\t")
        if len(cols) < 5:
            continue
        while len(cols) < 25:
            cols.append("")
        cat = sanitize_tsv(cols[0])
        iid_s = cols[1].strip()
        name = sanitize_tsv(cols[2])
        if not cat or not iid_s.isdigit() or not name or name == "0" or name.startswith("ItemTable_") or cat == "CashShop":
            skipped += 1
            continue

        iid = int(iid_s)
        typ = sanitize_tsv(cols[3])
        req_lv = _parse_int(cols[4])
        price_buy = _parse_int(cols[5])
        price_sell = _parse_int(cols[6])
        phys_min = _parse_int(cols[8])
        phys_max = _parse_int(cols[9])
        chi_min = _parse_int(cols[10])
        chi_max = _parse_int(cols[11])
        def_p = _parse_int(cols[12])
        def_c = _parse_int(cols[13])
        power = _parse_int(cols[14])
        set_id = _parse_int(cols[15])
        cash_price = _parse_int(cols[16])
        desc_vn = sanitize_tsv(cols[20])
        def_p_max = _parse_int(cols[21])
        def_c_max = _parse_int(cols[22])
        sockets = _parse_int(cols[23])
        set_bonus = sanitize_tsv(cols[24])

        if len(set_bonus) > 180:
            set_bonus = set_bonus[:177] + "..."
        if len(desc_vn) > 240:
            desc_vn = desc_vn[:237] + "..."

        grp, sub_vi = _classify_item(cat, typ)
        is_set = 1 if (set_id > 0 or len(set_bonus) > 0) else 0
        key = f"{cat}:{iid}"
        icon_idx = icon_map.get(key, icon_map.get(key.lower(), -1))

        if cat == "Clothes" and not typ and icon_idx < 0:
            skipped += 1
            continue

        gender, clan = equip_rules.get(key, (0, 0))
        if clan == 0 and cat in ("Clothes", "Book", "Weapon", "Accessory"):
            txt = (name + " " + desc_vn).lower()
            clan_kws = (
                (1, ("cái bang", "cai bang")),
                (2, ("bí cung", "bi cung")),
                (3, ("thiếu lâm", "thieu lam")),
                (4, ("lục lâm", "luc lam")),
                (5, ("võ đang", "vo dang")),
                (6, ("ma giáo", "ma giao")),
            )
            hits = [cid for cid, kws in clan_kws if any(kw in txt for kw in kws)]
            if len(hits) == 1:
                clan = hits[0]
        if cat == "Clothes" and gender == 0:
            nl = name.lower()
            has_nam = "(nam)" in nl or " nam)" in nl
            has_nu = "(nữ)" in nl or "(nu)" in nl or " nữ)" in nl
            if has_nam and not has_nu:
                gender = 1
            elif has_nu and not has_nam:
                gender = 2
            else:
                gender = 3

        gender_counts[gender] = gender_counts.get(gender, 0) + 1
        if clan > 0:
            clan_restricted += 1
        if icon_idx >= 0:
            with_icon += 1
        if is_set:
            with_set += 1
        grp_counts[grp] = grp_counts.get(grp, 0) + 1

        lines_out.append(
            f"{cat}\t{iid}\t{grp}\t{is_set}\t{req_lv}\t{icon_idx}\t"
            f"{phys_min}\t{phys_max}\t{chi_min}\t{chi_max}\t"
            f"{def_p}\t{def_p_max}\t{def_c}\t{def_c_max}\t"
            f"{power}\t{sockets}\t{set_id}\t{price_buy}\t{price_sell}\t{cash_price}\t"
            f"{sub_vi}\t{name}\t{set_bonus}\t{desc_vn}\t{gender}\t{clan}\n"
        )

    out_path = os.path.join(ROMFS_DIR, "items_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines_out)
    print(
        f"items_vi.tsv: {len(lines_out)} items (skipped {skipped} dummy), "
        f"icons={with_icon}, sets={with_set}, gender={gender_counts}, clan={clan_restricted}, "
        f"groups={dict(sorted(grp_counts.items()))}, size={os.path.getsize(out_path)} B"
    )


def build_titles_tsv():
    raw = open(SRC_DATA_TEXT, "rb").read()
    txt = extract_text_asset(raw, b"titles_rt")
    data = json.loads(txt)
    titles = data.get("titles", [])
    lines_out = []
    for t in titles:
        tid = int(t.get("id", 0))
        sf = int(t.get("slotFirst", 0))
        sc = int(t.get("slotCount", 1))
        clan = int(t.get("clan", 99))
        name = sanitize_tsv(t.get("name", f"Title {tid}"))
        effs = t.get("effText") or []
        eff_sum = sanitize_tsv("; ".join(str(x) for x in effs if x))
        if len(eff_sum) > 180:
            eff_sum = eff_sum[:177] + "..."
        lines_out.append(f"{tid}\t{sf}\t{sc}\t{clan}\t{name}\t{eff_sum}\n")

    out_path = os.path.join(ROMFS_DIR, "titles_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines_out)
    print(f"titles_vi.tsv: {len(lines_out)} titles ({os.path.getsize(out_path)} B)")


def build_fame_tsv():
    raw = open(SRC_DATA_TEXT, "rb").read()
    p = raw.find(b'"file": "US_Fame_Infamy_Ref.txt')
    if p < 0:
        raise RuntimeError("US_Fame_Infamy_Ref not found")
    end = raw.find(b"]", p)
    block = raw[p : end + 2].decode("utf-8", "replace")
    rows = re.findall(
        r'"index":\s*(\d+),\s*"fame_need":\s*(\d+),\s*"fame_vi":\s*"([^"]+)",[^}]*"infamy_need":\s*(\d+),\s*"infamy_vi":\s*"([^"]+)"',
        block,
    )
    if len(rows) < 10:
        raise RuntimeError(f"Expected 10 Fame/Infamy rows, got {len(rows)}")
    out_path = os.path.join(ROMFS_DIR, "fame_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        for idx, fn, fv, ineed, iv in rows:
            f.write(f"{idx}\t{fn}\t{sanitize_tsv(fv)}\t{ineed}\t{sanitize_tsv(iv)}\n")
    print(f"fame_vi.tsv: {len(rows)} tiers")


def build_maps_tsv():
    maps = [
        ("TruongTruc_Play", "Thôn Thường Trúc", 165, 145),
        ("HopPhi_Play", "Hợp Phì", 0, 0),
        ("HuyetSaBinh_Play", "Huyết Sa Bình", 0, 0),
        ("TrinhChau_Play", "Trịnh Châu", 0, 0),
        ("VoDang_Play", "Võ Đang Sơn (Võ Đang)", 0, 0),
        ("SoRim_Play", "Tung Sơn (Thiếu Lâm)", 0, 0),
        ("CaiBang_Play", "Thiên Tân (Cái Bang)", 0, 0),
        ("ThaiSon_Play", "Thái Sơn (Lục Lâm)", 0, 0),
        ("BiCung_Play", "Tử Hà Động (Bí Cung)", 0, 0),
        ("ViemMaSon_Play", "Viêm Ma Sơn (Ma Giáo)", 0, 0),
        ("ThachGiaTrang_Play", "Thạch Gia Trang", 0, 0),
        ("SinhTu_Play", "Sinh Tử Quyết", 0, 0),
        ("BaVuongDong_Play", "Bá Vương Động", 0, 0),
        ("HangChau_Play", "Hàng Châu", 0, 0),
        ("NamXuong_Play", "Nam Xương", 0, 0),
        ("LieuDong_Play", "Liêu Đông", 0, 0),
        ("DaiDong_Play", "Đại Đồng", 0, 0),
        ("TeNam_Play", "Tế Nam", 0, 0),
        ("BacHai_Play", "Bắc Hải Băng Cung", 0, 0),
        ("TayTang_Play", "Tây Tạng", 0, 0),
        ("ConLon_Play", "Côn Lôn", 0, 0),
    ]
    out_path = os.path.join(ROMFS_DIR, "maps_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        for sc, nm, x, z in maps:
            f.write(f"{sc}\t{nm}\t{x}\t{z}\n")
    print(f"maps_vi.tsv: {len(maps)} maps")


def main():
    os.makedirs(ROMFS_DIR, exist_ok=True)
    build_icon()
    cps = collect_codepoints()
    for sz in (16, 20, 26):
        build_font(sz, f"font{sz}.bin", cps)
    icon_map = build_icons_pack()
    build_items_tsv(icon_map)
    build_titles_tsv()
    build_fame_tsv()
    build_maps_tsv()


if __name__ == "__main__":
    main()
