#!/usr/bin/env python3
"""
IL2CPP v39 Metadata + libil2cpp.so CodeRegistration Dumper for 9Dragons Mobile (Unity 6000.3.27f1).
Extracts exact namespaces, types, fields, methods, and RVAs (via CodeRegistration) for:
  - Offline / Backend / Save / CharacterRoster / FrontEndFlow
  - CombatRuntime / Progression / LootRoller / RefineData / GmPanel / QuestEngine / GraphicsQuality
Outputs:
  - temp/il2cpp_v39_dump.txt  (human-readable class/field/method + RVA dump)
  - tools/hook_manifest.json  (manifest of critical types/fields/methods for future APK compatibility diffing)
"""
import os
import sys
import json
import struct
import zipfile
import argparse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DEFAULT_APK = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
OUT_DUMP = os.path.join(ROOT, "temp", "il2cpp_v39_dump.txt")
OUT_MANIFEST = os.path.join(ROOT, "tools", "hook_manifest.json")

TARGET_TYPES = [
    "NineD.Service.IGameBackend",
    "NineD.Service.GameBackend",
    "NineD.Service.RemoteBackend",
    "NineD.Service.ZoneSession",
    "NineD.Service.GameSaveService",
    "NineD.Service.CharacterSave",
    "NineD.Service.AccountSave",
    "NineD.Service.CharacterRecord",
    "NineD.Service.CharacterRoster",
    "NineD.Service.SaveQItem",
    "NineD.Service.SaveKV",
    "NineD.Service.SaveState",
    "NineD.Service.RatesResponse",
    "NineD.Service.LiveGatesClient",
    "NineD.FrontEnd.FrontEndFlow",
    "NineD.GameCore.CombatRuntime",
    "NineD.GameCore.Progression",
    "NineD.GameCore.StateSystem",
    "NineD.Items.LootRoller",
    "NineD.Items.IDropOverrides",
    "NineD.Items.MobDropOverride",
    "NineD.Items.RefineData",
    "NineD.Items.WeaponRefineFx",
    "NineD.Items.ClothRefineFx",
    "NineD.UI.GmPanel",
    "NineD.UI.NpcServices",
    "NineD.Quest.QuestEngine",
    "NineD.Quest.QuestSystem",
    "NineD.GraphicsQuality",
    "NineD.GameOptions",
    "NineD.TouchOnlyUiInput",
    "NineD.ThermalGovernor",
    "NineD.MobileFrameRate",
    "NineD.ItemDB.ItemRecord",
]


def parse_il2cpp_rvas(so_bytes: bytes):
    """Locate CodeRegistration -> codeGenModules -> methodPointers for each assembly."""
    phoff = struct.unpack_from("<Q", so_bytes, 32)[0]
    phent, phnum = struct.unpack_from("<HH", so_bytes, 54)
    segs = []
    for i in range(phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, _ = struct.unpack_from(
            "<IIQQQQQQ", so_bytes, phoff + i * phent
        )
        if p_type == 1:
            segs.append((p_vaddr, p_offset, p_filesz))

    def va2off(va):
        for sva, soff, sfsz in segs:
            if sva <= va < sva + sfsz:
                return va - sva + soff
        return None

    shoff = struct.unpack_from("<Q", so_bytes, 40)[0]
    shent, shnum, shstr = struct.unpack_from("<HHH", so_bytes, 58)
    ssoff = struct.unpack_from("<Q", so_bytes, shoff + shstr * shent + 24)[0]
    secs = {}
    for i in range(shnum):
        sh = struct.unpack_from("<IIQQQQIIQQ", so_bytes, shoff + i * shent)
        nm = so_bytes[ssoff + sh[0]:so_bytes.find(b"\x00", ssoff + sh[0])].decode("ascii", "ignore")
        secs[nm] = sh

    rela = secs[".rela.dyn"]
    relocs = {}
    for o in range(rela[4], rela[4] + rela[5], 24):
        r_off, r_info, r_add = struct.unpack_from("<QQq", so_bytes, o)
        if (r_info & 0xFFFFFFFF) == 1027:
            relocs[r_off] = r_add

    ro = secs[".rodata"]
    ro_va, ro_off, ro_sz = ro[3], ro[4], ro[5]
    # Find "Assembly-CSharp.dll\0" inside .rodata
    idx = so_bytes.find(b"Assembly-CSharp.dll\x00", ro_off, ro_off + ro_sz)
    if idx == -1:
        return {}
    acs_va = ro_va + (idx - ro_off)

    # Locate CodeRegistration -> codeGenModules array
    cgm_vas = [k for k, v in relocs.items() if v == acs_va]
    arr_va = None
    for cgm in cgm_vas:
        arr_refs = [k for k, v in relocs.items() if v == cgm]
        if arr_refs:
            arr_va = arr_refs[0]
            break
    if not arr_va:
        return {}

    # Walk codeGenModules array from arr_va until non-relocated entry
    modules = {}
    cur = arr_va
    while cur in relocs:
        mod_va = relocs[cur]
        mod_off = va2off(mod_va)
        if mod_off is None:
            break
        name_va = relocs.get(mod_va, 0)
        name_off = va2off(name_va)
        if not name_off:
            break
        mod_name = so_bytes[name_off:so_bytes.find(b"\x00", name_off)].decode("utf-8", "ignore")
        if not mod_name.endswith(".dll") and mod_name != "__Generated":
            break
        m_cnt = struct.unpack_from("<I", so_bytes, mod_off + 8)[0]
        m_ptrs_va = relocs.get(mod_va + 16, 0)
        ptrs = []
        if m_ptrs_va and m_cnt > 0:
            for j in range(m_cnt):
                ptrs.append(relocs.get(m_ptrs_va + j * 8, 0))
        modules[mod_name] = ptrs
        cur += 8
    return modules


class MetadataV39:
    def __init__(self, gm: bytes):
        self.gm = gm
        self.hdr = struct.unpack("<80I", gm[:320])
        if self.hdr[0] != 0xFAB11BAF or self.hdr[1] != 39:
            raise ValueError(f"Unexpected metadata magic/version: {hex(self.hdr[0])} v{self.hdr[1]}")
        self.str_off, self.str_sz = self.hdr[8], self.hdr[9]
        self.mth_off, self.mth_cnt = self.hdr[17], self.hdr[19]
        self.prm_off, self.prm_cnt = self.hdr[32], self.hdr[34]
        self.fld_off, self.fld_cnt = self.hdr[35], self.hdr[37]
        self.td_off, self.td_cnt = self.hdr[59], self.hdr[61]
        self.img_off, self.img_cnt = self.hdr[62], self.hdr[64]

    def get_str(self, idx: int) -> str:
        if idx < 0 or idx >= self.str_sz:
            return ""
        e = self.gm.find(b"\x00", self.str_off + idx)
        return self.gm[self.str_off + idx:e].decode("utf-8", "replace")

    def iter_types(self):
        for ti in range(self.td_cnt):
            o = self.td_off + ti * 76
            u32 = struct.unpack_from("<19i", self.gm, o)
            u16 = struct.unpack_from("<38H", self.gm, o)
            name = self.get_str(u32[0])
            ns = self.get_str(u32[1])
            full = f"{ns}.{name}" if ns else name
            fs, fc = u32[5], u16[28]
            ms, mc = u32[6], u16[26]
            fields = []
            if fs >= 0:
                for k in range(fc):
                    if fs + k < self.fld_cnt:
                        fn_idx, ftype, ftok = struct.unpack_from("<IIH", self.gm, self.fld_off + (fs + k) * 10)
                        fields.append(self.get_str(fn_idx))
            methods = []
            if ms >= 0:
                for k in range(mc):
                    if ms + k < self.mth_cnt:
                        raw = self.gm[self.mth_off + (ms + k) * 30:self.mth_off + (ms + k + 1) * 30]
                        mn_idx = struct.unpack_from("<I", raw, 0)[0]
                        tok = struct.unpack_from("<I", raw, 18)[0]
                        pcnt = struct.unpack_from("<H", raw, 28)[0]
                        pstart = struct.unpack_from("<i", raw, 12)[0]
                        pnames = []
                        if pstart >= 0:
                            for p in range(pcnt):
                                if pstart + p < self.prm_cnt:
                                    pn_idx = struct.unpack_from("<I", self.gm, self.prm_off + (pstart + p) * 10)[0]
                                    pnames.append(self.get_str(pn_idx))
                        methods.append({
                            "name": self.get_str(mn_idx),
                            "token": tok,
                            "rid": tok & 0x00FFFFFF,
                            "params": pnames,
                        })
            yield {
                "type_index": ti,
                "namespace": ns,
                "name": name,
                "full_name": full,
                "fields": fields,
                "methods": methods,
                "token": u32[18],
            }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apk", nargs="?", default=DEFAULT_APK)
    args = ap.parse_args()

    z = zipfile.ZipFile(args.apk)
    gm = z.read("assets/bin/Data/Managed/Metadata/global-metadata.dat")
    so = z.read("lib/arm64-v8a/libil2cpp.so")

    md = MetadataV39(gm)
    rva_mods = parse_il2cpp_rvas(so)
    acs_ptrs = rva_mods.get("Assembly-CSharp.dll", [])
    print(f"Metadata v39: {md.td_cnt} types, {md.mth_cnt} methods, {md.fld_cnt} fields")
    print(f"CodeRegistration modules: {len(rva_mods)}, Assembly-CSharp methodPtrs: {len(acs_ptrs)}")

    all_types = list(md.iter_types())
    by_full = {}
    by_name = {}
    for t in all_types:
        by_full.setdefault(t["full_name"], []).append(t)
        by_name.setdefault(t["name"], []).append(t)

    # Also collect all NineD.* types for overview
    nined_types = [t for t in all_types if t["namespace"].startswith("NineD")]
    print(f"NineD.* types found: {len(nined_types)}")

    dump_lines = [
        f"# IL2CPP v39 Dump for {os.path.basename(args.apk)}",
        f"# Types: {md.td_cnt}, Methods: {md.mth_cnt}, Fields: {md.fld_cnt}, Assembly-CSharp ptrs: {len(acs_ptrs)}",
        "",
        "## All NineD.* Types Summary",
    ]
    for t in sorted(nined_types, key=lambda x: x["full_name"]):
        dump_lines.append(f"- {t['full_name']} (fields={len(t['fields'])}, methods={len(t['methods'])}, token={t['token']:#x})")

    dump_lines += ["", "## Detailed Target Types"]
    manifest_hooks = []

    for target in TARGET_TYPES:
        matches = by_full.get(target)
        if not matches:
            short = target.split(".")[-1]
            matches = by_name.get(short, [])
        if not matches:
            dump_lines.append(f"\n### [MISSING] {target}")
            continue
        for t in matches:
            dump_lines.append(f"\n### {t['full_name']} (typeIdx={t['type_index']}, token={t['token']:#x})")
            dump_lines.append("Fields:")
            for fn in t["fields"]:
                dump_lines.append(f"  - {fn}")
            dump_lines.append("Methods:")
            m_list = []
            for m in t["methods"]:
                rva = acs_ptrs[m["rid"] - 1] if (m["rid"] > 0 and m["rid"] <= len(acs_ptrs)) else 0
                sig = f"{m['name']}({', '.join(m['params'])})"
                dump_lines.append(f"  - {sig:55s} token={m['token']:#010x} RVA={rva:#x}")
                m_list.append({"name": m["name"], "params": m["params"], "rva": hex(rva)})
            manifest_hooks.append({
                "namespace": t["namespace"],
                "name": t["name"],
                "fields": t["fields"],
                "methods": [m["name"] for m in t["methods"]],
            })

    with open(OUT_DUMP, "w", encoding="utf-8") as f:
        f.write("\n".join(dump_lines) + "\n")

    manifest = {
        "source_apk": os.path.basename(args.apk),
        "metadata_version": md.hdr[1],
        "required_sos": [
            "libmain.so", "libunity.so", "libil2cpp.so",
            "libc++_shared.so", "lib_burst_generated.so", "libgame.so"
        ],
        "critical_types": manifest_hooks,
        "critical_rate_fields": [
            {"namespace": "NineD.GameCore", "class": "CombatRuntime", "fields": ["GmMaxDamage", "GmExpMul", "GmSkillExpMul", "GmDropMul"]},
            {"namespace": "NineD.GameCore", "class": "Progression", "fields": ["PlayerKillExp", "ServerOwnsExp"]},
            {"namespace": "NineD.Service", "class": "GameBackend", "fields": ["_cur", "_def", "<Account>k__BackingField", "<GmRole>k__BackingField"]},
            {"namespace": "NineD.Service", "class": "CharacterSave", "fields": ["level", "exp", "freePoints", "masteryPoints", "allocStr", "allocDex", "allocInt", "allocZen", "allocCon", "skillStep", "skillExp", "mastery"]},
            {"namespace": "NineD.Service", "class": "AccountSave", "fields": ["storageSlots", "storageGold", "kimLong", "storage"]},
        ],
    }
    with open(OUT_MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False)

    print(f"Wrote {OUT_DUMP} and {OUT_MANIFEST} ({len(manifest_hooks)} target types)")


if __name__ == "__main__":
    main()
