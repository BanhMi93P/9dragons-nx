#!/usr/bin/env python3
"""
Crash Log Symbol Resolver for 9Dragons Switch Port.
Parses crash_*.log produced by crash_handler.c and resolves `module + 0xOFFSET`
entries against temp/libs/*.so (and work/game_nx/9dragons_nx.elf) using
aarch64-none-elf-addr2line / nm / CodeRegistration RVAs.
"""
import os
import re
import sys
import subprocess
import argparse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
TEMP_LIBS = os.path.join(ROOT, "temp", "libs")
NRO_ELF = os.path.join(ROOT, "work", "game_nx", "9dragons_nx.elf")
ADDR2LINE = r"C:\devkitPro\devkitA64\bin\aarch64-none-elf-addr2line.exe"
NM = r"C:\devkitPro\devkitA64\bin\aarch64-none-elf-nm.exe"


def load_nm_symbols(elf_path: str):
    syms = []
    if not os.path.isfile(elf_path) or not os.path.isfile(NM):
        return syms
    out = subprocess.check_output([NM, "-nC", elf_path], text=True, errors="ignore")
    for line in out.splitlines():
        parts = line.strip().split(None, 2)
        if len(parts) == 3:
            try:
                addr = int(parts[0], 16)
                syms.append((addr, parts[2]))
            except ValueError:
                pass
    return syms


def lookup_nearest(syms, offset: int):
    lo, hi = 0, len(syms) - 1
    best = None
    while lo <= hi:
        mid = (lo + hi) // 2
        if syms[mid][0] <= offset:
            best = syms[mid]
            lo = mid + 1
        else:
            hi = mid - 1
    if best:
        return f"{best[1]} + {offset - best[0]:#x}"
    return None


def resolve_nro_addr2line(offset: int):
    if not os.path.isfile(NRO_ELF) or not os.path.isfile(ADDR2LINE):
        return None
    try:
        out = subprocess.check_output([ADDR2LINE, "-fCe", NRO_ELF, hex(offset)], text=True, errors="ignore").strip()
        return out.replace("\n", " @ ")
    except Exception:
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("crash_log")
    args = ap.parse_args()

    txt = open(args.crash_log, "r", encoding="utf-8", errors="ignore").read()
    sym_cache = {}
    pat = re.compile(r"([A-Za-z0-9_+.-]+\.(?:so|nro))\s*\+\s*0x([0-9a-fA-F]+)")

    print(f"=== Crash Analysis: {args.crash_log} ===")
    for line in txt.splitlines():
        m = pat.search(line)
        if m:
            mod, off_hex = m.group(1), m.group(2)
            off = int(off_hex, 16)
            resolved = None
            if mod.endswith(".nro"):
                resolved = resolve_nro_addr2line(off)
            else:
                if mod not in sym_cache:
                    sym_cache[mod] = load_nm_symbols(os.path.join(TEMP_LIBS, mod))
                resolved = lookup_nearest(sym_cache[mod], off)
            print(f"{line}  ==>  {resolved or '(no symbol)'}")
        elif any(k in line for k in ("Exception", "PC:", "LR:", "SP:", "Fault", "error_desc", "FATAL")):
            print(line)


if __name__ == "__main__":
    main()
