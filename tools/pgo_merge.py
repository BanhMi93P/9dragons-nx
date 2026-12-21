#!/usr/bin/env python3
"""
Merge nd_pgo_*.stream runtime profile dumps from Switch into work/game_nx/pgo/*.gcda
for PGO=use builds.

Usage:
  python tools/pgo_merge.py <stream_dir> [<pgo_out_dir>] [--gen-build <nro_or_elf>] [--all] [--force]
"""
import argparse
import hashlib
import os
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DEFAULT_PGO_DIR = os.path.join(ROOT, "work", "game_nx", "pgo")
GCOV_TOOL = "C:/devkitPro/devkitA64/bin/aarch64-none-elf-gcov-tool.exe"


def source_root_hash(path: str) -> str:
    norm = os.path.abspath(path).replace("\\", "/").rstrip("/")
    return hashlib.sha256((norm[:1].upper() + norm[1:]).encode("utf-8")).hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(description="Merge Switch nd_pgo_*.stream files into .gcda profile.")
    ap.add_argument("stream_dir", help="Directory containing nd_pgo_*.stream files copied from Switch")
    ap.add_argument("pgo_dir", nargs="?", default=DEFAULT_PGO_DIR, help=f"Output .gcda directory (default: {DEFAULT_PGO_DIR})")
    ap.add_argument("--gen-build", help="Optional path to instrumented .nro/.elf to reject stale streams")
    ap.add_argument("--all", action="store_true", help="Allow merging multiple streams from the SAME instrumented build")
    ap.add_argument("--force", action="store_true", help="Delete existing *.gcda files in pgo_dir before merging")
    args = ap.parse_args()

    if not os.path.isfile(GCOV_TOOL):
        sys.exit(f"gcov-tool not found at {GCOV_TOOL}")
    if not os.path.isdir(args.stream_dir):
        sys.exit(f"Stream directory not found: {args.stream_dir}")

    files = sorted(
        f for f in os.listdir(args.stream_dir)
        if f.startswith("nd_pgo_") and f.endswith(".stream")
    )
    if not files:
        sys.exit(f"No nd_pgo_*.stream files found in {args.stream_dir}")

    for fn in files:
        fp = os.path.join(args.stream_dir, fn)
        ts = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(os.path.getmtime(fp)))
        print(f"  {fn} ({os.path.getsize(fp) / 1024:.1f} KB, modified {ts})")

    if len(files) > 1 and not args.all:
        sys.exit(
            f"Found {len(files)} streams in {args.stream_dir}. Pass --all to merge multiple sessions "
            "from the SAME instrumented build, or keep only the latest stream."
        )

    if args.gen_build:
        if not os.path.isfile(args.gen_build):
            sys.exit(f"--gen-build file not found: {args.gen_build}")
        built = os.path.getmtime(args.gen_build)
        stale = [fn for fn in files if os.path.getmtime(os.path.join(args.stream_dir, fn)) < built]
        if stale:
            sys.exit(f"Refusing stale stream(s) older than {args.gen_build}: {stale}")

    os.makedirs(args.pgo_dir, exist_ok=True)
    old_gcda = [f for f in os.listdir(args.pgo_dir) if f.endswith(".gcda")]
    if old_gcda:
        if not args.force:
            sys.exit(
                f"{args.pgo_dir} already has {len(old_gcda)} .gcda files (merge-stream adds counts). "
                "Re-run with --force or remove old .gcda files first."
            )
        for f in old_gcda:
            os.remove(os.path.join(args.pgo_dir, f))

    for fn in files:
        fp = os.path.join(args.stream_dir, fn)
        print(f"Merging {fn}...", flush=True)
        r = subprocess.run([GCOV_TOOL, "merge-stream", fp])
        if r.returncode != 0:
            sys.exit(f"gcov-tool merge-stream failed on {fp}")

    gcda_count = sum(1 for f in os.listdir(args.pgo_dir) if f.endswith(".gcda"))
    if gcda_count == 0:
        sys.exit(
            f"No .gcda files produced in {args.pgo_dir}; streams must be merged on the same PC "
            "path where the PGO=generate build compiled."
        )

    r = subprocess.run(
        [sys.executable, os.path.join(ROOT, "tools", "pgo_summary.py"), args.pgo_dir, str(len(files))]
    )
    if r.returncode != 0:
        sys.exit("pgo_summary.py failed")

    with open(os.path.join(args.pgo_dir, "source_root.sha256"), "w", encoding="utf-8", newline="\n") as f:
        f.write(source_root_hash(ROOT) + "\n")

    print(f"Done: merged {len(files)} stream(s) into {gcda_count} .gcda file(s) in {args.pgo_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
