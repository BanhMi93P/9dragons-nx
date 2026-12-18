#!/usr/bin/env python3
"""Generate 1280x720 custom colored loading screens for HaiNam_Play and ThanhDao_Play from 9D-Thanh-Phong."""
import io
import os
import zipfile

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
TP_APKS = os.path.join(ROOT, "9dTPL", "9D-Thanh-Phong_1.0.8_apkcube.apks")
OUT_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")

FONT_BOLD = r"C:\Windows\Fonts\timesbd.ttf"
FONT_SUB = r"C:\Windows\Fonts\timesi.ttf"


def make_bg(raw_bytes: bytes, title_vi: str, subtitle: str, out_path: str):
    im = Image.open(io.BytesIO(raw_bytes)).convert("RGB").resize((1280, 720), Image.Resampling.LANCZOS)
    arr = np.asarray(im, dtype=np.float32)

    # Apply subtle bottom-right dark vignette so map title pops clearly
    y = np.linspace(0.0, 1.0, 720, dtype=np.float32)[:, None]
    x = np.linspace(0.0, 1.0, 1280, dtype=np.float32)[None, :]
    br = np.clip((y - 0.55) / 0.45, 0.0, 1.0) * np.clip((x - 0.40) / 0.60, 0.0, 1.0)
    bottom = np.clip((y - 0.80) / 0.20, 0.0, 1.0)
    dark = np.clip(1.0 - 0.65 * br - 0.45 * bottom, 0.22, 1.0)
    arr = np.clip(arr * dark[:, :, None], 0, 255).astype(np.uint8)
    out_im = Image.fromarray(arr, mode="RGB")

    draw = ImageDraw.Draw(out_im)
    f_title = ImageFont.truetype(FONT_BOLD, 56)
    f_sub = ImageFont.truetype(FONT_SUB, 26)

    # Bottom-right text placement matching NineD LoadingBG convention
    tb = draw.textbbox((0, 0), title_vi, font=f_title)
    sb = draw.textbbox((0, 0), subtitle, font=f_sub)
    tx = 1280 - 60 - (tb[2] - tb[0])
    ty = 720 - 115 - (tb[3] - tb[1])
    sx = 1280 - 60 - (sb[2] - sb[0])
    sy = 720 - 70 - (sb[3] - sb[1])

    # Drop shadow + warm gold/ivory text
    draw.text((tx + 2, ty + 2), title_vi, font=f_title, fill=(0, 0, 0))
    draw.text((tx, ty), title_vi, font=f_title, fill=(246, 232, 198))
    draw.text((sx + 2, sy + 2), subtitle, font=f_sub, fill=(0, 0, 0))
    draw.text((sx, sy), subtitle, font=f_sub, fill=(224, 178, 112))

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    out_im.save(out_path, format="JPEG", quality=88, optimize=True)
    sz = os.path.getsize(out_path)
    assert sz > 40000, f"Unexpectedly small JPEG {out_path}: {sz} B"
    chk = Image.open(out_path)
    assert chk.size == (1280, 720) and chk.mode == "RGB"
    print(f"Generated {out_path}: {chk.size}, {chk.mode}, {sz:,d} B")


def main():
    with zipfile.ZipFile(TP_APKS, "r") as z:
        with zipfile.ZipFile(io.BytesIO(z.read("split_UnityDataAssetPack.apk")), "r") as az:
            raw_hn = az.read("assets/nd_seed/files/Data/loadquyet.png")
            raw_td = az.read("assets/nd_seed/files/Data/Loadmap.png")

    make_bg(raw_hn, "Hải Nam", "Hainan Island", os.path.join(OUT_DIR, "loading_hainam.jpg"))
    make_bg(raw_td, "Thanh Đảo", "Qingdao", os.path.join(OUT_DIR, "loading_thanhdao.jpg"))


if __name__ == "__main__":
    main()
