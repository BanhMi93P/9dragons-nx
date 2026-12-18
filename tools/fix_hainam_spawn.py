#!/usr/bin/env python3
"""Move HaiNam_Play spawn, exit trigger, and village NPCs out of the volcano crater onto the flat SE coastal village."""
import hashlib
import json
import os
import struct
import sys

import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cook_map_from_103 import save_unityfs_chunked_lz4hc  # noqa: E402

BUNDLE_PATH = os.path.join(
    ROOT, "output", "9dragons_nx", "assets", "packs", "map_hainam_play.bundle"
)
MAPS_JSON_PATH = os.path.join(
    ROOT, "output", "9dragons_nx", "assets", "packs", "maps.json"
)

TARGETS = {
    "Player": (206.7, -167.8, 0.5),
    "Exit_HaiNam_Center": (222.0, -192.0, 0.0),
    "NPC_15901_npc_a_01": (198.0, -162.0, 0.0),
    "NPC_15902_npc_a_13": (202.0, -158.0, 0.0),
    "NPC_15903_npc_a_02": (212.0, -160.0, 0.0),
    "NPC_15904_npc_a_08": (215.0, -172.0, 0.0),
    "NPC_15905_npc_buff_01": (201.0, -174.0, 0.0),
}


def compute_ground_y(td, ox: float, oy: float, oz: float, wx: float, wz: float) -> float:
    hb = td.m_Heightmap
    res = hb.m_Resolution
    sx, sy, sz = hb.m_Scale.x, hb.m_Scale.y, hb.m_Scale.z
    heights = hb.m_Heights
    gx = (wx - ox) / sx
    gz = (wz - oz) / sz
    ix = min(max(int(gx), 0), res - 2)
    iz = min(max(int(gz), 0), res - 2)
    fx = gx - ix
    fz = gz - iz

    def at(c: int, r: int) -> float:
        return oy + (heights[r * res + c] / 32766.0) * sy

    h00 = at(ix, iz)
    h10 = at(ix + 1, iz)
    h01 = at(ix, iz + 1)
    h11 = at(ix + 1, iz + 1)
    return h00 * (1.0 - fx) * (1.0 - fz) + h10 * fx * (1.0 - fz) + h01 * (1.0 - fx) * fz + h11 * fx * fz


def verify_unityfs_lz4hc(path: str):
    with open(path, "rb") as f:
        hdr = f.read(64)
    sig_end = hdr.index(b"\x00")
    off = sig_end + 1
    ver = struct.unpack_from(">I", hdr, off)[0]
    off += 4
    vp_end = hdr.index(b"\x00", off)
    off = vp_end + 1
    ve_end = hdr.index(b"\x00", off)
    off = ve_end + 1
    size, c_info, u_info, flags = struct.unpack_from(">QIII", hdr, off)
    assert flags == 0x243, f"Expected flags=0x243, got {hex(flags)}"
    assert size == os.path.getsize(path), f"Header size {size} != disk size {os.path.getsize(path)}"
    return ver, flags, size


def main():
    env = UnityPy.load(BUNDLE_PATH)
    td = None
    terrain_origin = None
    target_gos = {}

    for obj in env.objects:
        if obj.type.name == "TerrainData":
            td = obj.read()
        elif obj.type.name == "GameObject":
            d = obj.read()
            name = getattr(d, "m_Name", "")
            if name == "HaiNam_Terrain_Native":
                tr_tt = d.m_Transform.get_obj().read_typetree()
                lp = tr_tt["m_LocalPosition"]
                terrain_origin = (lp["x"], lp["y"], lp["z"])
            elif name in TARGETS:
                target_gos[name] = d

    assert td is not None, "HaiNam_TerrainData not found"
    assert terrain_origin is not None, "HaiNam_Terrain_Native not found"
    missing = set(TARGETS.keys()) - set(target_gos.keys())
    assert not missing, f"Missing GameObjects in HaiNam bundle: {missing}"

    ox, oy, oz = terrain_origin
    for name, (wx, wz, y_off) in TARGETS.items():
        gy = compute_ground_y(td, ox, oy, oz, wx, wz)
        wy = gy + y_off
        tr_obj = target_gos[name].m_Transform.get_obj()
        tt = tr_obj.read_typetree()
        tt["m_LocalPosition"]["x"] = float(wx)
        tt["m_LocalPosition"]["y"] = float(wy)
        tt["m_LocalPosition"]["z"] = float(wz)
        tr_obj.save_typetree(tt)
        print(f"Updated {name}: ({wx:.3f}, {wy:.3f}, {wz:.3f}) [ground={gy:.3f}]")

    blocks, raw_len = save_unityfs_chunked_lz4hc(env.file, BUNDLE_PATH, chunk_size=131072)
    ver, flags, disk_sz = verify_unityfs_lz4hc(BUNDLE_PATH)
    print(f"Saved {BUNDLE_PATH}: blocks={blocks}, raw={raw_len}, disk={disk_sz}, ver={ver}, flags={hex(flags)}")

    # Reload to verify persisted transforms & Player y in [3.0, 6.0]
    verify_env = UnityPy.load(BUNDLE_PATH)
    for obj in verify_env.objects:
        if obj.type.name == "GameObject":
            d = obj.read()
            name = getattr(d, "m_Name", "")
            if name in TARGETS:
                p = d.m_Transform.get_obj().read_typetree()["m_LocalPosition"]
                if name == "Player":
                    assert 3.0 <= p["y"] <= 6.0, f"Player y out of [3.0, 6.0]: {p['y']}"
                print(f"Verified {name}: ({p['x']:.3f}, {p['y']:.3f}, {p['z']:.3f})")

    with open(BUNDLE_PATH, "rb") as f:
        md5 = hashlib.md5(f.read()).hexdigest()

    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    updated = False
    for pack in mj.get("packs", []):
        if pack.get("name") == "map_hainam_play":
            pack["size"] = disk_sz
            pack["md5"] = md5
            updated = True
            break
    assert updated, "map_hainam_play entry not found in maps.json"

    with open(MAPS_JSON_PATH, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"Updated maps.json map_hainam_play: size={disk_sz}, md5={md5}")


if __name__ == "__main__":
    main()
