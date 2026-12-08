#!/usr/bin/env python3
"""
Phase 0 APK & ELF64 Symbol Coverage Auditor for 9Dragons Mobile (ARM64 -> Switch).
Extracts lib/arm64-v8a/*.so to temp/libs/, parses PT_LOAD segments, NEEDED, UNDEF, DEF,
scans reference Switch ports (sd2-nx, cwkingdom_nx), and writes temp/symbol_matrix.md.
"""
import os
import re
import sys
import json
import struct
import zipfile
import argparse
from collections import defaultdict

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DEFAULT_APK = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
TEMP_LIBS = os.path.join(ROOT, "temp", "libs")
OUT_MATRIX = os.path.join(ROOT, "temp", "symbol_matrix.md")
OUT_JSON = os.path.join(ROOT, "temp", "apk_audit.json")


def parse_elf64(data: bytes):
    if data[:4] != b"\x7fELF" or data[4] != 2:
        raise ValueError("Not ELF64")
    e_phoff, e_shoff = struct.unpack_from("<QQ", data, 32)
    e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHHHH", data, 54)

    loads = []
    min_va = None
    max_va = 0
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            "<IIQQQQQQ", data, e_phoff + i * e_phentsize
        )
        if p_type == 1:
            loads.append({
                "vaddr": p_vaddr, "offset": p_offset, "filesz": p_filesz,
                "memsz": p_memsz, "flags": p_flags, "align": p_align
            })
            if min_va is None or p_vaddr < min_va:
                min_va = p_vaddr
            if p_vaddr + p_memsz > max_va:
                max_va = p_vaddr + p_memsz

    shstr_off = struct.unpack_from("<Q", data, e_shoff + e_shstrndx * e_shentsize + 24)[0]
    secs = {}
    for i in range(e_shnum):
        sh = struct.unpack_from("<IIQQQQIIQQ", data, e_shoff + i * e_shentsize)
        end = data.find(b"\x00", shstr_off + sh[0])
        name = data[shstr_off + sh[0]:end].decode("ascii", "ignore")
        secs[name] = sh

    needed, undefs, defs = [], [], []
    dyn = secs.get(".dynamic")
    dynstr = secs.get(".dynstr")
    dynsym = secs.get(".dynsym")
    ds = data[dynstr[4]:dynstr[4] + dynstr[5]] if dynstr else b""
    if dyn:
        for o in range(dyn[4], dyn[4] + dyn[5], 16):
            tag, val = struct.unpack_from("<qQ", data, o)
            if tag == 1:
                needed.append(ds[val:ds.find(b"\x00", val)].decode("ascii", "ignore"))
    if dynsym:
        for o in range(dynsym[4], dynsym[4] + dynsym[5], 24):
            sn, si, so, sx, sv, ss = struct.unpack_from("<IBBHQQ", data, o)
            nm = ds[sn:ds.find(b"\x00", sn)].decode("ascii", "ignore")
            if nm:
                if sx == 0:
                    undefs.append(nm)
                else:
                    defs.append((nm, sv))

    return {
        "va_span": (max_va - (min_va or 0)),
        "min_va": min_va or 0,
        "max_va": max_va,
        "loads": loads,
        "needed": needed,
        "undefs": sorted(set(undefs)),
        "defs": defs,
    }


def scan_ref_symbols(ref_dir: str):
    """Scan so_resolve/dynarec import tables and C function defs in a reference repo."""
    syms = set()
    src_dir = os.path.join(ref_dir, "source")
    if not os.path.isdir(src_dir):
        return syms
    pat_tbl = re.compile(r'\{\s*"([^"]+)"\s*,')
    for fn in os.listdir(src_dir):
        if not fn.endswith((".c", ".h", ".inc", ".cpp")):
            continue
        txt = open(os.path.join(src_dir, fn), "r", encoding="utf-8", errors="ignore").read()
        for m in pat_tbl.findall(txt):
            syms.add(m)
    return syms


def inspect_unity_boot_and_dex(z: zipfile.ZipFile, unity_bytes: bytes, game_bytes: bytes):
    info = {}
    # Unity version from globalgamemanagers
    ggm = z.read("assets/bin/Data/globalgamemanagers")
    ver_m = re.search(rb"(6000\.[0-9]+\.[0-9]+[a-z][0-9]+)", ggm)
    info["unity_version"] = ver_m.group(1).decode() if ver_m else "unknown"

    # Check UnityPlayer JNI methods in libunity.so
    natives = []
    for k in [
        b"initJni", b"nativeRender", b"nativeUnityPlayerSetRunning", b"nativeRecreateGfxState",
        b"nativeSendSurfaceChangedEvent", b"nativeResume", b"nativePause", b"nativeDone",
        b"nativeFocusChanged", b"nativeInjectEvent", b"nativeSetInputString",
        b"UnityPlayerForGameActivity", b"UnityPlayerForActivityOrService",
        b"GameActivity_onCreate", b"ANativeActivity_onCreate"
    ]:
        natives.append((k.decode(), unity_bytes.count(k), game_bytes.count(k)))
    info["unity_markers"] = natives

    # Extract RegisterNatives signature strings around initJni in libunity.so
    p = unity_bytes.find(b"initJni")
    if p != -1:
        blob = unity_bytes[max(0, p - 256):p + 2048]
        sigs = re.findall(rb"[A-Za-z0-9_]+\x00\([^)]*\)[A-Za-z0-9_/;$]+", blob)
        info["initJni_nearby_sigs"] = [s.replace(b"\x00", b" : ").decode("ascii", "ignore") for s in sigs[:30]]

    # Check classes.dex for FMOD / GameActivity / custom 9D classes
    dex = z.read("classes.dex")
    dex_cls = sorted(set(m.decode("ascii", "ignore") for m in re.findall(rb"L([a-zA-Z0-9_/\$]+);", dex)))
    info["dex_9d_classes"] = [c for c in dex_cls if "ninedragons" in c.lower()]
    info["dex_fmod_classes"] = [c for c in dex_cls if "fmod" in c.lower()]
    info["dex_unity_classes"] = [c for c in dex_cls if "unity3d" in c.lower()][:40]
    return info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apk", nargs="?", default=DEFAULT_APK)
    ap.add_argument("--no-extract", action="store_true")
    args = ap.parse_args()

    os.makedirs(TEMP_LIBS, exist_ok=True)
    z = zipfile.ZipFile(args.apk)

    libs_arm64 = [i for i in z.infolist() if i.filename.startswith("lib/arm64-v8a/") and i.filename.endswith(".so")]
    libs_v7 = [i for i in z.infolist() if i.filename.startswith("lib/armeabi-v7a/")]
    print(f"APK: {args.apk} ({os.path.getsize(args.apk)/1048576:.1f} MB)")
    print(f"ABIs: arm64-v8a={len(libs_arm64)} .so files, armeabi-v7a={len(libs_v7)} .so files")

    elfs = {}
    all_defs_across_sos = set()
    sym_to_sos = defaultdict(list)

    for info in sorted(libs_arm64, key=lambda x: x.filename):
        bn = os.path.basename(info.filename)
        data = z.read(info.filename)
        if not args.no_extract:
            with open(os.path.join(TEMP_LIBS, bn), "wb") as f:
                f.write(data)
        parsed = parse_elf64(data)
        elfs[bn] = parsed
        for d, _ in parsed["defs"]:
            all_defs_across_sos.add(d)
        for u in parsed["undefs"]:
            sym_to_sos[u].append(bn)
        print(f"  {bn:28s}: size={len(data):9d} B, va_span={parsed['va_span']/1048576:6.2f} MB, needed={parsed['needed']}, undef={len(parsed['undefs'])}, def={len(parsed['defs'])}")

    sd2_syms = scan_ref_symbols(os.path.join(ROOT, "input", "refs", "sd2-nx"))
    cwk_syms = scan_ref_symbols(os.path.join(ROOT, "input", "refs", "cwkingdom_nx"))
    print(f"Reference symbols scanned: sd2-nx={len(sd2_syms)}, cwkingdom_nx={len(cwk_syms)}")

    # Categorize every unique UNDEF symbol across all .so files
    unique_undefs = sorted(sym_to_sos.keys())
    covered_sd2 = []
    covered_cwk = []
    inter_so = []
    missing = []

    for sym in unique_undefs:
        in_so = sym in all_defs_across_sos
        in_sd2 = sym in sd2_syms
        in_cwk = sym in cwk_syms
        if in_sd2:
            covered_sd2.append(sym)
        if in_cwk:
            covered_cwk.append(sym)
        if not in_sd2 and not in_cwk:
            if in_so:
                inter_so.append(sym)
            else:
                missing.append(sym)

    # Write symbol matrix markdown
    lines = [
        "# Symbol Coverage Matrix (`9D_Mobile_Test_0.3.61.apk` arm64-v8a)",
        "",
        f"- Total unique `UNDEF` symbols across 6 `.so`: **{len(unique_undefs)}**",
        f"- Covered in `sd2-nx`: **{len(covered_sd2)}**",
        f"- Covered in `cwkingdom_nx`: **{len(covered_cwk)}**",
        f"- Resolved inter-`.so` (`libc++_shared.so` / `libmain.so` / `libil2cpp.so` / `libunity.so`): **{len(inter_so)}**",
        f"- **NOT in sd2-nx or cwkingdom_nx (need newlib/shim/stub)**: **{len(missing)}**",
        "",
        "## Missing / Custom Symbols Not Found in Reference Tables",
        "",
        "| Symbol | Requiring `.so` | Notes |",
        "|---|---|---|",
    ]
    for s in missing:
        lines.append(f"| `{s}` | {', '.join(sym_to_sos[s])} | |")

    lines += ["", "## Full Symbol Matrix", "", "| Symbol | Requiring `.so` | sd2-nx | cwkingdom_nx | Inter-SO |", "|---|---|---|---|---|"]
    for s in unique_undefs:
        lines.append(
            f"| `{s}` | {', '.join(sym_to_sos[s])} | {'Y' if s in sd2_syms else '-'} | {'Y' if s in cwk_syms else '-'} | {'Y' if s in all_defs_across_sos else '-'} |"
        )

    with open(OUT_MATRIX, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")

    unity_bytes = z.read("lib/arm64-v8a/libunity.so")
    game_bytes = z.read("lib/arm64-v8a/libgame.so")
    boot_info = inspect_unity_boot_and_dex(z, unity_bytes, game_bytes)

    audit_summary = {
        "apk": os.path.basename(args.apk),
        "apk_size": os.path.getsize(args.apk),
        "unity_version": boot_info["unity_version"],
        "libs": {k: {"va_span": v["va_span"], "needed": v["needed"], "undef_count": len(v["undefs"]), "def_count": len(v["defs"])} for k, v in elfs.items()},
        "unique_undefs_count": len(unique_undefs),
        "missing_from_refs_count": len(missing),
        "missing_from_refs": missing,
        "boot_info": boot_info,
    }
    with open(OUT_JSON, "w", encoding="utf-8") as f:
        json.dump(audit_summary, f, indent=2, ensure_ascii=False)

    print(f"Missing from sd2-nx & cwkingdom_nx: {len(missing)} -> {missing}")
    print(f"Wrote {OUT_MATRIX} and {OUT_JSON}")


if __name__ == "__main__":
    main()
