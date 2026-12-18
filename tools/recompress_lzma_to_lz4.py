#!/usr/bin/env python3
"""
Losslessly convert UnityFS LZMA bundles in output/9dragons_nx/assets/packs/
to 128 KB chunked LZ4HC (UnityFS flags=0x243), respecting ZIP32 <4 GiB vapk limit.
"""
import glob
import hashlib
import json
import lzma
import os
import struct
import sys
import lz4.block
import UnityPy

ROOT = r"g:\!Project\!port\9dragons"
ASSETS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets")
PACKS_DIR = os.path.join(ASSETS_DIR, "packs")
REPORT_PATH = os.path.join(ROOT, "temp", "recompress_report.json")
CHUNK_SIZE = 131072
MAX_VAPK_BYTES = 4_130_000_000  # < 4 GiB ZIP32 limit with >160 MB safety margin


def read_cstr(f):
    buf = bytearray()
    while True:
        b = f.read(1)
        if not b or b == b"\x00":
            return buf.decode("utf-8", "strict")
        buf.extend(b)


def parse_nodes(nodes_bytes: bytes):
    nn = struct.unpack(">I", nodes_bytes[:4])[0]
    off = 4
    nodes = []
    for _ in range(nn):
        no, ns, nf = struct.unpack(">QQI", nodes_bytes[off : off + 20])
        off += 20
        end = nodes_bytes.index(0, off)
        nm = nodes_bytes[off:end].decode("utf-8", "strict")
        off = end + 1
        nodes.append((nm, no, ns, nf))
    return nodes


def parse_unityfs_header_and_blocks(f):
    sig = read_cstr(f)
    if sig != "UnityFS":
        raise ValueError(f"Not UnityFS: {sig!r}")
    ver = struct.unpack(">I", f.read(4))[0]
    uv = read_cstr(f)
    ur = read_cstr(f)
    size, cbsz, ubsz, flags = struct.unpack(">QIII", f.read(20))
    hcomp = flags & 0x3F
    if flags & 0x80:
        # directory at end
        data_start = f.tell()
        if ver >= 7:
            data_start = (data_start + 15) & ~15
        f.seek(size - cbsz)
        cb = f.read(cbsz)
    else:
        if ver >= 7:
            pad = (-f.tell()) % 16
            if pad:
                f.seek(pad, 1)
        cb = f.read(cbsz)
        data_start = f.tell()
        if flags & 0x200:
            data_start = (data_start + 15) & ~15

    if hcomp in (2, 3):
        ub = lz4.block.decompress(cb, uncompressed_size=ubsz)
    elif hcomp == 0:
        ub = cb
    else:
        raise ValueError(f"Unsupported header compression {hcomp}")

    if len(ub) != ubsz:
        raise ValueError(f"Header blockinfo size mismatch {len(ub)} != {ubsz}")

    nb = struct.unpack(">I", ub[16:20])[0]
    off = 20
    blocks = []
    for _ in range(nb):
        u_sz, c_sz, bf = struct.unpack(">IIH", ub[off : off + 10])
        off += 10
        blocks.append((u_sz, c_sz, bf))
    nodes_bytes = ub[off:]
    nodes = parse_nodes(nodes_bytes)
    return {
        "sig": sig,
        "ver": ver,
        "uv": uv,
        "ur": ur,
        "size": size,
        "flags": flags,
        "blocks": blocks,
        "nodes_bytes": nodes_bytes,
        "nodes": nodes,
        "data_start": data_start,
    }


def decompress_blocks(f, info):
    f.seek(info["data_start"])
    parts = []
    for idx, (u_sz, c_sz, bf) in enumerate(info["blocks"]):
        cdata = f.read(c_sz)
        if len(cdata) != c_sz:
            raise EOFError(f"Short read on block {idx}: {len(cdata)} != {c_sz}")
        bcomp = bf & 0x3F
        if bcomp == 0:
            dec = cdata
        elif bcomp == 1:
            props, dict_size = struct.unpack("<BI", cdata[:5])
            lc = props % 9
            rem = props // 9
            pb = rem // 5
            lp = rem % 5
            lzd = lzma.LZMADecompressor(
                format=lzma.FORMAT_RAW,
                filters=[
                    {
                        "id": lzma.FILTER_LZMA1,
                        "dict_size": dict_size,
                        "lc": lc,
                        "lp": lp,
                        "pb": pb,
                    }
                ],
            )
            dec = lzd.decompress(cdata[5:], max_length=u_sz)
        elif bcomp in (2, 3):
            dec = lz4.block.decompress(cdata, uncompressed_size=u_sz)
        else:
            raise ValueError(f"Unsupported block compression {bcomp}")
        if len(dec) != u_sz:
            raise ValueError(f"Block {idx} decompressed {len(dec)} != {u_sz}")
        parts.append(dec)
    return b"".join(parts)


def verify_converted(tmp_path: str, sha_expected: str, expected_nodes):
    with open(tmp_path, "rb") as f:
        info2 = parse_unityfs_header_and_blocks(f)
        for _, _, bf in info2["blocks"]:
            if (bf & 0x3F) not in (0, 3):
                raise ValueError(f"Unexpected block compression in output: {bf & 0x3F}")
        raw2 = decompress_blocks(f, info2)
    sha_after = hashlib.sha256(raw2).hexdigest()
    if sha_after != sha_expected:
        raise ValueError(f"SHA256 mismatch: {sha_after} != {sha_expected}")
    if [(n[0], n[2]) for n in info2["nodes"]] != [(n[0], n[2]) for n in expected_nodes]:
        raise ValueError("Node directory mismatch after write")

    env = UnityPy.load(tmp_path)
    bfs = list(env.files.values())
    if not bfs or len(bfs[0].files) == 0:
        raise ValueError("UnityPy.load returned empty bundle")
    bf_files = bfs[0].files
    for nm, _, ns, _ in expected_nodes:
        if nm not in bf_files:
            raise ValueError(f"UnityPy missing node {nm}")
        sf = bf_files[nm]
        r = getattr(sf, "reader", None)
        got_len = r.Length if r is not None else len(getattr(sf, "bytes", b""))
        if got_len != ns:
            raise ValueError(f"UnityPy node {nm} length {got_len} != {ns}")


def compute_vapk_total() -> int:
    total = 0
    for root, _, files in os.walk(ASSETS_DIR):
        for fn in files:
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, ASSETS_DIR).replace(os.sep, "/")
            if rel in ("vapk_index.txt", "bin/data_pack.bin") or fn.endswith(".tmp"):
                continue
            total += os.path.getsize(full)
    return total


def main():
    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    cur_vapk_total = compute_vapk_total()
    print(f"Initial vapk total: {cur_vapk_total:,} bytes (limit={MAX_VAPK_BYTES:,})")

    candidates = []
    for p in sorted(glob.glob(os.path.join(PACKS_DIR, "*.bundle"))):
        try:
            with open(p, "rb") as f:
                if f.read(8) != b"UnityFS\x00":
                    continue
                f.seek(0)
                info = parse_unityfs_header_and_blocks(f)
            if any((bf & 0x3F) == 1 for _, _, bf in info["blocks"]):
                tot_u = sum(u for u, _, _ in info["blocks"])
                candidates.append((tot_u, os.path.getsize(p), p, info))
        except Exception as e:
            print(f"WARN inspecting {os.path.basename(p)}: {e}")

    candidates.sort(key=lambda x: -x[0])
    print(f"Found {len(candidates)} LZMA bundle(s) sorted by descending uncompressed size.")

    converted = []
    skipped = []

    for tot_u, old_sz, path, info in candidates:
        name = os.path.basename(path)
        print(f"\nConverting {name}: disk={old_sz:,} B ({old_sz/1048576:.1f} MB) -> unc={tot_u:,} B ({tot_u/1048576:.1f} MB)...")
        with open(path, "rb") as f:
            raw_stream = decompress_blocks(f, info)
        if len(raw_stream) != tot_u:
            raise RuntimeError(f"{name}: decompressed length {len(raw_stream)} != {tot_u}")
        sha_before = hashlib.sha256(raw_stream).hexdigest()

        blocks = []
        comp_chunks = []
        for pos in range(0, tot_u, CHUNK_SIZE):
            chunk = raw_stream[pos : pos + CHUNK_SIZE]
            u_sz = len(chunk)
            c_chunk = lz4.block.compress(chunk, mode="high_compression", store_size=False)
            if len(c_chunk) < u_sz:
                blocks.append((u_sz, len(c_chunk), 3))
                comp_chunks.append(c_chunk)
            else:
                blocks.append((u_sz, u_sz, 0))
                comp_chunks.append(chunk)

        info_parts = [b"\x00" * 16, struct.pack(">i", len(blocks))]
        for u_sz, c_sz, fl in blocks:
            info_parts.append(struct.pack(">IIH", u_sz, c_sz, fl))
        info_parts.append(info["nodes_bytes"])
        raw_info = b"".join(info_parts)
        comp_info = lz4.block.compress(raw_info, mode="high_compression", store_size=False)

        data_flag = 0x243
        buf = bytearray()
        buf.extend(b"UnityFS\x00")
        buf.extend(struct.pack(">I", info["ver"]))
        buf.extend(info["uv"].encode("utf-8") + b"\x00")
        buf.extend(info["ur"].encode("utf-8") + b"\x00")
        size_pos = len(buf)
        buf.extend(struct.pack(">QIII", 0, len(comp_info), len(raw_info), data_flag))
        if info["ver"] >= 7:
            pad = (-len(buf)) % 16
            if pad:
                buf.extend(b"\x00" * pad)
        buf.extend(comp_info)
        if data_flag & 0x200:
            pad = (-len(buf)) % 16
            if pad:
                buf.extend(b"\x00" * pad)
        for cc in comp_chunks:
            buf.extend(cc)
        new_sz = len(buf)
        struct.pack_into(">Q", buf, size_pos, new_sz)

        projected_vapk = cur_vapk_total - old_sz + new_sz
        if projected_vapk >= MAX_VAPK_BYTES:
            print(
                f"SKIP {name}: new_sz={new_sz:,} B would push vapk to {projected_vapk:,} B >= {MAX_VAPK_BYTES:,} B"
            )
            skipped.append(
                {
                    "name": name,
                    "old_size": old_sz,
                    "projected_new_size": new_sz,
                    "uncompressed_size": tot_u,
                    "projected_vapk": projected_vapk,
                }
            )
            continue

        tmp_path = path + ".tmp"
        with open(tmp_path, "wb") as wf:
            wf.write(buf)

        # Release huge buffers before UnityPy check
        del buf, comp_chunks, raw_stream

        verify_converted(tmp_path, sha_before, info["nodes"])
        os.replace(tmp_path, path)
        cur_vapk_total = projected_vapk
        md5_hex = hashlib.md5(open(path, "rb").read()).hexdigest()
        print(
            f"OK {name}: {old_sz/1048576:.1f} MB -> {new_sz/1048576:.1f} MB ({len(blocks)} blks LZ4HC), vapk_total={cur_vapk_total/1048576:.1f} MB"
        )
        converted.append(
            {
                "name": name,
                "pack_name": name[:-7] if name.endswith(".bundle") else name,
                "old_size": old_sz,
                "new_size": new_sz,
                "md5": md5_hex,
                "uncompressed_size": tot_u,
                "blocks": len(blocks),
            }
        )

    report = {
        "max_vapk_bytes": MAX_VAPK_BYTES,
        "final_vapk_bytes": cur_vapk_total,
        "converted": converted,
        "skipped": skipped,
    }
    with open(REPORT_PATH, "w", encoding="utf-8") as rf:
        json.dump(report, rf, indent=2)
    print(f"\nDone. Converted={len(converted)}, Skipped={len(skipped)}, Final vapk total={cur_vapk_total:,} B")


if __name__ == "__main__":
    main()
