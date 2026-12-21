#!/usr/bin/env python3
"""
Patch OBJECT_SUMMARY in PGO .gcda files merged from __gcov_info_to_gcda streams.

__gcov_info_to_gcda emits OBJECT_SUMMARY (tag 0xa1000000) as (runs=0, sum_max=0).
GCC's -fprofile-use requires non-zero runs and global sum_max to distinguish hot
vs cold basic blocks properly.

Usage:
  python tools/pgo_summary.py <pgo_dir> <sessions>
"""
import os
import struct
import sys

TAG_SUMMARY = 0xA1000000
TAG_ARCS = 0x01A10000
MAGIC = 0x67636461  # 'gcda' little-endian


def iter_records(data: bytes):
    if len(data) < 16 or struct.unpack_from("<I", data, 0)[0] != MAGIC:
        raise ValueError("Not a little-endian .gcda file")
    pos = 16
    while pos + 8 <= len(data):
        tag, length = struct.unpack_from("<Ii", data, pos)
        if length < 0:
            yield tag, pos + 8, 0
            pos += 8
            continue
        yield tag, pos + 8, length
        pos += 8 + length


def main() -> int:
    if len(sys.argv) < 3:
        sys.exit("Usage: python tools/pgo_summary.py <pgo_dir> <sessions>")
    folder = sys.argv[1]
    sessions = int(sys.argv[2])
    files = sorted(
        os.path.join(d, f)
        for d, _, fs in os.walk(folder)
        for f in fs
        if f.endswith(".gcda")
    )
    if not files:
        sys.exit(f"No .gcda files found in {folder}")

    top = 0
    for path in files:
        data = open(path, "rb").read()
        for tag, start, length in iter_records(data):
            if tag == TAG_ARCS:
                for i in range(length // 8):
                    top = max(top, struct.unpack_from("<Q", data, start + 8 * i)[0])

    sum_max = min(top, 0xFFFFFFFF)
    patched = 0
    for path in files:
        data = bytearray(open(path, "rb").read())
        for tag, start, length in iter_records(data):
            if tag == TAG_SUMMARY and length >= 8:
                struct.pack_into("<II", data, start, sessions, sum_max)
                patched += 1
                break
        with open(path, "wb") as f:
            f.write(data)

    print(
        f"{len(files)} .gcda file(s): summary runs={sessions}, sum_max={sum_max} "
        f"(peak arc={top}), {patched} patched"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
