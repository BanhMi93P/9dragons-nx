#!/usr/bin/env python3
"""
Export 3D animated skeleton + weapon-blade GIF previews of the 8 Awaken weapon skill
AnimationClips into output/skill_previews/ so they can be inspected visually on PC.

Reuses Unity Mecanim m_StreamedClip / m_DenseClip / m_ConstantClip decoders from
tools/cook_pets_bundle.py and the female Bip01 rig from data_parts_0.bundle.
"""
import glob
import math
import os
import sys
import zlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PACKS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
OUT_DIR = os.path.join(ROOT, "output", "skill_previews")
TOOLS_DIR = os.path.dirname(__file__)
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

from cook_pets_bundle import (
    _decode_streamed_clip_curves,
    _eval_dense_curve,
    _eval_streamed_curve,
    is_finite_float,
    norm_quat,
)

# (skill_id, ascii_slug, vn_name, clip_name, kr_orig, en_orig)
SKILLS = [
    (9014, "HacLongBaoPhong",       "Hắc Long Bão Phong",       "wf_b_c_hyulpungbc_a",  "일대종사 - 캐시무구", "Grandmaster Cash Weapon Buff"),
    (9015, "BichNgocThanhLongTram", "Bích Ngọc Thanh Long Trảm","wf_b_c_julmyungma_c",  "백룡기",              "White Dragon Aura"),
    (9016, "TuTieuMaLongKhieu",     "Tử Tiêu Ma Long Khiếu",    "wf_c_x_suramyuljul_a", "만상 명혼 무구",      "Infinite Dark Soul Buff"),
    (9017, "HuyetNhatMaHoangAn",    "Huyết Nhật Ma Hoàng Ấn",   "wf_c_x_hulindb_a",     "만상 비사문천 무구",  "Vaisravana Weapon Buff"),
    (9018, "NguHanhThanBinhQuyet",  "Ngũ Hành Thần Binh Quyết", "wf_b_c_sooraguryu_b",  "만상지왕",            "King of All Things Buff"),
    (8390, "LoiDinhSongKiem",       "Lôi Đình Song Kiếm",       "wf_b_c_chunmasam_a",   "뇌신강기",            "Thunder God Aura"),
    (8391, "HacViemPhaHon",         "Hắc Viêm Phá Hồn",         "wf_b_c_chohoncham_a",  "흑혈역류강기",        "Black Blood Reverse Aura"),
    (8395, "ThienThuanBatDiet",     "Thiên Thuẫn Bất Diệt",     "wf_c_x_hkmashin_a",    "흑기호신",            "Dark Qi Body Protection"),
]

FPS = 24
IMG_SIZE = 512


def quat_to_mat(q):
    x, y, z, w = q
    n = x * x + y * y + z * z + w * w
    if n < 1e-12:
        return np.eye(3, dtype=np.float64)
    s = 2.0 / n
    xx, yy, zz = x * x * s, y * y * s, z * z * s
    xy, xz, yz = x * y * s, x * z * s, y * z * s
    wx, wy, wz = w * x * s, w * y * s, w * z * s
    return np.array([
        [1.0 - (yy + zz), xy - wz, xz + wy],
        [xy + wz, 1.0 - (xx + zz), yz - wx],
        [xz - wy, yz + wx, 1.0 - (xx + yy)],
    ], dtype=np.float64)


def make_trs(pos, rot, scale):
    m = np.eye(4, dtype=np.float64)
    r = quat_to_mat(rot)
    r[:, 0] *= scale[0]
    r[:, 1] *= scale[1]
    r[:, 2] *= scale[2]
    m[:3, :3] = r
    m[:3, 3] = pos
    return m


def load_female_skeleton():
    """Return ordered list of nodes: [{name, rel_path, full_path, parent, pos, rot, scale}]."""
    p = os.path.join(PACKS_DIR, "data_parts_0.bundle")
    env = UnityPy.load(p)
    ab = next(o.read_typetree() for o in env.objects if o.type.name == "AssetBundle")
    by_pid = {o.path_id: o for o in env.objects}
    _, entry = next((k, v) for k, v in ab["m_Container"] if "playerbody_female_base00" in k.lower())
    root_go = by_pid[entry["asset"]["m_PathID"]].read_typetree()
    root_tf = next(
        by_pid[c["component"]["m_PathID"]].read_typetree()
        for c in root_go["m_Component"]
        if by_pid[c["component"]["m_PathID"]].type.name == "Transform"
    )
    nodes = []

    def walk(tf, parent_idx, rel_prefix, full_prefix):
        go = by_pid[tf["m_GameObject"]["m_PathID"]].read_typetree()
        nm = go["m_Name"]
        if parent_idx < 0:
            rel_path = ""
            full_path = nm
        else:
            rel_path = f"{rel_prefix}/{nm}" if rel_prefix else nm
            full_path = f"{full_prefix}/{nm}" if full_prefix else nm
        lp = tf["m_LocalPosition"]
        lr = tf["m_LocalRotation"]
        ls = tf["m_LocalScale"]
        idx = len(nodes)
        nodes.append({
            "name": nm,
            "rel_path": rel_path,
            "full_path": full_path,
            "parent": parent_idx,
            "pos": [float(lp["x"]), float(lp["y"]), float(lp["z"])],
            "rot": [float(lr["x"]), float(lr["y"]), float(lr["z"]), float(lr["w"])],
            "scale": [float(ls["x"]), float(ls["y"]), float(ls["z"])],
        })
        for ch in tf["m_Children"]:
            ch_tf = by_pid[ch["m_PathID"]].read_typetree()
            walk(ch_tf, idx, rel_path, full_path)

    walk(root_tf, -1, "", "")
    return nodes


def build_clip_sampler(clip_tt: dict, crc_to_idx: dict[int, int]):
    mc = clip_tt["m_MuscleClip"]
    duration = max(0.1, float(mc.get("m_StopTime", 1.0)))
    clip_data = mc["m_Clip"]["data"]
    sc_curves, sc_cnt = _decode_streamed_clip_curves(clip_tt)
    dc = clip_data["m_DenseClip"]
    dc_cnt = int(dc.get("m_CurveCount", 0))
    cc_data = clip_data["m_ConstantClip"].get("data") or []
    cc_cnt = len(cc_data)

    gbs = clip_tt["m_ClipBindingConstant"].get("genericBindings") or []
    tracks = []  # (node_idx, attr, chs)
    matched_nodes = set()
    ch_cur = 0
    for b in gbs:
        attr = int(b.get("attribute", 0))
        if attr in (1, 3):
            dim = 3
        elif attr == 2:
            dim = 4
        else:
            dim = 1
        chs = list(range(ch_cur, ch_cur + dim))
        ch_cur += dim
        crc = int(b.get("path", 0)) & 0xFFFFFFFF
        nidx = crc_to_idx.get(crc)
        if nidx is not None and attr in (1, 2, 3):
            tracks.append((nidx, attr, chs))
            matched_nodes.add(nidx)

    def sample_ch(ch: int, t: float) -> float:
        if ch < sc_cnt:
            return _eval_streamed_curve(sc_curves[ch], t)
        dch = ch - sc_cnt
        if dch < dc_cnt:
            return _eval_dense_curve(dc, dch, t)
        cch = dch - dc_cnt
        if 0 <= cch < cc_cnt:
            v = float(cc_data[cch])
            return v if is_finite_float(v) else 0.0
        return 0.0

    def sample_pose(nodes, t: float):
        pos_l = [list(n["pos"]) for n in nodes]
        rot_l = [list(n["rot"]) for n in nodes]
        scl_l = [list(n["scale"]) for n in nodes]
        for nidx, attr, chs in tracks:
            if attr == 1:
                pos_l[nidx] = [sample_ch(chs[0], t), sample_ch(chs[1], t), sample_ch(chs[2], t)]
            elif attr == 2:
                rot_l[nidx] = norm_quat([sample_ch(chs[0], t), sample_ch(chs[1], t), sample_ch(chs[2], t), sample_ch(chs[3], t)])
            elif attr == 3:
                scl_l[nidx] = [sample_ch(chs[0], t), sample_ch(chs[1], t), sample_ch(chs[2], t)]
        world = [None] * len(nodes)
        pts = np.zeros((len(nodes), 3), dtype=np.float64)
        for i, n in enumerate(nodes):
            lm = make_trs(pos_l[i], rot_l[i], scl_l[i])
            if n["parent"] < 0:
                world[i] = lm
            else:
                world[i] = world[n["parent"]] @ lm
            pts[i] = world[i][:3, 3]
        return pts, world

    return duration, len(matched_nodes), sample_pose


def bone_group_color(name_a: str, name_b: str):
    nm = (name_a + " " + name_b).lower()
    if "finger" in nm:
        return (120, 210, 220), 2
    if "l upperarm" in nm or "l forearm" in nm or "l hand" in nm or "l clavicle" in nm:
        return (72, 210, 255), 5
    if "r upperarm" in nm or "r forearm" in nm or "r hand" in nm or "r clavicle" in nm:
        return (80, 240, 210), 5
    if "thigh" in nm or "calf" in nm or "foot" in nm or "toe" in nm:
        return (255, 158, 66), 5
    if "bo0" in nm:
        return (255, 96, 120), 3
    if "head" in nm or "neck" in nm or "spine" in nm or "pelvis" in nm:
        return (255, 220, 96), 6
    return (180, 180, 195), 2


def load_font(size: int):
    for fp in (
        r"C:\Windows\Fonts\segoeui.ttf",
        r"C:\Windows\Fonts\arial.ttf",
        r"C:\Windows\Fonts\tahoma.ttf",
    ):
        if os.path.exists(fp):
            try:
                return ImageFont.truetype(fp, size)
            except Exception:
                pass
    return ImageFont.load_default()


def load_font_bold(size: int):
    for fp in (
        r"C:\Windows\Fonts\segoeuib.ttf",
        r"C:\Windows\Fonts\arialbd.ttf",
        r"C:\Windows\Fonts\tahomabd.ttf",
    ):
        if os.path.exists(fp):
            try:
                return ImageFont.truetype(fp, size)
            except Exception:
                pass
    return load_font(size)


def make_camera(center, radius, yaw_deg=35.0, pitch_deg=18.0):
    yaw = math.radians(yaw_deg)
    pitch = math.radians(pitch_deg)
    fwd = np.array([
        -math.sin(yaw) * math.cos(pitch),
        -math.sin(pitch),
        -math.cos(yaw) * math.cos(pitch),
    ], dtype=np.float64)
    cam_pos = center - fwd * (radius * 2.85)
    up_w = np.array([0.0, 1.0, 0.0], dtype=np.float64)
    right = np.cross(fwd, up_w)
    rn = np.linalg.norm(right)
    right = right / rn if rn > 1e-9 else np.array([1.0, 0.0, 0.0])
    up = np.cross(right, fwd)
    up /= np.linalg.norm(up)
    fov = radius * 1.12

    def project(p3):
        rel = p3 - cam_pos
        cz = float(np.dot(rel, fwd))
        cx = float(np.dot(rel, right))
        cy = float(np.dot(rel, up))
        if cz < 0.05:
            cz = 0.05
        scale = (IMG_SIZE * 0.44) / (fov * (cz / (radius * 2.85)))
        sx = IMG_SIZE * 0.5 + cx * scale
        sy = IMG_SIZE * 0.56 - cy * scale
        return (sx, sy, cz)

    return project


def render_skill_gif(skill_meta, nodes, clip_tt, crc_to_idx):
    sid, slug, vn_name, clip_name, kr_orig, en_orig = skill_meta
    duration, matched_bones, sample_pose = build_clip_sampler(clip_tt, crc_to_idx)
    n_frames = max(16, int(round(duration * FPS)))

    name_to_idx = {n["name"]: i for i, n in enumerate(nodes)}
    bo05_idx = name_to_idx.get("Bip01 bo05")
    bo06_idx = name_to_idx.get("Bip01 bo06")
    rhand_idx = name_to_idx.get("Bip01 R Hand")
    head_idx = name_to_idx.get("Bip01 Head")
    pelvis_idx = name_to_idx.get("Bip01 Pelvis")
    bip_idx = name_to_idx.get("Bip01")

    # Bones to draw (skip Footsteps & root dummy lines)
    edges = []
    for i, n in enumerate(nodes):
        p = n["parent"]
        if p < 0:
            continue
        pn = nodes[p]["name"].lower()
        cn = n["name"].lower()
        if "footsteps" in cn or "footsteps" in pn:
            continue
        if p == 0 and "bo0" in cn:
            continue
        if p == 0 and cn == "bip01":
            continue
        if "finger" in cn and ("01" in cn or "02" in cn or "11" in cn or "12" in cn):
            continue
        edges.append((p, i, bone_group_color(nodes[p]["name"], n["name"])))

    # Sample all frames
    all_pts = []
    blade_segs = []
    for fi in range(n_frames):
        t = duration * (fi / n_frames)
        pts, world = sample_pose(nodes, t)
        all_pts.append(pts)
        # Weapon blade anchored at Bip01 bo05 -> along bo05->bo06 or local axis (fallback R Hand)
        if bo05_idx is not None:
            p0 = world[bo05_idx][:3, 3].copy()
            if bo06_idx is not None and np.linalg.norm(world[bo06_idx][:3, 3] - p0) > 0.02:
                dir_v = world[bo06_idx][:3, 3] - p0
                dir_v = dir_v / np.linalg.norm(dir_v)
            else:
                dir_v = world[bo05_idx][:3, 2]
                dn = np.linalg.norm(dir_v)
                dir_v = dir_v / dn if dn > 1e-6 else np.array([0.0, 0.0, 1.0])
            p1 = p0 + dir_v * 0.90
            blade_segs.append((p0, p1))
        elif rhand_idx is not None:
            p0 = world[rhand_idx][:3, 3].copy()
            dir_v = world[rhand_idx][:3, 0]
            dn = np.linalg.norm(dir_v)
            dir_v = dir_v / dn if dn > 1e-6 else np.array([0.0, 1.0, 0.0])
            blade_segs.append((p0, p0 + dir_v * 0.85))
        else:
            blade_segs.append(None)

    # Measure motion across body joints (excluding root dummy)
    body_idxs = [i for i, n in enumerate(nodes) if i > 0 and "footsteps" not in n["name"].lower() and "bo0" not in n["name"].lower()]
    body_stack = np.stack([pts[body_idxs] for pts in all_pts], axis=0)  # (F, B, 3)
    ref = body_stack[0]
    max_joint_disp = float(np.max(np.linalg.norm(body_stack - ref[None, :, :], axis=2)))

    # Framing bbox from body + weapon tips
    flat_pts = body_stack.reshape(-1, 3)
    bmin = flat_pts.min(axis=0)
    bmax = flat_pts.max(axis=0)
    center = 0.5 * (bmin + bmax)
    span = bmax - bmin
    radius = max(0.95, float(np.max(span)) * 0.62)
    floor_y = float(bmin[1])

    font_title = load_font_bold(17)
    font_sub = load_font(12)
    font_small = load_font(11)

    frames_rgb = []
    for fi in range(n_frames):
        t = duration * (fi / n_frames)
        # Gentle 3/4 orbit so 3D motion reads clearly
        yaw = 32.0 + 18.0 * math.sin(2.0 * math.pi * fi / n_frames)
        project = make_camera(center, radius, yaw_deg=yaw, pitch_deg=17.0)

        img = Image.new("RGB", (IMG_SIZE, IMG_SIZE), (18, 22, 30))
        draw = ImageDraw.Draw(img, "RGBA")

        # Floor grid around character center
        gx0 = round(float(center[0]) * 2.0) * 0.5
        gz0 = round(float(center[2]) * 2.0) * 0.5
        grid_r = 2.0
        step = 0.5
        v = -grid_r
        while v <= grid_r + 1e-6:
            p_a = project(np.array([gx0 + v, floor_y, gz0 - grid_r]))
            p_b = project(np.array([gx0 + v, floor_y, gz0 + grid_r]))
            draw.line([(p_a[0], p_a[1]), (p_b[0], p_b[1])], fill=(45, 55, 72, 255), width=1)
            p_c = project(np.array([gx0 - grid_r, floor_y, gz0 + v]))
            p_d = project(np.array([gx0 + grid_r, floor_y, gz0 + v]))
            draw.line([(p_c[0], p_c[1]), (p_d[0], p_d[1])], fill=(45, 55, 72, 255), width=1)
            v += step

        # Soft ground shadow under pelvis
        pts = all_pts[fi]
        if pelvis_idx is not None:
            ps = project(np.array([pts[pelvis_idx][0], floor_y, pts[pelvis_idx][2]]))
            draw.ellipse([ps[0] - 26, ps[1] - 10, ps[0] + 26, ps[1] + 10], fill=(0, 0, 0, 110))

        # 6-frame fading weapon slash trail polygon
        trail_len = 6
        if blade_segs[fi] is not None:
            for ti in range(trail_len, 0, -1):
                j0 = fi - ti
                j1 = j0 + 1
                if j0 < 0:
                    continue
                s0 = blade_segs[j0]
                s1 = blade_segs[j1]
                if s0 is None or s1 is None:
                    continue
                alpha = int(170 * (1.0 - ti / (trail_len + 1)))
                q = [project(s0[0]), project(s0[1]), project(s1[1]), project(s1[0])]
                draw.polygon([(x, y) for x, y, _ in q], fill=(120, 210, 255, alpha // 2))
                draw.line([(q[1][0], q[1][1]), (q[2][0], q[2][1])], fill=(175, 240, 255, alpha), width=3)

        # Depth-sort skeleton edges
        proj = [project(pts[i]) for i in range(len(nodes))]
        draw_list = []
        for p, i, (col, w) in edges:
            z = 0.5 * (proj[p][2] + proj[i][2])
            draw_list.append((z, (proj[p][0], proj[p][1]), (proj[i][0], proj[i][1]), col, w))
        draw_list.sort(key=lambda it: it[0], reverse=True)
        for _, pa, pb, col, w in draw_list:
            draw.line([pa, pb], fill=col + (255,), width=w)

        # Joint dots + head circle
        for i in body_idxs:
            nm = nodes[i]["name"].lower()
            if "finger" in nm:
                continue
            x, y, _ = proj[i]
            if i == head_idx:
                draw.ellipse([x - 11, y - 13, x + 11, y + 11], fill=(255, 224, 128, 255), outline=(255, 250, 210, 255), width=2)
            elif "hand" in nm:
                draw.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(150, 255, 245, 255))
            elif "foot" in nm:
                draw.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(255, 190, 100, 255))
            elif "pelvis" in nm or "spine" in nm:
                draw.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(255, 235, 150, 255))

        # Active weapon blade on top (glowing white-cyan + hilt dot)
        if blade_segs[fi] is not None:
            bp0 = project(blade_segs[fi][0])
            bp1 = project(blade_segs[fi][1])
            draw.line([(bp0[0], bp0[1]), (bp1[0], bp1[1])], fill=(80, 195, 255, 180), width=9)
            draw.line([(bp0[0], bp0[1]), (bp1[0], bp1[1])], fill=(235, 250, 255, 255), width=3)
            draw.ellipse([bp0[0] - 5, bp0[1] - 5, bp0[0] + 5, bp0[1] + 5], fill=(255, 190, 60, 255))

        # Top header overlay
        draw.rectangle([0, 0, IMG_SIZE, 62], fill=(10, 13, 20, 220))
        draw.text((12, 8), f"[{sid}] {vn_name}", font=font_title, fill=(255, 215, 95, 255))
        draw.text((12, 32), f"Clip: {clip_name}   |   {duration:.2f}s   |   {t:.2f}s ({fi+1}/{n_frames})", font=font_sub, fill=(185, 210, 240, 255))

        # Bottom footer + progress bar
        draw.rectangle([0, IMG_SIZE - 34, IMG_SIZE, IMG_SIZE], fill=(10, 13, 20, 220))
        draw.text((12, IMG_SIZE - 26), f"9D Awaken: {en_orig}  (note: PC goc dung Mi_b_b_stan02_a)", font=font_small, fill=(155, 168, 190, 255))
        bar_w = int((IMG_SIZE - 24) * ((fi + 1) / n_frames))
        draw.rectangle([12, IMG_SIZE - 7, IMG_SIZE - 12, IMG_SIZE - 3], fill=(45, 55, 72, 255))
        draw.rectangle([12, IMG_SIZE - 7, 12 + bar_w, IMG_SIZE - 3], fill=(80, 210, 255, 255))

        frames_rgb.append(img.convert("P", palette=Image.ADAPTIVE, colors=128))

    out_path = os.path.join(OUT_DIR, f"{sid}_{slug}_{clip_name}.gif")
    frames_rgb[0].save(
        out_path,
        save_all=True,
        append_images=frames_rgb[1:],
        duration=int(round(1000.0 / FPS)),
        loop=0,
        optimize=True,
    )

    # Programmatic motion check
    arr0 = np.asarray(frames_rgb[0].convert("RGB"), dtype=np.float32)
    arrM = np.asarray(frames_rgb[n_frames // 2].convert("RGB"), dtype=np.float32)
    mean_diff = float(np.mean(np.abs(arrM - arr0)))
    return out_path, os.path.getsize(out_path), n_frames, matched_bones, max_joint_disp, mean_diff


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    nodes = load_female_skeleton()
    print(f"Loaded female skeleton: {len(nodes)} transforms")

    crc_to_idx = {}
    for i, n in enumerate(nodes):
        if n["rel_path"]:
            crc_to_idx[zlib.crc32(n["rel_path"].encode("utf-8")) & 0xFFFFFFFF] = i
        if n["full_path"]:
            crc_to_idx[zlib.crc32(n["full_path"].encode("utf-8")) & 0xFFFFFFFF] = i
        crc_to_idx[zlib.crc32(n["name"].encode("utf-8")) & 0xFFFFFFFF] = i

    want_clips = {s[3].lower() for s in SKILLS}
    clips = {}
    for bp in sorted(glob.glob(os.path.join(PACKS_DIR, "data_skills_*.bundle"))):
        ev = UnityPy.load(bp)
        for o in ev.objects:
            if o.type.name == "AnimationClip":
                ct = o.read_typetree()
                nm = ct["m_Name"].lower()
                if nm in want_clips and nm not in clips:
                    clips[nm] = ct

    missing = want_clips - set(clips.keys())
    assert not missing, f"Missing AnimationClips: {missing}"

    print(f"\nExporting {len(SKILLS)} GIF previews -> {OUT_DIR}")
    for sk in SKILLS:
        clip_tt = clips[sk[3].lower()]
        out_path, sz, nf, mb, disp, diff = render_skill_gif(sk, nodes, clip_tt, crc_to_idx)
        print(f"  OK {os.path.basename(out_path):52s} {sz:8,d} B | frames={nf:2d} | bones={mb:2d} | max_disp={disp:.3f}m | diff={diff:.2f}")
        assert sz > 20_000, f"GIF too small: {out_path}"
        assert nf >= 15, f"Too few frames: {out_path}"
        assert mb >= 15, f"Too few matched bones ({mb}): {out_path}"
        assert disp > 0.15, f"Animation looks static (disp={disp:.3f}m): {out_path}"
        assert diff > 1.0, f"Frames too similar (diff={diff:.2f}): {out_path}"

    print("\nALL 8 SKILL ANIMATION GIF PREVIEWS EXPORTED & VERIFIED!")


if __name__ == "__main__":
    main()
