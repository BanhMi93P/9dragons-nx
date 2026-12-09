#!/usr/bin/env python3
"""Build clean GitHub Release zip archives for 9Dragons NX under <root>/release/."""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parent.parent
OUT_GAME = ROOT / "output" / "9dragons_nx"
OUT_ADMIN = ROOT / "output" / "9d_admin"
RELEASE_DIR = ROOT / "release"

DEFAULT_VERSION = "v1.0.1"
BASE_ZIP = RELEASE_DIR / f"9dragons_nx_{DEFAULT_VERSION}_base.zip"
PACKS_ZIP = RELEASE_DIR / f"9dragons_nx_{DEFAULT_VERSION}_packs.zip"

SKIP_DIR_NAMES = {"logs", "saves", "__pycache__"}
SKIP_FILE_NAMES = {"prefs.kv", "admin_lang.cfg", "thumbs.db", ".ds_store"}
SKIP_SUFFIXES = (".bak", ".tmp")


def should_skip(rel_parts: tuple[str, ...], filename: str) -> bool:
    lower_parts = {p.lower() for p in rel_parts}
    if lower_parts & SKIP_DIR_NAMES:
        return True
    fl = filename.lower()
    if fl in SKIP_FILE_NAMES or fl.endswith(SKIP_SUFFIXES):
        return True
    return False


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while chunk := f.read(1024 * 1024):
            h.update(chunk)
    return h.hexdigest().upper()


def build_base_zip() -> None:
    if BASE_ZIP.exists():
        BASE_ZIP.unlink()
    count = 0
    with zipfile.ZipFile(BASE_ZIP, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=1) as zf:
        # Game base files (everything in output/9dragons_nx except logs/, saves/, assets/packs/)
        for dirpath, dirnames, filenames in os.walk(OUT_GAME):
            dp = Path(dirpath)
            rel_dir = dp.relative_to(OUT_GAME)
            # Prune skipped directories in-place
            dirnames[:] = [
                d for d in sorted(dirnames)
                if d.lower() not in SKIP_DIR_NAMES
                and not (rel_dir == Path("assets") and d.lower() == "packs")
            ]
            if rel_dir.parts and should_skip(rel_dir.parts, ""):
                continue
            for fn in sorted(filenames):
                if should_skip(rel_dir.parts, fn):
                    continue
                src = dp / fn
                arc = Path("switch/9dragons_nx") / rel_dir / fn
                zf.write(src, arc.as_posix())
                count += 1

        # Admin tool
        for dirpath, dirnames, filenames in os.walk(OUT_ADMIN):
            dp = Path(dirpath)
            rel_dir = dp.relative_to(OUT_ADMIN)
            dirnames[:] = [d for d in sorted(dirnames) if d.lower() not in SKIP_DIR_NAMES]
            for fn in sorted(filenames):
                if should_skip(rel_dir.parts, fn):
                    continue
                src = dp / fn
                arc = Path("switch/9d_admin") / rel_dir / fn
                zf.write(src, arc.as_posix())
                count += 1

        # Documentation
        for doc in ("README.md", "README.en.md"):
            doc_path = ROOT / doc
            if doc_path.exists():
                zf.write(doc_path, doc)
                count += 1

    size = BASE_ZIP.stat().st_size
    print(f"Built {BASE_ZIP.name}: {count} entries, {size:,} bytes ({size / (1024*1024):.2f} MiB), SHA-256={sha256_file(BASE_ZIP)}")


def build_packs_zip() -> None:
    if PACKS_ZIP.exists():
        PACKS_ZIP.unlink()
    packs_dir = OUT_GAME / "assets" / "packs"
    if not packs_dir.is_dir():
        raise FileNotFoundError(f"Missing packs directory: {packs_dir}")
    count = 0
    with zipfile.ZipFile(PACKS_ZIP, "w", compression=zipfile.ZIP_STORED) as zf:
        for dirpath, dirnames, filenames in os.walk(packs_dir):
            dp = Path(dirpath)
            rel_dir = dp.relative_to(packs_dir)
            dirnames[:] = [d for d in sorted(dirnames) if d.lower() not in SKIP_DIR_NAMES]
            for fn in sorted(filenames):
                if should_skip(rel_dir.parts, fn):
                    continue
                src = dp / fn
                arc = Path("switch/9dragons_nx/assets/packs") / rel_dir / fn
                zf.write(src, arc.as_posix())
                count += 1

    size = PACKS_ZIP.stat().st_size
    print(f"Built {PACKS_ZIP.name}: {count} entries, {size:,} bytes ({size / (1024*1024):.2f} MiB), SHA-256={sha256_file(PACKS_ZIP)}")
    if size >= 2 * 1024 * 1024 * 1024:
        raise RuntimeError(f"{PACKS_ZIP.name} exceeds GitHub 2 GiB asset limit ({size} bytes)!")


def main() -> None:
    global BASE_ZIP, PACKS_ZIP
    ap = argparse.ArgumentParser(description="Build 9Dragons NX GitHub Release zip archives.")
    ap.add_argument("--version", default=DEFAULT_VERSION, help="Release version tag prefix (default: v1.0.1)")
    args = ap.parse_args()
    BASE_ZIP = RELEASE_DIR / f"9dragons_nx_{args.version}_base.zip"
    PACKS_ZIP = RELEASE_DIR / f"9dragons_nx_{args.version}_packs.zip"
    RELEASE_DIR.mkdir(parents=True, exist_ok=True)
    build_base_zip()
    build_packs_zip()


if __name__ == "__main__":
    main()
