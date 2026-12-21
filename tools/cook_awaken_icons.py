#!/usr/bin/env python3
"""
Phase 1: Pack authentic 9D Awaken PC skill & Guardian Buff icons into
output/9dragons_nx/data_awaken_icons.bin (magic NDAW01\0\0) and write a
labeled contact sheet to temp/awaken_icons_sheet.png for visual QA.

Binary layout:
  Header (16B): <8sII  magic="NDAW01\0\0", count, reserved=0
  Table (12B * count): <iII  skill_id, png_offset, png_size
  Payloads: raw 64x64 RGBA PNGs
"""
import io
import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)
import cook_awaken_gear as cag  # noqa: E402

ROOT = os.path.abspath(os.path.join(TOOLS_DIR, ".."))
SRC_DIR = os.path.join(ROOT, "temp", "awaken_ui_check")
AUDIT_DIR = os.path.join(ROOT, "temp", "awaken_icon_audit")
TR_MAIN_UI_XP = os.path.join(ROOT, "9d awaken", "Data", "Texture", "TR_MAININTERFACE.XP")
OUT_BIN = os.path.join(ROOT, "output", "9dragons_nx", "data_awaken_icons.bin")
OUT_SHEET = os.path.join(ROOT, "temp", "awaken_icons_sheet.png")

# (skill_id, sheet_filename, row, col, add_border, label)
# Verified strictly against 9d awaken\Data\Texture\TR_MAININTERFACE.XP + visual QA.
ICON_SPECS = [
    # --- 6 Official PC Guardian (Pet) Buffs (skill_icon_08_04.tga) ---
    (8271, "skill_icon_08_04.tga",  1, 6, False, "8271 Ty Thi"),
    (8272, "skill_icon_08_04.tga",  1, 7, False, "8272 Phong Ngu"),
    (8273, "skill_icon_08_04.tga",  2, 0, False, "8273 Thuoc Tinh"),
    (8274, "skill_icon_08_04.tga",  2, 1, False, "8274 Toc Chien"),
    (8275, "skill_icon_08_04.tga",  2, 2, False, "8275 Truong Thanh"),
    (8276, "skill_icon_08_04.tga",  2, 3, False, "8276 Tai Loc"),
    # --- 14 Weapon Skills (skill_icon_09_00.tga, 0-based idx = sid - 9000) ---
    (9000, "skill_icon_09_00.tga",  0, 0, True,  "9000"),
    (9001, "skill_icon_09_00.tga",  0, 1, True,  "9001 Ky Lan"),
    (9002, "skill_icon_09_00.tga",  0, 2, True,  "9002 Hap Thien"),
    (9003, "skill_icon_09_00.tga",  0, 3, True,  "9003 Hac Vu"),
    (9004, "skill_icon_09_00.tga",  0, 4, True,  "9004 Thien Ho VL"),
    (9005, "skill_icon_09_00.tga",  0, 5, True,  "9005 Am Thien KL"),
    (9006, "skill_icon_09_00.tga",  0, 6, True,  "9006 Thien Ho KC"),
    (9009, "skill_icon_09_00.tga",  1, 1, True,  "9009 Doc Huyet"),
    (9011, "skill_icon_09_00.tga",  1, 3, True,  "9011 KL Pha Anh"),
    (9014, "skill_icon_09_00.tga",  1, 6, True,  "9014"),
    (9015, "skill_icon_09_00.tga",  1, 7, True,  "9015"),
    (9016, "skill_icon_09_00.tga",  2, 0, True,  "9016"),
    (9017, "skill_icon_09_00.tga",  2, 1, True,  "9017"),
    (9018, "skill_icon_09_00.tga",  2, 2, True,  "9018"),
    # --- High-Tier Lightfoot 9020 (= PC 601 Shadowless Rattling Arrow) ---
    (9020, "skill_icon_00_09.tga",  3, 0, True,  "9020 Khinh Cong"),
    # --- 6 Hắc Long / Huyết Lân / Phá Hồn (skill_icon_08_06.tga) ---
    (8390, "skill_icon_08_06.tga",  0, 5, True,  "8390"),
    (8391, "skill_icon_08_06.tga",  0, 6, True,  "8391"),
    (8392, "skill_icon_08_06.tga",  0, 7, True,  "8392 Am Doat CK"),
    (8393, "skill_icon_08_06.tga",  1, 0, True,  "8393 Hac Toa TS"),
    (8394, "skill_icon_08_06.tga",  1, 1, True,  "8394 Am Hac YV"),
    (8395, "skill_icon_08_06.tga",  1, 2, True,  "8395"),
    # --- 10 Dark Soul / Eclipse Weapon Skills (Rank 32..41) — exact PC skill_icon_00_11.tga! ---
    (707,  "skill_icon_00_11.tga",  0, 2, True,  "707 DS Kiem"),
    (708,  "skill_icon_00_11.tga",  0, 3, True,  "708 DS Dao"),
    (709,  "skill_icon_00_11.tga",  0, 4, True,  "709 DS Bong"),
    (710,  "skill_icon_00_11.tga",  0, 5, True,  "710 DS Quyen"),
    (711,  "skill_icon_00_11.tga",  0, 6, True,  "711 DS DoanKiem"),
    (712,  "skill_icon_00_11.tga",  0, 7, True,  "712 DS Phu"),
    (713,  "skill_icon_00_11.tga",  1, 0, True,  "713 DS Thuong"),
    (714,  "skill_icon_00_11.tga",  1, 1, True,  "714 DS Con"),
    (715,  "skill_icon_00_11.tga",  1, 2, True,  "715 DS Luan"),
    (716,  "skill_icon_00_11.tga",  1, 3, True,  "716 DS Cuong"),
    # --- 2 Đại chiêu AoE xóa buff (FIXED SWAP: 717=Purple Moon (1,5), 718=Falling Sword (1,4)) ---
    (717,  "skill_icon_00_11.tga",  1, 5, True,  "717 Doat Hon"),
    (718,  "skill_icon_00_11.tga",  1, 4, True,  "718 Thien Phat"),
    # --- 11 Tuyệt kỹ giang hồ ---
    (101,  "skill_icon_00_01.tga",  4, 4, True,  "101 Huyet Sat"),
    (201,  "skill_icon_00_03.tga",  1, 0, True,  "201 Am Anh"),
    (301,  "skill_icon_00_04.tga",  5, 4, True,  "301 Thien Loi"),
    (401,  "skill_icon_00_06.tga",  2, 0, True,  "401 Loi Dinh"),
    (501,  "skill_icon_00_07.tga",  6, 4, True,  "501 Cuu Huyen"),
    (701,  "skill_icon_00_10.tga",  7, 4, True,  "701 Ba Vuong VL"),
    (702,  "skill_icon_00_10.tga",  7, 5, True,  "702 Ba Vuong KC"),
    (703,  "skill_icon_00_10.tga",  7, 6, True,  "703 LangKhong VL"),
    (704,  "skill_icon_00_10.tga",  7, 7, True,  "704 LangKhong KC"),
    (705,  "skill_icon_00_11.tga",  0, 0, True,  "705 Pha Ma VL"),
    (706,  "skill_icon_00_11.tga",  0, 1, True,  "706 Pha Ma KC"),
    # --- 6 Thần Chưởng Môn Phái ---
    (1216, "skill_icon_01_03.tga",  2, 7, True,  "1216 Am Long"),
    (2227, "skill_icon_02_03.tga",  4, 2, True,  "2227 Tu Ha"),
    (3220, "skill_icon_03_03.tga",  3, 3, True,  "3220 Thien Phat"),
    (4220, "skill_icon_04_03.tga",  3, 3, True,  "4220 Loi Lang"),
    (5209, "skill_icon_05_03.tga",  2, 0, True,  "5209 HuyenThien"),
    (6209, "skill_icon_06_03.tga",  2, 0, True,  "6209 Huyet Ma"),
    # --- 12 Võ công tầng cao / Hộ thể môn phái ---
    (1088, "skill_icon_01_01.tga",  2, 7, True,  "1088 Khai Da"),
    (1089, "skill_icon_01_01.tga",  3, 0, True,  "1089 QuangKhuy"),
    (2047, "skill_icon_02_00.tga",  5, 6, True,  "2047 Thien Nu"),
    (2111, "skill_icon_02_01.tga",  5, 6, True,  "2111 Tang Quy"),
    (2112, "skill_icon_02_01.tga",  5, 7, True,  "2112 Huyet Hon"),
    (3104, "skill_icon_03_01.tga",  4, 7, True,  "3104 Da Van"),
    (3105, "skill_icon_03_01.tga",  5, 0, True,  "3105 Tri Quoc"),
    (4105, "skill_icon_04_01.tga",  5, 0, True,  "4105 ThanhLong"),
    (5107, "skill_icon_05_01.tga",  5, 2, True,  "5107 ThaiThanh"),
    (5108, "skill_icon_05_01.tga",  5, 3, True,  "5108 Dai La"),
    (6107, "skill_icon_06_01.tga",  5, 2, True,  "6107 Bach Ma"),
    (6108, "skill_icon_06_01.tga",  5, 3, True,  "6108 Huyet Ma"),
    # --- 4 Thân pháp / Khinh công môn phái ---
    (1006, "skill_icon_01_00.tga",  0, 5, True,  "1006 Van Ly"),
    (2006, "skill_icon_02_00.tga",  0, 5, True,  "2006 Vo Anh PH"),
    (3006, "skill_icon_03_00.tga",  0, 5, True,  "3006 Kim Cuong"),
    (4006, "skill_icon_04_00.tga",  0, 5, True,  "4006 Con Long"),
    # --- 10 Authentic PC Dark Soul Weapon Icons (keys 1000000 + weapon_id) ---
    (1006121, "Item_Wea_13.png",    5, 3, "ds",  "W6121 DS Kiem"),
    (1006122, "Item_Wea_14.png",    5, 3, "ds",  "W6122 DS Dao"),
    (1006123, "Item_Wea_02.png",    5, 2, "ds",  "W6123 DS Bong"),
    (1006124, "Item_Wea_04.png",    5, 2, "ds",  "W6124 DS Quyen"),
    (1006125, "Item_Wea_05.png",    5, 2, "ds",  "W6125 DS DoanK"),
    (1006126, "Item_Wea_06.png",    5, 2, "ds",  "W6126 DS Phu"),
    (1006127, "Item_Wea_11.png",    5, 2, "ds",  "W6127 DS Thuong"),
    (1006128, "Item_Wea_12.png",    5, 2, "ds",  "W6128 DS Con"),
    (1006129, "item_wea_w22.png",   5, 2, "ds",  "W6129 DS Luan"),
    (1006130, "Item_Wea_023.png",   5, 2, "ds",  "W6130 DS Cuong"),
    # --- 10 Authentic PC Eclipse Weapon Icons (keys 1000000 + weapon_id) ---
    (1006131, "Item_Wea_13.png",    5, 4, "ec",  "W6131 EC Kiem"),
    (1006132, "Item_Wea_14.png",    5, 4, "ec",  "W6132 EC Dao"),
    (1006133, "Item_Wea_02.png",    5, 3, "ec",  "W6133 EC Bong"),
    (1006134, "Item_Wea_04.png",    5, 3, "ec",  "W6134 EC Quyen"),
    (1006135, "Item_Wea_05.png",    5, 3, "ec",  "W6135 EC DoanK"),
    (1006136, "Item_Wea_06.png",    5, 3, "ec",  "W6136 EC Phu"),
    (1006137, "Item_Wea_11.png",    5, 3, "ec",  "W6137 EC Thuong"),
    (1006138, "Item_Wea_12.png",    5, 3, "ec",  "W6138 EC Con"),
    (1006139, "item_wea_w22.png",   5, 3, "ec",  "W6139 EC Luan"),
    (1006140, "Item_Wea_023.png",   5, 3, "ec",  "W6140 EC Cuong"),
]


def crop_icon(sheet: Image.Image, row: int, col: int, add_border) -> Image.Image:
    # Sheets are 256x256 (8x8 cells of 32x32).
    x0, y0 = col * 32, row * 32
    cell = sheet.crop((x0, y0, x0 + 32, y0 + 32)).convert("RGBA")
    out = cell.resize((64, 64), Image.Resampling.LANCZOS)
    if add_border == "ds":
        d = ImageDraw.Draw(out)
        d.rectangle([0, 0, 63, 63], outline=(205, 58, 48, 255), width=2)
        d.rectangle([2, 2, 61, 61], outline=(232, 188, 92, 235), width=1)
    elif add_border == "ec":
        d = ImageDraw.Draw(out)
        d.rectangle([0, 0, 63, 63], outline=(235, 178, 66, 255), width=2)
        d.rectangle([2, 2, 61, 61], outline=(168, 38, 38, 235), width=1)
    elif add_border:
        d = ImageDraw.Draw(out)
        d.rectangle([0, 0, 63, 63], outline=(182, 146, 86, 255), width=2)
        d.rectangle([2, 2, 61, 61], outline=(58, 42, 24, 220), width=1)
    return out


def _load_sheet(fname: str, tr_xp: cag.XpArchive) -> Image.Image:
    key = fname.lower()
    if key in tr_xp.index:
        raw = tr_xp.read_exact(key)
        if raw:
            return Image.open(io.BytesIO(raw)).convert("RGBA")
    for d in (AUDIT_DIR, SRC_DIR):
        p = os.path.join(d, fname)
        if os.path.exists(p):
            return Image.open(p).convert("RGBA")
    raise FileNotFoundError(f"Missing sheet {fname} in {TR_MAIN_UI_XP}, {AUDIT_DIR}, or {SRC_DIR}")


def main():
    sheets: dict[str, Image.Image] = {}
    blobs: list[tuple[int, bytes, Image.Image, str]] = []
    tr_xp = cag.XpArchive(TR_MAIN_UI_XP)
    try:
        for sid, fname, row, col, add_border, label in ICON_SPECS:
            if fname not in sheets:
                sheets[fname] = _load_sheet(fname, tr_xp)
            im = crop_icon(sheets[fname], row, col, add_border)
            buf = io.BytesIO()
            im.save(buf, format="PNG")
            data = buf.getvalue()
            # Check non-blank alpha & variance
            extrema = im.getextrema()
            assert extrema[3][1] > 200, f"Blank/transparent icon {sid} from {fname} ({row},{col})"
            assert len(data) > 1000, f"Suspiciously small PNG ({len(data)}B) for {sid}"
            blobs.append((sid, data, im, label))
    finally:
        tr_xp.close()

    # Write NDAW01 binary pack
    os.makedirs(os.path.dirname(OUT_BIN), exist_ok=True)
    count = len(blobs)
    header_sz = 16
    table_sz = count * 12
    cur_off = header_sz + table_sz
    table = bytearray()
    payload = bytearray()
    for sid, data, _, _ in blobs:
        table += struct.pack("<iII", sid, cur_off, len(data))
        payload += data
        cur_off += len(data)

    with open(OUT_BIN, "wb") as f:
        f.write(struct.pack("<8sII", b"NDAW01\x00\x00", count, 0))
        f.write(table)
        f.write(payload)

    # Render contact sheet for QA
    cols = 6
    rows = (count + cols - 1) // cols
    cw, ch = 128, 96
    sheet = Image.new("RGBA", (cols * cw, rows * ch), (24, 22, 20, 255))
    draw = ImageDraw.Draw(sheet)
    for i, (sid, data, im, label) in enumerate(blobs):
        r, c = divmod(i, cols)
        ox, oy = c * cw, r * ch
        sheet.alpha_composite(im, (ox + 32, oy + 6))
        draw.text((ox + 6, oy + 74), label[:18], fill=(240, 225, 190, 255))
    os.makedirs(os.path.dirname(OUT_SHEET), exist_ok=True)
    sheet.save(OUT_SHEET)

    print(f"Wrote {OUT_BIN}: {os.path.getsize(OUT_BIN):,} B ({count} icons)")
    for sid, data, _, label in blobs:
        print(f"  {sid:5d}  {len(data):5d} B  {label}")
    print(f"Contact sheet: {OUT_SHEET}")


if __name__ == "__main__":
    main()
