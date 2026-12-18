#!/usr/bin/env python3
"""
Cook a Unity 6000.3.27f1 scene bundle from the 103_bundles Built-in RP format
into a playable 9dragons_nx URP scene bundle by grafting world geometry,
terrain, trees, colliders, and water into a donor 9dragons_nx scene skeleton.

Usage:
  python tools/cook_map_from_103.py \
      --src 9dTPL/103_bundles/map_kunlun_f4cd3babad68baff.bundle \
      --src-root DongThanDien \
      --scene-name ConLon_Play \
      --bundle-name map_conlon_play \
      --zone-key kunlun \
      --display-name "Côn Lôn Sơn" \
      --spawn 351.8 -402.0 \
      --out output/9dragons_nx/assets/packs/map_conlon_play.bundle
"""
import argparse
import copy
import hashlib
import json
import math
import os
import struct
import sys
import zipfile
import lz4.block
import numpy as np
import texture2ddecoder
import UnityPy
from UnityPy.enums import ClassIDType
from UnityPy.files.ObjectReader import ObjectReader
from UnityPy.streams import EndianBinaryReader, EndianBinaryWriter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DEFAULT_DONOR = os.path.join(
    ROOT, "output", "9dragons_nx", "assets", "packs", "map_laulan_play.bundle"
)
SHARED_MATS_CAB = "CAB-7672fbc30316eee2e9ff28bc98a3ba3f"
COMMON_CAB_103 = "CAB-16e852a5c861d195727b245d594bab88"

# Target shader PathIDs inside shared_mats_0.bundle (CAB-7672fbc30316eee2e9ff28bc98a3ba3f)
SH_GLTF_PBR = 1632444612906188811
SH_SPEEDTREE = 4810370903095213109
SH_STATIC = 8928308689003779929
SH_TERRAIN = -412821773602982755
SH_WATER = -3013916438574300530


def find_subfiles(bf):
    sh_sf = sc_sf = None
    sh_name = sc_name = None
    for sfn, sf in bf.files.items():
        if not hasattr(sf, "objects"):
            continue
        if sfn.endswith(".sharedAssets"):
            sh_sf, sh_name = sf, sfn
        else:
            sc_sf, sc_name = sf, sfn
    if sh_sf is None or sc_sf is None:
        raise RuntimeError(f"Expected .sharedAssets + scene subfile, got {list(bf.files.keys())}")
    return sh_name, sh_sf, sc_name, sc_sf


def save_tree_live(obj: ObjectReader, tree: dict) -> bytes:
    raw = obj.save_typetree(tree)
    obj.reader = EndianBinaryReader(raw, endian=obj.reader.endian)
    obj.byte_start = 0
    obj.byte_size = len(raw)
    return raw


class IdAllocator:
    def __init__(self, sf):
        self.sf = sf
        self.next_id = max((pid for pid in sf.objects.keys() if pid > 0), default=100) + 1
        self.templates = {}
        for o in sf.objects.values():
            cid = o.type
            if cid not in self.templates:
                self.templates[cid] = o

    def alloc_id(self) -> int:
        while self.next_id in self.sf.objects:
            self.next_id += 1
        pid = self.next_id
        self.next_id += 1
        return pid

    def _new_shell(self, cid: ClassIDType, pid: int | None = None):
        tpl = self.templates.get(cid)
        if tpl is None:
            raise KeyError(f"No template object for {cid} in {self.sf.name}")
        if pid is None:
            pid = self.alloc_id()
        obj = ObjectReader.__new__(ObjectReader)
        obj.__dict__.update(tpl.__dict__)
        obj.path_id = pid
        obj._read_until = None
        obj.data = b""
        obj.byte_start = 0
        obj.byte_size = 0
        return pid, obj

    def clone_object_raw(self, cid: ClassIDType, raw_bytes: bytes, forced_pid: int | None = None) -> int:
        pid, obj = self._new_shell(cid, forced_pid)
        obj.set_raw_data(raw_bytes)
        obj.reader = EndianBinaryReader(raw_bytes, endian=obj.reader.endian)
        obj.byte_start = 0
        obj.byte_size = len(raw_bytes)
        self.sf.objects[pid] = obj
        return pid

    def clone_object_tree(self, cid: ClassIDType, tree: dict, forced_pid: int | None = None) -> int:
        pid, obj = self._new_shell(cid, forced_pid)
        save_tree_live(obj, tree)
        self.sf.objects[pid] = obj
        return pid

    def clone_from_reader(self, tpl_reader: ObjectReader, tree: dict, forced_pid: int | None = None) -> int:
        pid = forced_pid if forced_pid is not None else self.alloc_id()
        obj = ObjectReader.__new__(ObjectReader)
        obj.__dict__.update(tpl_reader.__dict__)
        obj.path_id = pid
        obj._read_until = None
        obj.data = b""
        obj.byte_start = 0
        obj.byte_size = 0
        save_tree_live(obj, tree)
        self.sf.objects[pid] = obj
        return pid


def find_root_go(sc_sf, name: str):
    for o in sc_sf.objects.values():
        if o.type == ClassIDType.Transform:
            tf = o.read_typetree()
            if tf["m_Father"]["m_PathID"] == 0:
                go = sc_sf.objects[tf["m_GameObject"]["m_PathID"]].read_typetree()
                if go["m_Name"] == name:
                    return tf["m_GameObject"]["m_PathID"], o.path_id, go, tf
    return None


def collect_subtree_ids(sc_sf, tf_pid: int, out_set: set):
    if tf_pid in out_set or tf_pid not in sc_sf.objects:
        return
    tf = sc_sf.objects[tf_pid].read_typetree()
    go_pid = tf["m_GameObject"]["m_PathID"]
    out_set.add(tf_pid)
    if go_pid in sc_sf.objects:
        out_set.add(go_pid)
        go = sc_sf.objects[go_pid].read_typetree()
        for comp in go["m_Component"]:
            cpid = comp["component"]["m_PathID"]
            if cpid:
                out_set.add(cpid)
    for ch in tf["m_Children"]:
        collect_subtree_ids(sc_sf, ch["m_PathID"], out_set)


def scan_pptr_refs(val, target_fids, out_pids: set):
    if isinstance(val, dict):
        if "m_FileID" in val and "m_PathID" in val:
            if val["m_FileID"] in target_fids and val["m_PathID"] != 0:
                out_pids.add(val["m_PathID"])
            return
        for v in val.values():
            scan_pptr_refs(v, target_fids, out_pids)
    elif isinstance(val, (list, tuple)):
        for v in val:
            scan_pptr_refs(v, target_fids, out_pids)


def remap_internal_pptrs(val, id_map: dict):
    if isinstance(val, dict):
        if "m_FileID" in val and "m_PathID" in val:
            if val["m_FileID"] == 0 and val["m_PathID"] in id_map:
                val["m_PathID"] = id_map[val["m_PathID"]]
            return
        for v in val.values():
            remap_internal_pptrs(v, id_map)
    elif isinstance(val, list):
        for v in val:
            remap_internal_pptrs(v, id_map)


def snapshot_subtree(sc_sf, root_tf_pid: int, include_children: bool = True) -> dict:
    """Capture a donor GO subtree with exact ObjectReaders (preserving MonoBehaviour type_ids)."""
    pids = set()
    if include_children:
        collect_subtree_ids(sc_sf, root_tf_pid, pids)
    else:
        tf = sc_sf.objects[root_tf_pid].read_typetree()
        go_pid = tf["m_GameObject"]["m_PathID"]
        pids.add(root_tf_pid)
        pids.add(go_pid)
        go = sc_sf.objects[go_pid].read_typetree()
        for comp in go["m_Component"]:
            cpid = comp["component"]["m_PathID"]
            if cpid:
                pids.add(cpid)
    root_tf_tt = sc_sf.objects[root_tf_pid].read_typetree()
    root_go_pid = root_tf_tt["m_GameObject"]["m_PathID"]
    objs = {}
    for pid in pids:
        o = sc_sf.objects[pid]
        tt = o.read_typetree()
        if not include_children and pid == root_tf_pid:
            tt["m_Children"] = []
        objs[pid] = (o, copy.deepcopy(tt))
    return {"root_tf": root_tf_pid, "root_go": root_go_pid, "objs": objs}


def clone_donor_snapshot(alloc_sc: IdAllocator, snap: dict, new_father_pid: int):
    """Clone a snapshotted donor subtree under new_father_pid and return (go_pid, tf_pid, id_map)."""
    id_map = {old_pid: alloc_sc.alloc_id() for old_pid in snap["objs"]}
    for old_pid, (tpl_reader, orig_tt) in snap["objs"].items():
        tt = copy.deepcopy(orig_tt)
        remap_internal_pptrs(tt, id_map)
        if old_pid == snap["root_tf"]:
            tt["m_Father"] = {"m_FileID": 0, "m_PathID": new_father_pid}
        alloc_sc.clone_from_reader(tpl_reader, tt, forced_pid=id_map[old_pid])
    return id_map[snap["root_go"]], id_map[snap["root_tf"]], id_map


def read_apk_textasset(apk_zip: zipfile.ZipFile, name: str) -> str | None:
    """Find a TextAsset by m_Name in assets/bin/Data/ using UnityPy."""
    needle = name.encode("utf-8")
    for info in apk_zip.infolist():
        fn = info.filename
        if not fn.startswith("assets/bin/Data/") or info.file_size > 20_000_000:
            continue
        if fn.endswith((".resS", ".resource", ".dat", ".config")):
            continue
        raw = apk_zip.read(fn)
        if needle not in raw:
            continue
        try:
            env = UnityPy.load(raw)
            for o in env.objects:
                if o.type == ClassIDType.TextAsset:
                    tt = o.read_typetree()
                    if tt.get("m_Name") == name:
                        return tt.get("m_Script", "")
        except Exception:
            continue
    return None


def sample_height(h_grid: np.ndarray, x: float, z: float, t_meta: dict | None = None) -> float:
    if t_meta:
        N = t_meta["N"]
        x_min = t_meta["x_min"]
        z_min = t_meta["z_min"]
        inv_cell = 1.0 / t_meta["cell"]
    else:
        N = h_grid.shape[0]
        x_min = -512.0
        z_min = -512.0
        inv_cell = 0.5
    max_i = float(N - 1)
    fx = max(0.0, min(max_i, (x - x_min) * inv_cell))
    fz = max(0.0, min(max_i, (z - z_min) * inv_cell))
    x0 = min(N - 2, int(fx))
    z0 = min(N - 2, int(fz))
    dx = fx - x0
    dz = fz - z0
    h00 = float(h_grid[z0, x0])
    h10 = float(h_grid[z0, x0 + 1])
    h01 = float(h_grid[z0 + 1, x0])
    h11 = float(h_grid[z0 + 1, x0 + 1])
    return (h00 * (1.0 - dx) + h10 * dx) * (1.0 - dz) + (h01 * (1.0 - dx) + h11 * dx) * dz


def build_auto_minimap_rgb24(h_grid: np.ndarray, water_y: float | None = None) -> bytes:
    """Render a 512x512 RGB24 shaded top-down minimap from the heightmap (bottom-up rows for Unity Texture2D)."""
    from PIL import Image
    N = h_grid.shape[0]
    h = h_grid.astype(np.float32)
    h_min = float(h.min())
    h_max = max(float(h.max()), h_min + 1.0)
    hn = (h - h_min) / (h_max - h_min)
    gy, gx = np.gradient(h)
    shade = np.clip(0.82 - gx * 0.14 - gy * 0.10, 0.35, 1.25)

    rgb = np.zeros((N, N, 3), dtype=np.uint8)
    # Earthy sand/rock/grass ramp
    r = np.clip((92.0 + 78.0 * hn) * shade, 0, 255)
    g = np.clip((104.0 + 62.0 * hn) * shade, 0, 255)
    b = np.clip((74.0 + 44.0 * hn) * shade, 0, 255)
    if water_y is not None:
        wet = h <= (water_y + 0.2)
        depth = np.clip((water_y + 0.2 - h) / 8.0, 0.0, 1.0)
        r = np.where(wet, 30.0 - 12.0 * depth, r)
        g = np.where(wet, 72.0 - 24.0 * depth, g)
        b = np.where(wet, 118.0 - 28.0 * depth, b)
    rgb[:, :, 0] = r.astype(np.uint8)
    rgb[:, :, 1] = g.astype(np.uint8)
    rgb[:, :, 2] = b.astype(np.uint8)
    im = Image.fromarray(rgb, mode="RGB").resize((512, 512), Image.Resampling.BILINEAR)
    return im.tobytes()


def build_103_shader_map(common_path: str):
    env = UnityPy.load(common_path)
    out = {}
    for o in env.objects:
        if o.type == ClassIDType.Shader:
            tt = o.read_typetree()
            nm = tt.get("m_ParsedForm", {}).get("m_Name") or tt.get("m_Name", "")
            out[o.path_id] = nm
    return out


def save_unityfs_chunked_lz4hc(bf, out_path: str, chunk_size: int = 131072):
    """Save BundleFile as UnityFS v8 with flags=0x243 and 128 KB LZ4HC chunks."""
    files = []
    raw_parts = []
    offset = 0
    for name, f in bf.files.items():
        f_bytes = (
            f.bytes
            if isinstance(f, (EndianBinaryReader, EndianBinaryWriter))
            else f.save()
        )
        f_len = len(f_bytes)
        files.append((name, getattr(f, "flags", 4), offset, f_len))
        offset += f_len
        raw_parts.append(f_bytes)
    raw_stream = b"".join(raw_parts)

    blocks = []
    comp_chunks = []
    total_len = len(raw_stream)
    for pos in range(0, total_len, chunk_size):
        chunk = raw_stream[pos : pos + chunk_size]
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
    info_parts.append(struct.pack(">i", len(files)))
    for name, f_flag, f_off, f_len in files:
        info_parts.append(struct.pack(">QQI", f_off, f_len, f_flag))
        info_parts.append(name.encode("utf-8") + b"\x00")
    raw_info = b"".join(info_parts)
    comp_info = lz4.block.compress(raw_info, mode="high_compression", store_size=False)

    data_flag = 0x243
    buf = bytearray()
    buf.extend(bf.signature.encode("utf-8") + b"\x00")
    buf.extend(struct.pack(">I", bf.version))
    buf.extend(bf.version_player.encode("utf-8") + b"\x00")
    buf.extend(bf.version_engine.encode("utf-8") + b"\x00")
    size_pos = len(buf)
    buf.extend(struct.pack(">QIII", 0, len(comp_info), len(raw_info), data_flag))
    if bf.version >= 7:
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
    struct.pack_into(">Q", buf, size_pos, len(buf))

    tmp_out = out_path + ".tmp"
    with open(tmp_out, "wb") as wf:
        wf.write(buf)
    os.replace(tmp_out, out_path)
    return len(blocks), total_len


def make_pptr(fid: int, pid: int):
    return {"m_FileID": fid, "m_PathID": pid}


def convert_terrain(
    sh_d, sc_d, alloc_sh: IdAllocator, sh_s, sc_s, src_root_name: str, scene_prefix: str
):
    # Locate 103 terrain GO & Mesh + TerrainSplat Material
    root_info = find_root_go(sc_s, src_root_name)
    if not root_info:
        raise RuntimeError(f"Source root GO '{src_root_name}' not found")
    _, _, _, src_root_tf = root_info
    x3d_tf = None
    for ch in src_root_tf["m_Children"]:
        ctf = sc_s.objects[ch["m_PathID"]].read_typetree()
        cgo = sc_s.objects[ctf["m_GameObject"]["m_PathID"]].read_typetree()
        if cgo["m_Name"] == "X3D_Root":
            x3d_tf = ctf
            break
    if x3d_tf is None:
        raise RuntimeError(f"X3D_Root not found under {src_root_name}")

    terrain_mesh_pid = None
    terrain_mat_pid = None
    for ch in x3d_tf["m_Children"]:
        ctf = sc_s.objects[ch["m_PathID"]].read_typetree()
        cgo = sc_s.objects[ctf["m_GameObject"]["m_PathID"]].read_typetree()
        if cgo["m_Name"] == "terrain":
            for comp in cgo["m_Component"]:
                co = sc_s.objects[comp["component"]["m_PathID"]]
                if co.type == ClassIDType.MeshFilter:
                    terrain_mesh_pid = co.read_typetree()["m_Mesh"]["m_PathID"]
                elif co.type == ClassIDType.MeshRenderer:
                    mats = co.read_typetree()["m_Materials"]
                    if mats:
                        terrain_mat_pid = mats[0]["m_PathID"]
            break
    if terrain_mesh_pid is None or terrain_mat_pid is None:
        raise RuntimeError("Could not locate 103 terrain Mesh or TerrainSplat Material")

    # 1. Extract heightmap (NxN), normals (NxN), vertex colors (NxN)
    mtt = sh_s.objects[terrain_mesh_pid].read_typetree()
    vd = mtt["m_VertexData"]
    n_verts = vd["m_VertexCount"]
    N = int(round(math.sqrt(n_verts)))
    if N * N != n_verts or (N - 1) % 16 != 0:
        raise RuntimeError(f"Unsupported terrain vertex count {n_verts} (N={N})")
    raw_vd = bytes(vd["m_DataSize"])
    s0_len = n_verts * 24
    s1_off = (s0_len + 15) & ~15
    s0 = np.frombuffer(raw_vd[:s0_len], dtype=np.float32).reshape(n_verts, 6)
    s1 = np.frombuffer(raw_vd[s1_off : s1_off + n_verts * 16], dtype=np.float32).reshape(
        n_verts, 4
    )

    h_grid = np.zeros((N, N), dtype=np.float32)
    n_grid = np.zeros((N, N, 4), dtype=np.float32)
    c_grid = np.zeros((N, N, 4), dtype=np.float32)

    xs = s0[:, 0]
    ys = s0[:, 1]
    zs = s0[:, 2]
    x_min = float(round(float(xs.min()), 2))
    x_max = float(round(float(xs.max()), 2))
    z_min = float(round(float(zs.min()), 2))
    z_max = float(round(float(zs.max()), 2))
    world_w = max(1.0, float(round(x_max - x_min)))
    world_d = max(1.0, float(round(z_max - z_min)))
    cell = world_w / float(N - 1)

    ix = np.clip(np.rint((xs - x_min) / cell).astype(np.int32), 0, N - 1)
    iz = np.clip(np.rint((zs - z_min) / cell).astype(np.int32), 0, N - 1)

    h_grid[iz, ix] = ys
    n_grid[iz, ix, :3] = s0[:, 3:6]
    n_grid[iz, ix, 3] = 1.0
    c_grid[iz, ix, :3] = s1[:, :3]
    c_grid[iz, ix, 3] = 1.0

    y_min = float(h_grid.min())
    y_max = float(h_grid.max())
    y_span = max(y_max - y_min, 1.0)
    heights_u16 = np.clip(
        np.rint((h_grid - y_min) / y_span * 32766.0), 0, 32766
    ).astype(np.int32)

    # Update donor TerrainData + recompute quadtree m_MinMaxPatchHeights & m_PrecomputedError
    h_norm = heights_u16.astype(np.float32) / 32766.0
    grid_max = (N - 1) // 16
    levels_list = []
    g = grid_max
    while g >= 1:
        levels_list.append(g)
        g //= 2
    minmax_patches = []
    precomp_errs = []
    for grid_n in levels_list:
        step = (N - 1) // grid_n
        for pz in range(grid_n):
            for px in range(grid_n):
                patch = h_norm[pz * step : (pz + 1) * step + 1, px * step : (px + 1) * step + 1]
                pmin = float(patch.min())
                pmax = float(patch.max())
                minmax_patches.extend((pmin, pmax))
                precomp_errs.append(0.0 if grid_n == grid_max else (pmax - pmin))

    td_obj = next(o for o in sh_d.objects.values() if o.type == ClassIDType.TerrainData)
    td_tt = td_obj.read_typetree()
    td_tt["m_Name"] = f"{scene_prefix}_TerrainData"
    td_tt["m_Heightmap"]["m_Resolution"] = N
    td_tt["m_Heightmap"]["m_Levels"] = int(round(math.log2(grid_max)))
    td_tt["m_Heightmap"]["m_Scale"] = {"x": cell, "y": y_span, "z": world_d / float(N - 1)}
    td_tt["m_Heightmap"]["m_Heights"] = heights_u16.ravel().tolist()
    td_tt["m_Heightmap"]["m_MinMaxPatchHeights"] = minmax_patches
    td_tt["m_Heightmap"]["m_PrecomputedError"] = precomp_errs
    save_tree_live(td_obj, td_tt)

    # Update donor Terrain GO transform & name
    tgo_info = find_root_go(sc_d, "LauLan_Terrain_Native")
    if not tgo_info:
        raise RuntimeError("Donor LauLan_Terrain_Native not found")
    tgo_pid, ttf_pid, tgo_tt, ttf_tt = tgo_info
    tgo_tt["m_Name"] = f"{scene_prefix}_Terrain_Native"
    ttf_tt["m_LocalPosition"] = {"x": x_min, "y": y_min, "z": z_min}
    save_tree_live(sc_d.objects[tgo_pid], tgo_tt)
    save_tree_live(sc_d.objects[ttf_pid], ttf_tt)

    # 2. Extract 103 TerrainSplat Material textures & parameters
    ts_tt = sh_s.objects[terrain_mat_pid].read_typetree()
    ts_texs = dict(ts_tt["m_SavedProperties"]["m_TexEnvs"])
    ts_flts = dict(ts_tt["m_SavedProperties"]["m_Floats"])
    ts_cols = dict(ts_tt["m_SavedProperties"]["m_Colors"])

    layer_count = int(round(ts_flts.get("_Layers", 10.0)))
    c0_pid = ts_texs["_Control0"]["m_Texture"]["m_PathID"]
    c0_tt = sh_s.objects[c0_pid].read_typetree()
    ctrl_w = int(c0_tt["m_Width"])
    ctrl_h = int(c0_tt["m_Height"])
    ctrl_bytes = {}
    for ci, cname in enumerate(("_Control0", "_Control1", "_Control2")):
        tp = ts_texs[cname]["m_Texture"] if cname in ts_texs else {"m_PathID": 0}
        if tp["m_PathID"]:
            ctt = sh_s.objects[tp["m_PathID"]].read_typetree()
            arr = np.frombuffer(bytes(ctt["image data"]), dtype=np.uint8).reshape(ctrl_h, ctrl_w, 4)
            ctrl_bytes[ci] = arr
        else:
            ctrl_bytes[ci] = np.zeros((ctrl_h, ctrl_w, 4), dtype=np.uint8)

    # 9D/TerrainFixed expects _Blend = L1..L4, _Blend2 = L5..L8, _Blend3 = L9..L12
    # while 103 _Control0 = L0..L3, _Control1 = L4..L7, _Control2 = L8..L11
    blend1 = np.stack(
        [ctrl_bytes[0][:, :, 1], ctrl_bytes[0][:, :, 2], ctrl_bytes[0][:, :, 3], ctrl_bytes[1][:, :, 0]],
        axis=2,
    ).astype(np.uint8)
    blend2 = np.stack(
        [ctrl_bytes[1][:, :, 1], ctrl_bytes[1][:, :, 2], ctrl_bytes[1][:, :, 3], ctrl_bytes[2][:, :, 0]],
        axis=2,
    ).astype(np.uint8)
    blend3 = np.stack(
        [ctrl_bytes[2][:, :, 1], ctrl_bytes[2][:, :, 2], ctrl_bytes[2][:, :, 3], np.zeros((ctrl_h, ctrl_w), dtype=np.uint8)],
        axis=2,
    ).astype(np.uint8)

    # Slice Texture2DArray _LayerArr into individual 512x512 ETC2_RGB (fmt=45) Texture2Ds (all 10 mips: 512..1)
    arr_pid = ts_texs["_LayerArr"]["m_Texture"]["m_PathID"]
    arr_tt = sh_s.objects[arr_pid].read_typetree()
    arr_depth = arr_tt["m_Depth"]
    arr_raw = bytes(arr_tt["image data"])
    slice_stride = len(arr_raw) // arr_depth
    mip1_off = 524288
    mip1_len = slice_stride - mip1_off
    mip1_count = max(1, int(arr_tt.get("m_MipCount", 11)) - 1)
    if arr_tt["m_Width"] != 1024 or mip1_len < 131072:
        raise RuntimeError(
            f"Unexpected Texture2DArray layout: {arr_tt['m_Width']}x{arr_tt['m_Height']} depth={arr_depth} stride={slice_stride}"
        )

    # Find donor TerrainFixed_Nuran material and replace its textures in-place / add missing _L slots
    tmat_obj = None
    for o in sh_d.objects.values():
        if o.type == ClassIDType.Material:
            tt = o.read_typetree()
            if tt["m_Shader"]["m_PathID"] == SH_TERRAIN:
                tmat_obj = o
                break
    if tmat_obj is None:
        raise RuntimeError("Donor 9D/TerrainFixed material not found")
    tmat_tt = tmat_obj.read_typetree()
    donor_tex_map = {k: v["m_Texture"]["m_PathID"] for k, v in tmat_tt["m_SavedProperties"]["m_TexEnvs"]}

    # Helper to overwrite existing donor Texture2D
    def write_raw_tex(pid: int, name: str, w: int, h: int, fmt: int, raw: bytes, mip_count: int = 1):
        o = sh_d.objects[pid]
        tt = o.read_typetree()
        tt["m_Name"] = name
        tt["m_Width"] = w
        tt["m_Height"] = h
        tt["m_CompleteImageSize"] = len(raw)
        tt["m_MipsStripped"] = 0
        tt["m_TextureFormat"] = fmt
        tt["m_MipCount"] = mip_count
        tt["m_IsReadable"] = False
        tt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
        tt["image data"] = raw
        o.save_typetree(tt)

    write_raw_tex(donor_tex_map["_Nrm"], f"{scene_prefix}_normals", N, N, 17, n_grid.astype(np.float16).tobytes())
    write_raw_tex(donor_tex_map["_Vc"], f"{scene_prefix}_vc", N, N, 17, c_grid.astype(np.float16).tobytes())
    write_raw_tex(donor_tex_map["_Blend"], f"{scene_prefix}_blend_L1-4", ctrl_w, ctrl_h, 4, blend1.tobytes())
    write_raw_tex(donor_tex_map["_Blend2"], f"{scene_prefix}_blend_L5-8", ctrl_w, ctrl_h, 4, blend2.tobytes())
    write_raw_tex(donor_tex_map["_Blend3"], f"{scene_prefix}_blend_L9", ctrl_w, ctrl_h, 4, blend3.tobytes())

    # Prepare template for creating extra _L10+ textures if needed (decode ETC2 -> Switch-native RGB24 fmt=3)
    l0_tpl_tt = sh_d.objects[donor_tex_map["_L0"]].read_typetree()
    layer_pids = {}
    for li in range(layer_count):
        s_off = li * slice_stride + mip1_off
        etc2_512 = arr_raw[s_off : s_off + 131072]
        dec_bgra = np.frombuffer(texture2ddecoder.decode_etc2(etc2_512, 512, 512), dtype=np.uint8).reshape(512, 512, 4)
        layer_bytes = dec_bgra[:, :, [2, 1, 0]].tobytes()
        lkey = f"_L{li}"
        if lkey in donor_tex_map and donor_tex_map[lkey]:
            pid = donor_tex_map[lkey]
            write_raw_tex(pid, f"{scene_prefix}_layer_{li}", 512, 512, 3, layer_bytes, mip_count=1)
        else:
            nt = copy.deepcopy(l0_tpl_tt)
            nt["m_Name"] = f"{scene_prefix}_layer_{li}"
            nt["m_Width"] = 512
            nt["m_Height"] = 512
            nt["m_CompleteImageSize"] = len(layer_bytes)
            nt["m_MipsStripped"] = 0
            nt["m_TextureFormat"] = 3
            nt["m_MipCount"] = 1
            nt["m_ColorSpace"] = 1
            nt["m_IsReadable"] = False
            nt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
            nt["image data"] = layer_bytes
            pid = alloc_sh.clone_object_tree(ClassIDType.Texture2D, nt)
        layer_pids[lkey] = pid

    # Extract tiling scales from _Scale0123 / _Scale4567 / _Scale891011
    scales = []
    for sk in ("_Scale0123", "_Scale4567", "_Scale891011"):
        c = ts_cols.get(sk, {"r": 1.0, "g": 1.0, "b": 1.0, "a": 1.0})
        scales.extend([c["r"], c["g"], c["b"], c["a"]])

    tmat_tt["m_Name"] = f"TerrainFixed_{scene_prefix}"
    new_texenvs = []
    for k, v in tmat_tt["m_SavedProperties"]["m_TexEnvs"]:
        if k in layer_pids:
            v["m_Texture"] = make_pptr(0, layer_pids[k])
        new_texenvs.append([k, v])
    for li in range(layer_count):
        lkey = f"_L{li}"
        if lkey not in donor_tex_map:
            new_texenvs.append([
                lkey,
                {
                    "m_Texture": make_pptr(0, layer_pids[lkey]),
                    "m_Scale": {"x": 1.0, "y": 1.0},
                    "m_Offset": {"x": 0.0, "y": 0.0},
                },
            ])
    tmat_tt["m_SavedProperties"]["m_TexEnvs"] = new_texenvs
    tmat_tt["m_SavedProperties"]["m_Floats"] = [
        ["_Cell", cell],
        ["_GridN", float(N - 1)],
        ["_LRot4", 0.0],
        ["_LRot9", 0.0],
        ["_LayerCount", float(layer_count)],
    ]
    # Preserve _MapOrigin, _MatAmbient, _MatEmissive while updating _LP0.._LPn
    col_dict = {k: v for k, v in tmat_tt["m_SavedProperties"]["m_Colors"] if not k.startswith("_LP")}
    col_dict["_MapOrigin"] = {"r": x_min, "g": z_min, "b": 0.0, "a": 0.0}
    col_dict["_LRot0123"] = {"r": 0.0, "g": 0.0, "b": 0.0, "a": 0.0}
    col_dict["_LRot5678"] = {"r": 0.0, "g": 0.0, "b": 0.0, "a": 0.0}
    lp_cols = [
        [f"_LP{li}", {"r": 0.0, "g": 0.0, "b": float(scales[li] or 1.0), "a": float(scales[li] or 1.0)}]
        for li in range(min(layer_count, len(scales)))
    ]
    tmat_tt["m_SavedProperties"]["m_Colors"] = lp_cols + [[k, v] for k, v in col_dict.items()]
    save_tree_live(tmat_obj, tmat_tt)

    t_meta = {
        "N": N,
        "grid_max": grid_max,
        "x_min": x_min,
        "x_max": x_max,
        "z_min": z_min,
        "z_max": z_max,
        "world_w": world_w,
        "world_d": world_d,
        "cell": cell,
    }
    return h_grid, y_min, y_max, layer_count, t_meta


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--donor", default=DEFAULT_DONOR)
    ap.add_argument("--src", required=True)
    ap.add_argument("--common", default=None)
    ap.add_argument("--src-root", required=True)
    ap.add_argument("--scene-name", required=True)
    ap.add_argument("--bundle-name", required=True)
    ap.add_argument("--zone-key", required=True)
    ap.add_argument("--display-name", required=True)
    ap.add_argument("--spawn", nargs=2, type=float, required=True, metavar=("X", "Z"))
    ap.add_argument("--minimap-from", default=None, help="bundle_path:tex_name for minimap Texture2D")
    ap.add_argument("--minimap-auto", action="store_true", help="Synthesize 512x512 RGB24 minimap from heightmap")
    ap.add_argument("--water-y", type=float, default=None, help="Optional water plane Y for auto minimap & land filter")
    ap.add_argument("--far-clip", type=float, default=800.0, help="9D_ZoneSettings farClip")
    ap.add_argument("--apk", default=None, help="Path to 9D_Mobile APK containing npc_texts, spawns.tsv, mob_stats.tsv")
    ap.add_argument("--exits-json", default=None, help="JSON path configuring MapExits [{name,x,z,title,destinations,useRange}]")
    ap.add_argument("--npc-override", default=None, help="JSON path mapping npcId->info and optional _extra list")
    ap.add_argument("--mob-spec", default=None, help="JSON path with custom {mobs:[{id,name,lv,hp,atk,rank,model,alive,respawn,pts}]} ")
    ap.add_argument("--max-live-mobs", type=int, default=0, help="Cap non-boss trash live mobs across spawn groups")
    ap.add_argument("--clamp-to-land", type=float, default=None, help="Drop spawn points whose terrain Y < threshold")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    src_path = os.path.abspath(args.src)
    common_path = args.common or os.path.join(
        os.path.dirname(src_path), "common_00d6e9c8e6730be1.bundle"
    )
    out_path = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    scene_prefix = args.scene_name.replace("_Play", "")

    print(f"[1/6] Loading donor ({os.path.basename(args.donor)}) & source ({os.path.basename(src_path)})...")
    env_d = UnityPy.load(args.donor)
    bf_d = list(env_d.files.values())[0]
    sh_d_name, sh_d, sc_d_name, sc_d = find_subfiles(bf_d)

    env_s = UnityPy.load(src_path)
    bf_s = list(env_s.files.values())[0]
    _, sh_s, _, sc_s = find_subfiles(bf_s)

    sh103_names = build_103_shader_map(common_path)

    # Locate shared_mats_0.bundle fileID in donor sh_d.externals (1-based)
    shared_mats_fid = None
    for idx, ext in enumerate(sh_d.externals, 1):
        if SHARED_MATS_CAB in ext.path:
            shared_mats_fid = idx
            break
    if shared_mats_fid is None:
        raise RuntimeError(f"Could not find {SHARED_MATS_CAB} in donor externals")
    print(f"      shared_mats_0 fileID in donor .sharedAssets = {shared_mats_fid}")

    # Snapshot donor material templates BEFORE pruning
    mat_templates = {}
    for o in sh_d.objects.values():
        if o.type == ClassIDType.Material:
            tt = o.read_typetree()
            spid = tt["m_Shader"]["m_PathID"]
            if spid == SH_GLTF_PBR:
                if not tt["m_ValidKeywords"] and "gltf_opaque" not in mat_templates:
                    mat_templates["gltf_opaque"] = copy.deepcopy(tt)
                elif "_ALPHATEST_ON" in tt["m_ValidKeywords"] and "gltf_cutout" not in mat_templates:
                    mat_templates["gltf_cutout"] = copy.deepcopy(tt)
            elif spid == SH_SPEEDTREE and "speedtree" not in mat_templates:
                mat_templates["speedtree"] = copy.deepcopy(tt)
            elif spid == SH_STATIC and "static" not in mat_templates:
                mat_templates["static"] = copy.deepcopy(tt)
            elif spid == SH_WATER and "water" not in mat_templates:
                mat_templates["water"] = copy.deepcopy(tt)

    for req in ("gltf_opaque", "gltf_cutout", "speedtree", "static", "water"):
        if req not in mat_templates:
            raise RuntimeError(f"Missing donor material template '{req}'")

    alloc_sh = IdAllocator(sh_d)
    alloc_sc = IdAllocator(sc_d)

    # Snapshot donor NPC templates, Mob visual prototypes, MobGroupSpawner & MapExit BEFORE pruning
    npc_templates = {}       # model_key -> snapshot
    npc_template_list = []   # [(model_key, snapshot), ...]
    npcs_donor_info = find_root_go(sc_d, "LauLan_NPCs")
    if npcs_donor_info:
        for ch in npcs_donor_info[3]["m_Children"]:
            snap = snapshot_subtree(sc_d, ch["m_PathID"], include_children=True)
            gname = snap["objs"][snap["root_go"]][1]["m_Name"]
            parts = gname.split("_", 2)
            mkey = parts[2] if len(parts) == 3 else gname
            npc_templates[mkey] = snap
            npc_template_list.append((mkey, snap))
            base_key = mkey[:-2] if mkey.endswith("_w") else mkey
            npc_templates.setdefault(base_key, snap)

    mob_proto_by_mesh = {}   # mesh_name -> (snap, mobai_old_pid, mobcombat_old_pid)
    def register_mob_proto(proto_tf_pid: int):
        snap = snapshot_subtree(sc_d, proto_tf_pid, include_children=True)
        mesh_name = None
        mobai_old = None
        mobcombat_old = None
        for pid, (obj, tt) in snap["objs"].items():
            if obj.type == ClassIDType.GameObject and tt["m_Name"].endswith("_mesh"):
                mesh_name = tt["m_Name"]
            elif obj.type == ClassIDType.MonoBehaviour:
                if "maxHp" in tt and "grade" in tt:
                    mobai_old = pid
                elif "monsterLevel" in tt and "monsterId" in tt:
                    mobcombat_old = pid
        if mesh_name and mobai_old and mesh_name not in mob_proto_by_mesh:
            mob_proto_by_mesh[mesh_name] = (snap, mobai_old, mobcombat_old)

    mob_tpls_info = find_root_go(sc_d, "LauLan_MobTemplates")
    if mob_tpls_info:
        for ch in mob_tpls_info[3]["m_Children"]:
            register_mob_proto(ch["m_PathID"])
    mob_spawner_snap = None
    mobs_donor_info = find_root_go(sc_d, "LauLan_Mobs")
    if mobs_donor_info:
        for ch in mobs_donor_info[3]["m_Children"]:
            if mob_spawner_snap is None:
                mob_spawner_snap = snapshot_subtree(sc_d, ch["m_PathID"], include_children=False)
            ctf = sc_d.objects[ch["m_PathID"]].read_typetree()
            cgo = sc_d.objects[ctf["m_GameObject"]["m_PathID"]].read_typetree()
            for cc in cgo["m_Component"]:
                co = sc_d.objects[cc["component"]["m_PathID"]]
                if co.type == ClassIDType.MonoBehaviour:
                    ctt = co.read_typetree()
                    pp = ctt.get("prototype", {}).get("m_PathID", 0)
                    if pp and pp in sc_d.objects:
                        po = sc_d.objects[pp]
                        pgo_pid = pp if po.type == ClassIDType.GameObject else po.read_typetree()["m_GameObject"]["m_PathID"]
                        ptf_pid = sc_d.objects[pgo_pid].read_typetree()["m_Component"][0]["component"]["m_PathID"]
                        register_mob_proto(ptf_pid)

    map_exit_snap = None
    exits_donor_info = find_root_go(sc_d, "LauLan_MapExits")
    if exits_donor_info and exits_donor_info[3]["m_Children"]:
        map_exit_snap = snapshot_subtree(sc_d, exits_donor_info[3]["m_Children"][0]["m_PathID"], include_children=True)

    print(f"      Snapshotted {len(npc_template_list)} donor NPCs, {len(mob_proto_by_mesh)} unique mob models")

    # [2/6] Prune LauLan world subtrees in sc_d & trim MapExits
    print("[2/6] Pruning donor LauLan subtrees & configuring ZoneSettings/Player/MapExits...")
    prune_roots = [
        "LauLan_Statics_Engine",
        "LauLan_SpeedTrees",
        "LauLan_Grass_Decoded",
        "LauLan_Water",
        "LauLan_Mobs",
        "LauLan_MobTemplates",
        "LauLan_NPCs",
        "LauLan_EnvEffects",
        "LauLan_EnvSounds",
    ]
    dead_sc_ids = set()
    for rname in prune_roots:
        info = find_root_go(sc_d, rname)
        if info:
            collect_subtree_ids(sc_d, info[1], dead_sc_ids)
    for pid in dead_sc_ids:
        sc_d.objects.pop(pid, None)

    # Trim LauLan_MapExits -> keep 1 exit, rename parent
    exits_info = find_root_go(sc_d, "LauLan_MapExits")
    if exits_info:
        ego_pid, etf_pid, ego_tt, etf_tt = exits_info
        ego_tt["m_Name"] = f"{scene_prefix}_MapExits"
        kept_child = etf_tt["m_Children"][0]
        for drop_ch in etf_tt["m_Children"][1:]:
            drop_ids = set()
            collect_subtree_ids(sc_d, drop_ch["m_PathID"], drop_ids)
            for pid in drop_ids:
                sc_d.objects.pop(pid, None)
        etf_tt["m_Children"] = [kept_child]
        save_tree_live(sc_d.objects[ego_pid], ego_tt)
        save_tree_live(sc_d.objects[etf_pid], etf_tt)

    # [3/6] Convert Terrain & TerrainSplat -> TerrainData + 9D/TerrainFixed
    print("[3/6] Converting terrain mesh, splatmaps, normals, vertex colors & layers...")
    h_grid, y_min, y_max, layer_cnt, t_meta = convert_terrain(
        sh_d, sc_d, alloc_sh, sh_s, sc_s, args.src_root, scene_prefix
    )

    sx, sz = args.spawn
    ground_y = sample_height(h_grid, sx, sz, t_meta)
    print(
        f"      Terrain {t_meta['N']}x{t_meta['N']} world={t_meta['world_w']:.0f}x{t_meta['world_d']:.0f} "
        f"origin=({t_meta['x_min']:.0f},{t_meta['z_min']:.0f}) Y=[{y_min:.2f}, {y_max:.2f}], "
        f"layers={layer_cnt}, ground at ({sx:.1f}, {sz:.1f}) = {ground_y:.2f}"
    )

    # Update Player pos & 9D_ZoneSettings (+ optional minimap swap)
    player_info = find_root_go(sc_d, "Player")
    if player_info:
        _, ptf_pid, _, ptf_tt = player_info
        ptf_tt["m_LocalPosition"] = {"x": float(sx), "y": ground_y + 0.5, "z": float(sz)}
        save_tree_live(sc_d.objects[ptf_pid], ptf_tt)

    minimap_pid = 744
    zs_info = find_root_go(sc_d, "9D_ZoneSettings")
    if zs_info:
        _, _, zs_go, _ = zs_info
        for comp in zs_go["m_Component"]:
            co = sc_d.objects[comp["component"]["m_PathID"]]
            if co.type == ClassIDType.MonoBehaviour:
                ct = co.read_typetree()
                ct["zoneKey"] = args.zone_key
                ct["displayName"] = args.display_name
                ct["mapWorld"] = float(t_meta["world_w"])
                ct["farClip"] = float(args.far_clip)
                if ct.get("minimap", {}).get("m_PathID"):
                    minimap_pid = ct["minimap"]["m_PathID"]
                save_tree_live(co, ct)

    if args.minimap_from:
        mm_bundle_path, mm_tex_name = args.minimap_from.rsplit(":", 1)
        mm_env = UnityPy.load(mm_bundle_path)
        mm_bf = list(mm_env.files.values())[0]
        mm_tt = None
        for o in mm_env.objects:
            if o.type == ClassIDType.Texture2D:
                t = o.read_typetree()
                if t.get("m_Name") == mm_tex_name:
                    mm_tt = t
                    break
        if mm_tt is None:
            raise RuntimeError(f"Minimap Texture2D '{mm_tex_name}' not found in {mm_bundle_path}")
        mm_raw = bytes(mm_tt.get("image data", b""))
        sd = mm_tt.get("m_StreamData", {})
        if not mm_raw and sd.get("size", 0) > 0:
            ress_key = sd["path"].split("/")[-1]
            rf = mm_bf.files[ress_key]
            rf.Position = sd["offset"]
            mm_raw = rf.read_bytes(sd["size"])
        target_mm = sh_d.objects[minimap_pid]
        tmm = target_mm.read_typetree()
        tmm["m_Name"] = mm_tex_name
        tmm["m_Width"] = mm_tt["m_Width"]
        tmm["m_Height"] = mm_tt["m_Height"]
        tmm["m_TextureFormat"] = mm_tt["m_TextureFormat"]
        tmm["m_MipCount"] = mm_tt["m_MipCount"]
        tmm["m_MipsStripped"] = 0
        tmm["m_CompleteImageSize"] = len(mm_raw)
        tmm["m_IsReadable"] = False
        tmm["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
        tmm["image data"] = mm_raw
        save_tree_live(target_mm, tmm)
        print(f"      Swapped minimap -> {mm_tex_name} ({tmm['m_Width']}x{tmm['m_Height']}, fmt={tmm['m_TextureFormat']}, {len(mm_raw):,d} B)")
    elif args.minimap_auto:
        mm_raw = build_auto_minimap_rgb24(h_grid, water_y=args.water_y)
        target_mm = sh_d.objects[minimap_pid]
        tmm = target_mm.read_typetree()
        tmm["m_Name"] = f"us_minimap_{args.zone_key}"
        tmm["m_Width"] = 512
        tmm["m_Height"] = 512
        tmm["m_TextureFormat"] = 3
        tmm["m_MipCount"] = 1
        tmm["m_MipsStripped"] = 0
        tmm["m_CompleteImageSize"] = len(mm_raw)
        tmm["m_IsReadable"] = False
        tmm["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
        tmm["image data"] = mm_raw
        save_tree_live(target_mm, tmm)
        print(f"      Generated auto minimap -> us_minimap_{args.zone_key} (512x512 RGB24, {len(mm_raw):,d} B)")

    # Configure MapExits (custom JSON list, ox East Gates, or single Main exit)
    def configure_exit(
        go_pid: int,
        tf_pid: int,
        name: str,
        ex_x: float,
        ex_z: float,
        destinations=None,
        menu_title=None,
        use_range: float = 4.0,
    ):
        ex_y = sample_height(h_grid, ex_x, ex_z, t_meta)
        go_tt = sc_d.objects[go_pid].read_typetree()
        tf_tt = sc_d.objects[tf_pid].read_typetree()
        go_tt["m_Name"] = name
        tf_tt["m_LocalPosition"] = {"x": float(ex_x), "y": ex_y + 1.0, "z": float(ex_z)}
        save_tree_live(sc_d.objects[go_pid], go_tt)
        save_tree_live(sc_d.objects[tf_pid], tf_tt)
        dests = list(destinations) if destinations else ["Hợp Phì"]
        half = max(3.5, float(use_range))
        for comp in go_tt["m_Component"]:
            co = sc_d.objects[comp["component"]["m_PathID"]]
            if co.type == ClassIDType.MonoBehaviour:
                ct = co.read_typetree()
                ct["useRange"] = float(use_range)
                ct["quad"] = [
                    {"x": float(ex_x) - half, "y": float(ex_z) + half},
                    {"x": float(ex_x) + half, "y": float(ex_z) + half},
                    {"x": float(ex_x) + half, "y": float(ex_z) - half},
                    {"x": float(ex_x) - half, "y": float(ex_z) - half},
                ]
                ct["destinations"] = dests
                ct["menuLabels"] = dests
                ct["menuTitle"] = menu_title or f"Rời {args.display_name}"
                ct["condition"] = ""
                ct["factionFilter"] = 0
                ct["optionFilter"] = [0] * len(dests)
                save_tree_live(co, ct)

    exits_info = find_root_go(sc_d, f"{scene_prefix}_MapExits")
    if exits_info:
        _, etf_pid, _, etf_tt = exits_info
        ctf_pid = etf_tt["m_Children"][0]["m_PathID"]
        cgo_pid = sc_d.objects[ctf_pid].read_typetree()["m_GameObject"]["m_PathID"]
        if args.exits_json:
            ex_list = json.load(open(args.exits_json, "r", encoding="utf-8"))
            if isinstance(ex_list, dict):
                ex_list = ex_list.get("exits", [])
            if ex_list:
                e0 = ex_list[0]
                configure_exit(
                    cgo_pid, ctf_pid,
                    e0.get("name", f"Exit_{scene_prefix}_0"),
                    float(e0["x"]), float(e0["z"]),
                    destinations=e0.get("destinations"),
                    menu_title=e0.get("title"),
                    use_range=float(e0.get("useRange", 4.0)),
                )
                for ei, ex in enumerate(ex_list[1:], 1):
                    if map_exit_snap:
                        ngo, ntf, _ = clone_donor_snapshot(alloc_sc, map_exit_snap, etf_pid)
                        configure_exit(
                            ngo, ntf,
                            ex.get("name", f"Exit_{scene_prefix}_{ei}"),
                            float(ex["x"]), float(ex["z"]),
                            destinations=ex.get("destinations"),
                            menu_title=ex.get("title"),
                            use_range=float(ex.get("useRange", 4.0)),
                        )
                        etf_tt["m_Children"].append(make_pptr(0, ntf))
                save_tree_live(sc_d.objects[etf_pid], etf_tt)
        elif args.zone_key == "ox":
            configure_exit(cgo_pid, ctf_pid, f"Exit_{scene_prefix}_East1", 465.7, -428.0, ["Tây Tạng", "Lâu Lan", "Hợp Phì"])
            if map_exit_snap:
                e2_go, e2_tf, _ = clone_donor_snapshot(alloc_sc, map_exit_snap, etf_pid)
                configure_exit(e2_go, e2_tf, f"Exit_{scene_prefix}_East2", 481.9, -431.7, ["Tây Tạng", "Lâu Lan", "Hợp Phì"])
                etf_tt["m_Children"].append(make_pptr(0, e2_tf))
                save_tree_live(sc_d.objects[etf_pid], etf_tt)
        else:
            configure_exit(cgo_pid, ctf_pid, f"Exit_{scene_prefix}_Main", sx - 7.5, sz + 12.4, ["Hợp Phì"])

    # Defer helper declaration for create_empty_root so NPC/Mob populator can use it
    def create_empty_root(name: str, layer: int = 0):
        tf_pid = alloc_sc.alloc_id()
        go_pid = alloc_sc.alloc_id()
        tf_tt = {
            "m_GameObject": make_pptr(0, go_pid),
            "m_LocalRotation": {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0},
            "m_LocalPosition": {"x": 0.0, "y": 0.0, "z": 0.0},
            "m_LocalScale": {"x": 1.0, "y": 1.0, "z": 1.0},
            "m_ConstrainProportionsScale": 0,
            "m_Children": [],
            "m_Father": make_pptr(0, 0),
            "m_LocalEulerAnglesHint": {"x": 0.0, "y": 0.0, "z": 0.0},
        }
        alloc_sc.clone_object_tree(ClassIDType.Transform, tf_tt, forced_pid=tf_pid)
        alloc_sc.clone_object_tree(ClassIDType.GameObject, {
            "m_Component": [{"component": make_pptr(0, tf_pid)}],
            "m_Layer": layer,
            "m_Name": name,
            "m_Tag": 0,
            "m_IsActive": True,
        }, forced_pid=go_pid)
        return go_pid, tf_pid, tf_tt

    # Find source groups under DongThanDien
    _, _, _, sroot_tf = find_root_go(sc_s, args.src_root)
    src_groups = {}
    for ch in sroot_tf["m_Children"]:
        ctf = sc_s.objects[ch["m_PathID"]].read_typetree()
        cgo = sc_s.objects[ctf["m_GameObject"]["m_PathID"]].read_typetree()
        src_groups[cgo["m_Name"]] = ctf

    # [3.5/6] Populate NPCs + Mobs from APK and/or --npc-override / --mob-spec
    npc_count = 0
    mob_tpl_count = 0
    mob_grp_count = 0
    live_mob_total = 0
    npc_ov = json.load(open(args.npc_override, "r", encoding="utf-8")) if args.npc_override else {}
    mob_spec = json.load(open(args.mob_spec, "r", encoding="utf-8")) if args.mob_spec else None

    if args.apk or args.npc_override or args.mob_spec:
        print(f"[3.5/6] Populating NPCs & Mobs for zone '{args.zone_key}'...")
        npc_texts = {}
        mob_stats_raw = None
        spawns_raw = None
        if args.apk:
            with zipfile.ZipFile(args.apk) as apk_zip:
                npc_texts_raw = read_apk_textasset(apk_zip, f"{args.zone_key}_npc_texts")
                npc_texts = json.loads(npc_texts_raw) if npc_texts_raw else {}
                mob_stats_raw = read_apk_textasset(apk_zip, f"{args.zone_key}_mob_stats.tsv")
                spawns_raw = read_apk_textasset(apk_zip, f"{args.zone_key}_spawns.tsv")

        # Populate NPCs from 103 NPCs group (unless _replace_all) + _extra list
        has_src_npcs = ("NPCs" in src_groups and len(src_groups["NPCs"]["m_Children"]) > 0 and not npc_ov.get("_replace_all"))
        extra_npcs = npc_ov.get("_extra", [])
        if (has_src_npcs or extra_npcs) and npc_template_list:
            _, npcs_tf, npcs_tf_tt = create_empty_root(f"{scene_prefix}_NPCs", layer=0)
            used_nids = set()

            def spawn_one_npc(nid: int, dname: str, rtitle: str, px: float, py_hint: float, pz: float, rot: dict, mkey_hint: str = "", idx_fallback: int = 0):
                nonlocal npc_count
                tl = (rtitle + " " + dname).lower()
                if mkey_hint and mkey_hint in npc_templates:
                    mkey = mkey_hint
                elif "tiêu cục" in tl:
                    mkey = "npc_a_01"
                elif "rèn" in tl or "thiết" in tl or "thợ sửa" in tl:
                    mkey = "npc_a_02"
                elif "y trang" in tl:
                    mkey = "npc_a_08"
                elif "quản" in tl or "gác" in tl or "trưởng" in tl or "lão" in tl:
                    mkey = "npc_a_10"
                elif "thương" in tl:
                    mkey = "npc_a_11"
                elif "khám" in tl or "y phòng" in tl or "đại phu" in tl or "dược" in tl:
                    mkey = "npc_a_13"
                elif "khách điếm" in tl or "tửu" in tl or "chủ nhân" in tl:
                    mkey = "npc_a_26"
                elif "nguyên liệu" in tl:
                    mkey = "npc_resource_08"
                elif "ẩn cư" in tl:
                    mkey = "npc_buff_01" if (nid % 2 == 0) else "npc_a_58"
                else:
                    mkey = npc_template_list[nid % len(npc_template_list)][0]
                snap = npc_templates.get(mkey) or npc_template_list[idx_fallback % len(npc_template_list)][1]

                new_go, new_tf, _ = clone_donor_snapshot(alloc_sc, snap, npcs_tf)
                ngo_tt = sc_d.objects[new_go].read_typetree()
                ntf_tt = sc_d.objects[new_tf].read_typetree()
                gy = sample_height(h_grid, px, pz, t_meta)
                py = py_hint if (py_hint >= gy - 0.5 and abs(py_hint) >= 0.001) else gy
                ngo_tt["m_Name"] = f"NPC_{nid}_{mkey}"
                ngo_tt["m_IsActive"] = True
                ntf_tt["m_LocalPosition"] = {"x": float(px), "y": float(py), "z": float(pz)}
                ntf_tt["m_LocalRotation"] = rot
                save_tree_live(sc_d.objects[new_go], ngo_tt)
                save_tree_live(sc_d.objects[new_tf], ntf_tt)
                for cc in ngo_tt["m_Component"]:
                    co = sc_d.objects[cc["component"]["m_PathID"]]
                    if co.type == ClassIDType.MonoBehaviour:
                        ctt = co.read_typetree()
                        if "uid" in ctt and "displayName" in ctt:
                            ctt["uid"] = int(nid)
                            ctt["useRange"] = 3.0
                            ctt["displayName"] = dname
                            ctt["title"] = rtitle
                            save_tree_live(co, ctt)
                npcs_tf_tt["m_Children"].append(make_pptr(0, new_tf))
                used_nids.add(int(nid))
                npc_count += 1

            if has_src_npcs:
                disable_ids = set(npc_ov.get("_disable_ids", []))
                for idx_n, ch in enumerate(src_groups["NPCs"]["m_Children"]):
                    ctf = sc_s.objects[ch["m_PathID"]].read_typetree()
                    cgo = sc_s.objects[ctf["m_GameObject"]["m_PathID"]].read_typetree()
                    nid, dname, rtitle = 0, cgo["m_Name"], ""
                    for cc in cgo["m_Component"]:
                        co = sc_s.objects[cc["component"]["m_PathID"]]
                        if co.type == ClassIDType.MonoBehaviour:
                            ctt = co.read_typetree()
                            if "NpcId" in ctt:
                                nid = int(ctt["NpcId"])
                            if "DisplayName" in ctt and ctt["DisplayName"]:
                                dname = ctt["DisplayName"]
                            if "Role" in ctt and ctt["Role"]:
                                rtitle = ctt["Role"]
                    if nid in disable_ids:
                        continue
                    nt_info = npc_texts.get(str(nid))
                    if nt_info:
                        dname = nt_info.get("name") or dname
                        rtitle = nt_info.get("title") or rtitle
                    ov = npc_ov.get(str(nid)) or npc_ov.get(f"idx:{idx_n}") or {}
                    dname = ov.get("name") or dname
                    rtitle = ov.get("title") if "title" in ov else rtitle
                    px = float(ov.get("x", ctf["m_LocalPosition"]["x"]))
                    pz = float(ov.get("z", ctf["m_LocalPosition"]["z"]))
                    py = float(ov.get("y", ctf["m_LocalPosition"]["y"]))
                    spawn_one_npc(nid, dname, rtitle, px, py, pz, ctf["m_LocalRotation"], ov.get("model", ""), idx_n)

            for idx_e, ex in enumerate(extra_npcs):
                nid = int(ex["id"])
                if nid in used_nids:
                    continue
                spawn_one_npc(
                    nid,
                    ex["name"],
                    ex.get("title", ""),
                    float(ex["x"]),
                    float(ex.get("y", -9999.0)),
                    float(ex["z"]),
                    {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0},
                    ex.get("model", ""),
                    idx_e,
                )
            save_tree_live(sc_d.objects[npcs_tf], npcs_tf_tt)

        # Populate MobTemplates & Mobs (from APK tables and/or --mob-spec)
        if (spawns_raw or mob_spec) and mob_proto_by_mesh and mob_spawner_snap:
            mob_stats = {}
            col_i = {}
            if mob_stats_raw:
                ms_lines = mob_stats_raw.splitlines()
                ms_cols = ms_lines[0].split("\t")
                col_i = {c: i for i, c in enumerate(ms_cols)}
                for ln in ms_lines[1:]:
                    p = ln.split("\t")
                    if len(p) > col_i["monster_id"] and p[col_i["monster_id"]].isdigit():
                        mob_stats[int(p[col_i["monster_id"]])] = p

            groups = {}
            group_order = []
            if spawns_raw and not (mob_spec and mob_spec.get("replace_apk_spawns")):
                sp_lines = spawns_raw.splitlines()
                sp_cols = sp_lines[0].split("\t")
                sp_i = {c: i for i, c in enumerate(sp_cols)}
                for ln in sp_lines[1:]:
                    p = ln.split("\t")
                    if len(p) <= sp_i["respawn_max_s"]:
                        continue
                    xs_str = p[sp_i["x"]].strip()
                    zs_str = p[sp_i["z"]].strip()
                    if not xs_str or not zs_str:
                        continue
                    px = float(xs_str)
                    pz = float(zs_str)
                    if px < t_meta["x_min"] + 4.0 or px > t_meta["x_max"] - 4.0 or pz < t_meta["z_min"] + 4.0 or pz > t_meta["z_max"] - 4.0:
                        continue
                    if args.clamp_to_land is not None and sample_height(h_grid, px, pz, t_meta) < args.clamp_to_land:
                        continue
                    reg = int(p[sp_i["region"]])
                    mid = int(p[sp_i["monster_id"]])
                    key = (reg, mid)
                    if key not in groups:
                        groups[key] = {
                            "reg": reg,
                            "mid": mid,
                            "name_kr": p[sp_i["name_kr"]],
                            "name_vn": p[sp_i["name_vn"]],
                            "lv": int(p[sp_i["level"]]) if p[sp_i["level"]].isdigit() else 225,
                            "alive": int(p[sp_i["group_alive_count"]]) if p[sp_i["group_alive_count"]].isdigit() else 3,
                            "rmin": int(p[sp_i["respawn_min_s"]]) if p[sp_i["respawn_min_s"]].isdigit() else 15,
                            "rmax": int(p[sp_i["respawn_max_s"]]) if p[sp_i["respawn_max_s"]].isdigit() else 30,
                            "pts": [],
                        }
                        group_order.append(key)
                    groups[key]["pts"].append((px, pz))

            custom_stats = {}
            if mob_spec:
                for idx_m, cm in enumerate(mob_spec.get("mobs", [])):
                    mid = int(cm["id"])
                    reg = int(cm.get("region", 900 + idx_m))
                    pts = [(float(px), float(pz)) for px, pz in cm.get("pts", [])]
                    if not pts:
                        continue
                    key = (reg, mid)
                    custom_stats[mid] = cm
                    if key not in groups:
                        group_order.append(key)
                    groups[key] = {
                        "reg": reg,
                        "mid": mid,
                        "name_kr": cm.get("name_kr", cm["name"]),
                        "name_vn": cm["name"],
                        "lv": int(cm.get("lv", 220)),
                        "alive": int(cm.get("alive", 1)),
                        "rmin": int(cm.get("respawn", 20)),
                        "rmax": int(cm.get("respawn", 35)),
                        "pts": pts,
                    }

            # Enforce --max-live-mobs cleanly: always keep rank >= 4 Bosses & custom mobs, trim/sample dense trash waves
            if args.max_live_mobs > 0:
                boss_keys = []
                trash_keys = []
                for key in group_order:
                    mid = key[1]
                    cm = custom_stats.get(mid)
                    row = mob_stats.get(mid)
                    rk = int(cm.get("rank", 0)) if cm else (int(row[col_i["rank"]]) if (row and row[col_i["rank"]].isdigit()) else 0)
                    if rk >= 4 or cm is not None:
                        boss_keys.append(key)
                    else:
                        trash_keys.append(key)
                # Keep evenly spaced trash groups up to ~max_live_mobs (1-2 alive per group)
                kept_trash = []
                if trash_keys:
                    stride = max(1, len(trash_keys) // max(1, args.max_live_mobs // 2))
                    budget = args.max_live_mobs
                    for ti, k in enumerate(trash_keys):
                        if ti % stride == 0 and budget > 0:
                            groups[k]["alive"] = min(groups[k]["alive"], 2)
                            kept_trash.append(k)
                            budget -= groups[k]["alive"]
                group_order = kept_trash + boss_keys

            warrior_pool = sorted(
                k for k in mob_proto_by_mesh
                if k.startswith(("Mob_cham_001_g", "mob_c8_", "mob_c4_"))
            )
            def pick_mob_mesh(mid: int, mbase: str, mname: str) -> str:
                cm = custom_stats.get(mid)
                if cm and cm.get("model") in mob_proto_by_mesh:
                    return cm["model"]
                explicit = {
                    8088: "mob_raid_001_b_01_mesh",
                    8089: "mob_raid_002_n_mesh",
                    8090: "mob_raid_002_r_01_mesh",
                    8091: "mob_raid_001_a_mesh",
                    8159: "mob_raid_002_p_01_mesh",
                    8160: "mob_raid_002_o_01_mesh",
                    8161: "mob_raid_002_q_01_mesh",
                    8162: "mob_raid_002_e_01_mesh",
                    7167: "mob_raid_002_n_mesh",
                    7173: "mob_raid_002_r_01_mesh",
                    6145: "mob_raid_001_b_01_mesh",
                }
                if mid in explicit and explicit[mid] in mob_proto_by_mesh:
                    return explicit[mid]
                low = (mbase + " " + mname).lower()
                if mbase.startswith("lps_") or "hũ" in low or "bó " in low or "mộ " in low or "thảo" in low or "cốc đá" in low:
                    cand = "lps_box_006_mesh"
                elif "fox" in low or "hồ" in low or "cáo" in low:
                    cand = "mob_etc_001_g_mesh"
                elif "dingo" in low or "chó" in low or "khuyển" in low or "sói" in low or "tuần lộc" in low:
                    cand = "mob_etc_001_b_01_mesh" if (mid % 2 == 0) else "mob_etc_001_a_mesh"
                elif "hổ" in low or "tiger" in low or "sư" in low:
                    cand = "mob_etc_001_m_01_mesh" if (mid % 2 == 0) else "mob_etc_001_e_mesh"
                elif "rat" in low or "thử" in low or "chuột" in low or "hầu" in low:
                    cand = "mob_c12_002_01_mesh" if (mid % 2 == 0) else "mob_c12_003_01_mesh"
                elif "ghost" in low or "haunt" in low or "hồn" in low or "quỷ" in low or "cốt" in low or "kỳ lân" in low:
                    cand = "mob_c2_008_mesh" if (mid % 2 == 0) else "mob_c2_009_mesh"
                elif "spi" in low or "tri chu" in low or "toad" in low or "phụng" in low or "xà" in low or "hải" in low:
                    pool = ["Mob_cham_001_b_01_mesh", "mob_raid_002_e_01_mesh", "mob_raid_002_e_02_mesh", "mob_etc_001_c_mesh"]
                    cand = pool[mid % len(pool)]
                elif "c4" in low:
                    pool = ["mob_c4_008_01_mesh", "mob_c4_009_01_mesh", "mob_c4_015_mesh"]
                    cand = pool[mid % len(pool)]
                else:
                    cand = warrior_pool[mid % len(warrior_pool)]
                return cand if cand in mob_proto_by_mesh else next(iter(mob_proto_by_mesh))

            _, mtpl_tf, mtpl_tf_tt = create_empty_root(f"{scene_prefix}_MobTemplates", layer=0)
            _, mobs_tf, mobs_tf_tt = create_empty_root(f"{scene_prefix}_Mobs", layer=0)

            unique_mids = sorted({g["mid"] for g in (groups[k] for k in group_order)})
            proto_ai_by_mid = {}
            grade_by_mid = {}
            for mid in unique_mids:
                cm = custom_stats.get(mid)
                row = mob_stats.get(mid)
                g_sample = next(groups[k] for k in group_order if groups[k]["mid"] == mid)
                if cm:
                    n_kr = cm.get("name_kr", cm["name"])
                    n_vn = cm["name"]
                    lv = int(cm.get("lv", 220))
                    hp = int(cm.get("hp", lv * 5000))
                    atk = int(cm.get("atk", lv * 18))
                    rk = int(cm.get("rank", 0))
                    mbase = cm.get("model_base", "")
                    atk_range = float(cm.get("attackRange", 2.4))
                    n_scope = float(cm.get("normalScope", 12.0))
                    c_scope = float(cm.get("chaseScope", 20.0))
                else:
                    n_kr = (row[col_i["name_kr"]] if row else "") or g_sample["name_kr"]
                    n_vn = (row[col_i["name_vn"]] if row else "") or g_sample["name_vn"] or n_kr
                    lv = int(row[col_i["level"]]) if (row and row[col_i["level"]].isdigit()) else g_sample["lv"]
                    hp = int(row[col_i["hp"]]) if (row and row[col_i["hp"]].isdigit()) else lv * 2000
                    atk = int(row[col_i["mAtkMax"]]) if (row and row[col_i["mAtkMax"]].isdigit()) else lv * 10
                    rk_str = row[col_i["rank"]] if row else "0"
                    rk = int(rk_str) if rk_str.isdigit() else 0
                    mbase = row[col_i["model_base"]] if row else ""
                    try:
                        atk_range = max(1.2, float(row[col_i["atk_range"]])) if row else 2.2
                    except ValueError:
                        atk_range = 2.2
                    try:
                        n_scope = max(5.0, float(row[col_i["normal_scope"]])) if row else 12.0
                    except ValueError:
                        n_scope = 12.0
                    try:
                        c_scope = max(12.0, float(row[col_i["chase_scope"]])) if row else 20.0
                    except ValueError:
                        c_scope = 20.0
                grade_by_mid[mid] = rk

                mesh_key = pick_mob_mesh(mid, mbase, n_vn)
                snap, old_ai_pid, old_combat_pid = mob_proto_by_mesh[mesh_key]
                p_go, p_tf, id_map = clone_donor_snapshot(alloc_sc, snap, mtpl_tf)
                pgo_tt = sc_d.objects[p_go].read_typetree()
                ptf_tt = sc_d.objects[p_tf].read_typetree()
                pgo_tt["m_Name"] = f"TPL_{mesh_key[:-5]}_{mid}"
                pgo_tt["m_IsActive"] = False
                ptf_tt["m_LocalPosition"] = {"x": 0.0, "y": 0.0, "z": 0.0}
                save_tree_live(sc_d.objects[p_go], pgo_tt)
                save_tree_live(sc_d.objects[p_tf], ptf_tt)

                new_ai_pid = id_map[old_ai_pid]
                ai_tt = sc_d.objects[new_ai_pid].read_typetree()
                ai_tt["monsterId"] = mid
                ai_tt["monsterName"] = n_kr or n_vn
                ai_tt["displayName"] = n_vn
                ai_tt["level"] = lv
                ai_tt["grade"] = rk
                ai_tt["attack"] = atk
                ai_tt["maxHp"] = hp
                ai_tt["walkSpeed"] = 1.2
                ai_tt["runSpeed"] = 3.8
                ai_tt["attackRange"] = atk_range
                ai_tt["normalScope"] = n_scope
                ai_tt["chaseScope"] = c_scope
                ai_tt["respawnDelay"] = float(g_sample["rmin"])
                ai_tt["respawnMob"] = 1
                ai_tt["passive"] = 1 if mbase.startswith("lps_") else 0
                save_tree_live(sc_d.objects[new_ai_pid], ai_tt)
                if old_combat_pid and old_combat_pid in id_map:
                    nc_pid = id_map[old_combat_pid]
                    ct_tt = sc_d.objects[nc_pid].read_typetree()
                    ct_tt["monsterId"] = mid
                    ct_tt["monsterLevel"] = lv
                    save_tree_live(sc_d.objects[nc_pid], ct_tt)
                proto_ai_by_mid[mid] = new_ai_pid
                mtpl_tf_tt["m_Children"].append(make_pptr(0, p_tf))
                mob_tpl_count += 1
            save_tree_live(sc_d.objects[mtpl_tf], mtpl_tf_tt)

            for key in group_order:
                g = groups[key]
                mid = g["mid"]
                rk = grade_by_mid.get(mid, 0)
                orig_alive = g["alive"]
                alive = orig_alive if (rk >= 4 or orig_alive <= 1) else min(orig_alive, 2)
                pts_3d = [
                    {"x": float(px), "y": sample_height(h_grid, px, pz, t_meta), "z": float(pz)}
                    for px, pz in g["pts"]
                ]
                cx = sum(p["x"] for p in pts_3d) / len(pts_3d)
                cz = sum(p["z"] for p in pts_3d) / len(pts_3d)
                cy = sample_height(h_grid, cx, cz, t_meta)
                disp = g["name_vn"] or g["name_kr"] or f"Mob_{mid}"

                s_go, s_tf, s_map = clone_donor_snapshot(alloc_sc, mob_spawner_snap, mobs_tf)
                sgo_tt = sc_d.objects[s_go].read_typetree()
                stf_tt = sc_d.objects[s_tf].read_typetree()
                sgo_tt["m_Name"] = f"G{g['reg']}_{mid}_{disp} x{alive} of {len(pts_3d)}"
                sgo_tt["m_IsActive"] = True
                stf_tt["m_LocalPosition"] = {"x": cx, "y": cy, "z": cz}
                save_tree_live(sc_d.objects[s_go], sgo_tt)
                save_tree_live(sc_d.objects[s_tf], stf_tt)
                for cc in sgo_tt["m_Component"]:
                    co = sc_d.objects[cc["component"]["m_PathID"]]
                    if co.type == ClassIDType.MonoBehaviour:
                        ctt = co.read_typetree()
                        if "prototype" in ctt and "aliveCount" in ctt:
                            ctt["region"] = g["reg"]
                            ctt["monsterId"] = mid
                            ctt["aliveCount"] = alive
                            ctt["cloneCount"] = alive
                            ctt["points"] = pts_3d
                            ctt["respawnMinSec"] = g["rmin"]
                            ctt["respawnMaxSec"] = g["rmax"]
                            ctt["members"] = []
                            ctt["missingModel"] = ""
                            ctt["prototype"] = make_pptr(0, proto_ai_by_mid[mid])
                            save_tree_live(co, ctt)
                mobs_tf_tt["m_Children"].append(make_pptr(0, s_tf))
                mob_grp_count += 1
                live_mob_total += alive
            save_tree_live(sc_d.objects[mobs_tf], mobs_tf_tt)

        print(f"      Populated {npc_count} NPCs, {mob_tpl_count} MobTemplates, {mob_grp_count} MobGroups ({live_mob_total} live mobs)")

    # GC unused meshes/materials/textures/anim/controllers in sh_d AFTER keeping NPCs/Mobs
    kept_sh_refs = set()
    for o in sc_d.objects.values():
        scan_pptr_refs(o.read_typetree(), {1}, kept_sh_refs)
    for o in sh_d.objects.values():
        if o.type in (ClassIDType.MonoScript, ClassIDType.TerrainData, ClassIDType.Material, ClassIDType.MonoBehaviour):
            if o.path_id in kept_sh_refs or o.type in (ClassIDType.MonoScript, ClassIDType.TerrainData):
                scan_pptr_refs(o.read_typetree(), {0}, kept_sh_refs)
    frontier = set(kept_sh_refs)
    while frontier:
        cur = frontier.pop()
        o = sh_d.objects.get(cur)
        if o is None or o.type in (ClassIDType.PreloadData, ClassIDType.AssetBundle):
            continue
        sub_refs = set()
        scan_pptr_refs(o.read_typetree(), {0}, sub_refs)
        for nr in sub_refs:
            if nr not in kept_sh_refs:
                kept_sh_refs.add(nr)
                frontier.add(nr)

    gc_types = {
        ClassIDType.Mesh,
        ClassIDType.Material,
        ClassIDType.Texture2D,
        ClassIDType.AnimationClip,
        ClassIDType.AnimatorController,
    }
    gc_count = 0
    for pid in list(sh_d.objects.keys()):
        o = sh_d.objects[pid]
        if o.type in gc_types and pid not in kept_sh_refs:
            del sh_d.objects[pid]
            gc_count += 1

    # Prune dead local material refs from EngineMaterialMap MonoBehaviours (CharMap / StaticMap)
    for pid, o in list(sh_d.objects.items()):
        if o.type == ClassIDType.MonoBehaviour:
            tt = o.read_typetree()
            if "source" in tt and "target" in tt and isinstance(tt["source"], list):
                nsrc, ntgt = [], []
                for sref, tref in zip(tt["source"], tt["target"]):
                    s_ok = (sref["m_FileID"] != 0) or (sref["m_PathID"] in sh_d.objects)
                    t_ok = (tref["m_FileID"] != 0) or (tref["m_PathID"] in sh_d.objects)
                    if s_ok and t_ok:
                        nsrc.append(sref)
                        ntgt.append(tref)
                tt["source"] = nsrc
                tt["target"] = ntgt
                o.save_typetree(tt)

    print(f"      Pruned {len(dead_sc_ids)} scene objs & GC'd {gc_count} unused sharedAssets objs")

    # [4/6] Deduplicated Mesh / Texture2D / Material importers + subtree grafter
    print("[4/6] Grafting X3D_Root statics, Trees, OBB BoxColliders & Water...")
    mesh_map = {}   # (src_sf_tag, src_pid) -> new sh_d pid
    tex_map = {}    # src_sh_pid -> new sh_d pid
    mat_map = {}    # src_sh_pid -> new sh_d pid

    def copy_mesh(m_file_id: int, m_pid: int) -> int:
        if m_pid == 0:
            return 0
        key = (m_file_id, m_pid)
        if key in mesh_map:
            return mesh_map[key]
        src_sf = sc_s if m_file_id == 0 else sh_s
        sobj = src_sf.objects[m_pid]
        new_pid = alloc_sh.clone_object_raw(ClassIDType.Mesh, sobj.get_raw_data())
        mesh_map[key] = new_pid
        return new_pid

    def copy_tex(t_file_id: int, t_pid: int) -> int:
        if t_pid == 0 or t_file_id != 0:
            return 0
        if t_pid in tex_map:
            return tex_map[t_pid]
        sobj = sh_s.objects[t_pid]
        new_pid = alloc_sh.clone_object_raw(ClassIDType.Texture2D, sobj.get_raw_data())
        tex_map[t_pid] = new_pid
        return new_pid

    def remap_mat(m_file_id: int, m_pid: int) -> int:
        if m_pid == 0 or m_file_id != 0:
            return 0
        if m_pid in mat_map:
            return mat_map[m_pid]
        stt = sh_s.objects[m_pid].read_typetree()
        sh_pptr = stt.get("m_Shader", {})
        sh_fid = sh_pptr.get("m_FileID", 0)
        sh_pid = sh_pptr.get("m_PathID", 0)
        if sh_fid > 0 and sh_fid - 1 < len(sh_s.externals) and COMMON_CAB_103 in sh_s.externals[sh_fid - 1].path:
            sh_name = sh103_names.get(sh_pid, "")
        else:
            sh_name = ""

        sp = stt.get("m_SavedProperties", {})
        src_texs = {k: v for k, v in sp.get("m_TexEnvs", [])}
        src_flts = {k: v for k, v in sp.get("m_Floats", [])}
        src_cols = {k: v for k, v in sp.get("m_Colors", [])}

        def copy_tex_entry(key_name):
            te = src_texs.get(key_name)
            if not te:
                return make_pptr(0, 0)
            tp = te["m_Texture"]
            if tp["m_PathID"] and tp["m_FileID"] == 0:
                return make_pptr(0, copy_tex(0, tp["m_PathID"]))
            return make_pptr(0, 0)

        if sh_name == "glTF/PbrMetallicRoughness":
            mode = int(round(src_flts.get("_Mode", 0.0)))
            is_cutout = (mode == 1)
            nt = copy.deepcopy(mat_templates["gltf_cutout" if is_cutout else "gltf_opaque"])
            nt["m_Name"] = stt.get("m_Name", f"mat_{m_pid}")
            nt["m_Shader"] = make_pptr(shared_mats_fid, SH_GLTF_PBR)
            # Remap textures
            for k, v in nt["m_SavedProperties"]["m_TexEnvs"]:
                if k in src_texs:
                    se = src_texs[k]
                    v["m_Texture"] = copy_tex_entry(k)
                    v["m_Scale"] = se.get("m_Scale", {"x": 1.0, "y": 1.0})
                    v["m_Offset"] = se.get("m_Offset", {"x": 0.0, "y": 0.0})
                elif k.startswith("unity_"):
                    v["m_Texture"] = make_pptr(0, 0)
            # Copy key floats
            flt_map = dict(nt["m_SavedProperties"]["m_Floats"])
            for fk in ("alphaCutoff", "metallicFactor", "roughnessFactor", "normalTexture_scale", "occlusionTexture_strength"):
                if fk in src_flts:
                    flt_map[fk] = float(src_flts[fk])
            cull = int(round(src_flts.get("_CullMode", 2.0)))
            flt_map["_Cull"] = float(cull)
            flt_map["_BUILTIN_CullMode"] = float(cull)
            if is_cutout:
                flt_map["_AlphaClip"] = 1.0
                flt_map["_BUILTIN_AlphaClip"] = 1.0
            nt["m_SavedProperties"]["m_Floats"] = [[k, v] for k, v in flt_map.items()]
            col_map = dict(nt["m_SavedProperties"]["m_Colors"])
            for ck in ("baseColorFactor", "emissiveFactor"):
                if ck in src_cols:
                    col_map[ck] = src_cols[ck]
            nt["m_SavedProperties"]["m_Colors"] = [[k, v] for k, v in col_map.items()]
        elif sh_name in ("NineDragons/TreeCutout", "NineDragons/TreeLeaf"):
            nt = copy.deepcopy(mat_templates["speedtree"])
            nt["m_Name"] = stt.get("m_Name", f"tree_{m_pid}")
            nt["m_Shader"] = make_pptr(shared_mats_fid, SH_SPEEDTREE)
            main_pptr = copy_tex_entry("_MainTex")
            nt["m_SavedProperties"]["m_TexEnvs"] = [[
                "_MainTex",
                {"m_Texture": main_pptr, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}},
            ]]
            cutoff = float(src_flts.get("_Cutoff", 0.33 if "Leaf" in sh_name else 0.0))
            if sh_name == "NineDragons/TreeLeaf" and cutoff < 0.05:
                cutoff = 0.33
            nt["m_SavedProperties"]["m_Floats"] = [
                ["_Billboard", 0.0],
                ["_Cull", 0.0],
                ["_Cutoff", cutoff],
            ]
        elif sh_name == "NineDragons/Water9D":
            nt = copy.deepcopy(mat_templates["water"])
            nt["m_Name"] = stt.get("m_Name", f"water_{m_pid}")
            nt["m_Shader"] = make_pptr(shared_mats_fid, SH_WATER)
            base_pptr = copy_tex_entry("_BaseTex")
            bump_pptr = copy_tex_entry("_BumpMap")
            for k, v in nt["m_SavedProperties"]["m_TexEnvs"]:
                if k == "_Bump" and bump_pptr["m_PathID"]:
                    v["m_Texture"] = bump_pptr
                elif k.startswith("_Water") and base_pptr["m_PathID"]:
                    v["m_Texture"] = base_pptr
        else:
            nt = copy.deepcopy(mat_templates["static"])
            nt["m_Name"] = stt.get("m_Name", f"static_{m_pid}")
            nt["m_Shader"] = make_pptr(shared_mats_fid, SH_STATIC)
            main_pptr = copy_tex_entry("_MainTex")
            if main_pptr["m_PathID"] == 0 and src_texs:
                first_k = next(iter(src_texs))
                main_pptr = copy_tex_entry(first_k)
            nt["m_SavedProperties"]["m_TexEnvs"] = [
                ["_LightMap", {"m_Texture": make_pptr(0, 0), "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}}],
                ["_MainTex", {"m_Texture": main_pptr, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}}],
            ]
            flt_map = dict(nt["m_SavedProperties"]["m_Floats"])
            flt_map["_UseLightMap"] = 0.0
            nt["m_SavedProperties"]["m_Floats"] = [[k, v] for k, v in flt_map.items()]

        new_pid = alloc_sh.clone_object_tree(ClassIDType.Material, nt)
        mat_map[m_pid] = new_pid
        return new_pid

    grafted_counts = {"go": 0, "mf": 0, "mr": 0, "bc": 0}

    def graft_subtree(src_tf_pid: int, new_father_pid: int, strip_layer_override=None) -> int:
        stf = sc_s.objects[src_tf_pid].read_typetree()
        sgo = sc_s.objects[stf["m_GameObject"]["m_PathID"]].read_typetree()

        new_go_pid = alloc_sc.alloc_id()
        new_tf_pid = alloc_sc.alloc_id()
        new_comps = [{"component": make_pptr(0, new_tf_pid)}]

        for comp in sgo["m_Component"]:
            co = sc_s.objects[comp["component"]["m_PathID"]]
            if co.type == ClassIDType.MeshFilter:
                ct = co.read_typetree()
                mp = ct["m_Mesh"]
                # NOTE: in source sc_s, external index 1 is src sh_s (BuildPlayer-...sharedAssets)
                # m_FileID==1 -> sh_s; m_FileID==0 -> sc_s
                if mp["m_FileID"] in (0, 1) and mp["m_PathID"]:
                    src_f = 1 if mp["m_FileID"] == 1 else 0
                    ct["m_Mesh"] = make_pptr(1, copy_mesh(src_f, mp["m_PathID"]))
                else:
                    ct["m_Mesh"] = make_pptr(0, 0)
                ct["m_GameObject"] = make_pptr(0, new_go_pid)
                cpid = alloc_sc.clone_object_tree(ClassIDType.MeshFilter, ct)
                new_comps.append({"component": make_pptr(0, cpid)})
                grafted_counts["mf"] += 1
            elif co.type == ClassIDType.MeshRenderer:
                ct = co.read_typetree()
                ct["m_GameObject"] = make_pptr(0, new_go_pid)
                new_mats = []
                for mp in ct.get("m_Materials", []):
                    if mp["m_FileID"] == 1 and mp["m_PathID"]:
                        new_mats.append(make_pptr(1, remap_mat(0, mp["m_PathID"])))
                    else:
                        new_mats.append(make_pptr(0, 0))
                ct["m_Materials"] = new_mats
                # Clear lightmap / probe references
                ct["m_LightmapIndex"] = 65535
                ct["m_LightmapIndexDynamic"] = 65535
                ct["m_ProbeAnchor"] = make_pptr(0, 0)
                ct["m_LightProbeVolumeOverride"] = make_pptr(0, 0)
                cpid = alloc_sc.clone_object_tree(ClassIDType.MeshRenderer, ct)
                new_comps.append({"component": make_pptr(0, cpid)})
                grafted_counts["mr"] += 1
            elif co.type == ClassIDType.BoxCollider:
                ct = co.read_typetree()
                ct["m_GameObject"] = make_pptr(0, new_go_pid)
                ct["m_Material"] = make_pptr(0, 0)
                cpid = alloc_sc.clone_object_tree(ClassIDType.BoxCollider, ct)
                new_comps.append({"component": make_pptr(0, cpid)})
                grafted_counts["bc"] += 1

        new_child_pids = []
        for ch in stf["m_Children"]:
            new_child_pids.append(graft_subtree(ch["m_PathID"], new_tf_pid, strip_layer_override))

        stf["m_GameObject"] = make_pptr(0, new_go_pid)
        stf["m_Father"] = make_pptr(0, new_father_pid)
        stf["m_Children"] = [make_pptr(0, cid) for cid in new_child_pids]
        alloc_sc.clone_object_tree(ClassIDType.Transform, stf, forced_pid=new_tf_pid)

        sgo["m_Component"] = new_comps
        sgo["m_Tag"] = 0
        if strip_layer_override is not None:
            sgo["m_Layer"] = strip_layer_override
        alloc_sc.clone_object_tree(ClassIDType.GameObject, sgo, forced_pid=new_go_pid)
        grafted_counts["go"] += 1
        return new_tf_pid

    # Statics, Trees, OBB, Water root grafting (src_groups already extracted above)

    statics_go, statics_tf, statics_tf_tt = create_empty_root(f"{scene_prefix}_Statics_103", layer=0)
    for ch in src_groups["X3D_Root"]["m_Children"]:
        ctf = sc_s.objects[ch["m_PathID"]].read_typetree()
        cgo = sc_s.objects[ctf["m_GameObject"]["m_PathID"]].read_typetree()
        if cgo["m_Name"] == "terrain":
            continue
        statics_tf_tt["m_Children"].append(make_pptr(0, graft_subtree(ch["m_PathID"], statics_tf, strip_layer_override=0)))
    sc_d.objects[statics_tf].save_typetree(statics_tf_tt)

    trees_go, trees_tf, trees_tf_tt = create_empty_root(f"{scene_prefix}_Trees_103", layer=0)
    if "Trees" in src_groups:
        for ch in src_groups["Trees"]["m_Children"]:
            trees_tf_tt["m_Children"].append(make_pptr(0, graft_subtree(ch["m_PathID"], trees_tf, strip_layer_override=0)))
    sc_d.objects[trees_tf].save_typetree(trees_tf_tt)

    obb_go, obb_tf, obb_tf_tt = create_empty_root(f"{scene_prefix}_OBB_103", layer=0)
    if "OBB" in src_groups:
        for ch in src_groups["OBB"]["m_Children"]:
            obb_tf_tt["m_Children"].append(make_pptr(0, graft_subtree(ch["m_PathID"], obb_tf, strip_layer_override=0)))
    sc_d.objects[obb_tf].save_typetree(obb_tf_tt)

    water_root = find_root_go(sc_s, "Water")
    water_go, water_tf, water_tf_tt = create_empty_root(f"{scene_prefix}_Water_103", layer=4)
    if water_root:
        for ch in water_root[3]["m_Children"]:
            water_tf_tt["m_Children"].append(make_pptr(0, graft_subtree(ch["m_PathID"], water_tf, strip_layer_override=4)))
    sc_d.objects[water_tf].save_typetree(water_tf_tt)

    print(
        f"      Grafted GOs={grafted_counts['go']} MeshFilter={grafted_counts['mf']} MeshRenderer={grafted_counts['mr']} "
        f"BoxCollider={grafted_counts['bc']} (uniq Meshes={len(mesh_map)}, Mats={len(mat_map)}, Texs={len(tex_map)})"
    )

    # [5/6] Update PreloadData, AssetBundle, subfile names & externals, then save
    print("[5/6] Updating PreloadData, AssetBundle metadata & saving chunked LZ4HC bundle...")
    preload_obj = sh_d.objects[1]
    pt = preload_obj.read_typetree()
    clean_assets = []
    for ref in pt["m_Assets"]:
        fid, pid = ref["m_FileID"], ref["m_PathID"]
        if fid == 0:
            if pid in sh_d.objects:
                clean_assets.append(ref)
        else:
            clean_assets.append(ref)
    pt["m_Assets"] = clean_assets
    preload_obj.save_typetree(pt)

    ab_obj = sh_d.objects[2]
    abt = ab_obj.read_typetree()
    abt["m_Name"] = args.bundle_name
    scene_asset_path = f"Assets/9D/Scenes/{args.scene_name}.unity"
    abt["m_Container"] = [
        [scene_asset_path, {"preloadIndex": 0, "preloadSize": 0, "asset": make_pptr(0, 0)}]
    ]
    ab_obj.save_typetree(abt)

    new_sh_name = f"BuildPlayer-{args.scene_name}.sharedAssets"
    new_sc_name = f"BuildPlayer-{args.scene_name}"
    sc_d.externals[0].path = f"archive:/{new_sc_name}/{new_sh_name}"

    # Ensure strictly ascending signed int64 PathID order for Unity's std::lower_bound
    sh_d.objects = dict(sorted(sh_d.objects.items(), key=lambda kv: kv[0]))
    sc_d.objects = dict(sorted(sc_d.objects.items(), key=lambda kv: kv[0]))

    bf_d.files[new_sh_name] = bf_d.files.pop(sh_d_name)
    bf_d.files[new_sc_name] = bf_d.files.pop(sc_d_name)
    bf_d.files[new_sh_name].name = new_sh_name
    bf_d.files[new_sc_name].name = new_sc_name

    n_blocks, raw_total = save_unityfs_chunked_lz4hc(bf_d, out_path)

    # [6/6] Post-cook validator
    print("[6/6] Validating saved bundle...")
    with open(out_path, "rb") as fp:
        hdr = fp.read(64)
    hi = hdr.index(b"\x00") + 1 + 4
    hi = hdr.index(b"\x00", hi) + 1
    hi = hdr.index(b"\x00", hi) + 1
    _, _, _, v_flags = struct.unpack(">QIII", hdr[hi : hi + 20])
    assert v_flags == 0x243, f"Expected UnityFS flags=0x243, got {hex(v_flags)}"
    assert n_blocks > 1, f"Expected chunked blocks (>1), got {n_blocks}"

    v_env = UnityPy.load(out_path)
    v_bf = list(v_env.files.values())[0]
    assert set(v_bf.files.keys()) == {new_sh_name, new_sc_name}, f"Bad subfiles: {v_bf.files.keys()}"
    v_sh = v_bf.files[new_sh_name]
    v_sc = v_bf.files[new_sc_name]

    sh_pids = list(v_sh.objects.keys())
    sc_pids = list(v_sc.objects.keys())
    assert sh_pids == sorted(sh_pids), "v_sh.objects not sorted ascending by path_id!"
    assert sc_pids == sorted(sc_pids), "v_sc.objects not sorted ascending by path_id!"

    v_pt = v_sh.objects[1].read_typetree()
    assert any(a["m_FileID"] == 1 and a["m_PathID"] == 10001 for a in v_pt["m_Assets"]), (
        "PreloadData missing Library/unity default resources (fid=1, pid=10001)"
    )
    dangling_pt0 = [a["m_PathID"] for a in v_pt["m_Assets"] if a["m_FileID"] == 0 and a["m_PathID"] not in v_sh.objects]
    assert not dangling_pt0, f"Dangling fid=0 in PreloadData: {dangling_pt0[:10]}"

    v_abt = v_sh.objects[2].read_typetree()
    assert v_abt["m_Name"] == args.bundle_name
    assert v_abt["m_Container"][0][0] == scene_asset_path
    assert v_sc.externals[0].path == f"archive:/{new_sc_name}/{new_sh_name}"

    for ext in list(v_sh.externals) + list(v_sc.externals):
        assert COMMON_CAB_103 not in ext.path, f"Leaked 103 common CAB in {ext.path}"

    # Verify zero dangling internal m_PathIDs (fid=0 in sc -> v_sc; fid=1 in sc -> v_sh; fid=0 in sh -> v_sh)
    bad_sc_0 = set()
    bad_sc_1 = set()
    for o in v_sc.objects.values():
        scan_pptr_refs(o.read_typetree(), {0}, bad_sc_0)
        scan_pptr_refs(o.read_typetree(), {1}, bad_sc_1)
    dangling_sc0 = bad_sc_0 - set(v_sc.objects.keys())
    dangling_sc1 = bad_sc_1 - set(v_sh.objects.keys())
    assert not dangling_sc0, f"Dangling fid=0 in scene: {list(dangling_sc0)[:10]}"
    assert not dangling_sc1, f"Dangling fid=1 in scene: {list(dangling_sc1)[:10]}"

    bad_sh_0 = set()
    for o in v_sh.objects.values():
        if o.type in (ClassIDType.PreloadData, ClassIDType.AssetBundle):
            continue
        scan_pptr_refs(o.read_typetree(), {0}, bad_sh_0)
    dangling_sh0 = bad_sh_0 - set(v_sh.objects.keys())
    assert not dangling_sh0, f"Dangling fid=0 in sharedAssets: {list(dangling_sh0)[:10]}"

    # Check every Material points to valid URP shader in externals (remapped mats -> shared_mats_fid)
    mat_cnt = 0
    remapped_pids = set(mat_map.values())
    for o in v_sh.objects.values():
        if o.type == ClassIDType.Material:
            mat_cnt += 1
            tt = o.read_typetree()
            sfid = tt["m_Shader"]["m_FileID"]
            if o.path_id in remapped_pids:
                assert sfid == shared_mats_fid, f"Remapped mat {tt['m_Name']} bad shader fid {tt['m_Shader']}"
            else:
                assert 1 <= sfid <= len(v_sh.externals), f"Mat {tt['m_Name']} bad shader fid {tt['m_Shader']}"

    # Verify TerrainData MinMaxPatchHeights matches spawn patch height
    v_td = next(o.read_typetree() for o in v_sh.objects.values() if o.type == ClassIDType.TerrainData)
    v_hm = v_td["m_Heightmap"]
    vN = t_meta["N"]
    vgrid = t_meta["grid_max"]
    six_v = max(0, min(vN - 2, int(round((sx - t_meta["x_min"]) / t_meta["cell"]))))
    siz_v = max(0, min(vN - 2, int(round((sz - t_meta["z_min"]) / t_meta["cell"]))))
    sp_idx = (siz_v // 16) * vgrid + (six_v // 16)
    sp_mm_min = v_hm["m_MinMaxPatchHeights"][sp_idx * 2]
    sp_mm_max = v_hm["m_MinMaxPatchHeights"][sp_idx * 2 + 1]
    sp_h_val = v_hm["m_Heights"][siz_v * vN + six_v] / 32766.0
    assert sp_mm_min - 1e-4 <= sp_h_val <= sp_mm_max + 1e-4, (
        f"Spawn height {sp_h_val} outside m_MinMaxPatchHeights [{sp_mm_min}, {sp_mm_max}]"
    )

    sz = os.path.getsize(out_path)
    md5 = hashlib.md5(open(out_path, "rb").read()).hexdigest()
    print(
        f"VALIDATED OK: {out_path}\n"
        f"  size={sz:,d} B ({sz/(1024*1024):.2f} MiB) | raw={raw_total:,d} B | blocks={n_blocks} (flags=0x243) | md5={md5}\n"
        f"  scene_objs={len(v_sc.objects)} | shared_objs={len(v_sh.objects)} | materials={mat_cnt}\n"
        f"  spawn=({sx:.1f}, {ground_y + 0.5:.2f}, {args.spawn[1]:.1f})"
    )


if __name__ == "__main__":
    main()
