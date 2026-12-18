#!/usr/bin/env python3
"""Fix ThanhDao_Play spawn/mobs/minimap and HaiNam_Play tropical minimap, updating maps.json."""
import hashlib
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw
import UnityPy
from UnityPy.enums import ClassIDType

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cook_map_from_103 import save_unityfs_chunked_lz4hc  # noqa: E402

THANHDAO_BUNDLE = os.path.join(
    ROOT, "output", "9dragons_nx", "assets", "packs", "map_thanhdao_play.bundle"
)
HAINAM_BUNDLE = os.path.join(
    ROOT, "output", "9dragons_nx", "assets", "packs", "map_hainam_play.bundle"
)
MAPS_JSON_PATH = os.path.join(
    ROOT, "output", "9dragons_nx", "assets", "packs", "maps.json"
)

THANHDAO_PLAYER_XZ = (-289.0, -253.0)
THANHDAO_MOB_SHIFT = (-256.0, -256.0)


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


def qmul(q1, q2):
    x1, y1, z1, w1 = q1
    x2, y2, z2, w2 = q2
    return (
        w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
        w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
        w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2,
        w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2,
    )


def qrot(q, v):
    x, y, z, w = q
    vx, vy, vz = v
    tx = 2.0 * (y * vz - z * vy)
    ty = 2.0 * (z * vx - x * vz)
    tz = 2.0 * (x * vy - y * vx)
    return (
        vx + w * tx + y * tz - z * ty,
        vy + w * ty + z * tx - x * tz,
        vz + w * tz + x * ty - y * tx,
    )


def verify_unityfs_lz4hc(path: str):
    with open(path, "rb") as f:
        hdr = f.read(64)
    off = hdr.index(b"\x00") + 1 + 4
    off = hdr.index(b"\x00", off) + 1
    off = hdr.index(b"\x00", off) + 1
    size, _, _, flags = struct.unpack_from(">QIII", hdr, off)
    assert flags == 0x243, f"Expected flags=0x243, got {hex(flags)}"
    assert size == os.path.getsize(path)
    return size, flags


def collect_thanhdao_building_polys(env):
    trs = {o.path_id: o.read_typetree() for o in env.objects if o.type == ClassIDType.Transform}
    meshes = {}
    for o in env.objects:
        if o.type == ClassIDType.Mesh:
            tt = o.read_typetree()
            ab = tt.get("m_LocalAABB", {})
            meshes[o.path_id] = (
                ab.get("m_Center", {"x": 0, "y": 0, "z": 0}),
                ab.get("m_Extent", {"x": 0, "y": 0, "z": 0}),
            )
    go_tr = {}
    for o in env.objects:
        if o.type == ClassIDType.GameObject:
            tt = o.read_typetree()
            nm = tt.get("m_Name", "")
            tr_id = next((c["component"]["m_PathID"] for c in tt.get("m_Component", []) if c["component"]["m_PathID"] in trs), 0)
            go_tr[o.path_id] = (nm, tr_id)

    def world_xform(tr_pid):
        chain = []
        cur = tr_pid
        while cur and cur in trs:
            chain.append(trs[cur])
            cur = trs[cur]["m_Father"]["m_PathID"]
        p = (0.0, 0.0, 0.0)
        q = (0.0, 0.0, 0.0, 1.0)
        s = (1.0, 1.0, 1.0)
        for t in reversed(chain):
            lp, lr, ls = t["m_LocalPosition"], t["m_LocalRotation"], t["m_LocalScale"]
            rp = qrot(q, (lp["x"] * s[0], lp["y"] * s[1], lp["z"] * s[2]))
            p = (p[0] + rp[0], p[1] + rp[1], p[2] + rp[2])
            q = qmul(q, (lr["x"], lr["y"], lr["z"], lr["w"]))
            s = (s[0] * ls["x"], s[1] * ls["y"], s[2] * ls["z"])
        return p, q, s

    polys = []
    for o in env.objects:
        if o.type in (ClassIDType.BoxCollider, ClassIDType.MeshCollider):
            tt = o.read_typetree()
            if tt.get("m_IsTrigger", 0):
                continue
            nm, tr_id = go_tr.get(tt["m_GameObject"]["m_PathID"], ("", 0))
            if not tr_id or "Terrain" in nm or "Water" in nm:
                continue
            p, q, s = world_xform(tr_id)
            if o.type == ClassIDType.BoxCollider:
                c, sz = tt["m_Center"], tt["m_Size"]
                lc = (c["x"], c["y"], c["z"])
                le = (abs(sz["x"]) * 0.5, abs(sz["y"]) * 0.5, abs(sz["z"]) * 0.5)
            else:
                mpid = tt.get("m_Mesh", {}).get("m_PathID", 0)
                if mpid not in meshes:
                    continue
                c, e = meshes[mpid]
                lc = (c["x"], c["y"], c["z"])
                le = (abs(e["x"]), abs(e["y"]), abs(e["z"]))
            # Footprint 4 XZ corners + height check
            ys = []
            corners_xz = []
            for dx, dz in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                v0 = ((lc[0] + dx * le[0]) * s[0], (lc[1] + le[1]) * s[1], (lc[2] + dz * le[2]) * s[2])
                rv0 = qrot(q, v0)
                corners_xz.append((p[0] + rv0[0], p[2] + rv0[2]))
                ys.append(p[1] + rv0[1])
            xs = [pt[0] for pt in corners_xz]
            zs = [pt[1] for pt in corners_xz]
            if max(xs) - min(xs) > 80 or max(zs) - min(zs) > 80 or max(ys) < 21.5:
                continue
            polys.append(corners_xz)
    return polys


def build_thanhdao_minimap(td, oy: float, polys: list) -> bytes:
    hb = td.m_Heightmap
    res = hb.m_Resolution
    sy = hb.m_Scale.y
    h = np.asarray(hb.m_Heights, dtype=np.float32).reshape((res, res))
    h_world = oy + (h / 32766.0) * sy
    gy, gx = np.gradient(h_world)
    shade = np.clip(0.86 - gx * 0.16 - gy * 0.12, 0.45, 1.22)

    # Coordinate grid in world space (-512..+512)
    lin = np.linspace(-512.0, 512.0, res, dtype=np.float32)
    wx_grid, wz_grid = np.meshgrid(lin, lin)

    # Raised terrain above water inside SW town quadrant (-512..0, -512..0)
    sea_mask = (h_world <= 21.26) | (wx_grid > -5.0) | (wz_grid > -5.0)
    hn = np.clip((h_world - 21.25) / 6.5, 0.0, 1.0)

    r = np.where(sea_mask, 24.0 + 4.0 * shade, (132.0 + 52.0 * hn) * shade)
    g = np.where(sea_mask, 66.0 + 6.0 * shade, (124.0 + 44.0 * hn) * shade)
    b = np.where(sea_mask, 104.0 + 8.0 * shade, (92.0 + 30.0 * hn) * shade)

    rgb = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255)], axis=-1).astype(np.uint8)
    im = Image.fromarray(rgb, mode="RGB").resize((512, 512), Image.Resampling.BILINEAR)
    draw = ImageDraw.Draw(im)
    for corners in polys:
        pxs = [((x + 512.0) * 0.5, (z + 512.0) * 0.5) for x, z in corners]
        draw.polygon(pxs, fill=(58, 49, 40), outline=(40, 34, 28))
    return im.tobytes()


def build_hainam_minimap(td, oy: float) -> bytes:
    hb = td.m_Heightmap
    res = hb.m_Resolution
    sy = hb.m_Scale.y
    h = np.asarray(hb.m_Heights, dtype=np.float32).reshape((res, res))
    h_world = oy + (h / 32766.0) * sy
    gy, gx = np.gradient(h_world)
    shade = np.clip(0.88 - gx * 0.14 - gy * 0.10, 0.42, 1.25)

    r = np.zeros_like(h_world)
    g = np.zeros_like(h_world)
    b = np.zeros_like(h_world)

    sea = h_world <= 0.6
    beach = (~sea) & (h_world <= 3.0)
    forest = (~sea) & (~beach) & (h_world <= 45.0)
    volcano = h_world > 45.0

    # Deep turquoise ocean with shallow reef transition
    r = np.where(sea, 18.0, r)
    g = np.where(sea, 74.0 + np.clip(h_world * 3.0, -20.0, 22.0), g)
    b = np.where(sea, 120.0 + np.clip(h_world * 2.0, -15.0, 18.0), b)

    # Golden coastal sand
    r = np.where(beach, 194.0 * shade, r)
    g = np.where(beach, 176.0 * shade, g)
    b = np.where(beach, 126.0 * shade, b)

    # Lush emerald island forest
    fn = np.clip((h_world - 3.0) / 42.0, 0.0, 1.0)
    r = np.where(forest, (64.0 + 42.0 * fn) * shade, r)
    g = np.where(forest, (124.0 + 24.0 * fn) * shade, g)
    b = np.where(forest, (62.0 + 18.0 * fn) * shade, b)

    # Central volcanic caldera rock
    vn = np.clip((h_world - 45.0) / 67.0, 0.0, 1.0)
    r = np.where(volcano, (124.0 - 20.0 * vn) * shade, r)
    g = np.where(volcano, (108.0 - 18.0 * vn) * shade, g)
    b = np.where(volcano, (92.0 - 14.0 * vn) * shade, b)

    rgb = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255)], axis=-1).astype(np.uint8)
    im = Image.fromarray(rgb, mode="RGB").resize((512, 512), Image.Resampling.BILINEAR)
    draw = ImageDraw.Draw(im)
    for vx, vz in ((206.7, -167.8), (-203.0, 173.3), (-215.5, -143.0), (218.5, 154.2)):
        px = (vx + 512.0) * 0.5
        pz = (vz + 512.0) * 0.5
        draw.ellipse((px - 4, pz - 4, px + 4, pz + 4), fill=(212, 188, 124), outline=(92, 72, 44))
    return im.tobytes()


def write_minimap_tex(env, tex_name: str, raw_rgb24: bytes):
    for o in env.objects:
        if o.type == ClassIDType.Texture2D:
            tt = o.read_typetree()
            if tt.get("m_Name") == tex_name:
                tt["m_Width"] = 512
                tt["m_Height"] = 512
                tt["m_TextureFormat"] = 3
                tt["m_MipCount"] = 1
                tt["m_MipsStripped"] = 0
                tt["m_CompleteImageSize"] = len(raw_rgb24)
                tt["m_IsReadable"] = False
                tt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
                tt["image data"] = raw_rgb24
                o.save_typetree(tt)
                return o.path_id
    raise RuntimeError(f"Texture2D {tex_name} not found")


def fix_thanhdao():
    env = UnityPy.load(THANHDAO_BUNDLE)
    td = next(o.read() for o in env.objects if o.type == ClassIDType.TerrainData)

    go_by_name = {}
    go_by_pid = {}
    trs = {}
    for o in env.objects:
        if o.type == ClassIDType.Transform:
            trs[o.path_id] = o.read_typetree()
        elif o.type == ClassIDType.GameObject:
            tt = o.read_typetree()
            go_by_pid[o.path_id] = tt
            go_by_name[tt.get("m_Name", "")] = tt

    tn_tr_pid = next(
        c["component"]["m_PathID"]
        for c in go_by_name["ThanhDao_Terrain_Native"]["m_Component"]
        if c["component"]["m_PathID"] in trs
    )
    t_lp = trs[tn_tr_pid]["m_LocalPosition"]
    ox, oy, oz = t_lp["x"], t_lp["y"], t_lp["z"]

    # 1. Move Player out of OBB_806_0 to open courtyard (-289, -253)
    px, pz = THANHDAO_PLAYER_XZ
    gy_p = compute_ground_y(td, ox, oy, oz, px, pz)
    p_tr_pid = next(
        c["component"]["m_PathID"]
        for c in go_by_name["Player"]["m_Component"]
        if c["component"]["m_PathID"] in trs
    )
    p_tt = trs[p_tr_pid]
    p_tt["m_LocalPosition"] = {"x": float(px), "y": float(gy_p + 0.5), "z": float(pz)}
    next(o for o in env.objects if o.path_id == p_tr_pid).save_typetree(p_tt)
    print(f"ThanhDao Player -> ({px:.1f}, {gy_p + 0.5:.3f}, {pz:.1f})")

    # 2. Shift all 79 ThanhDao_Mobs children by (-256, -256) into playable SW quadrant
    mobs_tr_pid = next(
        c["component"]["m_PathID"]
        for c in go_by_name["ThanhDao_Mobs"]["m_Component"]
        if c["component"]["m_PathID"] in trs
    )
    mob_kids = [ch["m_PathID"] for ch in trs[mobs_tr_pid].get("m_Children", [])]
    dx, dz = THANHDAO_MOB_SHIFT
    obj_by_pid = {o.path_id: o for o in env.objects}
    for ktr_pid in mob_kids:
        kt = trs[ktr_pid]
        lp = kt["m_LocalPosition"]
        nx = lp["x"] + dx
        nz = lp["z"] + dz
        ny = compute_ground_y(td, ox, oy, oz, nx, nz)
        kt["m_LocalPosition"] = {"x": float(nx), "y": float(ny), "z": float(nz)}
        obj_by_pid[ktr_pid].save_typetree(kt)
    print(f"ThanhDao shifted {len(mob_kids)} ThanhDao_Mobs children by ({dx}, {dz}) into SW quadrant")

    # 3. Re-render us_minimap_gyodo with ocean, terrain, and OBB footprints
    polys = collect_thanhdao_building_polys(env)
    mm_raw = build_thanhdao_minimap(td, oy, polys)
    mm_pid = write_minimap_tex(env, "us_minimap_gyodo", mm_raw)
    print(f"ThanhDao rebuilt us_minimap_gyodo (pid={mm_pid}, polys={len(polys)}, {len(mm_raw)} B)")

    blocks, raw_len = save_unityfs_chunked_lz4hc(env.file, THANHDAO_BUNDLE, chunk_size=131072)
    sz, flags = verify_unityfs_lz4hc(THANHDAO_BUNDLE)
    print(f"Saved map_thanhdao_play.bundle: blocks={blocks}, raw={raw_len}, disk={sz}, flags={hex(flags)}")
    return sz, hashlib.md5(open(THANHDAO_BUNDLE, "rb").read()).hexdigest()


def fix_hainam():
    env = UnityPy.load(HAINAM_BUNDLE)
    td = next(o.read() for o in env.objects if o.type == ClassIDType.TerrainData)
    oy = -21.51774787902832
    for o in env.objects:
        if o.type == ClassIDType.GameObject:
            d = o.read()
            if getattr(d, "m_Name", "") == "HaiNam_Terrain_Native":
                oy = d.m_Transform.get_obj().read_typetree()["m_LocalPosition"]["y"]
                break
    mm_raw = build_hainam_minimap(td, oy)
    mm_pid = write_minimap_tex(env, "us_minimap_hainan", mm_raw)
    print(f"HaiNam rebuilt us_minimap_hainan (pid={mm_pid}, {len(mm_raw)} B)")

    blocks, raw_len = save_unityfs_chunked_lz4hc(env.file, HAINAM_BUNDLE, chunk_size=131072)
    sz, flags = verify_unityfs_lz4hc(HAINAM_BUNDLE)
    print(f"Saved map_hainam_play.bundle: blocks={blocks}, raw={raw_len}, disk={sz}, flags={hex(flags)}")
    return sz, hashlib.md5(open(HAINAM_BUNDLE, "rb").read()).hexdigest()


def verify():
    # Verify ThanhDao Player, 79 Mobs inside [-512..0, -512..0], LZ4HC
    env_td = UnityPy.load(THANHDAO_BUNDLE)
    trs = {o.path_id: o.read_typetree() for o in env_td.objects if o.type == ClassIDType.Transform}
    gos = {o.read_typetree().get("m_Name", ""): o.read_typetree() for o in env_td.objects if o.type == ClassIDType.GameObject}
    p_tr = next(c["component"]["m_PathID"] for c in gos["Player"]["m_Component"] if c["component"]["m_PathID"] in trs)
    plp = trs[p_tr]["m_LocalPosition"]
    assert abs(plp["x"] + 289.0) < 0.01 and abs(plp["z"] + 253.0) < 0.01, plp
    m_tr = next(c["component"]["m_PathID"] for c in gos["ThanhDao_Mobs"]["m_Component"] if c["component"]["m_PathID"] in trs)
    kids = [ch["m_PathID"] for ch in trs[m_tr].get("m_Children", [])]
    assert len(kids) == 79
    for ktr in kids:
        lp = trs[ktr]["m_LocalPosition"]
        assert -512.0 <= lp["x"] <= 0.0 and -512.0 <= lp["z"] <= 0.0, lp
    print(f"Verified ThanhDao_Play: Player=({plp['x']:.1f},{plp['y']:.2f},{plp['z']:.1f}), {len(kids)} mobs in SW [-512..0,-512..0]")

    env_hn = UnityPy.load(HAINAM_BUNDLE)
    for o in env_hn.objects:
        if o.type == ClassIDType.GameObject:
            d = o.read()
            if getattr(d, "m_Name", "") == "Player":
                lp = d.m_Transform.get_obj().read_typetree()["m_LocalPosition"]
                assert 3.0 <= lp["y"] <= 6.0, lp
                print(f"Verified HaiNam_Play: Player=({lp['x']:.1f},{lp['y']:.2f},{lp['z']:.1f})")
                break


def main():
    td_sz, td_md5 = fix_thanhdao()
    hn_sz, hn_md5 = fix_hainam()
    with open(MAPS_JSON_PATH, "r", encoding="utf-8") as f:
        mj = json.load(f)
    for pack in mj.get("packs", []):
        if pack.get("name") == "map_thanhdao_play":
            pack["size"], pack["md5"] = td_sz, td_md5
        elif pack.get("name") == "map_hainam_play":
            pack["size"], pack["md5"] = hn_sz, hn_md5
    with open(MAPS_JSON_PATH, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print("Updated maps.json for map_thanhdao_play & map_hainam_play")
    verify()


if __name__ == "__main__":
    main()
