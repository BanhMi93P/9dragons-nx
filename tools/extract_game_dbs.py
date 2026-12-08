#!/usr/bin/env python3
"""
Phase 0 AssetBundle / Text Table Inspector for 9Dragons Mobile.
Decompresses UnityFS v8 LZ4 chunks in data_text_0.bundle & shared_text_0.bundle,
extracts embedded text tables into temp/text_tables/, and inspects character_database.json
and scene_layout.json.
"""
import os
import re
import json
import struct
import zipfile
import argparse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DEFAULT_APK = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
OUT_DIR = os.path.join(ROOT, "temp", "text_tables")


def lz4_decompress(src: bytes) -> bytes:
    out = bytearray()
    i = 0
    n = len(src)
    while i < n:
        tok = src[i]
        i += 1
        ll = tok >> 4
        if ll == 15:
            while True:
                b = src[i]
                i += 1
                ll += b
                if b != 255:
                    break
        out.extend(src[i:i + ll])
        i += ll
        if i >= n:
            break
        off = src[i] | (src[i + 1] << 8)
        i += 2
        ml = (tok & 15) + 4
        if ml == 19:
            while True:
                b = src[i]
                i += 1
                ml += b
                if b != 255:
                    break
        for _ in range(ml):
            out.append(out[-off])
    return bytes(out)


def unpack_unityfs(bundle_bytes: bytes):
    p = bundle_bytes.find(b"\x00", 0) + 1
    ver = struct.unpack_from(">I", bundle_bytes, p)[0]
    p += 4
    p = bundle_bytes.find(b"\x00", p) + 1
    p = bundle_bytes.find(b"\x00", p) + 1
    sz, csz, usz, fl = struct.unpack_from(">QIII", bundle_bytes, p)
    p += 20
    comp = fl & 0x3F
    at_end = bool(fl & 0x80)
    hdr_blk = bundle_bytes[-csz:] if at_end else bundle_bytes[((p + 15) & ~15):((p + 15) & ~15) + csz]
    hdr_dec = lz4_decompress(hdr_blk) if comp in (2, 3) else hdr_blk

    bc = struct.unpack_from(">I", hdr_dec, 16)[0]
    pos = 20
    blocks = []
    for _ in range(bc):
        bu, bcs, bf = struct.unpack_from(">IIH", hdr_dec, pos)
        pos += 10
        blocks.append((bu, bcs, bf))
    dc = struct.unpack_from(">I", hdr_dec, pos)[0]
    pos += 4
    dirs = []
    for _ in range(dc):
        doff, dsz, dflags = struct.unpack_from(">QQI", hdr_dec, pos)
        pos += 20
        e = hdr_dec.find(b"\x00", pos)
        dname = hdr_dec[pos:e].decode("utf-8", "replace")
        pos = e + 1
        dirs.append((dname, doff, dsz, dflags))

    data_off = p if at_end else p + csz
    if ver >= 7 or (fl & 0x200):
        data_off = (data_off + 15) & ~15

    dec = bytearray()
    cur = data_off
    for bu, bcs, bf in blocks:
        c = bf & 0x3F
        chunk = bundle_bytes[cur:cur + bcs]
        dec.extend(lz4_decompress(chunk) if c in (2, 3) else chunk)
        cur += bcs
    return bytes(dec), dirs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apk", nargs="?", default=DEFAULT_APK)
    args = ap.parse_args()

    os.makedirs(OUT_DIR, exist_ok=True)
    z = zipfile.ZipFile(args.apk)

    # 1. character_database.json & scene_layout.json
    for jname in ("assets/character_database.json", "assets/scene_layout.json"):
        data = json.loads(z.read(jname).decode("utf-8"))
        print(f"{jname}: top keys={list(data.keys())}")
        with open(os.path.join(OUT_DIR, os.path.basename(jname)), "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2, ensure_ascii=False)

    # 2. Decompress text bundles
    summary = {}
    for bn in ("assets/packs/data_text_0.bundle", "assets/packs/shared_text_0.bundle"):
        raw, dirs = unpack_unityfs(z.read(bn))
        out_raw = os.path.join(OUT_DIR, os.path.basename(bn) + ".unpacked")
        with open(out_raw, "wb") as f:
            f.write(raw)
        # Scan TextAsset names / headers in serialized assets
        names = sorted(set(
            m.decode("utf-8", "ignore")
            for m in re.findall(rb"[A-Za-z0-9_./\-]{4,100}\.(?:txt|TXT|csv|CSV|json|tsv|xml|dat|bytes)", raw)
        ))
        # Also extract readable TextAsset blocks (length-prefixed ASCII/UTF-8 text tables)
        csv_hits = [m.decode("utf-8", "ignore")[:120] for m in re.findall(rb"[A-Za-z0-9_]+(?:,[A-Za-z0-9_ ]+){4,}\r?\n[^\x00]{20,200}", raw)]
        summary[bn] = {
            "unpacked_bytes": len(raw),
            "dirs": [d[0] for d in dirs],
            "file_refs": names,
            "csv_samples": csv_hits[:10],
        }
        print(f"{bn}: unpacked={len(raw)} B, dirs={[d[0] for d in dirs]}, refs={len(names)}")
        for r in names[:30]:
            print("  ", r)

    with open(os.path.join(OUT_DIR, "text_bundles_summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2, ensure_ascii=False)


if __name__ == "__main__":
    main()
