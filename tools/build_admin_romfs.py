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
import sys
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
SRC_SHARED_TEXT_BUNDLE = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "shared_text_0.bundle")
SRC_PATCHED_II = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data", "735853279d2c8904dbd81bf05f3af7ac")
SRC_NEW_MANIFEST = os.path.join(ROOT, "tools", "tp_new_items.json")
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
        ii = open(SRC_PATCHED_II, "rb").read() if os.path.isfile(SRC_PATCHED_II) else z.read("assets/bin/Data/735853279d2c8904dbd81bf05f3af7ac")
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

        # Append authentic PC Dark Soul / Eclipse weapon icons from data_awaken_icons.bin (keys >= 1000000)
        aw_bin = os.path.join(ROOT, "output", "9dragons_nx", "data_awaken_icons.bin")
        aw_added = 0
        if os.path.isfile(aw_bin):
            aw_raw = open(aw_bin, "rb").read()
            if len(aw_raw) >= 16 and aw_raw[:8] == b"NDAW01\x00\x00":
                aw_cnt = struct.unpack_from("<I", aw_raw, 8)[0]
                for j in range(aw_cnt):
                    aw_id, aw_off, aw_sz = struct.unpack_from("<iII", aw_raw, 16 + j * 12)
                    if aw_id >= 1000000:
                        wid = aw_id - 1000000
                        import io as _io
                        im = Image.open(_io.BytesIO(aw_raw[aw_off : aw_off + aw_sz])).convert("RGBA")
                        if im.size != (ICON_DIM, ICON_DIM):
                            im = im.resize((ICON_DIM, ICON_DIM), Image.Resampling.LANCZOS)
                        rgb565 = _rgba_to_rgb565_bytes(im)
                        new_idx = len(blobs)
                        blobs.append(zlib.compress(rgb565, level=6))
                        icon_map[f"Weapon:{wid}"] = new_idx
                        icon_map[f"weapon:{wid}"] = new_idx
                        ok += 1
                        aw_added += 1
            print(f"  + Appended {aw_added} authentic PC Dark Soul/Eclipse weapon icons into icons.bin")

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


def _classify_item(cat: str, typ: str, b1: int = -1):
    """Map game category + type + equip_slot_rt b1 -> (primary_group 1..10, subtype_vi)."""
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
        if b1 == 0:
            return 2, "Áo (Thượng Y)"
        if b1 == 1:
            return 3, "Quần (Hạ Khố)"
        if b1 == 2:
            return 4, "Đai / Bao Tay"
        if b1 == 3:
            return 5, "Giày / Hài"
        if b1 == 4:
            return 6, "Mũ / Nón (Phụ Kiện)"
        if b1 == 7:
            return 6, "Túi Đeo (Phụ Kiện)"
        if b1 == 8:
            return 8, "Ngoại Trang (Bộ Phục)"
        if tp in ("CLOTH_Y", "BODY_THAN"):
            return 2, "Áo (Thượng Y)"
        if tp in ("CLOTH_KHO", "LEG_KHO"):
            return 3, "Quần (Hạ Khố)"
        if tp in ("CLOTH_DAI", "WAIST_DAI"):
            return 4, "Đai / Bao Tay"
        if tp in ("CLOTH_NGOA", "FOOT_GIAY"):
            return 5, "Giày / Hài"
        if tp in ("CLOTH_MAO", "CLOTH_MU", "HEAD_MAO"):
            return 6, "Mũ / Nón (Phụ Kiện)"
        if tp == "CLOTH_NANG":
            return 6, "Túi Đeo (Phụ Kiện)"
        if tp == "CLOTH_PHUC":
            return 8, "Ngoại Trang (Bộ Phục)"
        return 8, "Ngoại Trang"

    if cat == "Accessory":
        amap = {
            "GOURD_HOLO": "Hồ Lô (Phụ Kiện)",
            "BEADS_NIEM": "Tràng Hạt (Phụ Kiện)",
            "PENDANT_BAI": "Thẻ Bài (Phụ Kiện)",
            "PENDANT": "Ngọc Bội (Phụ Kiện)",
            "RING_HOAN": "Nhẫn / Hoàn (Phụ Kiện)",
        }
        return 6, amap.get(tp, "Phụ Kiện")

    if cat == "CashShop":
        return 8, "Kỳ Trân Các / Ngoại Trang"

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
        return 9, imap.get(cat, "Vật Phẩm")

    tmap = {
        "Socket": "Đá Khảm / Bảo Thạch",
        "Boxkey": "Chìa Khóa Rương",
        "Life": "Công Cụ Sinh Hoạt",
        "Dismantle": "Công Cụ Phân Giải",
    }
    return 10, tmap.get(cat, "Công Cụ")


def _format_equip_opts(r: dict, states: dict) -> str:
    parts = []
    pk = int(r.get("pk", 0) or 0)
    if pk > 0:
        parts.append(f"+{pk} ô balo")
    acc = int(r.get("acc", 0) or 0)
    if acc != 0:
        parts.append(f"Chính xác {'+' if acc > 0 else ''}{acc}")
    dod = int(r.get("dod", 0) or 0)
    if dod != 0:
        parts.append(f"Né tránh {'+' if dod > 0 else ''}{dod}")
    cri = int(r.get("cri", 0) or 0)
    if cri > 0:
        parts.append(f"Chí mạng +{cri / 100:g}%")

    req_specs = (("rstr", "Cân lực"), ("rdex", "Mẫn tiệp"), ("rvit", "Sinh lực"),
                 ("rzen", "Chân khí"), ("rint", "Trí tuệ"))
    reqs = [f"{lbl} {int(r.get(rk, 0) or 0)}" for rk, lbl in req_specs if int(r.get(rk, 0) or 0) > 0]
    if reqs:
        parts.append("YC: " + ", ".join(reqs))

    special_fmt = {
        149: lambda v: f"Chống tê liệt +{v}",
        308: lambda v: f"Sức sát thương +{v}",
        309: lambda v: f"Sát thương khí công +{v}",
        511: lambda v: f"Sát thương Boss +{v}",
        512: lambda v: f"Sát thương khí công Boss +{v}",
        1019: lambda v: f"Giảm lực phòng thủ {v}",
    }

    opt = r.get("opt") or []
    for i in range(0, len(opt) - 2, 3):
        sid = int(opt[i])
        val = int(opt[i + 1])
        pct = int(opt[i + 2])
        v = val if val != 0 else pct
        if sid <= 0 or v == 0 or sid == 28:
            continue
        if sid in special_fmt:
            s_out = special_fmt[sid](v)
        else:
            tmpl = str(states.get(sid, {}).get("text", "") or "").strip()
            if not tmpl:
                where = str(states.get(sid, {}).get("where", "") or sid)
                s_out = f"{where}: {'+' if v > 0 else ''}{v}"
            elif "%d/10000" in tmpl:
                s_out = tmpl.replace("%d/10000", f"{v / 100:g}%").rstrip(".")
            elif "%d" in tmpl:
                s_out = tmpl.replace("%%", "%").replace("%d", str(v)).rstrip(".")
            else:
                s_out = f"{tmpl.rstrip('.')} (+{v})"
        s_out = sanitize_tsv(s_out)
        if s_out and s_out not in parts:
            parts.append(s_out)

    res = sanitize_tsv("; ".join(parts))
    if len(res) > 360:
        res = res[:357].rsplit(";", 1)[0].strip() + "..."
    return res


def _load_apk_text_asset(z: zipfile.ZipFile, name: str, fast_path: str = None) -> str:
    nb = name.encode("utf-8")
    marker = struct.pack("<I", len(nb)) + nb
    if fast_path:
        loose_fp = os.path.join(ROOT, "output", "9dragons_nx", *fast_path.replace("\\", "/").split("/"))
        if os.path.isfile(loose_fp):
            with open(loose_fp, "rb") as lf:
                raw = lf.read()
            if marker in raw:
                return extract_text_asset(raw, nb)
    if fast_path and fast_path in z.namelist():
        raw = z.read(fast_path)
        if marker in raw:
            return extract_text_asset(raw, nb)
    for info in z.infolist():
        nm = info.filename
        if not nm.startswith("assets/bin/Data/") or not (200 < info.file_size < 15000000):
            continue
        base = nm[16:]
        if len(base) != 32 or not all(c in "0123456789abcdef" for c in base):
            continue
        with z.open(info) as f:
            if marker not in f.read(8192):
                continue
        return extract_text_asset(z.read(info), nb)
    raise RuntimeError(f"TextAsset {name} not found inside APK")


def _clean_col_hex(col: str) -> str:
    s = (col or "").strip()
    if not s:
        return ""
    if s.lower().startswith("0x"):
        s = s[2:]
    if len(s) == 8:
        s = s[2:]
    if len(s) == 6 and all(c in "0123456789abcdefABCDEF" for c in s):
        return s.upper()
    return ""


def _clan_str_to_id(s: str) -> int:
    low = (s or "").lower()
    if "cái bang" in low or "cai bang" in low: return 1
    if "bí cung" in low or "bi cung" in low: return 2
    if "thiếu lâm" in low or "thieu lam" in low: return 3
    if "lục lâm" in low or "luc lam" in low: return 4
    if "võ đang" in low or "vo dang" in low: return 5
    if "ma giáo" in low or "ma giao" in low: return 6
    return 0


def _clean_bonus_ratios(txt: str) -> str:
    def _rep10000(m):
        return f"{int(m.group(1)) / 100:g}%"
    def _rep1000(m):
        return f"{int(m.group(1)) / 10:g}%"
    txt = re.sub(r"(\d+)\s*/\s*10000\b", _rep10000, txt)
    txt = re.sub(r"(\d+)\s*/\s*1000\b", _rep1000, txt)
    return txt


def load_apk_enrichment():
    """Load equip_rt, equip_slot_rt, item_extra, set_rt, cloth_rec, acc_rec, weapon_rec from APK."""
    equip_rules = {}
    cloth_b1 = {}
    item_extra = {}
    recs = {}
    sets_S = {}
    sets_M = {}
    sets_W = {}

    with zipfile.ZipFile(SRC_APK) as z:
        obj = json.loads(_load_apk_text_asset(z, "equip_rt", "assets/bin/Data/458aabecb6193e1469ae90a7f092bf6a"))
        states = {int(st["s"]): st for st in obj.get("states", []) if st.get("s") is not None}
        for r in obj.get("rows", []):
            k = str(r.get("key", ""))
            if not k:
                continue
            g_raw = int(r.get("g", 0) or 0)
            gender = g_raw if g_raw in (1, 2, 3) else 0
            cs_raw = int(r.get("cs", 0) or 0)
            clan = cs_raw if 1 <= cs_raw <= 6 else 0
            rlv = int(r.get("rlv", 0) or 0)
            df = int(r.get("df", 0) or 0)
            opts_str = _format_equip_opts(r, states)
            equip_rules[k] = (gender, clan, rlv, df, opts_str)

        es_txt = _load_apk_text_asset(z, "equip_slot_rt", "assets/bin/Data/2dee7bb94fa47a240a23f3897cb3308d")
        for ln in es_txt.splitlines():
            if not ln or ln.startswith("#"):
                continue
            p = ln.split("\t")
            if p[0] == "C" and len(p) >= 4 and p[2] == "0":
                cloth_b1[int(p[1])] = int(p[3])

        ie_obj = json.loads(_load_apk_text_asset(z, "item_extra", "assets/bin/Data/ad534b2c11a33604d8d120f70bc022a5"))
        for r in ie_obj.get("rows", []):
            k = str(r.get("key", ""))
            if k:
                item_extra[k] = r

        for name, fpath in (
            ("cloth_rec", "assets/bin/Data/915a6f7e6790af148a82432c477016f1"),
            ("acc_rec", "assets/bin/Data/dd6c1e3ce58e6094d8223fe05fa6e6b7"),
            ("weapon_rec", "assets/bin/Data/f1d2d5badac354f42afb530313d4fdcf"),
        ):
            rtxt = _load_apk_text_asset(z, name, fpath)
            vocab = {}
            for ln in rtxt.splitlines():
                if not ln or ln.startswith("#"):
                    continue
                p = ln.split("\t")
                if p[0] == "V" and len(p) >= 3:
                    vocab[p[1]] = p[2]
                elif len(p) >= 3:
                    key = p[0]
                    rec_id = _parse_int(p[1])
                    d = {}
                    for kv in p[2].split("|"):
                        if "=" in kv:
                            kk, vv = kv.split("=", 1)
                            if vv.startswith("@"):
                                vv = vocab.get(vv[1:], vv)
                            d[kk] = vv
                    recs[(key, rec_id)] = d

        sr_txt = _load_apk_text_asset(z, "set_rt", "assets/bin/Data/da7ace46e8c2f8d469a6d6bd27dc4ce6")
        for ln in sr_txt.splitlines():
            if not ln or ln.startswith("#"):
                continue
            p = ln.split("\t")
            t = p[0]
            if t == "S" and len(p) > 5 and p[5].strip():
                sid = int(p[1])
                cnt = int(p[2])
                txt = _clean_bonus_ratios(p[5].strip().replace("|", "; "))
                sets_S.setdefault(sid, []).append((cnt, txt))
            elif t == "M" and len(p) >= 5:
                sid = int(p[1])
                sets_M.setdefault(sid, []).append((p[2], int(p[3]), sanitize_tsv(p[4])))
            elif t == "W" and len(p) >= 5:
                sid = int(p[4])
                sets_W.setdefault(sid, {})[(p[1], int(p[2]))] = int(p[3])

        elixirs = {}
        el_txt = _load_apk_text_asset(z, "elixir_rt", "assets/bin/Data/dc55b2e305b12c848b05ed4b69af8f45")
        for ln in el_txt.splitlines()[1:]:
            if not ln or ln.startswith("#"):
                continue
            p = ln.split("\t")
            if len(p) >= 19 and p[0].isdigit():
                elixirs[int(p[0])] = (
                    _parse_int(p[1]),   # kind (0=stat, 1=aux)
                    _parse_int(p[2]),   # stat (0..4)
                    _parse_int(p[3]),   # grade (1..10)
                    _parse_int(p[4]),   # req level
                    _parse_int(p[5]),   # min bonus
                    _parse_int(p[6]),   # max bonus
                    _parse_int(p[16]),  # tox
                    _parse_int(p[17]),  # aux_type
                    _parse_int(p[18]),  # aux_value
                )

    return {
        "equip_rules": equip_rules,
        "cloth_b1": cloth_b1,
        "item_extra": item_extra,
        "recs": recs,
        "sets_S": sets_S,
        "sets_M": sets_M,
        "sets_W": sets_W,
        "elixirs": elixirs,
    }


def _build_real_set_lookup(enr: dict):
    sets_S = enr["sets_S"]
    sets_M = enr["sets_M"]
    real_sids = sorted(sid for sid in sets_M if sets_S.get(sid))
    item_to_set = {}
    set_bonus_str = {}
    for sid in real_sids:
        tiers = sorted(sets_S[sid], key=lambda x: x[0])
        bstr = sanitize_tsv(" | ".join(f"[{n} món] {t}" for n, t in tiers))
        set_bonus_str[sid] = bstr
        for cat, iid, _ in sets_M[sid]:
            key = f"{cat}:{iid}"
            if key not in item_to_set:
                item_to_set[key] = (sid, bstr)
    return real_sids, item_to_set, set_bonus_str


def build_items_tsv(icon_map: dict, enr: dict):
    import UnityPy

    equip_rules = enr["equip_rules"]
    cloth_b1 = enr["cloth_b1"]
    item_extra = enr["item_extra"]
    elixirs = enr.get("elixirs", {})
    _, item_to_set, _ = _build_real_set_lookup(enr)
    elixir_stat_names = {
        0: "Cân Lực",
        1: "Chân Khí",
        2: "Trí Tuệ",
        3: "Sinh Lực",
        4: "Mẫn Tiệp",
    }

    new_keys = set()
    if os.path.isfile(SRC_NEW_MANIFEST):
        with open(SRC_NEW_MANIFEST, "r", encoding="utf-8") as mf:
            new_keys = set(json.load(mf).get("new_keys", []))

    if os.path.isfile(SRC_SHARED_TEXT_BUNDLE):
        env_st = UnityPy.load(SRC_SHARED_TEXT_BUNDLE)
        txt = next(
            bytes(o.read().m_Script).decode("utf-8", "replace")
            for o in env_st.objects
            if o.type.name == "TextAsset" and o.read().m_Name == "item_db_unity"
        )
    else:
        raw = open(SRC_SHARED_TEXT, "rb").read()
        txt = extract_text_asset(raw, b"item_db_unity")
    lines_out = []
    item_meta = {}
    grp_counts = {}
    gender_counts = {0: 0, 1: 0, 2: 0, 3: 0}
    clan_restricted = 0
    with_icon = 0
    with_set = 0
    with_opts = 0
    with_color = 0
    color_counts = {}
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
        if (not cat or not iid_s.isdigit() or name == "0" or cat == "CashShop"
                or ((not name or name.startswith("ItemTable_")) and f"{cat}:{iid_s}" not in item_to_set)):
            skipped += 1
            continue
        if not name or name.startswith("ItemTable_"):
            name = f"(Chưa đặt tên) #{iid_s}"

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
        set_id = 0
        cash_price = _parse_int(cols[16])
        desc_vn = sanitize_tsv(cols[20])
        def_p_max = _parse_int(cols[21])
        def_c_max = _parse_int(cols[22])
        sockets = _parse_int(cols[23])
        set_bonus = ""

        if len(desc_vn) > 240:
            desc_vn = desc_vn[:237] + "..."

        key = f"{cat}:{iid}"
        b1_val = cloth_b1.get(iid, -1) if cat == "Clothes" else -1
        grp, sub_vi = _classify_item(cat, typ, b1_val)
        icon_idx = icon_map.get(key, icon_map.get(key.lower(), -1))

        if cat == "Clothes" and not typ and icon_idx < 0 and b1_val < 0:
            skipped += 1
            continue

        if key in item_to_set:
            set_id, set_bonus = item_to_set[key]
        is_set = 1 if set_id > 0 else 0
        if len(set_bonus) > 180:
            set_bonus = set_bonus[:177] + "..."

        gender, clan, eq_rlv, eq_def, opts_str = equip_rules.get(key, (0, 0, 0, 0, ""))
        ie = item_extra.get(key, {})
        color_hex = _clean_col_hex(ie.get("col", ""))
        nick = sanitize_tsv(str(ie.get("nick", "") or ""))
        if len(nick) > 60:
            nick = nick[:57] + "..."

        if ie.get("eff"):
            eff_parts = [p.strip() for p in opts_str.split("; ") if p.strip()] if opts_str else []
            for ep in ie["eff"]:
                es = sanitize_tsv(str(ep or ""))
                if es and es not in eff_parts:
                    eff_parts.append(es)
            opts_str = sanitize_tsv("; ".join(eff_parts))
            while len(opts_str.encode("utf-8")) > 480 and "; " in opts_str:
                opts_str = opts_str.rsplit("; ", 1)[0].strip() + "..."
            if len(opts_str.encode("utf-8")) > 480:
                opts_str = opts_str.encode("utf-8")[:477].decode("utf-8", "ignore").rstrip() + "..."

        if req_lv == 0 and eq_rlv > 0:
            req_lv = eq_rlv
        if req_lv == 0 and _parse_int(str(ie.get("rlv", 0))) > 0:
            req_lv = _parse_int(str(ie.get("rlv", 0)))
        if cat == "Elixir" and iid in elixirs:
            e_kind, e_stat, e_grade, e_req, e_min, e_max, e_tox, e_at, e_av = elixirs[iid]
            if e_kind == 0:
                sname = elixir_stat_names.get(e_stat, "Linh Dược")
                sub_vi = f"{sname} • Cấp {e_grade} (+{e_max})"
                elix_opt = f"{sname} Linh Dược cấp {e_grade} (tăng tối đa {e_max})"
                if e_tox > 0:
                    elix_opt += f"; Độc tính +{e_tox}"
            else:
                if e_at == 1:
                    sub_vi = f"Phụ trợ (Chống tụt ≤{e_av})"
                    elix_opt = f"Hỗ trợ Linh Dược: giới hạn tụt tối đa {e_av} điểm khi thất bại"
                elif e_at == 2:
                    pct = e_av // 100 - 100
                    sub_vi = f"Phụ trợ (+{pct}% tỉ lệ)"
                    elix_opt = f"Hỗ trợ Linh Dược: tăng {pct}% tỉ lệ thành công"
                elif e_at == 3:
                    pct = e_av // 100
                    sub_vi = f"Phụ trợ (+{pct}% tối thiểu)"
                    elix_opt = f"Hỗ trợ Linh Dược: tăng {pct}% mức điểm tối thiểu nhận được"
                else:
                    sub_vi = "Đan Dược (Phụ trợ)"
                    elix_opt = ""
            if elix_opt:
                opts_str = sanitize_tsv(f"{elix_opt}; {opts_str}" if (e_kind == 0 and opts_str) else elix_opt)
            if req_lv == 0 and e_req > 0:
                req_lv = e_req
        if def_p == 0 and eq_def > 0:
            def_p = eq_def
        if clan == 0 and ie.get("clan"):
            clan = _clan_str_to_id(str(ie.get("clan", "")))
        if clan == 0 and cat in ("Clothes", "Book", "Weapon", "Accessory"):
            txt_ck = (name + " " + desc_vn).lower()
            clan_kws = (
                (1, ("cái bang", "cai bang")),
                (2, ("bí cung", "bi cung")),
                (3, ("thiếu lâm", "thieu lam")),
                (4, ("lục lâm", "luc lam")),
                (5, ("võ đang", "vo dang")),
                (6, ("ma giáo", "ma giao")),
            )
            hits = [cid for cid, kws in clan_kws if any(kw in txt_ck for kw in kws)]
            if len(hits) == 1:
                clan = hits[0]
        if cat == "Clothes" and gender == 0:
            nl = name.lower()
            has_nam = "(nam)" in nl or " nam)" in nl or "[nam]" in nl
            has_nu = "(nữ)" in nl or "(nu)" in nl or " nữ)" in nl or "[nữ]" in nl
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
        if opts_str:
            with_opts += 1
        if color_hex:
            with_color += 1
            color_counts[color_hex] = color_counts.get(color_hex, 0) + 1
        grp_counts[grp] = grp_counts.get(grp, 0) + 1

        item_meta[key] = {
            "cat": cat, "id": iid, "group": grp, "sub_vi": sub_vi,
            "name": name, "req_lv": req_lv, "icon_idx": icon_idx,
            "gender": gender, "clan": clan, "color_hex": color_hex, "nick": nick,
        }

        is_new_flag = 1 if key in new_keys else 0
        if key == "Potion:451":
            sub_vi = "Linh Thú (Hồn Năng)"
            desc_vn = "Cho Linh Thú ăn (+600 EXP) hoặc cường hóa Linh Thú. Rơi từ quái/boss và có bán tại NPC."
            is_new_flag = 1
        elif key == "Resource:2529":
            sub_vi = "Linh Thú (Hồn Năng Cầu)"
            desc_vn = "Cho Linh Thú ăn (+2,500 EXP) hoặc cường hóa Linh Thú (+1 cấp, tối đa +15). Rơi từ quái/boss và có bán tại NPC."
            is_new_flag = 1
        elif key == "Life:102":
            sub_vi = "Đồ Giám (Mở Ô)"
            desc_vn = "Mở thêm 1 ô Y phục Đồ Giám (từ ô thứ 7 trở đi). Có bán tại NPC."
            is_new_flag = 1
        lines_out.append(
            f"{cat}\t{iid}\t{grp}\t{is_set}\t{req_lv}\t{icon_idx}\t"
            f"{phys_min}\t{phys_max}\t{chi_min}\t{chi_max}\t"
            f"{def_p}\t{def_p_max}\t{def_c}\t{def_c_max}\t"
            f"{power}\t{sockets}\t{set_id}\t{price_buy}\t{price_sell}\t{cash_price}\t"
            f"{sub_vi}\t{name}\t{set_bonus}\t{desc_vn}\t{gender}\t{clan}\t{opts_str}\t"
            f"{color_hex}\t{nick}\t{is_new_flag}\n"
        )

    out_path = os.path.join(ROMFS_DIR, "items_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines_out)
    print(
        f"items_vi.tsv: {len(lines_out)} items (skipped {skipped} dummy), "
        f"icons={with_icon}, sets={with_set}, opts={with_opts}, colors={with_color} {color_counts}, "
        f"gender={gender_counts}, clan={clan_restricted}, "
        f"groups={dict(sorted(grp_counts.items()))}, size={os.path.getsize(out_path)} B"
    )
    return item_meta


def _derive_set_series_name(piece_names: list) -> str:
    if not piece_names:
        return "Bộ Trang Bị"
    n = piece_names[0]
    n = re.sub(r"\s*[\(\[]\s*(?:Nam|Nữ|Nu)\s*[\)\]]\s*$", "", n, flags=re.IGNORECASE).strip()
    n = re.sub(r"\s*[\(\[]\s*Loại\s+[^\)\]]+[\)\]]\s*$", "", n, flags=re.IGNORECASE).strip()
    n = re.sub(r"\s+(?:mạo|y|khố|đai|ngoa|cân|quan|nang|bài|châu|cương|phục)$", "", n, flags=re.IGNORECASE).strip()
    return n or piece_names[0]


def build_sets_tsv(enr: dict, item_meta: dict):
    real_sids, _, set_bonus_str = _build_real_set_lookup(enr)
    sets_M = enr["sets_M"]
    sets_W = enr["sets_W"]
    recs = enr["recs"]
    item_extra = enr["item_extra"]
    cloth_b1 = enr["cloth_b1"]

    raw_rows = []
    name_freq = {}
    for sid in real_sids:
        ms = sets_M[sid]
        specs = []
        pnames = []
        nicks = []
        cols = []
        rlvs = []
        genders = set()
        clans = set()
        best_icon = -1

        for cat, iid, pname in ms:
            key = f"{cat}:{iid}"
            rec_id = sets_W.get(sid, {}).get((cat, iid), 0)
            rd = recs.get((key, rec_id), {}) if rec_id > 0 else {}
            ie = item_extra.get(key, {})
            meta = item_meta.get(key, {})

            dm = _parse_int(str(rd.get("dm", 0) or 0))
            if dm <= 0:
                dur = _parse_int(str(rd.get("dur", 0) or ie.get("dur", 0) or 0))
                if dur > 0:
                    dm = dur * 100
            col = _clean_col_hex(rd.get("col") or ie.get("col") or meta.get("color_hex", ""))
            nk = sanitize_tsv(str(rd.get("nick") or ie.get("nick") or meta.get("nick", "") or ""))
            rlv = _parse_int(str(rd.get("rlv") or ie.get("rlv") or meta.get("req_lv", 0) or 0))
            if col:
                cols.append(col)
            if nk and nk not in nicks:
                nicks.append(nk)
            if rlv > 0:
                rlvs.append(rlv)
            if meta.get("gender"):
                genders.add(meta["gender"])
            if meta.get("clan"):
                clans.add(meta["clan"])
            ic = meta.get("icon_idx", -1)
            if ic >= 0:
                if cat == "Clothes" and cloth_b1.get(iid) == 0:
                    best_icon = ic
                elif best_icon < 0:
                    best_icon = ic

            sub = meta.get("sub_vi") or cat
            sub_short = sub.split(" (")[0]
            disp_p = rd.get("name") or pname or meta.get("name") or key
            specs.append(f"{cat}:{iid}:{rec_id}:{dm}")
            pnames.append(f"{sub_short}: {sanitize_tsv(disp_p)}")

        series = _derive_set_series_name([pn for _, _, pn in ms])
        base_name = f"{nicks[0]} — {series}" if nicks else series
        if 1 in genders and 2 not in genders:
            gender = 1
        elif 2 in genders and 1 not in genders:
            gender = 2
        elif 3 in genders or (1 in genders and 2 in genders):
            gender = 3
        else:
            gender = 0
        clan = next(iter(clans)) if len(clans) == 1 else 0
        color_hex = cols[0] if cols else ""
        req_lv = max(rlvs) if rlvs else 0
        bonuses = set_bonus_str.get(sid, "")

        # Hint if identical nick+series occurs for Công/Khí/Thủ
        blow = bonuses.lower()
        role_hint = ""
        if "khí công" in blow and "sát thương tăng" not in blow and "phòng thủ tăng" not in blow:
            role_hint = "Khí"
        elif "sinh mệnh" in blow and "sát thương" not in blow:
            role_hint = "Thủ/Máu"
        elif "chí mạng" in blow or "sát thương" in blow or "độ chính xác" in blow:
            role_hint = "Công"

        row_d = {
            "sid": sid, "base_name": base_name, "color_hex": color_hex,
            "req_lv": req_lv, "gender": gender, "clan": clan, "icon_idx": best_icon,
            "pieces_spec": ";".join(specs), "piece_names": ";".join(pnames),
            "bonuses": bonuses, "role_hint": role_hint,
        }
        name_freq[base_name] = name_freq.get(base_name, 0) + 1
        raw_rows.append(row_d)

    seen_final = {}
    lines_out = []
    for r in raw_rows:
        nm = r["base_name"]
        if name_freq.get(nm, 0) > 1:
            g_tag = " (Nam)" if r["gender"] == 1 else (" (Nữ)" if r["gender"] == 2 else "")
            if g_tag and g_tag.strip() not in nm:
                nm = nm + g_tag
            if seen_final.get(nm, 0) >= 1 or sum(1 for x in raw_rows if x["base_name"] == r["base_name"] and x["gender"] == r["gender"]) > 1:
                if r["role_hint"]:
                    nm = f"{nm} [{r['role_hint']}]"
        if nm in seen_final:
            nm = f"{nm} #{r['sid']}"
        seen_final[nm] = seen_final.get(nm, 0) + 1
        if len(nm) > 120:
            nm = nm[:117] + "..."
        lines_out.append(
            f"{r['sid']}\t{sanitize_tsv(nm)}\t{r['color_hex']}\t{r['req_lv']}\t"
            f"{r['gender']}\t{r['clan']}\t{r['icon_idx']}\t"
            f"{r['pieces_spec']}\t{r['piece_names']}\t{r['bonuses']}\n"
        )

    out_path = os.path.join(ROMFS_DIR, "sets_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines_out)
    print(f"sets_vi.tsv: {len(lines_out)} resonance sets, size={os.path.getsize(out_path)} B")


def build_rec_meta_tsv(enr: dict):
    recs = enr["recs"]
    sets_W = enr["sets_W"]
    rec_to_set = {}
    for sid, mp in sets_W.items():
        if not enr["sets_S"].get(sid):
            continue
        for (cat, iid), rec_id in mp.items():
            if rec_id > 0:
                rec_to_set[(cat, iid, rec_id)] = sid

    lines_out = []
    seen = set()
    for (key, rec_id), rd in sorted(recs.items()):
        if rec_id <= 0 or ":" not in key:
            continue
        cat, iid_s = key.split(":", 1)
        if not iid_s.isdigit():
            continue
        iid = int(iid_s)
        sid = rec_to_set.get((cat, iid, rec_id), 0)
        col = _clean_col_hex(rd.get("col", ""))
        nick = sanitize_tsv(str(rd.get("nick", "") or ""))
        nm = sanitize_tsv(str(rd.get("name", "") or ""))
        if not col and not nick and sid == 0:
            continue
        sig = (cat, iid, rec_id)
        if sig in seen:
            continue
        seen.add(sig)
        lines_out.append(f"{cat}\t{iid}\t{rec_id}\t{nm}\t{nick}\t{col}\t{sid}\n")

    pc_data_dir = os.path.join(ROOT, "work", "savemod_pc", "data")
    os.makedirs(pc_data_dir, exist_ok=True)
    out_path = os.path.join(pc_data_dir, "rec_meta.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines_out)
    old_nx = os.path.join(ROMFS_DIR, "rec_meta.tsv")
    if os.path.exists(old_nx):
        os.remove(old_nx)
    print(f"rec_meta.tsv: {len(lines_out)} rec entries, size={os.path.getsize(out_path)} B")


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
        ("LauLan_Play", "Lâu Lan", 82, -392),
        ("ConLon_Play", "Côn Lôn", 352, -402),
        ("ThanhDao_Play", "Thanh Đảo", -289, -253),
        ("HaiNam_Play", "Hải Nam", 207, -168),
        ("TeDanHacKyLan_Play", "Đông Thần Điện (Hắc Kỳ Lân)", 150, 100),
        ("TeDanHuyetKyLan_Play", "Tây Thần Điện (Huyết Kỳ Lân)", 150, 100),
        ("BaVuongQuyet_Play", "Quyết Bá Vương Động", 174, 28),
        ("VoTanMaGiao_Play", "Vô Tận Ma Giáo", -67, -49),
        ("VoTanVoDang_Play", "Vô Tận Võ Đang", 70, -46),
    ]
    out_path = os.path.join(ROMFS_DIR, "maps_vi.tsv")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        for sc, nm, x, z in maps:
            f.write(f"{sc}\t{nm}\t{x}\t{z}\n")
    print(f"maps_vi.tsv: {len(maps)} maps")


def load_existing_icon_map() -> dict:
    icon_map = {}
    tsv = os.path.join(ROMFS_DIR, "items_vi.tsv")
    if os.path.exists(tsv):
        with open(tsv, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) >= 6:
                    try:
                        idx = int(c[5])
                    except ValueError:
                        idx = -1
                    if idx >= 0:
                        icon_map[f"{c[0]}:{c[1]}"] = idx
    return icon_map


def main():
    os.makedirs(ROMFS_DIR, exist_ok=True)
    if "--items-only" in sys.argv:
        icon_map = load_existing_icon_map()
        if not icon_map:
            icon_map = build_icons_pack()
        enr = load_apk_enrichment()
        item_meta = build_items_tsv(icon_map, enr)
        build_sets_tsv(enr, item_meta)
        build_rec_meta_tsv(enr)
        return
    build_icon()
    cps = collect_codepoints()
    for sz in (16, 20, 26):
        build_font(sz, f"font{sz}.bin", cps)
    icon_map = build_icons_pack()
    enr = load_apk_enrichment()
    item_meta = build_items_tsv(icon_map, enr)
    build_sets_tsv(enr, item_meta)
    build_rec_meta_tsv(enr)
    build_titles_tsv()
    build_fame_tsv()
    build_maps_tsv()


if __name__ == "__main__":
    main()
