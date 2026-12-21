#!/usr/bin/env python3
"""
Sync databases/icons into work/savemod_pc/data/ and package 9D_SaveEditor_PC.exe
into output/9d_admin_pc/ via PyInstaller.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
NX_ROMFS = ROOT / "work" / "savemod_nx" / "romfs"
PC_DIR = ROOT / "work" / "savemod_pc"
PC_DATA = PC_DIR / "data"
OUT_DIR = ROOT / "output" / "9d_admin_pc"
WORK_BUILD = ROOT / "temp" / "pyinstaller_savemod_pc"

ASSETS_FROM_NX = (
    "items_vi.tsv",
    "sets_vi.tsv",
    "titles_vi.tsv",
    "fame_vi.tsv",
    "maps_vi.tsv",
    "icons.bin",
    "previews.bin",
)


def sync_data() -> Path:
    PC_DATA.mkdir(parents=True, exist_ok=True)
    for fn in ASSETS_FROM_NX:
        src = NX_ROMFS / fn
        if not src.is_file():
            raise FileNotFoundError(f"Missing {src}; run tools/build_admin_romfs.py first.")
        shutil.copy2(src, PC_DATA / fn)
        print(f"Synced {fn} ({src.stat().st_size} B)")

    src_png = ROOT / "admin_tool.png"
    ico_path = PC_DATA / "admin_tool.ico"
    if src_png.is_file():
        shutil.copy2(src_png, PC_DATA / "admin_tool.png")
        im = Image.open(src_png).convert("RGBA")
        im.save(ico_path, format="ICO", sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (16, 16)])
        print(f"Generated {ico_path.name} ({ico_path.stat().st_size} B)")
    return ico_path


def build_exe(ico_path: Path) -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    WORK_BUILD.mkdir(parents=True, exist_ok=True)

    cmd = [
        sys.executable, "-m", "PyInstaller",
        "--noconfirm",
        "--clean",
        "--onedir",
        "--windowed",
        "--name", "9D_SaveEditor_PC",
        "--distpath", str(OUT_DIR),
        "--workpath", str(WORK_BUILD),
        "--specpath", str(WORK_BUILD),
        "--paths", str(PC_DIR),
        "--add-data", f"{PC_DATA};data",
    ]
    if ico_path.is_file():
        cmd.extend(["--icon", str(ico_path)])
    cmd.append(str(PC_DIR / "main.py"))

    print("Running PyInstaller:", " ".join(cmd))
    subprocess.run(cmd, check=True)
    exe = OUT_DIR / "9D_SaveEditor_PC" / "9D_SaveEditor_PC.exe"
    if not exe.is_file():
        raise RuntimeError(f"Expected EXE not found at {exe}")
    print(f"Built {exe} ({exe.stat().st_size} B)")


def main() -> int:
    ico = sync_data()
    if "--sync-only" in sys.argv:
        return 0
    build_exe(ico)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
