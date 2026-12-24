#!/usr/bin/env python3
"""Build clean GitHub Release zip archives for 9Dragons NX under <root>/release/."""

from __future__ import annotations

import argparse
import hashlib
import math
import os
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parent.parent
OUT_GAME = ROOT / "output" / "9dragons_nx"
OUT_ADMIN = ROOT / "output" / "9d_admin"
OUT_PC = ROOT / "output" / "9d_admin_pc" / "9D_SaveEditor_PC"
RELEASE_DIR = ROOT / "release"

DEFAULT_VERSION = "v1.0.9"
GITHUB_2GIB_LIMIT = 2 * 1024 * 1024 * 1024
MAX_GITHUB_PART_BYTES = 1_850_000_000

BASE_ZIP = RELEASE_DIR / f"9dragons_nx_{DEFAULT_VERSION}_base.zip"
PACKS_CORE_ZIP = RELEASE_DIR / f"9dragons_nx_{DEFAULT_VERSION}_packs_core.zip"
PACKS_MAPS_PREFIX = f"9dragons_nx_{DEFAULT_VERSION}_packs_maps"
PC_EDITOR_ZIP = RELEASE_DIR / f"9dragons_nx_{DEFAULT_VERSION}_pc_save_editor.zip"

SKIP_DIR_NAMES = {"logs", "saves", "__pycache__"}
SKIP_FILE_NAMES = {"prefs.kv", "admin_lang.cfg", "thumbs.db", ".ds_store", "9dragons_nx_pgo_gen.nro", "9dragons_nx_deko3d.nro", "9dragons_nx_mesa.nro"}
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


def _build_core_packs_zip(zip_path: Path) -> None:
    if zip_path.exists():
        zip_path.unlink()
    packs_dir = OUT_GAME / "assets" / "packs"
    if not packs_dir.is_dir():
        raise FileNotFoundError(f"Missing packs directory: {packs_dir}")
    count = 0
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_STORED) as zf:
        for dirpath, dirnames, filenames in os.walk(packs_dir):
            dp = Path(dirpath)
            rel_dir = dp.relative_to(packs_dir)
            dirnames[:] = [d for d in sorted(dirnames) if d.lower() not in SKIP_DIR_NAMES]
            for fn in sorted(filenames):
                if should_skip(rel_dir.parts, fn):
                    continue
                is_map = fn.lower().startswith("map_") and rel_dir == Path(".")
                if is_map:
                    continue
                src = dp / fn
                arc = Path("switch/9dragons_nx/assets/packs") / rel_dir / fn
                zf.write(src, arc.as_posix())
                count += 1

    size = zip_path.stat().st_size
    print(f"Built {zip_path.name}: {count} entries, {size:,} bytes ({size / (1024*1024):.2f} MiB), SHA-256={sha256_file(zip_path)}")
    if size >= GITHUB_2GIB_LIMIT:
        raise RuntimeError(f"{zip_path.name} exceeds GitHub 2 GiB asset limit ({size} bytes)!")


def _partition_map_files(map_files: list[Path]) -> list[list[Path]]:
    total_bytes = sum(p.stat().st_size for p in map_files)
    if total_bytes < MAX_GITHUB_PART_BYTES:
        return [map_files]
    n_parts = math.ceil(total_bytes / MAX_GITHUB_PART_BYTES)
    target = total_bytes / n_parts
    chunks: list[list[Path]] = [[]]
    cur_bytes = 0
    for idx, fp in enumerate(map_files):
        sz = fp.stat().st_size
        remaining_parts = n_parts - len(chunks)
        remaining_files = len(map_files) - idx
        if chunks[-1] and remaining_parts > 0:
            would_exceed_cap = cur_bytes + sz > MAX_GITHUB_PART_BYTES
            over_target = cur_bytes >= target and remaining_files >= remaining_parts
            if would_exceed_cap or over_target:
                chunks.append([])
                cur_bytes = 0
        chunks[-1].append(fp)
        cur_bytes += sz
    return chunks


def _build_map_packs_zips() -> None:
    packs_dir = OUT_GAME / "assets" / "packs"
    if not packs_dir.is_dir():
        raise FileNotFoundError(f"Missing packs directory: {packs_dir}")
    for old in RELEASE_DIR.glob(f"{PACKS_MAPS_PREFIX}*.zip"):
        old.unlink()

    map_files = sorted(
        (fp for fp in packs_dir.iterdir()
         if fp.is_file() and fp.name.lower().startswith("map_") and not should_skip((), fp.name)),
        key=lambda p: p.name.lower(),
    )
    chunks = _partition_map_files(map_files)
    for part_idx, chunk in enumerate(chunks, 1):
        suffix = "" if len(chunks) == 1 else f"_part{part_idx}"
        zip_path = RELEASE_DIR / f"{PACKS_MAPS_PREFIX}{suffix}.zip"
        with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_STORED) as zf:
            for src in chunk:
                arc = Path("switch/9dragons_nx/assets/packs") / src.name
                zf.write(src, arc.as_posix())
        size = zip_path.stat().st_size
        print(f"Built {zip_path.name}: {len(chunk)} entries, {size:,} bytes ({size / (1024*1024):.2f} MiB), SHA-256={sha256_file(zip_path)}")
        if size >= GITHUB_2GIB_LIMIT:
            raise RuntimeError(f"{zip_path.name} exceeds GitHub 2 GiB asset limit ({size} bytes)!")


def build_packs_zips() -> None:
    _build_core_packs_zip(PACKS_CORE_ZIP)
    _build_map_packs_zips()


def build_pc_editor_zip() -> None:
    if not OUT_PC.is_dir():
        print(f"Skipping PC editor zip (missing {OUT_PC})")
        return
    if PC_EDITOR_ZIP.exists():
        PC_EDITOR_ZIP.unlink()
    count = 0
    with zipfile.ZipFile(PC_EDITOR_ZIP, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for dirpath, dirnames, filenames in os.walk(OUT_PC):
            dp = Path(dirpath)
            rel_dir = dp.relative_to(OUT_PC)
            dirnames[:] = [d for d in sorted(dirnames) if d.lower() not in SKIP_DIR_NAMES]
            for fn in sorted(filenames):
                if should_skip(rel_dir.parts, fn):
                    continue
                src = dp / fn
                arc = Path("9D_SaveEditor_PC") / rel_dir / fn
                zf.write(src, arc.as_posix())
                count += 1
    size = PC_EDITOR_ZIP.stat().st_size
    print(f"Built {PC_EDITOR_ZIP.name}: {count} entries, {size:,} bytes ({size / (1024*1024):.2f} MiB), SHA-256={sha256_file(PC_EDITOR_ZIP)}")


def main() -> None:
    global BASE_ZIP, PACKS_CORE_ZIP, PACKS_MAPS_PREFIX, PC_EDITOR_ZIP
    ap = argparse.ArgumentParser(description="Build 9Dragons NX GitHub Release zip archives.")
    ap.add_argument("--version", default=DEFAULT_VERSION, help=f"Release version tag prefix (default: {DEFAULT_VERSION})")
    ap.add_argument("--skip-packs", action="store_true", help="Skip rebuilding core/maps pack zips when only code/binaries changed")
    args = ap.parse_args()
    BASE_ZIP = RELEASE_DIR / f"9dragons_nx_{args.version}_base.zip"
    PACKS_CORE_ZIP = RELEASE_DIR / f"9dragons_nx_{args.version}_packs_core.zip"
    PACKS_MAPS_PREFIX = f"9dragons_nx_{args.version}_packs_maps"
    PC_EDITOR_ZIP = RELEASE_DIR / f"9dragons_nx_{args.version}_pc_save_editor.zip"
    RELEASE_DIR.mkdir(parents=True, exist_ok=True)
    build_base_zip()
    if not args.skip_packs:
        build_packs_zips()
    build_pc_editor_zip()


if __name__ == "__main__":
    main()
