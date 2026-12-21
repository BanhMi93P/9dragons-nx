#!/usr/bin/env python3
"""Pre-render 2D model preview thumbnails for Weapons, Clothes, and Gear Sets
from 9Dragons Unity AssetBundles and pack them into NDPV v1 (previews.bin).

Usage:
  python tools/render_item_previews.py --proto <out_png> [--no-vflip]
  python tools/render_item_previews.py --build [--out <previews.bin>] [--no-vflip]
"""

import argparse
import json
import math
import os
import re
import struct
import sys
import time
import zipfile
import zlib
from collections import defaultdict

import numpy as np
from numba import njit
from PIL import Image, ImageDraw
import texture2ddecoder
import UnityPy

ROOT = r"g:\!Project\!port\9dragons"
PACKS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
APK_PATH = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
ROMFS_DIR = os.path.join(ROOT, "work", "savemod_nx", "romfs")
ITEMS_TSV = os.path.join(ROMFS_DIR, "items_vi.tsv")
SETS_TSV = os.path.join(ROMFS_DIR, "sets_vi.tsv")
DEFAULT_OUT = os.path.join(ROMFS_DIR, "previews.bin")

OUT_W = 144
OUT_H = 192
SSAA = 2
RW = OUT_W * SSAA
RH = OUT_H * SSAA

# Studio backdrop gradient (#121720 top -> #1B2332 bottom)
BG_TOP = np.array([18.0, 23.0, 32.0], dtype=np.float32)
BG_BOT = np.array([27.0, 35.0, 50.0], dtype=np.float32)

# Unity VertexAttributeFormat byte sizes
ATTR_FMT_SIZE = {
    0: 4,   # Float32
    1: 2,   # Float16
    2: 1,   # UNorm8
    3: 1,   # SNorm8
    4: 2,   # UNorm16
    5: 2,   # SNorm16
    6: 1,   # UInt8
    7: 1,   # SInt8
    8: 2,   # UInt16
    9: 2,   # SInt16
    10: 4,  # UInt32
    11: 4,  # SInt32
}

CAB_RE = re.compile(r"(cab-[0-9a-f]{32})", re.IGNORECASE)

KIND_WEAPON = 1
KIND_CLOTHES = 2
KIND_SET = 3


def extract_cab(path_str: str) -> str:
    m = CAB_RE.search(path_str or "")
    return m.group(1).lower() if m else ""


def get_text_asset_from_apk(z: zipfile.ZipFile, entry: str) -> str:
    env = UnityPy.load(z.read("assets/bin/Data/" + entry))
    for o in env.objects:
        if o.type.name == "TextAsset":
            s = o.read().m_Script
            return s if isinstance(s, str) else bytes(s).decode("utf-8", "replace")
    raise RuntimeError(f"TextAsset not found in {entry}")


def quat_to_mat4(qx, qy, qz, qw, px, py, pz, sx, sy, sz) -> np.ndarray:
    n = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    if n > 1e-8:
        qx, qy, qz, qw = qx / n, qy / n, qz / n, qw / n
    else:
        qx, qy, qz, qw = 0.0, 0.0, 0.0, 1.0
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    m = np.eye(4, dtype=np.float32)
    m[0, 0] = (1.0 - 2.0 * (yy + zz)) * sx
    m[0, 1] = (2.0 * (xy - wz)) * sy
    m[0, 2] = (2.0 * (xz + wy)) * sz
    m[1, 0] = (2.0 * (xy + wz)) * sx
    m[1, 1] = (1.0 - 2.0 * (xx + zz)) * sy
    m[1, 2] = (2.0 * (yz - wx)) * sz
    m[2, 0] = (2.0 * (xz - wy)) * sx
    m[2, 1] = (2.0 * (yz + wx)) * sy
    m[2, 2] = (1.0 - 2.0 * (xx + yy)) * sz
    m[0, 3] = px
    m[1, 3] = py
    m[2, 3] = pz
    return m


def make_gradient_bg(w: int, h: int) -> np.ndarray:
    t = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    row = BG_TOP[None, :] * (1.0 - t) + BG_BOT[None, :] * t
    img = np.broadcast_to(row[:, None, :], (h, w, 3)).copy()
    # Add a very subtle radial studio spotlight behind center
    yy = np.linspace(-1.0, 1.0, h, dtype=np.float32)[:, None]
    xx = np.linspace(-1.0, 1.0, w, dtype=np.float32)[None, :]
    r2 = xx * xx * 1.1 + (yy - 0.05) * (yy - 0.05) * 0.85
    glow = np.exp(-r2 * 2.2) * 14.0
    img[:, :, 0] += glow * 0.85
    img[:, :, 1] += glow * 0.95
    img[:, :, 2] += glow * 1.15
    return np.clip(img, 0.0, 255.0).astype(np.float32)


def make_look_at(eye: np.ndarray, target: np.ndarray, up: np.ndarray) -> tuple:
    fwd = target - eye
    fl = np.linalg.norm(fwd)
    if fl < 1e-8:
        fwd = np.array([0.0, 0.0, 1.0], dtype=np.float32)
    else:
        fwd = fwd / fl
    right = np.cross(fwd, up)
    rl = np.linalg.norm(right)
    if rl < 1e-8:
        right = np.array([1.0, 0.0, 0.0], dtype=np.float32)
    else:
        right = right / rl
    cam_up = np.cross(right, fwd)
    return right.astype(np.float32), cam_up.astype(np.float32), fwd.astype(np.float32)


@njit(cache=True)
def _rasterize_submesh(
    color_buf,     # float32 (H, W, 3)
    z_buf,         # float32 (H, W)
    pos_w,         # float32 (V, 3) world positions
    nrm_w,         # float32 (V, 3) world normals (unit)
    uv,            # float32 (V, 2)
    indices,       # int32 (T, 3)
    tex,           # uint8 (TH, TW, 4)
    tint_r, tint_g, tint_b, tint_a,
    cam_eye_x, cam_eye_y, cam_eye_z,
    right_x, right_y, right_z,
    up_x, up_y, up_z,
    fwd_x, fwd_y, fwd_z,
    fx, fy, cx, cy,
    has_tex,
    use_cutout,
):
    H = color_buf.shape[0]
    W = color_buf.shape[1]
    TH = tex.shape[0]
    TW = tex.shape[1]
    nt = indices.shape[0]

    # 3-point studio lighting relative to camera basis (so every angle is well lit!)
    # Key: front-top-right
    lx0 = right_x * 0.50 + up_x * 0.62 - fwd_x * 0.60
    ly0 = right_y * 0.50 + up_y * 0.62 - fwd_y * 0.60
    lz0 = right_z * 0.50 + up_z * 0.62 - fwd_z * 0.60
    ll0 = math.sqrt(lx0 * lx0 + ly0 * ly0 + lz0 * lz0) + 1e-8
    lx0 /= ll0; ly0 /= ll0; lz0 /= ll0

    # Fill: front-left cool
    lx1 = -right_x * 0.72 + up_x * 0.22 - fwd_x * 0.66
    ly1 = -right_y * 0.72 + up_y * 0.22 - fwd_y * 0.66
    lz1 = -right_z * 0.72 + up_z * 0.22 - fwd_z * 0.66
    ll1 = math.sqrt(lx1 * lx1 + ly1 * ly1 + lz1 * lz1) + 1e-8
    lx1 /= ll1; ly1 /= ll1; lz1 /= ll1

    # Rim: back-top warm edge separation
    lx2 = -right_x * 0.25 + up_x * 0.45 + fwd_x * 0.86
    ly2 = -right_y * 0.25 + up_y * 0.45 + fwd_y * 0.86
    lz2 = -right_z * 0.25 + up_z * 0.45 + fwd_z * 0.86
    ll2 = math.sqrt(lx2 * lx2 + ly2 * ly2 + lz2 * lz2) + 1e-8
    lx2 /= ll2; ly2 /= ll2; lz2 /= ll2

    for t in range(nt):
        i0 = indices[t, 0]
        i1 = indices[t, 1]
        i2 = indices[t, 2]

        p0x = pos_w[i0, 0]; p0y = pos_w[i0, 1]; p0z = pos_w[i0, 2]
        p1x = pos_w[i1, 0]; p1y = pos_w[i1, 1]; p1z = pos_w[i1, 2]
        p2x = pos_w[i2, 0]; p2y = pos_w[i2, 1]; p2z = pos_w[i2, 2]

        d0x = p0x - cam_eye_x; d0y = p0y - cam_eye_y; d0z = p0z - cam_eye_z
        d1x = p1x - cam_eye_x; d1y = p1y - cam_eye_y; d1z = p1z - cam_eye_z
        d2x = p2x - cam_eye_x; d2y = p2y - cam_eye_y; d2z = p2z - cam_eye_z

        z0 = d0x * fwd_x + d0y * fwd_y + d0z * fwd_z
        z1 = d1x * fwd_x + d1y * fwd_y + d1z * fwd_z
        z2 = d2x * fwd_x + d2y * fwd_y + d2z * fwd_z

        if z0 <= 0.02 or z1 <= 0.02 or z2 <= 0.02:
            continue

        iz0 = 1.0 / z0
        iz1 = 1.0 / z1
        iz2 = 1.0 / z2

        x0 = (d0x * right_x + d0y * right_y + d0z * right_z) * iz0 * fx + cx
        y0 = -(d0x * up_x + d0y * up_y + d0z * up_z) * iz0 * fy + cy
        x1 = (d1x * right_x + d1y * right_y + d1z * right_z) * iz1 * fx + cx
        y1 = -(d1x * up_x + d1y * up_y + d1z * up_z) * iz1 * fy + cy
        x2 = (d2x * right_x + d2y * right_y + d2z * right_z) * iz2 * fx + cx
        y2 = -(d2x * up_x + d2y * up_y + d2z * up_z) * iz2 * fy + cy

        area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)
        if area > -1e-5 and area < 1e-5:
            continue
        inv_area = 1.0 / area

        minx = int(math.floor(min(x0, min(x1, x2))))
        maxx = int(math.ceil(max(x0, max(x1, x2))))
        miny = int(math.floor(min(y0, min(y1, y2))))
        maxy = int(math.ceil(max(y0, max(y1, y2))))

        if minx < 0: minx = 0
        if miny < 0: miny = 0
        if maxx >= W: maxx = W - 1
        if maxy >= H: maxy = H - 1
        if minx > maxx or miny > maxy:
            continue

        u0 = uv[i0, 0] * iz0; v0 = uv[i0, 1] * iz0
        u1 = uv[i1, 0] * iz1; v1 = uv[i1, 1] * iz1
        u2 = uv[i2, 0] * iz2; v2 = uv[i2, 1] * iz2

        n0x = nrm_w[i0, 0] * iz0; n0y = nrm_w[i0, 1] * iz0; n0z = nrm_w[i0, 2] * iz0
        n1x = nrm_w[i1, 0] * iz1; n1y = nrm_w[i1, 1] * iz1; n1z = nrm_w[i1, 2] * iz1
        n2x = nrm_w[i2, 0] * iz2; n2y = nrm_w[i2, 1] * iz2; n2z = nrm_w[i2, 2] * iz2

        # Geometric face normal sign check (two-sided lighting handles inward normals)
        for py in range(miny, maxy + 1):
            sy = py + 0.5
            for px in range(minx, maxx + 1):
                sx = px + 0.5
                w0 = ((x1 - sx) * (y2 - sy) - (y1 - sy) * (x2 - sx)) * inv_area
                w1 = ((x2 - sx) * (y0 - sy) - (y2 - sy) * (x0 - sx)) * inv_area
                w2 = 1.0 - w0 - w1
                if w0 < -1e-4 or w1 < -1e-4 or w2 < -1e-4:
                    continue

                iz = w0 * iz0 + w1 * iz1 + w2 * iz2
                if iz <= 0.0:
                    continue
                z = 1.0 / iz
                if z >= z_buf[py, px]:
                    continue

                if has_tex:
                    u = (w0 * u0 + w1 * u1 + w2 * u2) * z
                    v = (w0 * v0 + w1 * v1 + w2 * v2) * z
                    # Wrap UVs cleanly into [0, 1)
                    u = u - math.floor(u)
                    v = v - math.floor(v)
                    tx = u * (TW - 1)
                    ty = v * (TH - 1)
                    ix = int(tx)
                    iy = int(ty)
                    ix1 = (ix + 1) % TW
                    iy1 = (iy + 1) % TH
                    fx_t = tx - ix
                    fy_t = ty - iy

                    a00 = tex[iy, ix, 3]
                    a10 = tex[iy, ix1, 3]
                    a01 = tex[iy1, ix, 3]
                    a11 = tex[iy1, ix1, 3]
                    ta = ((a00 * (1.0 - fx_t) + a10 * fx_t) * (1.0 - fy_t) +
                          (a01 * (1.0 - fx_t) + a11 * fx_t) * fy_t) * tint_a
                    if use_cutout and ta < 90.0:
                        continue

                    r00 = tex[iy, ix, 0]; g00 = tex[iy, ix, 1]; b00 = tex[iy, ix, 2]
                    r10 = tex[iy, ix1, 0]; g10 = tex[iy, ix1, 1]; b10 = tex[iy, ix1, 2]
                    r01 = tex[iy1, ix, 0]; g01 = tex[iy1, ix, 1]; b01 = tex[iy1, ix, 2]
                    r11 = tex[iy1, ix1, 0]; g11 = tex[iy1, ix1, 1]; b11 = tex[iy1, ix1, 2]

                    cr = ((r00 * (1.0 - fx_t) + r10 * fx_t) * (1.0 - fy_t) +
                          (r01 * (1.0 - fx_t) + r11 * fx_t) * fy_t) * tint_r
                    cg = ((g00 * (1.0 - fx_t) + g10 * fx_t) * (1.0 - fy_t) +
                          (g01 * (1.0 - fx_t) + g11 * fx_t) * fy_t) * tint_g
                    cb = ((b00 * (1.0 - fx_t) + b10 * fx_t) * (1.0 - fy_t) +
                          (b01 * (1.0 - fx_t) + b11 * fx_t) * fy_t) * tint_b
                else:
                    cr = 205.0 * tint_r
                    cg = 205.0 * tint_g
                    cb = 205.0 * tint_b

                nx = (w0 * n0x + w1 * n1x + w2 * n2x) * z
                ny = (w0 * n0y + w1 * n1y + w2 * n2y) * z
                nz = (w0 * n0z + w1 * n1z + w2 * n2z) * z
                nl = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nl > 1e-6:
                    nx /= nl; ny /= nl; nz /= nl
                else:
                    nx = -fwd_x; ny = -fwd_y; nz = -fwd_z

                # Two-sided normal flip toward camera
                ndv = -(nx * fwd_x + ny * fwd_y + nz * fwd_z)
                if ndv < 0.0:
                    nx = -nx; ny = -ny; nz = -nz
                    ndv = -ndv

                # Hemisphere ambient + 3-point diffuse + mild rim
                hemi = 0.34 + 0.16 * (ny * 0.5 + 0.5)
                d0 = nx * lx0 + ny * ly0 + nz * lz0
                if d0 < 0.0: d0 = 0.0
                d1 = nx * lx1 + ny * ly1 + nz * lz1
                if d1 < 0.0: d1 = 0.0
                d2 = nx * lx2 + ny * ly2 + nz * lz2
                if d2 < 0.0: d2 = 0.0
                fres = 1.0 - ndv
                if fres < 0.0: fres = 0.0
                rim = fres * fres * (0.20 + 0.80 * d2) * 0.36

                lr = hemi + d0 * 0.72 + d1 * 0.38 * 0.94 + rim * 1.12
                lg = hemi + d0 * 0.70 + d1 * 0.38 * 0.97 + rim * 1.04
                lb = hemi + d0 * 0.67 + d1 * 0.38 * 1.08 + rim * 0.90

                # Soft shoulder highlight so white clothes/metal don't clip flat
                or_ = cr * lr
                og_ = cg * lg
                ob_ = cb * lb
                if or_ > 255.0: or_ = 255.0
                if og_ > 255.0: og_ = 255.0
                if ob_ > 255.0: ob_ = 255.0

                z_buf[py, px] = z
                color_buf[py, px, 0] = or_
                color_buf[py, px, 1] = og_
                color_buf[py, px, 2] = ob_


def decode_texture_rgba(tt: dict, ress_bytes: bytes | None) -> np.ndarray | None:
    w = int(tt.get("m_Width", 0))
    h = int(tt.get("m_Height", 0))
    fmt = int(tt.get("m_TextureFormat", 0))
    if w <= 0 or h <= 0:
        return None
    sd = tt.get("m_StreamData") or {}
    size = int(sd.get("size", 0))
    off = int(sd.get("offset", 0))
    if size > 0 and ress_bytes is not None:
        raw = bytes(ress_bytes[off : off + size])
    else:
        raw = bytes(tt.get("image data", b""))
    if not raw:
        return None

    if fmt in (50, 56):  # ASTC 6x6
        bgra = texture2ddecoder.decode_astc(raw, w, h, 6, 6)
        arr = np.frombuffer(bgra, dtype=np.uint8).reshape(h, w, 4)[:, :, [2, 1, 0, 3]].copy()
    elif fmt in (48, 54):  # ASTC 4x4
        bgra = texture2ddecoder.decode_astc(raw, w, h, 4, 4)
        arr = np.frombuffer(bgra, dtype=np.uint8).reshape(h, w, 4)[:, :, [2, 1, 0, 3]].copy()
    elif fmt in (52, 58):  # ASTC 8x8
        bgra = texture2ddecoder.decode_astc(raw, w, h, 8, 8)
        arr = np.frombuffer(bgra, dtype=np.uint8).reshape(h, w, 4)[:, :, [2, 1, 0, 3]].copy()
    elif fmt == 3:  # RGB24
        rgb = np.frombuffer(raw[: w * h * 3], dtype=np.uint8).reshape(h, w, 3)
        arr = np.empty((h, w, 4), dtype=np.uint8)
        arr[:, :, :3] = rgb
        arr[:, :, 3] = 255
    elif fmt == 4:  # RGBA32
        arr = np.frombuffer(raw[: w * h * 4], dtype=np.uint8).reshape(h, w, 4).copy()
    elif fmt == 5:  # ARGB32
        arr = np.frombuffer(raw[: w * h * 4], dtype=np.uint8).reshape(h, w, 4)[:, :, [1, 2, 3, 0]].copy()
    elif fmt == 7:  # RGB565
        v = np.frombuffer(raw[: w * h * 2], dtype="<u2").reshape(h, w)
        arr = np.empty((h, w, 4), dtype=np.uint8)
        r = ((v >> 11) & 0x1F).astype(np.uint8)
        g = ((v >> 5) & 0x3F).astype(np.uint8)
        b = (v & 0x1F).astype(np.uint8)
        arr[:, :, 0] = (r << 3) | (r >> 2)
        arr[:, :, 1] = (g << 2) | (g >> 4)
        arr[:, :, 2] = (b << 3) | (b >> 2)
        arr[:, :, 3] = 255
    elif fmt == 17:  # RGBAHalf
        hf = np.frombuffer(raw[: w * h * 8], dtype="<f2").reshape(h, w, 4).astype(np.float32)
        arr = np.clip(hf * 255.0, 0.0, 255.0).astype(np.uint8)
    else:
        return None
    return arr


def _reader_bytes(obj) -> bytes | None:
    if obj is None:
        return None
    if hasattr(obj, "bytes"):
        return obj.bytes
    if hasattr(obj, "view"):
        return bytes(obj.view)
    return None


class AssetStore:
    """Lazy-cached Unity bundle loader for weapons, player parts, materials, and textures."""

    def __init__(self, flip_v: bool = True):
        self.flip_v = flip_v
        self.bundles = {}          # bundle_name -> (env, sf_name, objs_by_pid, externals, ress_bytes)
        self.cab_to_bundle = {}    # cab_lower -> bundle_name
        self.part_index = {}       # stem_lower -> (bundle_name, container_name)
        self.weap_index = {}       # stem_lower -> container_name
        self.tex_cache = {}        # (bundle_name, path_id) -> np.ndarray | None
        self.mat_cache = {}        # (bundle_name, path_id) -> (tex_ref, tint, mat_name)
        self.mesh_cache = {}       # (bundle_name, path_id) -> (pos, nrm, uv, submeshes_idx)
        self._dummy_tex = np.full((1, 1, 4), 255, dtype=np.uint8)
        self._index_bundles()

    def _load_bundle(self, bn: str):
        if bn in self.bundles:
            return self.bundles[bn]
        bp = os.path.join(PACKS_DIR, bn)
        env = UnityPy.load(bp)
        sf_name = None
        externals = []
        ress_bytes = None
        for k, sf in env.file.files.items():
            if k.endswith(".resS"):
                ress_bytes = _reader_bytes(sf)
            elif hasattr(sf, "externals"):
                sf_name = k.lower()
                externals = [extract_cab(x.path) for x in sf.externals]
        objs = {o.path_id: o for o in env.objects}
        entry = (env, sf_name, objs, externals, ress_bytes)
        self.bundles[bn] = entry
        if sf_name:
            self.cab_to_bundle[sf_name] = bn
        return entry

    def _index_bundles(self):
        t0 = time.time()
        # Load core geometry bundles (including Awaken addon bundles data_parts_2, data_res_weapons_1, etc.)
        weap_bns = sorted(f for f in os.listdir(PACKS_DIR) if f.startswith("data_res_weapons_") and f.endswith(".bundle"))
        part_bns = sorted(f for f in os.listdir(PACKS_DIR) if f.startswith("data_parts_") and f.endswith(".bundle"))
        for bn in weap_bns + part_bns:
            _, _, objs, _, _ = self._load_bundle(bn)
            ab = next(o.read_typetree() for o in objs.values() if o.type.name == "AssetBundle")
            for cname, _ in ab["m_Container"]:
                if bn.startswith("data_res_weapons_"):
                    stem = os.path.basename(cname).lower()
                    self.weap_index[stem] = (bn, cname)
                else:
                    stem = os.path.splitext(os.path.basename(cname))[0].lower()
                    self.part_index[stem] = (bn, cname)

        # Register CAB names of shared_env_*, shared_mats_0, shared_chars_*
        shared_names = ["shared_mats_0.bundle"]
        shared_names += [f"shared_env_{i}.bundle" for i in range(8)]
        shared_names += [f"shared_chars_{i}.bundle" for i in range(8)]
        for bn in shared_names:
            if os.path.isfile(os.path.join(PACKS_DIR, bn)):
                self._load_bundle(bn)
        print(f"Indexed bundles in {time.time()-t0:.2f}s: parts={len(self.part_index)}, weapons={len(self.weap_index)}, cabs={len(self.cab_to_bundle)}")

    def get_texture(self, bn: str, pid: int) -> np.ndarray | None:
        key = (bn, pid)
        if key in self.tex_cache:
            return self.tex_cache[key]
        _, _, objs, _, ress_bytes = self._load_bundle(bn)
        o = objs.get(pid)
        if o is None or o.type.name != "Texture2D":
            self.tex_cache[key] = None
            return None
        tt = o.read_typetree()
        rgba = decode_texture_rgba(tt, ress_bytes)
        if rgba is not None and self.flip_v:
            rgba = rgba[::-1].copy()
        self.tex_cache[key] = rgba
        return rgba

    def get_material(self, bn: str, pid: int):
        key = (bn, pid)
        if key in self.mat_cache:
            return self.mat_cache[key]
        _, _, objs, externals, _ = self._load_bundle(bn)
        o = objs.get(pid)
        if o is None or o.type.name != "Material":
            res = (None, (1.0, 1.0, 1.0, 1.0), "")
            self.mat_cache[key] = res
            return res
        tt = o.read_typetree()
        name = str(tt.get("m_Name", ""))
        sp = tt.get("m_SavedProperties") or {}
        tex_map = dict(sp.get("m_TexEnvs") or [])
        tex_info = tex_map.get("baseColorTexture") or tex_map.get("_MainTex")
        tex_ref = None
        if tex_info:
            ptr = tex_info.get("m_Texture") or {}
            fid = int(ptr.get("m_FileID", 0))
            tpid = int(ptr.get("m_PathID", 0))
            if tpid != 0:
                if fid == 0:
                    tex_ref = (bn, tpid)
                elif 0 < fid <= len(externals):
                    cab = externals[fid - 1]
                    tbn = self.cab_to_bundle.get(cab)
                    if tbn:
                        tex_ref = (tbn, tpid)
        col_map = dict(sp.get("m_Colors") or [])
        c = col_map.get("baseColorFactor") or col_map.get("_Color")
        if c:
            tint = (float(c.get("r", 1.0)), float(c.get("g", 1.0)), float(c.get("b", 1.0)), float(c.get("a", 1.0)))
        else:
            tint = (1.0, 1.0, 1.0, 1.0)
        res = (tex_ref, tint, name)
        self.mat_cache[key] = res
        return res

    def _compute_normals(self, pos: np.ndarray, sub_indices: list) -> np.ndarray:
        nrm = np.zeros_like(pos, dtype=np.float32)
        for idx in sub_indices:
            p0 = pos[idx[:, 0]]
            p1 = pos[idx[:, 1]]
            p2 = pos[idx[:, 2]]
            fn = np.cross(p1 - p0, p2 - p0)
            np.add.at(nrm, idx[:, 0], fn)
            np.add.at(nrm, idx[:, 1], fn)
            np.add.at(nrm, idx[:, 2], fn)
        nl = np.linalg.norm(nrm, axis=1, keepdims=True)
        nrm = np.where(nl > 1e-8, nrm / np.maximum(nl, 1e-8), np.array([0.0, 1.0, 0.0], dtype=np.float32))
        return nrm

    def get_mesh(self, bn: str, pid: int):
        key = (bn, pid)
        if key in self.mesh_cache:
            return self.mesh_cache[key]
        _, _, objs, _, _ = self._load_bundle(bn)
        o = objs.get(pid)
        if o is None or o.type.name != "Mesh":
            self.mesh_cache[key] = None
            return None
        tt = o.read_typetree()
        vd = tt.get("m_VertexData") or {}
        vcount = int(vd.get("m_VertexCount", 0))
        if vcount <= 0:
            self.mesh_cache[key] = None
            return None
        raw = bytes(vd.get("m_DataSize", b""))
        channels = vd.get("m_Channels") or []

        # Compute per-stream stride & 16-byte-aligned offsets
        stream_stride = {}
        for c in channels:
            dim = int(c.get("dimension", 0))
            if dim <= 0:
                continue
            st = int(c.get("stream", 0))
            off = int(c.get("offset", 0))
            fmt = int(c.get("format", 0))
            end = off + dim * ATTR_FMT_SIZE.get(fmt, 4)
            if end > stream_stride.get(st, 0):
                stream_stride[st] = end
        max_st = max(stream_stride.keys()) if stream_stride else 0
        stream_off = {}
        cur = 0
        for st in range(max_st + 1):
            stream_off[st] = cur
            sz = vcount * stream_stride.get(st, 0)
            cur += (sz + 15) & ~15

        def read_chan(ci: int, need_dim: int) -> np.ndarray | None:
            if ci >= len(channels):
                return None
            c = channels[ci]
            dim = int(c.get("dimension", 0))
            if dim < need_dim:
                return None
            st = int(c.get("stream", 0))
            off = int(c.get("offset", 0))
            fmt = int(c.get("format", 0))
            stride = stream_stride.get(st, 0)
            base = stream_off.get(st, 0)
            if fmt == 0:
                dtype = "<f4"
            elif fmt == 1:
                dtype = "<f2"
            else:
                return None
            item_sz = np.dtype(dtype).itemsize
            buf_end = base + vcount * stride
            if buf_end > len(raw):
                # Tolerate minor trailing padding mismatch
                buf_end = len(raw)
            blob = raw[base:buf_end]
            dt = np.dtype({"names": ["v"], "formats": [(dtype, need_dim)], "offsets": [off], "itemsize": stride})
            arr = np.frombuffer(blob, dtype=dt, count=vcount)["v"].astype(np.float32).copy()
            return arr

        pos = read_chan(0, 3)
        if pos is None:
            self.mesh_cache[key] = None
            return None
        nrm = read_chan(1, 3)
        uv = read_chan(4, 2)
        if uv is None:
            uv = np.zeros((vcount, 2), dtype=np.float32)

        idx_raw = bytes(tt.get("m_IndexBuffer", b""))
        bpi = 4 if int(tt.get("m_IndexFormat", 0)) == 1 else 2
        idx_all = np.frombuffer(idx_raw, dtype="<u4" if bpi == 4 else "<u2")

        sub_indices = []
        for sm in tt.get("m_SubMeshes") or []:
            fb = int(sm.get("firstByte", 0))
            cnt = int(sm.get("indexCount", 0))
            bv = int(sm.get("baseVertex", 0))
            s = idx_all[fb // bpi : fb // bpi + cnt].astype(np.int32) + bv
            s = s[: (len(s) // 3) * 3].reshape(-1, 3)
            if len(s) > 0:
                valid = (s >= 0).all(axis=1) & (s < vcount).all(axis=1)
                s = s[valid]
            sub_indices.append(s)

        if nrm is None or np.abs(nrm).sum() < 1e-3:
            nrm = self._compute_normals(pos, [s for s in sub_indices if len(s) > 0])

        res = (pos, nrm, uv, sub_indices)
        self.mesh_cache[key] = res
        return res

    def _find_container_root_go(self, bn: str, cname: str):
        _, _, objs, _, _ = self._load_bundle(bn)
        ab = next(o.read_typetree() for o in objs.values() if o.type.name == "AssetBundle")
        for cn, info in ab["m_Container"]:
            if cn == cname:
                pid = int(info["asset"]["m_PathID"])
                o = objs.get(pid)
                if o is not None and o.type.name == "GameObject":
                    return pid
        return None

    def _build_container_map(self, bn: str):
        attr = f"_cmap_{bn}"
        if hasattr(self, attr):
            return getattr(self, attr)
        _, _, objs, _, _ = self._load_bundle(bn)
        ab = next(o.read_typetree() for o in objs.values() if o.type.name == "AssetBundle")
        cmap = {}
        for cn, info in ab["m_Container"]:
            if cn in cmap:
                continue
            pid = int(info["asset"]["m_PathID"])
            o = objs.get(pid)
            if o is not None and o.type.name == "GameObject":
                cmap[cn] = pid
        setattr(self, attr, cmap)
        return cmap

    def load_prefab_draw_calls(self, bn: str, cname: str, apply_world_tf: bool = True):
        """Return list of draw dicts: {pos, nrm, uv, sub_indices, mats}."""
        cmap = self._build_container_map(bn)
        root_pid = cmap.get(cname)
        if root_pid is None:
            return []
        _, _, objs, _, _ = self._load_bundle(bn)
        draws = []

        def walk(go_pid: int, parent_m: np.ndarray):
            go_obj = objs.get(go_pid)
            if go_obj is None:
                return
            gt = go_obj.read_typetree()
            tf_tt = None
            mf_mesh = None
            mr_mats = None
            smr_mesh = None
            smr_mats = None
            for c in gt.get("m_Component") or []:
                cpid = int(c["component"]["m_PathID"])
                co = objs.get(cpid)
                if co is None:
                    continue
                tn = co.type.name
                if tn == "Transform":
                    tf_tt = co.read_typetree()
                elif tn == "MeshFilter":
                    mf = co.read_typetree()
                    mf_mesh = int((mf.get("m_Mesh") or {}).get("m_PathID", 0))
                elif tn == "MeshRenderer":
                    mr = co.read_typetree()
                    mr_mats = [int(m.get("m_PathID", 0)) for m in (mr.get("m_Materials") or [])]
                elif tn == "SkinnedMeshRenderer":
                    smr = co.read_typetree()
                    smr_mesh = int((smr.get("m_Mesh") or {}).get("m_PathID", 0))
                    smr_mats = [int(m.get("m_PathID", 0)) for m in (smr.get("m_Materials") or [])]

            if tf_tt is not None:
                lp = tf_tt["m_LocalPosition"]
                lr = tf_tt["m_LocalRotation"]
                ls = tf_tt["m_LocalScale"]
                lm = quat_to_mat4(
                    lr["x"], lr["y"], lr["z"], lr["w"],
                    lp["x"], lp["y"], lp["z"],
                    ls["x"], ls["y"], ls["z"],
                )
                wm = parent_m @ lm
            else:
                wm = parent_m

            def add_mesh(mpid: int, mat_pids: list, use_tf: bool):
                if mpid == 0:
                    return
                mesh = self.get_mesh(bn, mpid)
                if mesh is None:
                    return
                pos, nrm, uv, sub_indices = mesh
                if use_tf:
                    rot = wm[:3, :3]
                    pos_t = pos @ rot.T + wm[:3, 3]
                    try:
                        nmat = np.linalg.inv(rot).T
                    except np.linalg.LinAlgError:
                        nmat = rot
                    nrm_t = nrm @ nmat.T
                    nl = np.linalg.norm(nrm_t, axis=1, keepdims=True)
                    nrm_t = np.where(nl > 1e-8, nrm_t / np.maximum(nl, 1e-8), nrm_t)
                else:
                    pos_t = pos
                    nrm_t = nrm
                mats = [self.get_material(bn, mp) if mp else (None, (1, 1, 1, 1), "") for mp in (mat_pids or [])]
                draws.append({
                    "pos": pos_t.astype(np.float32),
                    "nrm": nrm_t.astype(np.float32),
                    "uv": uv.astype(np.float32),
                    "sub_indices": sub_indices,
                    "mats": mats,
                })

            if mf_mesh and mr_mats is not None:
                add_mesh(mf_mesh, mr_mats, apply_world_tf)
            elif smr_mesh and smr_mats is not None:
                # SkinnedMeshRenderer vertices in data_parts are in character root pose space
                add_mesh(smr_mesh, smr_mats, False)

            if tf_tt is not None:
                for ch in tf_tt.get("m_Children") or []:
                    cpid = int(ch["m_PathID"])
                    co = objs.get(cpid)
                    if co is not None:
                        cht = co.read_typetree()
                        walk(int(cht["m_GameObject"]["m_PathID"]), wm)

        walk(root_pid, np.eye(4, dtype=np.float32))
        return draws

    def load_part(self, stem: str):
        info = self.part_index.get(stem.lower())
        if not info:
            return []
        bn, cname = info
        return self.load_prefab_draw_calls(bn, cname, apply_world_tf=False)

    def load_weapon(self, stem: str):
        info = self.weap_index.get(stem.lower())
        if not info:
            return []
        bn, cname = info
        return self.load_prefab_draw_calls(bn, cname, apply_world_tf=True)

    def render_scene(self, items, eye, target, fov_y_deg=32.0, w=RW, h=RH) -> np.ndarray:
        """items: list of (draw_dict, allowed_submesh_set_or_None)."""
        color_buf = make_gradient_bg(w, h)
        z_buf = np.full((h, w), 1e9, dtype=np.float32)

        right, up, fwd = make_look_at(
            np.asarray(eye, dtype=np.float32),
            np.asarray(target, dtype=np.float32),
            np.array([0.0, 1.0, 0.0], dtype=np.float32),
        )
        fy = (h * 0.5) / math.tan(math.radians(fov_y_deg) * 0.5)
        fx = fy
        cx = w * 0.5
        cy = h * 0.5

        for d, allowed in items:
            pos = d["pos"]
            nrm = d["nrm"]
            uv = d["uv"]
            mats = d["mats"]
            for si, idx in enumerate(d["sub_indices"]):
                if len(idx) == 0:
                    continue
                if allowed is not None and si not in allowed:
                    continue
                tex_ref, tint, mname = mats[si] if si < len(mats) else (None, (1, 1, 1, 1), "")
                tex = None
                if tex_ref is not None:
                    tex = self.get_texture(tex_ref[0], tex_ref[1])
                has_tex = 1 if tex is not None else 0
                use_tex = tex if tex is not None else self._dummy_tex
                # Only enable alpha cutout for genuine hair/foliage/feather/wing cards.
                # 9Dragons stores a specular/gloss mask in diffuse alpha on body, armor, and
                # costume textures, so treating low alpha as cutout carves holes in solid cloth/skin!
                use_cutout = 0
                if has_tex:
                    ml = mname.lower()
                    if re.match(r"^h_\d", ml) or any(k in ml for k in ("hair", "feather", "leaf", "wing", "eyelash")):
                        if int(use_tex[::8, ::8, 3].min()) < 200:
                            use_cutout = 1
                _rasterize_submesh(
                    color_buf, z_buf,
                    pos, nrm, uv, idx, use_tex,
                    float(tint[0]), float(tint[1]), float(tint[2]), float(tint[3]),
                    float(eye[0]), float(eye[1]), float(eye[2]),
                    float(right[0]), float(right[1]), float(right[2]),
                    float(up[0]), float(up[1]), float(up[2]),
                    float(fwd[0]), float(fwd[1]), float(fwd[2]),
                    float(fx), float(fy), float(cx), float(cy),
                    has_tex, use_cutout,
                )
        img = Image.fromarray(np.clip(color_buf, 0.0, 255.0).astype(np.uint8), mode="RGB")
        if w != OUT_W or h != OUT_H:
            img = img.resize((OUT_W, OUT_H), Image.Resampling.LANCZOS)
        return np.asarray(img, dtype=np.uint8)


def fit_camera_for_box(pts: np.ndarray, yaw_deg: float, pitch_deg: float, fov_y_deg: float = 32.0, fill: float = 0.84):
    yaw = math.radians(yaw_deg)
    pitch = math.radians(pitch_deg)
    # Front of character is -Z
    cam_dir = np.array([
        math.sin(yaw) * math.cos(pitch),
        math.sin(pitch),
        -math.cos(yaw) * math.cos(pitch),
    ], dtype=np.float32)
    target = (pts.min(axis=0) + pts.max(axis=0)) * 0.5
    right, up, _ = make_look_at(target + cam_dir, target, np.array([0.0, 1.0, 0.0], dtype=np.float32))
    rel = pts - target[None, :]
    x_ext = np.abs(rel @ right).max()
    y_ext = np.abs(rel @ up).max()
    z_ext = np.abs(rel @ (-cam_dir)).max()
    tan_y = math.tan(math.radians(fov_y_deg) * 0.5)
    tan_x = tan_y * (OUT_W / OUT_H)
    dist_y = (y_ext / (tan_y * fill)) + z_ext
    dist_x = (x_ext / (tan_x * fill)) + z_ext
    dist = max(dist_x, dist_y, 0.2)
    eye = target + cam_dir * dist
    return eye, target


def render_weapon(store: AssetStore, stem: str) -> np.ndarray | None:
    draws = store.load_weapon(stem)
    if not draws:
        return None
    # Dual-wield / hand-attached weapons (e.g. sword + offhand, left + right gauntlets)
    # sit at +/-0.38m in character space with nothing crossing X=0. Keep one side only so
    # the weapon fills the thumbnail cleanly instead of zooming out over an empty gap.
    if len(draws) > 1:
        left = []
        right = []
        crosses_center = False
        for d in draws:
            xmin = float(d["pos"][:, 0].min())
            xmax = float(d["pos"][:, 0].max())
            if xmax < -0.08:
                left.append(d)
            elif xmin > 0.08:
                right.append(d)
            else:
                crosses_center = True
                break
        if not crosses_center and left and right:
            ltris = sum(sum(len(s) for s in d["sub_indices"]) for d in left)
            rtris = sum(sum(len(s) for s in d["sub_indices"]) for d in right)
            draws = right if rtris >= ltris else left

    all_pts = np.concatenate([d["pos"] for d in draws], axis=0)
    if len(all_pts) < 3:
        return None
    center = (all_pts.min(axis=0) + all_pts.max(axis=0)) * 0.5
    centered = all_pts - center[None, :]

    # PCA to orient longest axis cleanly at a 36-degree diagonal in the 144x192 portrait card
    try:
        _, _, vt = np.linalg.svd(centered, full_matrices=False)
        ax0 = vt[0]
        ax1 = vt[1]
        ax2 = np.cross(ax0, ax1)
    except np.linalg.LinAlgError:
        ax0 = np.array([0.0, 1.0, 0.0], dtype=np.float32)
        ax1 = np.array([1.0, 0.0, 0.0], dtype=np.float32)
        ax2 = np.array([0.0, 0.0, 1.0], dtype=np.float32)

    # Consistent handedness & point heavier/wider end? keep natural tip upward
    if np.linalg.det(np.vstack([ax0, ax1, ax2])) < 0:
        ax2 = -ax2

    # Rotate local weapon frame -> screen frame:
    # ax0 -> diagonal (+sin(36), +cos(36), 0)
    ang = math.radians(36.0)
    sa, ca = math.sin(ang), math.cos(ang)
    # 18 deg tilt around diagonal for 3D blade depth
    tilt = math.radians(18.0)
    ct, st = math.cos(tilt), math.sin(tilt)
    r_align = np.vstack([ax0, ax1, ax2]).astype(np.float32)
    r_diag = np.array([
        [ca, -sa, 0.0],
        [sa,  ca, 0.0],
        [0.0, 0.0, 1.0],
    ], dtype=np.float32)
    r_swap = np.array([
        [0.0, 1.0, 0.0],
        [1.0, 0.0, 0.0],
        [0.0, 0.0, -1.0],
    ], dtype=np.float32)
    r_tilt = np.array([
        [1.0, 0.0, 0.0],
        [0.0,  ct, -st],
        [0.0,  st,  ct],
    ], dtype=np.float32)
    # First map ax0->Y, ax1->X, then tilt around Y, then rotate 36 deg in XY plane
    rot = (r_diag @ r_swap @ r_tilt @ r_align).astype(np.float32)

    rot_draws = []
    pts_rot = []
    for d in draws:
        p = (d["pos"] - center[None, :]) @ rot.T
        n = d["nrm"] @ rot.T
        nl = np.linalg.norm(n, axis=1, keepdims=True)
        n = np.where(nl > 1e-8, n / np.maximum(nl, 1e-8), n)
        rot_draws.append(({
            "pos": p.astype(np.float32),
            "nrm": n.astype(np.float32),
            "uv": d["uv"],
            "sub_indices": d["sub_indices"],
            "mats": d["mats"],
        }, None))
        pts_rot.append(p)

    pts_cat = np.concatenate(pts_rot, axis=0)
    eye, target = fit_camera_for_box(pts_cat, yaw_deg=0.0, pitch_deg=4.0, fov_y_deg=30.0, fill=0.80)
    return store.render_scene(rot_draws, eye, target, fov_y_deg=30.0)


def costume_keeps_face(draws) -> bool:
    for d in draws:
        for m in d["mats"]:
            mn = m[2].lower()
            if "face" in mn:
                return False
    return True


def render_character(store: AssetStore, gender: str, parts_by_slot: dict, focus_part: str) -> np.ndarray | None:
    """gender: 'm' or 'w'. parts_by_slot: {slot_name: [stem, ...]}."""
    body_stem = "playerbody_female_base00" if gender == "w" else "playerbody_male_base00"
    body_draws = store.load_part(body_stem)
    if not body_draws:
        return None

    has_costume = bool(parts_by_slot.get("costume"))
    equipped_items = []
    if has_costume:
        costume_draws = []
        for stem in parts_by_slot["costume"]:
            costume_draws.extend(store.load_part(stem))
        if not costume_draws:
            return None
        hide_body = {1, 2, 3, 4, 5, 6, 7}
        if not costume_keeps_face(costume_draws):
            hide_body.add(0)
        keep_body = set(range(8)) - hide_body
        if keep_body:
            for d in body_draws:
                equipped_items.append((d, keep_body))
        for d in costume_draws:
            equipped_items.append((d, None))
    else:
        hide_body = set()
        if parts_by_slot.get("cap"):      hide_body.add(1)
        if parts_by_slot.get("upper"):    hide_body.add(2)
        if parts_by_slot.get("lower"):    hide_body.add(3)
        if parts_by_slot.get("hands"):    hide_body.update((4, 5))
        if parts_by_slot.get("feet"):     hide_body.update((6, 7))
        keep_body = set(range(8)) - hide_body
        for d in body_draws:
            equipped_items.append((d, keep_body))
        for slot in ("upper", "lower", "hands", "feet", "cap", "backpack"):
            for stem in parts_by_slot.get(slot, []):
                for d in store.load_part(stem):
                    equipped_items.append((d, None))

    # Camera framing by focus_part
    is_female = (gender == "w")
    h_scale = 0.945 if is_female else 1.0
    if focus_part == "cap":
        pts = np.array([[-0.18, 1.07 * h_scale, -0.17], [0.18, 1.39 * h_scale, 0.17]], dtype=np.float32)
        yaw, pitch, fill = 18.0, 4.0, 0.85
    elif focus_part == "feet":
        pts = np.array([[-0.20, -0.01, -0.20], [0.20, 0.34 * h_scale, 0.12]], dtype=np.float32)
        yaw, pitch, fill = 22.0, 12.0, 0.82
    elif focus_part == "backpack":
        pts = np.array([[-0.40, -0.02, -0.22], [0.40, 1.38 * h_scale, 0.28]], dtype=np.float32)
        yaw, pitch, fill = 152.0, 7.0, 0.88
    else:
        # Full body (sets, costumes, upper, lower, hands) — avoids awkward mid-torso/headless crops
        all_pts = np.concatenate([d["pos"] for d, _ in equipped_items], axis=0)
        y0 = max(-0.04, float(all_pts[:, 1].min()))
        y1 = max(1.26 * h_scale, float(all_pts[:, 1].max()))
        x_abs = min(0.62, max(0.40, float(np.abs(all_pts[:, 0]).max())))
        pts = np.array([[-x_abs, y0, -0.22], [x_abs, y1, 0.22]], dtype=np.float32)
        yaw, pitch, fill = 18.0, 6.0, 0.88

    eye, target = fit_camera_for_box(pts, yaw_deg=yaw, pitch_deg=pitch, fov_y_deg=32.0, fill=fill)
    return store.render_scene(equipped_items, eye, target, fov_y_deg=32.0)


def _load_text_asset_override_or_apk(z, guid: str) -> str:
    lp = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data", guid)
    if os.path.isfile(lp):
        ev = UnityPy.load(lp)
        for o in ev.objects:
            if o.type.name == "TextAsset":
                d = o.read()
                return d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8", "replace")
    return get_text_asset_from_apk(z, guid)


def load_mappings():
    with zipfile.ZipFile(APK_PATH) as z:
        vis = json.loads(_load_text_asset_override_or_apk(z, "8380fff4a1afdc24098db7b906603a38"))
        mod = json.loads(_load_text_asset_override_or_apk(z, "5b79ec29e7ce1b84db87babe70b17a12"))

    vis_by_key = {r["key"]: r for r in vis["rows"]}
    mod_by_key = {it["key"]: it for it in mod["items"]}

    items_meta = {}
    with open(ITEMS_TSV, encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\r\n").split("\t")
            if len(p) < 25:
                continue
            key = f"{p[0]}:{p[1]}"
            items_meta[key] = {
                "cat": p[0],
                "id": int(p[1]),
                "sub_vi": p[20],
                "name": p[21],
                "gender": int(p[24]) if p[24] else 0,
            }

    sets_list = []
    with open(SETS_TSV, encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\r\n").split("\t")
            if len(p) < 10:
                continue
            pieces = [sp.split(":")[0] + ":" + sp.split(":")[1] for sp in p[7].split(";") if ":" in sp]
            sets_list.append({
                "id": int(p[0]),
                "name": p[1],
                "gender": int(p[4]) if p[4] else 0,
                "pieces": pieces,
            })

    return vis_by_key, mod_by_key, items_meta, sets_list


def resolve_clothes_part(store: AssetStore, r: dict, prefer_gender: int = 0):
    m_list = [p.lower() for p in r.get("m", []) if p and p.lower() in store.part_index]
    w_list = [p.lower() for p in r.get("w", []) if p and p.lower() in store.part_index]
    m_ok = bool(r.get("mOk")) and len(m_list) > 0
    w_ok = bool(r.get("wOk")) and len(w_list) > 0
    if prefer_gender == 2 and w_list:
        res_g, res_list = "w", w_list
    elif prefer_gender == 1 and m_list:
        res_g, res_list = "m", m_list
    elif w_ok and not m_ok:
        res_g, res_list = "w", w_list
    elif m_ok:
        res_g, res_list = "m", m_list
    elif m_list:
        res_g, res_list = "m", m_list
    elif w_list:
        res_g, res_list = "w", w_list
    else:
        return None, []
    # Cap entries list 3 hairstyle variants (h1/h2/h3); pick the first only so they don't overlap.
    if r.get("part") == "cap" and len(res_list) > 1:
        res_list = res_list[:1]
    return res_g, res_list


def img_coverage(rgb: np.ndarray) -> tuple[float, float]:
    bg = make_gradient_bg(rgb.shape[1], rgb.shape[0])
    diff = np.abs(rgb.astype(np.float32) - bg).max(axis=2)
    mask = diff > 10.0
    cov = float(mask.mean())
    if not mask.any():
        return 0.0, 0.0
    ys, xs = np.where(mask)
    fill_h = (ys.max() - ys.min() + 1) / rgb.shape[0]
    return cov, float(fill_h)


def rgb_to_rgb565_le(rgb: np.ndarray) -> bytes:
    r = (rgb[:, :, 0] >> 3).astype(np.uint16)
    g = (rgb[:, :, 1] >> 2).astype(np.uint16)
    b = (rgb[:, :, 2] >> 3).astype(np.uint16)
    p = (r << 11) | (g << 5) | b
    return p.astype("<u2").tobytes()


def save_contact_sheet(cells: list[tuple[str, np.ndarray]], out_path: str, cols: int = 4):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    rows = (len(cells) + cols - 1) // cols
    pad = 8
    lbl_h = 24
    cw = OUT_W + pad
    ch = OUT_H + lbl_h + pad
    sheet = Image.new("RGB", (cols * cw + pad, rows * ch + pad), (10, 12, 16))
    draw = ImageDraw.Draw(sheet)
    for idx, (label, rgb) in enumerate(cells):
        r = idx // cols
        c = idx % cols
        x = pad + c * cw
        y = pad + r * ch
        sheet.paste(Image.fromarray(rgb, mode="RGB"), (x, y))
        cov, fh = img_coverage(rgb)
        txt = f"{label} ({cov*100:.0f}%/h{fh*100:.0f}%)"
        draw.text((x + 2, y + OUT_H + 4), txt[:26], fill=(235, 200, 110))
        print(f"  [{idx:02d}] {label:28s} cov={cov*100:5.1f}% h_fill={fh*100:5.1f}%")
    sheet.save(out_path)
    print(f"Saved contact sheet: {out_path} ({sheet.size[0]}x{sheet.size[1]})")


def run_proto(store: AssetStore, out_png: str):
    vis_by_key, mod_by_key, items_meta, sets_list = load_mappings()
    cells = []

    # 4 diverse weapons
    for wk in ["Weapon:1625", "Weapon:1", "Weapon:436", "Weapon:100"]:
        it = mod_by_key.get(wk)
        if not it:
            continue
        stem = it["model"].lower()
        if stem not in store.weap_index:
            stem = it["female"].lower()
        rgb = render_weapon(store, stem)
        if rgb is not None:
            cells.append((f"{wk} ({stem[-6:]})", rgb))

    # 8 diverse clothes
    picks = []
    want_parts = [("upper", 1), ("upper", 2), ("lower", 1), ("cap", 1), ("feet", 1), ("backpack", 1), ("costume", 1), ("costume", 2)]
    used_sigs = set()
    used_keys = set()
    for wp, wg in want_parts:
        for k, r in vis_by_key.items():
            if k in used_keys or r["part"] != wp:
                continue
            g, stems = resolve_clothes_part(store, r, wg)
            if not stems:
                continue
            if (wg == 2 and g != "w") or (wg == 1 and g != "m"):
                continue
            sig = (wp, g, tuple(stems))
            if sig in used_sigs:
                continue
            # Prefer non-default naked armor (not _00_)
            if any("_00_" in s for s in stems):
                continue
            used_keys.add(k)
            used_sigs.add(sig)
            picks.append((k, wp, g, stems))
            break
    for k, wp, g, stems in picks:
        rgb = render_character(store, g, {wp: stems}, wp)
        if rgb is not None:
            cells.append((f"{k} {wp}/{g}", rgb))

    # 4 diverse sets (2 distinct male, 2 distinct female)
    s_picks = []
    seen_set_sigs = set()
    for want_g in (1, 1, 2, 2):
        for st in sets_list:
            if st["id"] in [x[0] for x in s_picks]:
                continue
            if want_g == 2 and st["gender"] != 2:
                continue
            if want_g == 1 and st["gender"] == 2:
                continue
            pbs = {}
            for pk in st["pieces"]:
                r = vis_by_key.get(pk)
                if not r:
                    continue
                g, stems = resolve_clothes_part(store, r, 2 if want_g == 2 else 1)
                if stems:
                    pbs[r["part"]] = stems
            sig = (want_g, tuple(sorted((k, tuple(v)) for k, v in pbs.items())))
            if len(pbs) >= 3 and sig not in seen_set_sigs:
                seen_set_sigs.add(sig)
                s_picks.append((st["id"], "w" if want_g == 2 else "m", pbs))
                break
    for sid, g, pbs in s_picks:
        rgb = render_character(store, g, pbs, "costume")
        if rgb is not None:
            cells.append((f"Set:{sid} ({g}/{len(pbs)}p)", rgb))

    save_contact_sheet(cells, out_png, cols=4)


def run_build(store: AssetStore, out_bin: str, sample_png: str | None = None):
    t0 = time.time()
    vis_by_key, mod_by_key, items_meta, sets_list = load_mappings()

    sig_to_img_idx = {}
    blobs = []
    key_map = []  # (kind, item_id, img_idx)
    stats = defaultdict(int)
    cov_list = []

    def add_render(sig, render_fn, kind: int, item_id: int, label: str):
        if sig in sig_to_img_idx:
            idx = sig_to_img_idx[sig]
            key_map.append((kind, item_id, idx))
            stats[f"mapped_{kind}"] += 1
            return True
        rgb = render_fn()
        if rgb is None:
            stats[f"fail_{kind}"] += 1
            return False
        cov, _ = img_coverage(rgb)
        cov_list.append((label, cov, rgb))
        if cov < 0.01:
            stats[f"blank_{kind}"] += 1
            return False
        raw565 = rgb_to_rgb565_le(rgb)
        z = zlib.compress(raw565, level=9)
        idx = len(blobs)
        blobs.append(z)
        sig_to_img_idx[sig] = idx
        key_map.append((kind, item_id, idx))
        stats[f"uniq_{kind}"] += 1
        stats[f"mapped_{kind}"] += 1
        return True

    # 1. Weapons
    w_keys = sorted(
        (int(k.split(":")[1]), it)
        for k, it in mod_by_key.items()
        if k.startswith("Weapon:")
    )
    print(f"Rendering Weapons ({len(w_keys)} entries)...")
    for iid, it in w_keys:
        m = it.get("model", "").lower()
        f = it.get("female", "").lower()
        stem = m if m in store.weap_index else (f if f in store.weap_index else "")
        if not stem:
            stats["miss_1"] += 1
            continue
        add_render(("W", stem), lambda s=stem: render_weapon(store, s), KIND_WEAPON, iid, f"Weapon:{iid}")
    print(f"  Weapons done: uniq={stats['uniq_1']}, mapped={stats['mapped_1']}, fail={stats['fail_1']}, blank={stats['blank_1']}, miss={stats['miss_1']} ({time.time()-t0:.1f}s)")

    # 2. Clothes
    c_keys = sorted(
        (int(k.split(":")[1]), k, r)
        for k, r in vis_by_key.items()
        if k.startswith("Clothes:")
    )
    print(f"Rendering Clothes ({len(c_keys)} entries)...")
    for n, (iid, k, r) in enumerate(c_keys):
        pref_g = items_meta.get(k, {}).get("gender", 0)
        g, stems = resolve_clothes_part(store, r, pref_g)
        if not stems:
            stats["miss_2"] += 1
            continue
        slot = r["part"]
        sig = ("C", slot, g, tuple(stems))
        add_render(
            sig,
            lambda gg=g, sl=slot, st=stems: render_character(store, gg, {sl: st}, sl),
            KIND_CLOTHES, iid, f"Clothes:{iid}",
        )
        if (n + 1) % 300 == 0:
            print(f"    ...{n+1}/{len(c_keys)} ({len(blobs)} unique imgs, {time.time()-t0:.1f}s)")
    print(f"  Clothes done: uniq={stats['uniq_2']}, mapped={stats['mapped_2']}, fail={stats['fail_2']}, blank={stats['blank_2']}, miss={stats['miss_2']} ({time.time()-t0:.1f}s)")

    # 3. Sets
    print(f"Rendering Sets ({len(sets_list)} entries)...")
    for st in sets_list:
        pref_g = st["gender"]
        pbs = {}
        for pk in st["pieces"]:
            if not pk.startswith("Clothes:"):
                continue
            r = vis_by_key.get(pk)
            if not r:
                continue
            g, stems = resolve_clothes_part(store, r, pref_g)
            if stems:
                pbs[r["part"]] = (g, tuple(stems))
        if not pbs:
            stats["miss_3"] += 1
            continue
        g_use = "w" if pref_g == 2 else ("m" if pref_g == 1 else next(iter(pbs.values()))[0])
        pbs_clean = {sl: list(v[1]) for sl, v in pbs.items()}
        sig = ("S", g_use, tuple(sorted((sl, tuple(v)) for sl, v in pbs_clean.items())))
        add_render(
            sig,
            lambda gg=g_use, pb=pbs_clean: render_character(store, gg, pb, "costume"),
            KIND_SET, st["id"], f"Set:{st['id']}",
        )
    print(f"  Sets done: uniq={stats['uniq_3']}, mapped={stats['mapped_3']}, fail={stats['fail_3']}, blank={stats['blank_3']}, miss={stats['miss_3']} ({time.time()-t0:.1f}s)")

    # Sort key_map ascending by (kind, item_id) for binary search in C
    key_map.sort(key=lambda x: (x[0], x[1]))

    hdr_size = 16
    tbl_size = len(blobs) * 8
    map_size = len(key_map) * 8
    cur_off = hdr_size + tbl_size + map_size
    tbl = []
    for b in blobs:
        tbl.append((cur_off, len(b)))
        cur_off += len(b)

    os.makedirs(os.path.dirname(out_bin), exist_ok=True)
    with open(out_bin, "wb") as f:
        f.write(struct.pack("<4sIIHH", b"NDPV", len(blobs), len(key_map), OUT_W, OUT_H))
        for off, csz in tbl:
            f.write(struct.pack("<II", off, csz))
        for kind, iid, img_idx in key_map:
            f.write(struct.pack("<BBHi", kind, 0, img_idx, iid))
        for b in blobs:
            f.write(b)

    fsize = os.path.getsize(out_bin)
    avg_c = sum(x[1] for x in cov_list) / max(1, len(cov_list))
    min_c = min((x[1] for x in cov_list), default=0.0)
    print(f"\nPACKED {out_bin}")
    print(f"  size={fsize:,} B ({fsize/1024/1024:.2f} MB), unique_imgs={len(blobs)}, mappings={len(key_map)}")
    print(f"  coverage avg={avg_c*100:.1f}%, min={min_c*100:.1f}%, total_time={time.time()-t0:.1f}s")

    if sample_png and len(cov_list) >= 16:
        rng = np.random.default_rng(42)
        idxs = rng.choice(len(cov_list), size=16, replace=False)
        cells = [(cov_list[i][0], cov_list[i][2]) for i in idxs]
        save_contact_sheet(cells, sample_png, cols=4)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--proto", type=str, default=None, help="Output path for 16-cell prototype contact sheet")
    ap.add_argument("--build", action="store_true", help="Batch render all items and pack previews.bin")
    ap.add_argument("--out", type=str, default=DEFAULT_OUT, help="Output previews.bin path")
    ap.add_argument("--sample", type=str, default=None, help="Optional random 16-cell sample contact sheet after --build")
    ap.add_argument("--no-vflip", action="store_true", help="Disable vertical flip of decoded Texture2D")
    args = ap.parse_args()

    store = AssetStore(flip_v=not args.no_vflip)
    if args.proto:
        run_proto(store, args.proto)
    elif args.build:
        run_build(store, args.out, args.sample)
    else:
        ap.print_help()


if __name__ == "__main__":
    main()
