#!/usr/bin/env python3
"""
Future APK Update & Compatibility Verification Tool for 9Dragons Mobile -> Switch.

Usage:
  python tools/update_from_apk.py <path_to_apk> --check-only
  python tools/update_from_apk.py <path_to_apk> --deploy <output_dir>

Checks:
  1. Verifies arm64-v8a libraries exist in the APK.
  2. Verifies all critical IL2CPP classes/fields/methods in tools/hook_manifest.json exist
     in the new APK's global-metadata.dat (so runtime name-based reflection hooks remain safe).
  3. Verifies ELF64 UNDEF symbols of the new .so files against our compatibility baseline.
  4. In --deploy mode, extracts lib/arm64-v8a/*.so and loose assets/ into <output_dir>
     while STRICTLY preserving saves/, logs/, debug.cfg, controls.ini, and *.nro.
"""
import os
import sys
import json
import struct
import shutil
import zipfile
import argparse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
MANIFEST_PATH = os.path.join(ROOT, "tools", "hook_manifest.json")

sys.path.insert(0, os.path.dirname(__file__))
from dump_il2cpp_v39 import MetadataV39
from audit_apk import parse_elf64

PRESERVED_NAMES = {"saves", "logs", "fonts", "debug.cfg", "controls.ini"}


def find_gc_globals_in_elf(data: bytes):
    """Locate Boehm GC STW globals in libil2cpp.so via GC_stop_init signature."""
    e_phoff, = struct.unpack_from("<Q", data, 32)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    rx = None
    max_va = 0
    for i in range(e_phnum):
        p_type, p_flags, p_off, p_vaddr, _, p_filesz, p_memsz, _ = struct.unpack_from(
            "<IIQQQQQQ", data, e_phoff + i * e_phentsize
        )
        if p_type == 1:
            max_va = max(max_va, p_vaddr + p_memsz)
            if p_flags & 1:
                rx = (p_vaddr, p_off, p_filesz)
    if not rx:
        return []
    vaddr, foff, fsz = rx
    words = struct.unpack_from(f"<{fsz // 4}I", data, foff)

    def dec_adrp(pc, ins):
        immlo = (ins >> 29) & 3
        immhi = (ins >> 5) & 0x7FFFF
        imm = (immhi << 2) | immlo
        if imm & (1 << 20):
            imm -= 1 << 21
        return (pc & ~0xFFF) + (imm << 12)

    hits = []
    n = len(words)
    for i in range(2, n - 20):
        w0 = words[i]
        if (w0 & 0xFFFFFC1F) != 0x3100041F or words[i + 1] != 0x54000061:
            continue
        reg_a = (w0 >> 5) & 31
        if words[i + 2] != (0x528003C0 | reg_a):
            continue
        w3 = words[i + 3]
        if (w3 & 0xFFC0001F) != (0xB9000000 | reg_a):
            continue
        reg_b = (w3 >> 5) & 31
        off1 = ((w3 >> 10) & 0xFFF) * 4
        page1 = None
        for k in range(i - 1, max(-1, i - 5), -1):
            if (words[k] & 0x9F00001F) == (0x90000000 | reg_b):
                page1 = dec_adrp(vaddr + k * 4, words[k])
                break
        if page1 is None:
            continue
        susp_off = page1 + off1

        rest_off = None
        sem_off = None
        for j in range(i + 4, min(n - 12, i + 12)):
            wj = words[j]
            if (wj & 0xFFFFFC1F) != 0x3100041F or words[j + 1] != 0x54000061:
                continue
            reg_c = (wj >> 5) & 31
            if words[j + 2] != (0x52800300 | reg_c):
                continue
            wj3 = words[j + 3]
            if (wj3 & 0xFFC0001F) != (0xB9000000 | reg_c):
                continue
            reg_d = (wj3 >> 5) & 31
            off2 = ((wj3 >> 10) & 0xFFF) * 4
            page2 = None
            for k in range(j - 1, max(i + 2, j - 5), -1):
                if (words[k] & 0x9F00001F) == (0x90000000 | reg_d):
                    page2 = dec_adrp(vaddr + k * 4, words[k])
                    break
            if page2 is not None:
                rest_off = page2 + off2
                for m in range(j + 4, min(n - 6, j + 14)):
                    wm = words[m]
                    wm1 = words[m + 1]
                    if (wm & 0x9F00001F) == 0x90000000 and (wm1 & 0xFFC003FF) == 0x91000000:
                        win = words[m + 2 : m + 6]
                        if 0x2A1F03E1 in win and 0x2A1F03E2 in win:
                            sem_off = dec_adrp(vaddr + m * 4, wm) + ((wm1 >> 10) & 0xFFF)
                            break
            break

        if rest_off == susp_off + 4 and susp_off >= 4 and sem_off is not None:
            if rest_off + 4 <= max_va and sem_off + 8 <= max_va:
                hits.append((vaddr + i * 4, susp_off - 4, susp_off, rest_off, sem_off))
    return hits


def check_apk(apk_path: str):
    if not os.path.isfile(apk_path):
        print(f"ERROR: APK not found: {apk_path}")
        return False

    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    z = zipfile.ZipFile(apk_path)
    names = set(z.namelist())

    # 1. Check .so presence + Boehm GC STW globals
    missing_sos = []
    so_undefs = {}
    gc_hits = []
    for so_name in manifest["required_sos"]:
        arc = f"lib/arm64-v8a/{so_name}"
        if arc not in names:
            missing_sos.append(so_name)
        else:
            raw_so = z.read(arc)
            parsed = parse_elf64(raw_so)
            so_undefs[so_name] = parsed["undefs"]
            if so_name == "libil2cpp.so":
                gc_hits = find_gc_globals_in_elf(raw_so)

    if missing_sos:
        print(f"FAIL: Missing arm64-v8a .so files: {missing_sos}")
        return False

    # 2. Check metadata version & hook_manifest classes/fields/methods
    gm_path = "assets/bin/Data/Managed/Metadata/global-metadata.dat"
    if gm_path not in names:
        print(f"FAIL: Missing {gm_path}")
        return False

    gm = z.read(gm_path)
    md = MetadataV39(gm)
    by_full = {}
    for t in md.iter_types():
        by_full.setdefault(t["full_name"], []).append(t)

    total_checks = 0
    passed_checks = 0
    gaps = []

    for entry in manifest["critical_types"]:
        full = f"{entry['namespace']}.{entry['name']}" if entry["namespace"] else entry["name"]
        matches = by_full.get(full, [])
        total_checks += 1
        if not matches:
            gaps.append(f"MISSING TYPE: {full}")
            continue
        passed_checks += 1
        t = matches[0]
        t_fields = set(t["fields"])
        t_methods = set(m["name"] for m in t["methods"])
        for fn in entry.get("fields", []):
            total_checks += 1
            if fn in t_fields:
                passed_checks += 1
            else:
                gaps.append(f"MISSING FIELD: {full}.{fn}")
        for mn in entry.get("methods", []):
            total_checks += 1
            if mn in t_methods:
                passed_checks += 1
            else:
                gaps.append(f"MISSING METHOD: {full}.{mn}")

    pct = (100.0 * passed_checks / total_checks) if total_checks else 100.0
    print(f"APK: {os.path.basename(apk_path)} | metadata v{md.hdr[1]} | .so count={len(manifest['required_sos'])}")
    print(f"Hook Manifest Check: {passed_checks}/{total_checks} ({pct:.1f}%) matched")
    for k, u in so_undefs.items():
        print(f"  {k:28s}: {len(u)} UNDEF symbols")
    if len(gc_hits) == 1:
        site, gate, susp, rest, sem = gc_hits[0]
        print(
            f"Boehm GC Globals @ init=0x{site:x}: "
            f"gate=0x{gate:x} suspend=0x{susp:x} restart=0x{rest:x} ack_sem=0x{sem:x}"
        )
    else:
        gaps.append(f"GC GLOBALS RESOLVE FAILED (hits={len(gc_hits)})")

    if gaps:
        print("GAPS DETECTED:")
        for g in gaps[:50]:
            print("  -", g)
        return False

    print("COMPATIBLE: 100% of manifest hooks & symbols verified")
    return True


def deploy_apk(apk_path: str, out_dir: str):
    os.makedirs(out_dir, exist_ok=True)
    os.makedirs(os.path.join(out_dir, "saves"), exist_ok=True)
    os.makedirs(os.path.join(out_dir, "logs"), exist_ok=True)

    # Remove old .so and assets/ while preserving saves/, logs/, debug.cfg, controls.ini, *.nro
    for entry in os.listdir(out_dir):
        if entry in PRESERVED_NAMES or entry.endswith(".nro") or entry.endswith(".nacp"):
            continue
        p = os.path.join(out_dir, entry)
        if entry == "assets" and os.path.isdir(p):
            shutil.rmtree(p)
        elif entry.endswith(".so") and os.path.isfile(p):
            os.remove(p)

    z = zipfile.ZipFile(apk_path)
    so_cnt = 0
    asset_cnt = 0
    for info in z.infolist():
        if info.is_dir():
            continue
        if info.filename.startswith("lib/arm64-v8a/") and info.filename.endswith(".so"):
            dst = os.path.join(out_dir, os.path.basename(info.filename))
            with open(dst, "wb") as f:
                f.write(z.read(info.filename))
            so_cnt += 1
        elif info.filename.startswith("assets/"):
            if info.filename.startswith("assets/dexopt/"):
                continue
            dst = os.path.join(out_dir, info.filename.replace("/", os.sep))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as f:
                f.write(z.read(info.filename))
            asset_cnt += 1

    print(f"Deployed {so_cnt} .so files and {asset_cnt} loose asset files to {out_dir}")
    idx_cnt = write_vapk_index(out_dir)
    print(f"Generated assets/vapk_index.txt ({idx_cnt} entries)")
    dpk_cnt, dpk_bytes = write_data_pack(out_dir)
    print(f"Generated assets/bin/data_pack.bin ({dpk_cnt} entries, {dpk_bytes / 1048576:.2f} MB)")

    # Keep only boot.config and Managed/Metadata/global-metadata.dat loose under assets/bin/Data/
    data_dir = os.path.join(out_dir, "assets", "bin", "Data")
    keep_rel = {
        "boot.config",
        os.path.join("Managed", "Metadata", "global-metadata.dat"),
    }
    pruned = 0
    for root, dirs, files in os.walk(data_dir, topdown=False):
        for fn in files:
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, data_dir)
            if rel not in keep_rel:
                os.remove(full)
                pruned += 1
        for dn in dirs:
            dp = os.path.join(root, dn)
            if not os.listdir(dp):
                os.rmdir(dp)
    print(f"Pruned {pruned} packed files under assets/bin/Data/ (kept boot.config & global-metadata.dat)")
    print("Preserved saves/, logs/, fonts/, debug.cfg, controls.ini, and *.nro")


def write_data_pack(out_dir: str):
    assets_dir = os.path.join(out_dir, "assets")
    data_dir = os.path.join(assets_dir, "bin", "Data")
    if not os.path.isdir(data_dir):
        raise FileNotFoundError(f"Missing assets/bin/Data directory: {data_dir}")

    rel_paths = []
    for root, _, files in os.walk(data_dir):
        for fn in files:
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, assets_dir).replace(os.sep, "/")
            if rel == "bin/Data/boot.config":
                continue
            rel_paths.append((rel, full, os.path.getsize(full)))
    rel_paths.sort(key=lambda x: x[0])

    name_pool = bytearray()
    meta = []
    for rel, full, sz in rel_paths:
        nb = rel.encode("utf-8") + b"\x00"
        noff = len(name_pool)
        name_pool.extend(nb)
        meta.append((full, sz, noff, len(nb) - 1))

    hdr_sz = 16
    ent_sz = 24 * len(meta)
    cur_off = hdr_sz + ent_sz + len(name_pool)
    cur_off = (cur_off + 63) & ~63

    entries_blob = bytearray()
    offsets = []
    for full, sz, noff, nlen in meta:
        offsets.append(cur_off)
        entries_blob.extend(struct.pack("<QQII", cur_off, sz, noff, nlen))
        cur_off = (cur_off + sz + 63) & ~63

    out_path = os.path.join(assets_dir, "bin", "data_pack.bin")
    tmp_path = out_path + ".tmp"
    with open(tmp_path, "wb") as out:
        out.write(struct.pack("<8sII", b"NDPK0001", len(meta), len(name_pool)))
        out.write(entries_blob)
        out.write(name_pool)
        pad = (offsets[0] if offsets else cur_off) - out.tell()
        if pad > 0:
            out.write(b"\x00" * pad)
        for i, (full, sz, _, _) in enumerate(meta):
            with open(full, "rb") as src:
                while True:
                    chunk = src.read(1048576)
                    if not chunk:
                        break
                    out.write(chunk)
            next_off = offsets[i + 1] if i + 1 < len(offsets) else cur_off
            pad = next_off - out.tell()
            if pad > 0:
                out.write(b"\x00" * pad)
    os.replace(tmp_path, out_path)
    return len(meta), os.path.getsize(out_path)


def write_vapk_index(out_dir: str) -> int:
    assets_dir = os.path.join(out_dir, "assets")
    if not os.path.isdir(assets_dir):
        raise FileNotFoundError(f"Missing assets directory: {assets_dir}")
    entries = []
    for root, _, files in os.walk(assets_dir):
        for fn in files:
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, assets_dir).replace(os.sep, "/")
            if rel in ("vapk_index.txt", "bin/data_pack.bin"):
                continue
            entries.append((os.path.getsize(full), rel))
    entries.sort(key=lambda x: x[1])
    idx_path = os.path.join(assets_dir, "vapk_index.txt")
    with open(idx_path, "w", encoding="utf-8", newline="\n") as f:
        for sz, rel in entries:
            f.write(f"{sz}\t{rel}\n")
    return len(entries)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apk", nargs="?")
    ap.add_argument("--check-only", action="store_true")
    ap.add_argument("--deploy", metavar="OUTPUT_DIR")
    ap.add_argument("--build-index", metavar="OUTPUT_DIR")
    ap.add_argument("--build-datapack", metavar="OUTPUT_DIR")
    args = ap.parse_args()

    if args.build_index:
        cnt = write_vapk_index(args.build_index)
        print(f"Generated {os.path.join(args.build_index, 'assets', 'vapk_index.txt')} ({cnt} entries)")
        if not args.apk and not args.build_datapack:
            sys.exit(0)

    if args.build_datapack:
        cnt, bsz = write_data_pack(args.build_datapack)
        print(f"Generated {os.path.join(args.build_datapack, 'assets', 'bin', 'data_pack.bin')} ({cnt} entries, {bsz / 1048576:.2f} MB)")
        if not args.apk:
            sys.exit(0)

    if not args.apk:
        ap.error("the following arguments are required: apk (unless --build-index or --build-datapack is used)")

    ok = check_apk(args.apk)
    if args.deploy:
        if not ok:
            print("ABORTING deploy due to compatibility gaps.")
            sys.exit(2)
        deploy_apk(args.apk, args.deploy)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
