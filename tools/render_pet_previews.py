#!/usr/bin/env python3
"""
Pre-render 40 crisp 192x192 3D Pet portrait PNGs from output/9dragons_nx/data_pets.bundle
into output/9dragons_nx/data_pets_icons.bin (NDPI01 format).

Also saves a visual contact sheet to temp/pet_previews_sheet.png.
"""
import io
import math
import os
import struct
import sys
import time

import numpy as np
from PIL import Image
import UnityPy
from UnityPy.enums import ClassIDType

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_item_previews import (
    ATTR_FMT_SIZE,
    _rasterize_submesh,
    decode_texture_rgba,
    make_look_at,
    quat_to_mat4,
)

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PET_BUNDLE = os.path.join(ROOT, "output", "9dragons_nx", "data_pets.bundle")
PET_ANIM = os.path.join(ROOT, "output", "9dragons_nx", "data_pets_anim.bin")
OUT_ICONS = os.path.join(ROOT, "output", "9dragons_nx", "data_pets_icons.bin")
OUT_SHEET = os.path.join(ROOT, "temp", "pet_previews_sheet.png")
ART_DIR = r"C:\Users\Admin\.gemini\antigravity\brain\01ad6e1c-f203-4fa5-80d1-13cdbd699e60"
RAW_ICON_LINHTHU = os.path.join(ART_DIR, "icon_linhthu_raw_1797734902102.jpg")
RAW_ICON_DOGIAM = os.path.join(ART_DIR, "icon_dogiam_raw_1797734904750.jpg")
FINAL_ICON_LINHTHU = os.path.join(ROOT, "temp", "icon_linhthu_final.png")
FINAL_ICON_DOGIAM = os.path.join(ROOT, "temp", "icon_dogiam_final.png")


def build_circular_medallion(src_jpg: str, out_png: str, size: int = 128) -> bytes:
    """Crop the painted medallion from a black-backed JPG, apply anti-aliased RGBA circular mask, save PNG."""
    im = Image.open(src_jpg).convert("RGB")
    arr = np.asarray(im, dtype=np.float32)
    lum = arr.max(axis=2)
    # Find bounding box of non-black medallion pixels
    mask_fg = lum > 22.0
    ys, xs = np.where(mask_fg)
    if len(xs) < 100:
        raise RuntimeError(f"Could not locate circular medallion in {src_jpg}")
    x0, x1 = int(xs.min()), int(xs.max())
    y0, y1 = int(ys.min()), int(ys.max())
    cx = 0.5 * (x0 + x1)
    cy = 0.5 * (y0 + y1)
    rad = 0.5 * max(x1 - x0, y1 - y0)
    # Crop centered square tightly around medallion rim
    pad = rad * 1.03
    crop = im.crop((int(round(cx - pad)), int(round(cy - pad)), int(round(cx + pad)), int(round(cy + pad))))
    ss = size * 4
    crop = crop.resize((ss, ss), resample=Image.LANCZOS).convert("RGBA")
    carr = np.asarray(crop, dtype=np.float32)

    # Anti-aliased circular mask (soft feather right on outer bevel edge)
    yy, xx = np.mgrid[0:ss, 0:ss]
    d = np.sqrt((xx - (ss - 1) * 0.5) ** 2 + (yy - (ss - 1) * 0.5) ** 2) / (ss * 0.5)
    r_cut = 0.965
    alpha = np.clip((r_cut - d) / 0.018, 0.0, 1.0)
    carr[:, :, 3] = alpha * 255.0
    out_im = Image.fromarray(np.clip(carr, 0, 255).astype(np.uint8), mode="RGBA")
    out_im = out_im.resize((size, size), resample=Image.LANCZOS)
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    out_im.save(out_png, format="PNG", optimize=True)
    bio = io.BytesIO()
    out_im.save(bio, format="PNG", optimize=True)
    return bio.getvalue()

OUT_W = 192
OUT_H = 192
SSAA = 2
RW = OUT_W * SSAA
RH = OUT_H * SSAA

# Warm dark-lacquer 9Dragons backdrop (#140F0B -> #251B12) + subtle golden radial glow
BG_TOP = np.array([20.0, 15.0, 11.0], dtype=np.float32)
BG_BOT = np.array([37.0, 27.0, 18.0], dtype=np.float32)


def make_pet_bg(w: int, h: int) -> np.ndarray:
    t = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    row = BG_TOP[None, :] * (1.0 - t) + BG_BOT[None, :] * t
    img = np.broadcast_to(row[:, None, :], (h, w, 3)).copy()
    yy = np.linspace(-1.0, 1.0, h, dtype=np.float32)[:, None]
    xx = np.linspace(-1.0, 1.0, w, dtype=np.float32)[None, :]
    r2 = xx * xx * 1.15 + (yy - 0.04) * (yy - 0.04) * 0.95
    glow = np.exp(-r2 * 2.4) * 28.0
    img[:, :, 0] += glow * 1.15
    img[:, :, 1] += glow * 0.88
    img[:, :, 2] += glow * 0.42
    return np.clip(img, 0.0, 255.0).astype(np.float32)


def read_mesh_arrays(tt: dict):
    vd = tt.get("m_VertexData") or {}
    vcount = int(vd.get("m_VertexCount", 0))
    if vcount <= 0:
        return None
    raw = bytes(vd.get("m_DataSize", b""))
    channels = vd.get("m_Channels") or []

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

    def read_chan(ci: int, need_dim: int):
        if ci >= len(channels):
            return None
        c = channels[ci]
        if int(c.get("dimension", 0)) < need_dim:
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
        buf_end = min(len(raw), base + vcount * stride)
        dt = np.dtype({"names": ["v"], "formats": [(dtype, need_dim)], "offsets": [off], "itemsize": stride})
        return np.frombuffer(raw[base:buf_end], dtype=dt, count=vcount)["v"].astype(np.float32).copy()

    pos = read_chan(0, 3)
    if pos is None:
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
        nrm = np.zeros_like(pos)
        for s in sub_indices:
            if len(s) == 0:
                continue
            v0, v1, v2 = pos[s[:, 0]], pos[s[:, 1]], pos[s[:, 2]]
            fn = np.cross(v1 - v0, v2 - v0)
            np.add.at(nrm, s[:, 0], fn)
            np.add.at(nrm, s[:, 1], fn)
            np.add.at(nrm, s[:, 2], fn)
        nl = np.linalg.norm(nrm, axis=1, keepdims=True)
        nrm = np.where(nl > 1e-8, nrm / np.maximum(nl, 1e-8), np.array([0.0, 1.0, 0.0], dtype=np.float32))

    # Optional: check Unity skinning matrices via m_BindPose + m_Skin/channels
    return pos, nrm, uv, sub_indices


def main() -> int:
    t0 = time.time()
    # Read curated order from data_pets_anim.bin
    anim_raw = open(PET_ANIM, "rb").read()
    magic, ver, pcnt, toff, _ = struct.unpack_from("<8sIIII", anim_raw, 0)
    assert magic == b"NDPET01\x00" and ver == 1
    pet_order = []
    for i in range(pcnt):
        mid, bscale, _, _ = struct.unpack_from("<IfII", anim_raw, toff + i * 80)
        name = anim_raw[toff + i * 80 + 16 : toff + i * 80 + 80].split(b"\x00", 1)[0].decode("utf-8", "replace")
        pet_order.append((mid, bscale, name))

    print(f"Loading {PET_BUNDLE} ...")
    env = UnityPy.load(PET_BUNDLE)
    sf = next(f for f in env.file.files.values() if hasattr(f, "objects"))
    objs = sf.objects

    gos = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.GameObject}
    tfs = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.Transform}
    smrs = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.SkinnedMeshRenderer}
    meshes = {}
    for o in objs.values():
        if o.type == ClassIDType.Mesh:
            meshes[o.path_id] = read_mesh_arrays(o.read_typetree())
    mats = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.Material}
    tex_cache = {}
    dummy_tex = np.full((1, 1, 4), 255, dtype=np.uint8)

    def get_tex(tpid: int):
        if tpid in tex_cache:
            return tex_cache[tpid]
        o = objs.get(tpid)
        if o is None or o.type != ClassIDType.Texture2D:
            tex_cache[tpid] = None
            return None
        tt = o.read_typetree()
        arr = decode_texture_rgba(tt, None)
        tex_cache[tpid] = arr
        return arr

    go_by_name = {g["m_Name"]: pid for pid, g in gos.items()}
    base_bg = make_pet_bg(RW, RH)

    png_blobs = []
    sheet_imgs = []
    blank_cnt = 0

    for idx, (mid, _, pname_vi) in enumerate(pet_order):
        gname = f"pet_{mid}"
        root_go_pid = go_by_name[gname]
        root_tf_pid = next(c["component"]["m_PathID"] for c in gos[root_go_pid]["m_Component"] if c["component"]["m_PathID"] in tfs)

        # Compute world matrices relative to root_tf_pid
        world_mat = {}

        def calc_tf(tpid: int, parent_m: np.ndarray):
            t = tfs[tpid]
            p, q, s = t["m_LocalPosition"], t["m_LocalRotation"], t["m_LocalScale"]
            lm = quat_to_mat4(q["x"], q["y"], q["z"], q["w"], p["x"], p["y"], p["z"], s["x"], s["y"], s["z"])
            wm = parent_m @ lm
            world_mat[tpid] = wm
            for ch in t["m_Children"]:
                calc_tf(ch["m_PathID"], wm)

        calc_tf(root_tf_pid, np.eye(4, dtype=np.float32))

        draw_calls = []
        all_pts = []

        for tpid, wm in world_mat.items():
            gpid = tfs[tpid]["m_GameObject"]["m_PathID"]
            for c in gos[gpid]["m_Component"]:
                cp = c["component"]["m_PathID"]
                if cp not in smrs:
                    continue
                smr = smrs[cp]
                mpid = smr["m_Mesh"]["m_PathID"]
                mdata = meshes.get(mpid)
                if mdata is None:
                    continue
                pos, nrm, uv, sub_indices = mdata
                # Transform vertices by SMR world matrix (bind-pose meshes match root space when identity/parent tf)
                pos_h = np.hstack([pos, np.ones((len(pos), 1), dtype=np.float32)])
                pos_w = (pos_h @ wm.T)[:, :3].astype(np.float32)
                rot_m = wm[:3, :3]
                nrm_w = (nrm @ rot_m.T).astype(np.float32)
                nl = np.linalg.norm(nrm_w, axis=1, keepdims=True)
                nrm_w = np.where(nl > 1e-8, nrm_w / np.maximum(nl, 1e-8), np.array([0.0, 1.0, 0.0], dtype=np.float32))

                all_pts.append(pos_w)
                mat_refs = smr.get("m_Materials") or []
                for si, idxs in enumerate(sub_indices):
                    if len(idxs) == 0:
                        continue
                    tex = None
                    tint = (1.0, 1.0, 1.0, 1.0)
                    use_cutout = False
                    if si < len(mat_refs):
                        mp = mat_refs[si]["m_PathID"]
                        if mp in mats:
                            mtt = mats[mp]
                            sp = mtt.get("m_SavedProperties") or {}
                            te = dict(sp.get("m_TexEnvs") or [])
                            bc = te.get("baseColorTexture")
                            if bc and bc["m_Texture"]["m_FileID"] == 0 and bc["m_Texture"]["m_PathID"] != 0:
                                tex = get_tex(bc["m_Texture"]["m_PathID"])
                            cols = dict(sp.get("m_Colors") or [])
                            bcf = cols.get("baseColorFactor")
                            if bcf:
                                tint = (float(bcf["r"]), float(bcf["g"]), float(bcf["b"]), float(bcf["a"]))
                            flts = dict(sp.get("m_Floats") or [])
                            if float(flts.get("_AlphaClip", 0.0)) > 0.5 or "_ALPHATEST_ON" in (mtt.get("m_ValidKeywords") or []):
                                use_cutout = True
                    draw_calls.append((pos_w, nrm_w, uv, idxs, tex, tint, use_cutout))

        color_buf = base_bg.copy()
        z_buf = np.full((RH, RW), 1e9, dtype=np.float32)

        if all_pts:
            pts = np.vstack(all_pts)
            pmin = pts.min(axis=0)
            pmax = pts.max(axis=0)
            center = (pmin + pmax) * 0.5
            ext = pmax - pmin
            radius = float(max(np.linalg.norm(ext) * 0.5, 0.25))

            # Hero 3/4 view facing -Z (azimuth 28 deg, elevation 14 deg)
            az = math.radians(28.0)
            el = math.radians(14.0)
            dir_v = np.array([
                math.sin(az) * math.cos(el),
                math.sin(el),
                -math.cos(az) * math.cos(el),
            ], dtype=np.float32)

            fov_y = math.radians(32.0)
            fy = (RH * 0.5) / math.tan(fov_y * 0.5)
            fx = fy
            cx = RW * 0.5
            cy = RH * 0.5

            # Fit exact projected bbox with margin (fill ~78% of square)
            up_world = np.array([0.0, 1.0, 0.0], dtype=np.float32)
            # Temporary eye to compute camera basis
            eye_tmp = center + dir_v * (radius * 4.0)
            right, cam_up, fwd = make_look_at(eye_tmp, center, up_world)

            rel = pts - center[None, :]
            xr = np.abs(rel @ right)
            yr = np.abs(rel @ cam_up)
            zr = rel @ fwd  # positive further away
            half_w = float(xr.max()) + 1e-4
            half_h = float(yr.max()) + 1e-4
            z_front = float((-zr).max())  # max distance toward camera from center
            tan_h = math.tan(fov_y * 0.5)
            dist = max(half_h / (tan_h * 0.78), half_w / (tan_h * 0.78)) + z_front * 1.05
            dist = max(dist, radius * 1.2)
            eye = center + dir_v * dist
            right, cam_up, fwd = make_look_at(eye, center, up_world)

            for pos_w, nrm_w, uv, idxs, tex, tint, use_cutout in draw_calls:
                _rasterize_submesh(
                    color_buf, z_buf, pos_w, nrm_w, uv, idxs,
                    tex if tex is not None else dummy_tex,
                    tint[0], tint[1], tint[2], tint[3],
                    float(eye[0]), float(eye[1]), float(eye[2]),
                    float(right[0]), float(right[1]), float(right[2]),
                    float(cam_up[0]), float(cam_up[1]), float(cam_up[2]),
                    float(fwd[0]), float(fwd[1]), float(fwd[2]),
                    float(fx), float(fy), float(cx), float(cy),
                    1 if tex is not None else 0,
                    1 if use_cutout else 0,
                )

        fg_px = int((z_buf < 1e8).sum())
        if fg_px < 100:
            blank_cnt += 1
            print(f"  WARN: {gname} only {fg_px} fg pixels!")

        img = Image.fromarray(np.clip(color_buf, 0, 255).astype(np.uint8), mode="RGB")
        img = img.resize((OUT_W, OUT_H), resample=Image.LANCZOS)
        sheet_imgs.append(img)

        bio = io.BytesIO()
        img.save(bio, format="PNG", optimize=True)
        png_blobs.append((mid, bio.getvalue()))

    # Save contact sheet (8 x dynamic rows)
    rows = max(1, (len(sheet_imgs) + 7) // 8)
    os.makedirs(os.path.dirname(OUT_SHEET), exist_ok=True)
    sheet = Image.new("RGB", (OUT_W * 8, OUT_H * rows), (16, 12, 9))
    for i, im in enumerate(sheet_imgs):
        sheet.paste(im, ((i % 8) * OUT_W, (i // 8) * OUT_H))
    sheet.save(OUT_SHEET)

    # Add custom circular HUD medallion icons: -1 = Linh Thú, -2 = Đồ Giám
    if os.path.isfile(RAW_ICON_LINHTHU):
        lt_png = build_circular_medallion(RAW_ICON_LINHTHU, FINAL_ICON_LINHTHU, 128)
        png_blobs.insert(0, (-1, lt_png))
        print(f"  Added HUD icon -1 (Linh Thú): {len(lt_png):,} B -> {FINAL_ICON_LINHTHU}")
    if os.path.isfile(RAW_ICON_DOGIAM):
        dg_png = build_circular_medallion(RAW_ICON_DOGIAM, FINAL_ICON_DOGIAM, 128)
        png_blobs.insert(1, (-2, dg_png))
        print(f"  Added HUD icon -2 (Đồ Giám):  {len(dg_png):,} B -> {FINAL_ICON_DOGIAM}")

    # Write NDPI01 binary
    hdr_sz = 16
    tbl_sz = len(png_blobs) * 12
    out = bytearray()
    out.extend(struct.pack("<8sII", b"NDPI01\x00\x00", 1, len(png_blobs)))
    cur_off = hdr_sz + tbl_sz
    for mid, pb in png_blobs:
        out.extend(struct.pack("<iII", int(mid), cur_off, len(pb)))
        cur_off += len(pb)
    for _, pb in png_blobs:
        out.extend(pb)
    with open(OUT_ICONS, "wb") as fp:
        fp.write(out)

    # Verify
    raw = open(OUT_ICONS, "rb").read()
    mg, vr, cnt = struct.unpack_from("<8sII", raw, 0)
    assert mg == b"NDPI01\x00\x00" and vr == 1 and cnt == len(png_blobs)
    for i in range(cnt):
        mid, po, ps = struct.unpack_from("<iII", raw, 16 + i * 12)
        assert raw[po : po + 8] == b"\x89PNG\r\n\x1a\n" and ps > 500
    print(f"OK! Rendered {cnt} icons ({pcnt} pets + {cnt - pcnt} HUD medallions, {blank_cnt} blank) in {time.time()-t0:.2f}s")
    print(f"  -> {OUT_ICONS} ({len(raw):,} bytes)")
    print(f"  -> {OUT_SHEET}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
