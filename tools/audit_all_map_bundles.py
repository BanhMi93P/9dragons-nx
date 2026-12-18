#!/usr/bin/env python3
"""
Audit ALL map_*.bundle files in output/9dragons_nx/assets/packs/ (and maps.json)
for structural integrity:
  - Clean UnityPy load
  - Ascending int64 PathIDs in every SerializedFile
  - Readable typetrees on all objects, and no NaN/Inf in BoxCollider fields
  - Every GameObject has at least one Transform or RectTransform component pointing
    to an existing path_id in the same SerializedFile
  - Zero dangling internal PPtrs (m_FileID == 0, m_PathID != 0 not in sf.objects)
  - maps.json size & md5 match on disk

Optional: --fix-conlon-orphans removes any orphan GameObjects lacking Transform or
corrupt orphan BoxColliders in map_conlon_play.bundle after verifying zero external
references to them, re-saves chunked LZ4HC, and updates maps.json.
"""
import argparse
import gc
import hashlib
import json
import math
import os
import sys

import UnityPy
from UnityPy.enums import ClassIDType
from UnityPy.streams import EndianBinaryReader

BLOB_SKIP_TYPES = {
    ClassIDType.Texture2D,
    ClassIDType.Cubemap,
    ClassIDType.Mesh,
    ClassIDType.AudioClip,
    ClassIDType.TextAsset,
    ClassIDType.Shader,
    ClassIDType.Font,
    ClassIDType.TerrainData,
    ClassIDType.AnimationClip,
}

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PACKS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
MAPS_JSON_PATH = os.path.join(PACKS_DIR, "maps.json")

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cook_map_from_103 import find_subfiles, save_unityfs_chunked_lz4hc  # noqa: E402


def iter_internal_pptrs(obj):
    """Yield (m_FileID, m_PathID) recursively from typetree dict/list."""
    if isinstance(obj, dict):
        if "m_FileID" in obj and "m_PathID" in obj and len(obj) == 2:
            yield obj["m_FileID"], obj["m_PathID"]
            return
        for v in obj.values():
            yield from iter_internal_pptrs(v)
    elif isinstance(obj, list):
        for v in obj:
            yield from iter_internal_pptrs(v)


def has_nonfinite_float(val) -> bool:
    if isinstance(val, float):
        return not math.isfinite(val)
    if isinstance(val, dict):
        return any(has_nonfinite_float(v) for v in val.values())
    if isinstance(val, list):
        return any(has_nonfinite_float(v) for v in val)
    return False


def audit_serialized_file(sf_name: str, sf):
    """Return list of error strings for a single SerializedFile."""
    errs = []
    pids = list(sf.objects.keys())
    if pids != sorted(pids):
        errs.append(f"{sf_name}: PathIDs not sorted ascending ({len(pids)} objs)")

    for pid, o in sf.objects.items():
        if o.type in BLOB_SKIP_TYPES:
            try:
                _ = o.get_raw_data()
            except Exception as exc:
                errs.append(f"{sf_name}: pid={pid} ({o.type.name}) raw read failed: {exc}")
            continue
        try:
            tt = o.read_typetree()
        except Exception as exc:
            errs.append(f"{sf_name}: pid={pid} ({o.type.name}) read_typetree failed: {exc}")
            continue

        for fid, tpid in iter_internal_pptrs(tt):
            if fid == 0 and tpid != 0 and tpid not in sf.objects:
                errs.append(
                    f"{sf_name}: pid={pid} ({o.type.name}) has dangling internal PPtr (0, {tpid})"
                )

        if o.type == ClassIDType.GameObject:
            has_tf = False
            for c in tt.get("m_Component", []):
                cp = c.get("component", {})
                if cp.get("m_FileID") == 0:
                    co = sf.objects.get(cp.get("m_PathID"))
                    if co and co.type in (ClassIDType.Transform, ClassIDType.RectTransform):
                        has_tf = True
                        break
            if not has_tf:
                errs.append(
                    f"{sf_name}: GameObject pid={pid} name={tt.get('m_Name')!r} has NO Transform/RectTransform"
                )
        elif o.type == ClassIDType.BoxCollider:
            for k in ("m_Size", "m_Center"):
                if k in tt and has_nonfinite_float(tt[k]):
                    errs.append(f"{sf_name}: BoxCollider pid={pid} has NaN/Inf in {k}: {tt[k]}")

    return errs


def fix_conlon_orphans() -> bool:
    conlon_path = os.path.join(PACKS_DIR, "map_conlon_play.bundle")
    env = UnityPy.load(conlon_path)
    bf = list(env.files.values())[0]
    sh_name, sh_sf, sc_name, sc_sf = find_subfiles(bf)

    changed = False
    modified_sfs = set()
    for sf_name, sf in ((sh_name, sh_sf), (sc_name, sc_sf)):
        orphan_pids = set()
        for pid, o in list(sf.objects.items()):
            if o.type not in (ClassIDType.GameObject, ClassIDType.BoxCollider):
                continue
            try:
                tt = o.read_typetree()
            except Exception:
                orphan_pids.add(pid)
                continue
            if o.type == ClassIDType.GameObject:
                has_tf = False
                for c in tt.get("m_Component", []):
                    cp = c.get("component", {})
                    if cp.get("m_FileID") == 0:
                        co = sf.objects.get(cp.get("m_PathID"))
                        if co and co.type in (ClassIDType.Transform, ClassIDType.RectTransform):
                            has_tf = True
                            break
                if not has_tf:
                    orphan_pids.add(pid)
            elif o.type == ClassIDType.BoxCollider:
                go_pptr = tt.get("m_GameObject", {})
                dangling_go = go_pptr.get("m_FileID") == 0 and (
                    go_pptr.get("m_PathID", 0) not in sf.objects
                )
                bad_flt = has_nonfinite_float(tt.get("m_Size")) or has_nonfinite_float(tt.get("m_Center"))
                if dangling_go or bad_flt:
                    orphan_pids.add(pid)

        if not orphan_pids:
            continue

        # Safety check: verify zero non-orphan objects reference any orphan_pid internally
        ext_refs = []
        for pid, o in sf.objects.items():
            if pid in orphan_pids or o.type in BLOB_SKIP_TYPES:
                continue
            tt = o.read_typetree()
            for fid, tpid in iter_internal_pptrs(tt):
                if fid == 0 and tpid in orphan_pids:
                    ext_refs.append((pid, o.type.name, tpid))
        if ext_refs:
            raise RuntimeError(
                f"{sf_name}: Refusing to delete orphan_pids={sorted(orphan_pids)} because referenced by {ext_refs[:5]}"
            )

        for pid in sorted(orphan_pids):
            o = sf.objects.pop(pid)
            print(f"[Fix] Removed orphan object from {sf_name}: pid={pid} type={o.type.name}")
        sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
        changed = True
        modified_sfs.add(sf_name)

    if not changed:
        print("[Fix] No orphans found in map_conlon_play.bundle")
        return False

    # Stream untouched subfiles directly instead of re-serializing multi-hundred-MB assets
    for sf_name, sf in list(bf.files.items()):
        if hasattr(sf, "objects") and sf_name not in modified_sfs and hasattr(sf, "reader"):
            raw_sf = EndianBinaryReader(sf.reader.bytes, endian=sf.reader.endian)
            raw_sf.flags = getattr(sf, "flags", 4)
            bf.files[sf_name] = raw_sf

    gc.collect()
    n_blocks, _ = save_unityfs_chunked_lz4hc(bf, conlon_path, chunk_size=131072)
    disk_sz = os.path.getsize(conlon_path)
    md5 = hashlib.md5(open(conlon_path, "rb").read()).hexdigest()
    print(f"[Fix] Saved {conlon_path} ({disk_sz:,d} B, blocks={n_blocks}, md5={md5})")

    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    updated = False
    for p in mj.get("packs", []):
        if p.get("name") == "map_conlon_play":
            p["size"] = disk_sz
            p["md5"] = md5
            updated = True
            break
    assert updated, "map_conlon_play entry not found in maps.json"
    with open(MAPS_JSON_PATH, "w", encoding="utf-8", newline="\n") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print("[Fix] Updated maps.json size & md5 for map_conlon_play")
    return True


def sync_maps_json() -> int:
    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    updated = 0
    for p in mj.get("packs", []):
        nm = p.get("name", "")
        if not nm.startswith("map_"):
            continue
        full = os.path.join(PACKS_DIR, nm + ".bundle")
        if not os.path.isfile(full):
            continue
        disk_sz = os.path.getsize(full)
        md5 = hashlib.md5(open(full, "rb").read()).hexdigest()
        if p.get("size") != disk_sz or p.get("md5") != md5:
            print(f"[Sync] {nm}: size {p.get('size')}->{disk_sz}, md5 {p.get('md5')}->{md5}")
            p["size"] = disk_sz
            p["md5"] = md5
            updated += 1
    if updated:
        with open(MAPS_JSON_PATH, "w", encoding="utf-8", newline="\n") as f:
            json.dump(mj, f, ensure_ascii=False, indent=2)
            f.write("\n")
        print(f"[Sync] Updated {updated} entries in {MAPS_JSON_PATH}")
    else:
        print("[Sync] All maps.json map_* entries already match disk")
    return updated


def audit_all() -> int:
    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    mj_by_name = {p["name"]: p for p in mj.get("packs", []) if "name" in p}

    bundle_files = sorted(fn for fn in os.listdir(PACKS_DIR) if fn.startswith("map_") and fn.endswith(".bundle"))
    print(f"Auditing {len(bundle_files)} map_*.bundle files in {PACKS_DIR}...")
    failed = 0
    for idx, fn in enumerate(bundle_files, 1):
        full = os.path.join(PACKS_DIR, fn)
        pack_name = fn[:-7]
        errs = []
        disk_sz = os.path.getsize(full)
        md5 = hashlib.md5(open(full, "rb").read()).hexdigest()
        meta = mj_by_name.get(pack_name)
        if meta is None:
            errs.append(f"maps.json missing pack entry for {pack_name}")
        else:
            if meta.get("size") != disk_sz:
                errs.append(f"maps.json size mismatch: json={meta.get('size')} disk={disk_sz}")
            if meta.get("md5") != md5:
                errs.append(f"maps.json md5 mismatch: json={meta.get('md5')} disk={md5}")

        try:
            env = UnityPy.load(full)
            bf = list(env.files.values())[0]
            for sfn, sf in bf.files.items():
                if hasattr(sf, "objects"):
                    errs.extend(audit_serialized_file(sfn, sf))
            del bf, env
            gc.collect()
        except Exception as exc:
            errs.append(f"UnityPy load failed: {exc}")

        if errs:
            failed += 1
            print(f"[{idx:02d}/{len(bundle_files)}] FAIL {fn} ({len(errs)} issues):")
            for e in errs[:20]:
                print(f"    - {e}")
        else:
            print(f"[{idx:02d}/{len(bundle_files)}] PASS {fn} ({disk_sz / 1048576:.1f} MB)")

    print(f"\nSummary: {len(bundle_files) - failed}/{len(bundle_files)} PASS, {failed} FAIL")
    return 0 if failed == 0 else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fix-conlon-orphans", action="store_true")
    ap.add_argument("--sync-maps-json", action="store_true")
    args = ap.parse_args()
    if args.fix_conlon_orphans:
        fix_conlon_orphans()
    if args.sync_maps_json:
        sync_maps_json()
    rc = audit_all()
    sys.exit(rc)


if __name__ == "__main__":
    main()
