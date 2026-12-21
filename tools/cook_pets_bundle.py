#!/usr/bin/env python3
"""
Cook 9dTPL/103_bundles/pets_550190762ba2c1d3.bundle into:
  - output/9dragons_nx/data_pets.bundle      (clean Unity 6000.3.27f1 URP non-scene AssetBundle)
  - output/9dragons_nx/data_pets_anim.bin    (compact NDPET01 catalog + 30Hz Hermite-sampled clips)

All 40 pets from PetLib are preserved with:
  - Iconic mythical pets ordered first (Page 1, indices 0..9)
  - Auto-normalized base_scale from Mesh.m_LocalAABB
  - URP glTF/PbrMetallicRoughness materials referencing shared_mats_0.bundle
  - Stripped Animation/AnimationClip/Shader/Cubemap/MonoScript/PreloadData/skybox Material
  - 3 animation slots per pet (0=idle, 1=walk, 2=run; pets without run copy walk)
"""
import copy
import math
import os
import struct
import sys
import zlib
import UnityPy
from UnityPy.enums import ClassIDType

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC_BUNDLE = os.path.join(ROOT, "9dTPL", "103_bundles", "pets_550190762ba2c1d3.bundle")
DONOR_BODY = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs", "data_body_0.bundle")
OUT_BUNDLE = os.path.join(ROOT, "output", "9dragons_nx", "data_pets.bundle")
OUT_ANIM = os.path.join(ROOT, "output", "9dragons_nx", "data_pets_anim.bin")

NEW_CAB = "CAB-9d00pets2026aabbccddeeff00112233"
SHARED_MATS_CAB = "CAB-7672fbc30316eee2e9ff28bc98a3ba3f"
SH_GLTF_PBR = 1632444612906188811

SAMPLE_RATE = 30.0

ICONIC_FIRST = [2985, 2986, 2961, 2910, 2970, 2958, 1933, 2930, 1584, 1581]

NAME_OVERRIDES = {
    2958: "Kim Trư (Heo Vàng)",
    2985: "(Thần) Thanh Lôi Long Thần Đại Vương",
    2986: "(Hồn) Huyền Vũ Đại Vương",
    2961: "[EVENT] Cuồng Nộ Hắc Kỳ Lân",
    2910: "(Dương) Đại Liệt Hỏa Phượng Hoàng",
    2970: "(Chân) Bạch Hổ Thiên Vương",
    1933: "Con Cáo Xảo Quyệt",
    2930: "(Dương) Mãnh Long Tiểu Vĩ Hồ",
    1584: "Mãnh Kiếm Hổ",
    1581: "Huyết Xích Lang",
}


def make_pptr(fid: int, pid: int) -> dict:
    return {"m_FileID": fid, "m_PathID": pid}


def pad4(buf: bytearray) -> None:
    rem = len(buf) & 3
    if rem:
        buf.extend(b"\x00" * (4 - rem))


def clean_utf8_name(s: str, max_bytes: int = 63) -> bytes:
    s = s.strip()
    raw = s.encode("utf-8")
    if len(raw) <= max_bytes:
        return raw + b"\x00" * (64 - len(raw))
    # Trim on char boundary cleanly
    out = ""
    for ch in s:
        cand = (out + ch).encode("utf-8")
        if len(cand) > max_bytes:
            break
        out += ch
    raw = out.encode("utf-8")
    return raw + b"\x00" * (64 - len(raw))


def is_finite_float(v: float) -> bool:
    return math.isfinite(v)


def eval_hermite_vec(keys: list, t: float, dims: int) -> list:
    """Evaluate a Unity AnimationCurve (vector of 3 or 4 floats) at time t."""
    n = len(keys)
    if n == 0:
        return [0.0] * (dims - 1) + ([1.0] if dims == 4 else [0.0])
    if n == 1 or t <= keys[0]["time"]:
        v = keys[0]["value"]
        return [v["x"], v["y"], v["z"], v["w"]] if dims == 4 else [v["x"], v["y"], v["z"]]
    if t >= keys[-1]["time"]:
        v = keys[-1]["value"]
        return [v["x"], v["y"], v["z"], v["w"]] if dims == 4 else [v["x"], v["y"], v["z"]]

    # Binary search segment [lo, lo+1]
    lo, hi = 0, n - 1
    while lo + 1 < hi:
        mid = (lo + hi) >> 1
        if keys[mid]["time"] <= t:
            lo = mid
        else:
            hi = mid

    k0, k1 = keys[lo], keys[lo + 1]
    t0, t1 = float(k0["time"]), float(k1["time"])
    dt = t1 - t0
    comps = ("x", "y", "z", "w") if dims == 4 else ("x", "y", "z")
    if dt <= 1e-6:
        v = k0["value"]
        return [float(v[c]) for c in comps]

    u = (t - t0) / dt
    u2 = u * u
    u3 = u2 * u
    h00 = 2.0 * u3 - 3.0 * u2 + 1.0
    h10 = u3 - 2.0 * u2 + u
    h01 = -2.0 * u3 + 3.0 * u2
    h11 = u3 - u2

    out = []
    for c in comps:
        p0 = float(k0["value"][c])
        p1 = float(k1["value"][c])
        m0 = float(k0["outSlope"][c])
        m1 = float(k1["inSlope"][c])
        if not (is_finite_float(m0) and is_finite_float(m1)):
            # Stepped or broken tangent -> linear fallback (or step if inf outSlope)
            if math.isinf(m0) or math.isinf(m1):
                val = p0
            else:
                val = p0 + (p1 - p0) * u
        else:
            val = h00 * p0 + h10 * (dt * m0) + h01 * p1 + h11 * (dt * m1)
        if not is_finite_float(val):
            val = p0 + (p1 - p0) * u
        if not is_finite_float(val):
            val = 1.0 if (dims == 4 and c == "w") else 0.0
        out.append(val)
    return out


def norm_quat(q: list) -> list:
    x, y, z, w = q
    l2 = x * x + y * y + z * z + w * w
    if l2 <= 1e-12 or not math.isfinite(l2):
        return [0.0, 0.0, 0.0, 1.0]
    inv = 1.0 / math.sqrt(l2)
    return [x * inv, y * inv, z * inv, w * inv]


def build_anim_block(clip_by_slot: list, bone_paths_valid: set) -> tuple[bytes, list[str]]:
    """
    Build per-pet binary animation block.
    clip_by_slot: [idle_clip_tt, walk_clip_tt, run_clip_tt] (always 3 dicts).
    Returns (raw_bytes, bone_path_list).
    """
    # Collect union of bone paths referenced across all 3 clips
    bone_order = []
    bone_idx_map = {}

    def get_bidx(p: str) -> int:
        if p in bone_idx_map:
            return bone_idx_map[p]
        idx = len(bone_order)
        bone_order.append(p)
        bone_idx_map[p] = idx
        return idx

    for ct in clip_by_slot:
        for rc in ct.get("m_RotationCurves", []):
            p = rc["path"]
            if p and p in bone_paths_valid:
                get_bidx(p)
        for pc in ct.get("m_PositionCurves", []):
            p = pc["path"]
            if p and p in bone_paths_valid:
                get_bidx(p)

    buf = bytearray()
    buf.extend(struct.pack("<II", len(bone_order), 4))

    # Bone path string table
    for p in bone_order:
        pb = p.encode("utf-8")
        buf.extend(struct.pack("<H", len(pb)))
        buf.extend(pb)
    pad4(buf)

    for ct in clip_by_slot:
        rot_curves = [rc for rc in ct.get("m_RotationCurves", []) if rc["path"] in bone_idx_map and rc["curve"]["m_Curve"]]
        pos_curves = [pc for pc in ct.get("m_PositionCurves", []) if pc["path"] in bone_idx_map and pc["curve"]["m_Curve"]]

        max_t = 0.0
        for rc in rot_curves:
            max_t = max(max_t, float(rc["curve"]["m_Curve"][-1]["time"]))
        for pc in pos_curves:
            max_t = max(max_t, float(pc["curve"]["m_Curve"][-1]["time"]))
        duration = max(0.1, max_t)
        frame_count = max(2, int(round(duration * SAMPLE_RATE)) + 1)

        buf.extend(struct.pack("<ffIII", duration, SAMPLE_RATE, frame_count, len(rot_curves), len(pos_curves)))

        # Bone indices
        for rc in rot_curves:
            buf.extend(struct.pack("<H", bone_idx_map[rc["path"]]))
        pad4(buf)
        for pc in pos_curves:
            buf.extend(struct.pack("<H", bone_idx_map[pc["path"]]))
        pad4(buf)

        # Sample rotations (frame-major: [frame][track][4]) with sign continuity
        prev_q = [[0.0, 0.0, 0.0, 1.0] for _ in rot_curves]
        for fi in range(frame_count):
            t = duration if fi == frame_count - 1 else (fi / SAMPLE_RATE)
            if t > duration:
                t = duration
            for ti, rc in enumerate(rot_curves):
                q = norm_quat(eval_hermite_vec(rc["curve"]["m_Curve"], t, 4))
                if fi > 0:
                    dot = q[0] * prev_q[ti][0] + q[1] * prev_q[ti][1] + q[2] * prev_q[ti][2] + q[3] * prev_q[ti][3]
                    if dot < 0.0:
                        q = [-q[0], -q[1], -q[2], -q[3]]
                prev_q[ti] = q
                buf.extend(struct.pack("<4f", q[0], q[1], q[2], q[3]))

        # Sample positions (frame-major: [frame][track][3])
        for fi in range(frame_count):
            t = duration if fi == frame_count - 1 else (fi / SAMPLE_RATE)
            if t > duration:
                t = duration
            for pc in pos_curves:
                v = eval_hermite_vec(pc["curve"]["m_Curve"], t, 3)
                buf.extend(struct.pack("<3f", v[0], v[1], v[2]))

    # Synthesize 4th ATTACK clip (0.60s 3-phase idle-based combat strike: wind-up -> lunge -> settle)
    idle_ct = clip_by_slot[0]
    rot_curves = [rc for rc in idle_ct.get("m_RotationCurves", []) if rc["path"] in bone_idx_map and rc["curve"]["m_Curve"]]
    pos_curves = [pc for pc in idle_ct.get("m_PositionCurves", []) if pc["path"] in bone_idx_map and pc["curve"]["m_Curve"]]
    idle_max_t = 0.0
    for rc in rot_curves:
        idle_max_t = max(idle_max_t, float(rc["curve"]["m_Curve"][-1]["time"]))
    for pc in pos_curves:
        idle_max_t = max(idle_max_t, float(pc["curve"]["m_Curve"][-1]["time"]))
    idle_dur = max(0.1, idle_max_t)
    atk_dur = 0.60
    atk_frames = max(2, int(round(atk_dur * SAMPLE_RATE)) + 1)
    buf.extend(struct.pack("<ffIII", atk_dur, SAMPLE_RATE, atk_frames, len(rot_curves), len(pos_curves)))
    for rc in rot_curves:
        buf.extend(struct.pack("<H", bone_idx_map[rc["path"]]))
    pad4(buf)
    for pc in pos_curves:
        buf.extend(struct.pack("<H", bone_idx_map[pc["path"]]))
    pad4(buf)

    def strike_env(u: float) -> tuple[float, float, float]:
        if u < 0.28:
            k = u / 0.28
            s = k * k * (3.0 - 2.0 * k)
            return (-math.radians(18.0) * s, -math.radians(10.0) * s, -0.08 * s)
        elif u < 0.56:
            k = (u - 0.28) / 0.28
            s = k * k * (3.0 - 2.0 * k)
            return (math.radians(-18.0 + 48.0 * s), math.radians(-10.0 + 28.0 * s), -0.08 + 0.32 * s)
        else:
            k = (u - 0.56) / 0.44
            s = 1.0 - (1.0 - k) * (1.0 - k) * (1.0 - k)
            return (math.radians(30.0) * (1.0 - s), math.radians(18.0) * (1.0 - s), 0.24 * (1.0 - s))

    prev_q = [[0.0, 0.0, 0.0, 1.0] for _ in rot_curves]
    for fi in range(atk_frames):
        u = fi / max(1, atk_frames - 1)
        t = min(idle_dur, (u * 0.35) % idle_dur)
        pitch, yaw, _ = strike_env(u)
        for ti, rc in enumerate(rot_curves):
            q = norm_quat(eval_hermite_vec(rc["curve"]["m_Curve"], t, 4))
            lp = rc["path"].lower()
            w_p = 0.0
            w_y = 0.0
            if ti == 0 or lp.endswith(("bip01", "pelvis", "root")):
                w_p, w_y = 0.55, 0.35
            elif lp.endswith(("spine", "spine1", "spine2", "chest")):
                w_p, w_y = 0.65, 0.55
            elif lp.endswith(("neck", "head")):
                w_p, w_y = 0.45, 0.35
            elif "r upperarm" in lp or "r_arm" in lp or "r shoulder" in lp:
                w_p, w_y = 1.15, -0.45
            if w_p != 0.0 or w_y != 0.0:
                sp_ = math.sin(pitch * w_p * 0.5); cp_ = math.cos(pitch * w_p * 0.5)
                sy_ = math.sin(yaw * w_y * 0.5);   cy_ = math.cos(yaw * w_y * 0.5)
                bx = sp_ * cy_
                by = cp_ * sy_
                bz = -sp_ * sy_
                bw = cp_ * cy_
                ax, ay, az, aw = q
                q = norm_quat([
                    aw * bx + ax * bw + ay * bz - az * by,
                    aw * by - ax * bz + ay * bw + az * bx,
                    aw * bz + ax * by - ay * bx + az * bw,
                    aw * bw - ax * bx - ay * by - az * bz,
                ])
            if fi > 0:
                dot = q[0] * prev_q[ti][0] + q[1] * prev_q[ti][1] + q[2] * prev_q[ti][2] + q[3] * prev_q[ti][3]
                if dot < 0.0:
                    q = [-q[0], -q[1], -q[2], -q[3]]
            prev_q[ti] = q
            buf.extend(struct.pack("<4f", q[0], q[1], q[2], q[3]))
    for fi in range(atk_frames):
        u = fi / max(1, atk_frames - 1)
        t = min(idle_dur, (u * 0.35) % idle_dur)
        _, _, fwd = strike_env(u)
        lift = 0.08 * math.sin(min(1.0, max(0.0, (u - 0.25) / 0.40)) * math.pi) if 0.25 <= u <= 0.65 else 0.0
        for pi, pc in enumerate(pos_curves):
            v = list(eval_hermite_vec(pc["curve"]["m_Curve"], t, 3))
            if pi == 0:
                v[1] += lift
                v[2] -= fwd
            buf.extend(struct.pack("<3f", v[0], v[1], v[2]))

    pad4(buf)
    return bytes(buf), bone_order


def _u32_to_f32(u: int) -> float:
    return struct.unpack("<f", struct.pack("<I", u & 0xFFFFFFFF))[0]


def _decode_streamed_clip_curves(clip_tt: dict) -> tuple[dict[int, list[tuple[float, float, float, float, float]]], int]:
    """Parse Unity Mecanim m_StreamedClip into per-curve list of (t, c0, c1, c2, c3)."""
    sc = clip_tt["m_MuscleClip"]["m_Clip"]["data"]["m_StreamedClip"]
    data = sc.get("data") or []
    ccnt = int(sc.get("curveCount", 0))
    curves: dict[int, list[tuple[float, float, float, float, float]]] = {i: [] for i in range(ccnt)}
    pos = 0
    n = len(data)
    while pos + 2 <= n:
        t = _u32_to_f32(data[pos])
        kcnt = int(data[pos + 1])
        pos += 2
        if kcnt < 0 or pos + kcnt * 5 > n:
            break
        for _ in range(kcnt):
            idx = int(data[pos])
            c0 = _u32_to_f32(data[pos + 1])
            c1 = _u32_to_f32(data[pos + 2])
            c2 = _u32_to_f32(data[pos + 3])
            c3 = _u32_to_f32(data[pos + 4])
            pos += 5
            if 0 <= idx < ccnt:
                curves[idx].append((t, c0, c1, c2, c3))
    return curves, ccnt


def _eval_streamed_curve(keys: list, t: float) -> float:
    if not keys:
        return 0.0
    # Find last keyframe with key_t <= t (ignore -FLT_MAX sentinel if later key applies)
    lo, hi = 0, len(keys) - 1
    while lo < hi:
        mid = (lo + hi + 1) >> 1
        if keys[mid][0] <= t:
            lo = mid
        else:
            hi = mid - 1
    kt, c0, c1, c2, c3 = keys[lo]
    if kt < -1e30:
        return c3 if is_finite_float(c3) else 0.0
    dt = max(0.0, t - kt)
    val = ((c0 * dt + c1) * dt + c2) * dt + c3
    return val if is_finite_float(val) else (c3 if is_finite_float(c3) else 0.0)


def _eval_dense_curve(dc: dict, local_idx: int, t: float) -> float:
    fc = int(dc.get("m_FrameCount", 0))
    cc = int(dc.get("m_CurveCount", 0))
    sr = float(dc.get("m_SampleRate", 60.0))
    bt = float(dc.get("m_BeginTime", 0.0))
    arr = dc.get("m_SampleArray") or []
    if fc <= 0 or cc <= 0 or local_idx < 0 or local_idx >= cc:
        return 0.0
    f = (t - bt) * sr
    if f <= 0.0 or fc == 1:
        v = float(arr[local_idx])
        return v if is_finite_float(v) else 0.0
    if f >= fc - 1:
        v = float(arr[(fc - 1) * cc + local_idx])
        return v if is_finite_float(v) else 0.0
    i0 = int(f)
    u = f - i0
    v0 = float(arr[i0 * cc + local_idx])
    v1 = float(arr[(i0 + 1) * cc + local_idx])
    val = v0 + (v1 - v0) * u
    return val if is_finite_float(val) else 0.0


def build_anim_block_from_generic_clips(clip_by_slot: list, bone_paths_valid: set) -> tuple[bytes, list[str]]:
    """Decode 3 Unity Mecanim generic AnimationClips [idle, walk, run] into an NDPET01 anim block."""
    crc2path = {zlib.crc32(p.encode("utf-8")) & 0xFFFFFFFF: p for p in bone_paths_valid}

    parsed = []
    bone_order = []
    bone_idx_map = {}

    def get_bidx(p: str) -> int:
        if p in bone_idx_map:
            return bone_idx_map[p]
        idx = len(bone_order)
        bone_order.append(p)
        bone_idx_map[p] = idx
        return idx

    for ct in clip_by_slot:
        mc = ct["m_MuscleClip"]
        duration = max(0.1, float(mc.get("m_StopTime", 1.0)))
        clip_data = mc["m_Clip"]["data"]
        sc_curves, sc_cnt = _decode_streamed_clip_curves(ct)
        dc = clip_data["m_DenseClip"]
        dc_cnt = int(dc.get("m_CurveCount", 0))
        cc_data = clip_data["m_ConstantClip"].get("data") or []
        cc_cnt = len(cc_data)

        gbs = ct["m_ClipBindingConstant"].get("genericBindings") or []
        rot_tracks = []  # (bidx, [ch0..ch3])
        pos_tracks = []  # (bidx, [ch0..ch2])
        ch_cur = 0
        for b in gbs:
            attr = int(b.get("attribute", 0))
            if attr == 1:
                dim = 3
            elif attr == 2:
                dim = 4
            elif attr == 3:
                dim = 3
            else:
                dim = 1
            chs = list(range(ch_cur, ch_cur + dim))
            ch_cur += dim
            p = crc2path.get(int(b.get("path", 0)) & 0xFFFFFFFF)
            if p is None:
                continue
            if attr == 2:
                rot_tracks.append((get_bidx(p), chs))
            elif attr == 1:
                pos_tracks.append((get_bidx(p), chs))

        def make_sampler(sc_curves_, sc_cnt_, dc_, dc_cnt_, cc_data_, cc_cnt_):
            def _sample(ch: int, t: float) -> float:
                if ch < sc_cnt_:
                    return _eval_streamed_curve(sc_curves_[ch], t)
                dch = ch - sc_cnt_
                if dch < dc_cnt_:
                    return _eval_dense_curve(dc_, dch, t)
                cch = dch - dc_cnt_
                if 0 <= cch < cc_cnt_:
                    v = float(cc_data_[cch])
                    return v if is_finite_float(v) else 0.0
                return 0.0
            return _sample

        sample_ch = make_sampler(sc_curves, sc_cnt, dc, dc_cnt, cc_data, cc_cnt)
        vad = mc.get("m_ValueArrayDelta") or []
        if vad:
            err0 = max(abs(sample_ch(c, 0.0) - float(vad[c]["m_Start"])) for c in range(len(vad)))
            err1 = max(abs(sample_ch(c, duration) - float(vad[c]["m_Stop"])) for c in range(len(vad)))
            assert err0 < 1e-2 and err1 < 1e-2, f"Clip decode mismatch: err0={err0} err1={err1}"

        parsed.append((duration, rot_tracks, pos_tracks, sample_ch))

    buf = bytearray()
    buf.extend(struct.pack("<II", len(bone_order), len(parsed)))
    for p in bone_order:
        pb = p.encode("utf-8")
        buf.extend(struct.pack("<H", len(pb)))
        buf.extend(pb)
    pad4(buf)

    for duration, rot_tracks, pos_tracks, sample_ch in parsed:
        frame_count = max(2, int(round(duration * SAMPLE_RATE)) + 1)
        buf.extend(struct.pack("<ffIII", duration, SAMPLE_RATE, frame_count, len(rot_tracks), len(pos_tracks)))
        for bidx, _ in rot_tracks:
            buf.extend(struct.pack("<H", bidx))
        pad4(buf)
        for bidx, _ in pos_tracks:
            buf.extend(struct.pack("<H", bidx))
        pad4(buf)

        prev_q = [[0.0, 0.0, 0.0, 1.0] for _ in rot_tracks]
        for fi in range(frame_count):
            t = duration if fi == frame_count - 1 else min(duration, fi / SAMPLE_RATE)
            for ti, (_, chs) in enumerate(rot_tracks):
                q = norm_quat([sample_ch(chs[0], t), sample_ch(chs[1], t), sample_ch(chs[2], t), sample_ch(chs[3], t)])
                if fi > 0:
                    dot = q[0] * prev_q[ti][0] + q[1] * prev_q[ti][1] + q[2] * prev_q[ti][2] + q[3] * prev_q[ti][3]
                    if dot < 0.0:
                        q = [-q[0], -q[1], -q[2], -q[3]]
                prev_q[ti] = q
                buf.extend(struct.pack("<4f", q[0], q[1], q[2], q[3]))

        for fi in range(frame_count):
            t = duration if fi == frame_count - 1 else min(duration, fi / SAMPLE_RATE)
            for _, chs in pos_tracks:
                vx, vy, vz = sample_ch(chs[0], t), sample_ch(chs[1], t), sample_ch(chs[2], t)
                if not (is_finite_float(vx) and is_finite_float(vy) and is_finite_float(vz)):
                    vx = vy = vz = 0.0
                buf.extend(struct.pack("<3f", vx, vy, vz))

    pad4(buf)
    return bytes(buf), bone_order


def inline_tex_stream(tex_tt: dict, env) -> dict:
    """Copy raw bytes from bundle .resS into Texture2D['image data'] and clear m_StreamData."""
    tt = dict(tex_tt)
    sd = tt.get("m_StreamData") or {}
    sz = int(sd.get("size", 0))
    off = int(sd.get("offset", 0))
    path = sd.get("path") or ""
    if sz > 0 and path:
        ress_name = path.split("/")[-1]
        rf = env.file.files.get(ress_name)
        if rf is None:
            for k, f in env.file.files.items():
                if k.endswith(".resS"):
                    rf = f
                    break
        if rf is None:
            raise RuntimeError(f"Could not find .resS '{ress_name}' for texture '{tt.get('m_Name')}'")
        rf.Position = off
        raw = rf.read_bytes(sz)
        tt["image data"] = raw
        tt["m_CompleteImageSize"] = len(raw)
        tt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
    return tt


def build_urp_mat_from_tex(urp_mat_tpl: dict, name: str, tex_pid: int, cutout=False) -> dict:
    nt = copy.deepcopy(urp_mat_tpl)
    nt["m_Name"] = name
    nt["m_Shader"] = make_pptr(1, SH_GLTF_PBR)
    for k, v in nt["m_SavedProperties"]["m_TexEnvs"]:
        if k == "baseColorTexture" and tex_pid != 0:
            v["m_Texture"] = make_pptr(0, tex_pid)
        else:
            v["m_Texture"] = make_pptr(0, 0)
        v["m_Scale"] = {"x": 1.0, "y": 1.0}
        v["m_Offset"] = {"x": 0.0, "y": 0.0}
    flt_map = dict(nt["m_SavedProperties"]["m_Floats"])
    flt_map["_Cull"] = 0.0
    flt_map["_BUILTIN_CullMode"] = 0.0
    col_map = dict(nt["m_SavedProperties"]["m_Colors"])
    col_map["baseColorFactor"] = {"r": 1.0, "g": 1.0, "b": 1.0, "a": 1.0}
    if cutout == "transparent":
        flt_map["_Surface"] = 1.0
        flt_map["_BUILTIN_Surface"] = 1.0
        flt_map["_Blend"] = 0.0
        flt_map["_SrcBlend"] = 5.0
        flt_map["_DstBlend"] = 10.0
        flt_map["_SrcBlendAlpha"] = 1.0
        flt_map["_DstBlendAlpha"] = 10.0
        flt_map["_ZWrite"] = 0.0
        flt_map["_AlphaClip"] = 0.0
        flt_map["_BUILTIN_AlphaClip"] = 0.0
        kws = list(nt.get("m_ValidKeywords") or [])
        if "_SURFACE_TYPE_TRANSPARENT" not in kws:
            kws.append("_SURFACE_TYPE_TRANSPARENT")
        nt["m_ValidKeywords"] = kws
        nt["stringTagMap"] = [["RenderType", "Transparent"]]
        nt["m_CustomRenderQueue"] = 3000
        col_map["baseColorFactor"] = {"r": 1.0, "g": 1.0, "b": 1.0, "a": 0.85}
    elif cutout is True or cutout == "cutout":
        flt_map["_AlphaClip"] = 1.0
        flt_map["_BUILTIN_AlphaClip"] = 1.0
        flt_map["alphaCutoff"] = 0.35
        kws = list(nt.get("m_ValidKeywords") or [])
        if "_ALPHATEST_ON" not in kws:
            kws.append("_ALPHATEST_ON")
        nt["m_ValidKeywords"] = kws
        nt["stringTagMap"] = [["RenderType", "TransparentCutout"]]
        nt["m_CustomRenderQueue"] = 2450
    else:
        nt["m_CustomRenderQueue"] = 2000
    nt["m_SavedProperties"]["m_Floats"] = [[k, v] for k, v in flt_map.items()]
    nt["m_SavedProperties"]["m_Colors"] = [[k, v] for k, v in col_map.items()]
    return nt


CUSTOM_PETS = [
    {
        "model_id": 9001,
        "name": "Lãnh Mỹ",
        "rig_bundle": "map_yodongboss_play.bundle",
        "rig_go": "T_5824",
        "mesh_bundle": "shared_chars_1.bundle",
        "mesh_pid": 1378786343357454374,
        "submesh_mats": [("all", "shared_env_0.bundle", -7332496750259260281, False, "pet_9001_main")],
        "clip_specs": [
            ("shared_chars_1.bundle", "mob_c7_001_c1_bas"),
            ("shared_chars_1.bundle", "mob_c7_001_c1_wa"),
            ("shared_chars_1.bundle", "mob_c7_001_c1_run"),
            ("shared_chars_1.bundle", "mob_c7_001_c1_ratt"),
        ],
        "bone_from_external": False,
    },
    {
        "model_id": 9002,
        "name": "Lãnh Mỹ (Bikini)",
        "rig_bundle": "map_yodongboss_play.bundle",
        "rig_go": "T_5858",
        "mesh_bundle": "shared_chars_3.bundle",
        "mesh_pid": 7714538614130463079,
        "submesh_mats": [
            ("idx:4", "map_yodongboss_play.bundle", 647, "transparent", "pet_9002_veil"),
            ("rest",  "shared_env_5.bundle", -9112788830816657558, False, "pet_9002_main"),
        ],
        "clip_specs": [
            ("shared_chars_3.bundle", "mob_c7_001_c3_bas"),
            ("shared_chars_3.bundle", "mob_c7_001_c3_wa"),
            ("shared_chars_3.bundle", "mob_c7_001_c3_run"),
            ("shared_chars_3.bundle", "mob_c7_001_c3_att"),
        ],
        "bone_from_external": False,
    },
    {
        "model_id": 9003,
        "name": "Xà Hạt Mỵ Cơ",
        "rig_bundle": "map_daidong_play.bundle",
        "rig_go": "MOB_mob_raid_002_h_사갈미희",
        "mesh_bundle": "shared_chars_2.bundle",
        "mesh_pid": 2852146358347571310,
        "submesh_mats": [
            ("idx:0", "shared_chars_0.bundle", -3546265705681256365, True,  "pet_9003_alpha"),
            ("rest",  "shared_env_2.bundle",    7080575298914920329, False, "pet_9003_main"),
        ],
        "clip_specs": [
            ("shared_chars_2.bundle", "mob_raid_002_h_bas"),
            ("shared_chars_2.bundle", "mob_raid_002_h_wa"),
            ("shared_chars_2.bundle", "mob_raid_002_h_run"),
            ("shared_chars_2.bundle", "mob_raid_002_h_satt"),
        ],
        "bone_from_external": False,
    },
    {
        "model_id": 9004,
        "name": "Bạch Phát Ma Nữ",
        "rig_bundle": "map_diemvuong_play.bundle",
        "rig_go": "T_4153",
        "mesh_bundle": "shared_chars_3.bundle",
        "mesh_pid": -8176564009554898858,
        "submesh_mats": [("all", "shared_env_5.bundle", -2551819454237504952, False, "pet_9004_main")],
        "clip_specs": [
            ("shared_chars_3.bundle", "mob_c3_019_bas"),
            ("shared_chars_3.bundle", "mob_c3_019_wa"),
            ("shared_chars_3.bundle", "mob_c3_019_run"),
            ("shared_chars_3.bundle", "mob_c3_019_att"),
        ],
        "bone_from_external": False,
    },
]


def cook_custom_pets(sh_p, urp_mat_tpl: dict, preload_table: list, pet_container_entries: list,
                     pet_records: list, anim_blobs: bytearray, reachable_global: set) -> None:
    """Cook custom boss/character models from local packs into sh_p + NDPET01 anim tables."""
    packs_dir = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
    env_cache = {}

    def get_env(bn: str):
        if bn not in env_cache:
            env_cache[bn] = UnityPy.load(os.path.join(packs_dir, bn))
        return env_cache[bn]

    def get_sf_with_obj(bn: str, pred):
        e = get_env(bn)
        for sf in e.file.files.values():
            if hasattr(sf, "objects") and pred(sf):
                return e, sf
        raise RuntimeError(f"Could not locate matching SerializedFile in {bn}")

    # Donor ObjectReaders from sh_p (each class)
    donors = {}
    for cls in (ClassIDType.GameObject, ClassIDType.Transform, ClassIDType.SkinnedMeshRenderer,
                ClassIDType.Mesh, ClassIDType.Material, ClassIDType.Texture2D):
        donors[cls] = next(o for o in sh_p.objects.values() if o.type == cls)

    next_pid = 9000001

    def alloc_pid() -> int:
        nonlocal next_pid
        while next_pid in sh_p.objects:
            next_pid += 1
        p = next_pid
        next_pid += 1
        return p

    from UnityPy.files.ObjectReader import ObjectReader

    created_tts = {}

    def add_obj(cls, tt: dict, fixed_pid: int = 0) -> int:
        npid = fixed_pid if fixed_pid else alloc_pid()
        d = donors[cls]
        o = object.__new__(ObjectReader)
        o.__dict__.update(d.__dict__)
        o.path_id = npid
        o.assets_file = sh_p
        o.data = b""
        o.save_typetree(tt)
        sh_p.objects[npid] = o
        created_tts[npid] = tt
        return npid

    custom_records = []
    custom_containers = []

    for spec in CUSTOM_PETS:
        mid = spec["model_id"]
        disp_name = spec["name"]
        rig_go_name = spec["rig_go"]
        _, rig_sf = get_sf_with_obj(
            spec["rig_bundle"],
            lambda sf: any(o.type == ClassIDType.GameObject and o.read_typetree().get("m_Name") == rig_go_name for o in sf.objects.values()),
        )
        r_gos = {o.path_id: o.read_typetree() for o in rig_sf.objects.values() if o.type == ClassIDType.GameObject}
        r_tfs = {o.path_id: o.read_typetree() for o in rig_sf.objects.values() if o.type == ClassIDType.Transform}
        r_smrs = {o.path_id: o.read_typetree() for o in rig_sf.objects.values() if o.type == ClassIDType.SkinnedMeshRenderer}

        src_root_gpid = next(pid for pid, g in r_gos.items() if g["m_Name"] == rig_go_name)
        src_root_tpid = next(c["component"]["m_PathID"] for c in r_gos[src_root_gpid]["m_Component"] if c["component"]["m_PathID"] in r_tfs)

        # Load source mesh
        m_env = get_env(spec["mesh_bundle"])
        m_sf = next(f for f in m_env.file.files.values() if hasattr(f, "objects"))
        if "mesh_pid" in spec:
            src_mesh_tt = m_sf.objects[spec["mesh_pid"]].read_typetree()
        else:
            src_mesh_tt = next(
                o.read_typetree()
                for o in m_sf.objects.values()
                if o.type == ClassIDType.Mesh and o.read_typetree().get("m_Name") == spec["mesh_name"]
            )
        src_mesh_tt["m_Name"] = f"pet_{mid}_mesh"
        new_mesh_pid = add_obj(ClassIDType.Mesh, src_mesh_tt)

        ab = src_mesh_tt["m_LocalAABB"]
        h = max(0.55, float(ab["m_Extent"]["y"]) * 2.0)
        dim = max(float(ab["m_Extent"]["x"]), float(ab["m_Extent"]["y"]), float(ab["m_Extent"]["z"])) * 2.0
        base_scale = min(1.15, 0.95 / h)
        if dim * base_scale > 1.50:
            base_scale = 1.50 / dim
        base_scale = max(0.15, min(1.15, base_scale))

        # Clone textures & build URP materials
        new_tex_pids = []
        sub_count = len(src_mesh_tt["m_SubMeshes"])
        mat_pid_by_sub = [0] * sub_count
        new_mat_pids = []
        for target_sel, t_bn, t_pid, cutout, mname in spec["submesh_mats"]:
            t_env = get_env(t_bn)
            t_sf = next(f for f in t_env.file.files.values() if hasattr(f, "objects") and t_pid in f.objects)
            t_tt = inline_tex_stream(t_sf.objects[t_pid].read_typetree(), t_env)
            t_tt["m_Name"] = f"{mname}_tex"
            nt_pid = add_obj(ClassIDType.Texture2D, t_tt)
            new_tex_pids.append(nt_pid)
            nm_tt = build_urp_mat_from_tex(urp_mat_tpl, mname, nt_pid, cutout=cutout)
            nm_pid = add_obj(ClassIDType.Material, nm_tt)
            new_mat_pids.append(nm_pid)
            if target_sel == "all":
                for si in range(sub_count):
                    mat_pid_by_sub[si] = nm_pid
            elif target_sel == "rest":
                for si in range(sub_count):
                    if mat_pid_by_sub[si] == 0:
                        mat_pid_by_sub[si] = nm_pid
            elif target_sel.startswith("idx:"):
                for tok in target_sel[4:].split(","):
                    si = int(tok)
                    if 0 <= si < sub_count:
                        mat_pid_by_sub[si] = nm_pid
        assert all(mp != 0 for mp in mat_pid_by_sub), f"pet_{mid}: unassigned submesh material: {mat_pid_by_sub}"

        # Collect source bone names for external mesh (z_w_swim) or source SMR
        ext_bone_names = None
        src_smr_tt = None
        if spec["bone_from_external"]:
            p_gos = {o.path_id: o.read_typetree() for o in m_sf.objects.values() if o.type == ClassIDType.GameObject}
            p_tfs = {o.path_id: o.read_typetree() for o in m_sf.objects.values() if o.type == ClassIDType.Transform}
            p_smrs = {o.path_id: o.read_typetree() for o in m_sf.objects.values() if o.type == ClassIDType.SkinnedMeshRenderer}
            swim_gp = next(pid for pid, g in p_gos.items() if g["m_Name"] == spec["mesh_name"] and any(c["component"]["m_PathID"] in p_smrs for c in g["m_Component"]))
            src_smr_tt = next(p_smrs[c["component"]["m_PathID"]] for c in p_gos[swim_gp]["m_Component"] if c["component"]["m_PathID"] in p_smrs)
            ext_bone_names = [p_gos[p_tfs[b["m_PathID"]]["m_GameObject"]["m_PathID"]]["m_Name"] for b in src_smr_tt["m_Bones"]]
        else:
            def find_smr(tp):
                nonlocal src_smr_tt
                gp = r_tfs[tp]["m_GameObject"]["m_PathID"]
                for c in r_gos[gp]["m_Component"]:
                    cp = c["component"]["m_PathID"]
                    if cp in r_smrs:
                        src_smr_tt = r_smrs[cp]
                        return
                for ch in r_tfs[tp]["m_Children"]:
                    if ch["m_PathID"] in r_tfs:
                        find_smr(ch["m_PathID"])
            find_smr(src_root_tpid)
        assert src_smr_tt is not None, f"pet_{mid}: source SMR not found"

        # Clone full GameObject + Transform hierarchy into sh_p with fresh PathIDs
        tf_old2new = {}
        tf_name2new = {}
        new_go_pids = []
        new_tf_pids = []
        src_smr_owner_tf = None

        def collect_tree(tp):
            tf_old2new[tp] = alloc_pid()
            for ch in r_tfs[tp]["m_Children"]:
                if ch["m_PathID"] in r_tfs:
                    collect_tree(ch["m_PathID"])

        collect_tree(src_root_tpid)

        def clone_node(tp, new_father_pid: int, is_root: bool):
            nonlocal src_smr_owner_tf
            old_t = r_tfs[tp]
            old_gpid = old_t["m_GameObject"]["m_PathID"]
            old_g = r_gos[old_gpid]
            new_tpid = tf_old2new[tp]
            new_gpid = alloc_pid()
            gname = f"pet_{mid}" if is_root else old_g["m_Name"]
            tf_name2new[gname] = new_tpid

            new_comps = [{"component": make_pptr(0, new_tpid)}]
            if not spec["bone_from_external"]:
                for c in old_g["m_Component"]:
                    cp = c["component"]["m_PathID"]
                    if cp in r_smrs and src_smr_owner_tf is None:
                        src_smr_owner_tf = new_tpid

            ng = {
                "m_Component": new_comps,
                "m_Layer": 0,
                "m_Name": gname,
                "m_Tag": 0,
                "m_IsActive": True,
            }
            add_obj(ClassIDType.GameObject, ng, new_gpid)
            new_go_pids.append(new_gpid)

            nt = {
                "m_GameObject": make_pptr(0, new_gpid),
                "m_LocalRotation": {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0} if is_root else copy.deepcopy(old_t["m_LocalRotation"]),
                "m_LocalPosition": {"x": 0.0, "y": 0.0, "z": 0.0} if is_root else copy.deepcopy(old_t["m_LocalPosition"]),
                "m_LocalScale": {"x": 1.0, "y": 1.0, "z": 1.0} if is_root else copy.deepcopy(old_t["m_LocalScale"]),
                "m_Children": [make_pptr(0, tf_old2new[ch["m_PathID"]]) for ch in old_t["m_Children"] if ch["m_PathID"] in tf_old2new],
                "m_Father": make_pptr(0, new_father_pid),
            }
            add_obj(ClassIDType.Transform, nt, new_tpid)
            new_tf_pids.append(new_tpid)

            for ch in old_t["m_Children"]:
                if ch["m_PathID"] in r_tfs:
                    clone_node(ch["m_PathID"], new_tpid, False)
            return new_gpid

        new_root_gpid = clone_node(src_root_tpid, 0, True)
        new_root_tpid = tf_old2new[src_root_tpid]

        # Build clean SkinnedMeshRenderer attached to either mesh child GO (bosses) or new child GO (bikini)
        if spec["bone_from_external"]:
            new_bones = [make_pptr(0, tf_name2new[bn]) for bn in ext_bone_names]
            new_root_bone = make_pptr(0, tf_name2new.get("Bip01", new_root_tpid))
            mesh_gpid = alloc_pid()
            mesh_tpid = alloc_pid()
        else:
            new_bones = [make_pptr(0, tf_old2new.get(b["m_PathID"], new_root_tpid)) for b in src_smr_tt["m_Bones"]]
            rb_old = src_smr_tt["m_RootBone"]["m_PathID"]
            new_root_bone = make_pptr(0, tf_old2new.get(rb_old, new_root_tpid))
            mesh_tpid = src_smr_owner_tf if src_smr_owner_tf is not None else new_root_tpid
            mesh_gpid = created_tts[mesh_tpid]["m_GameObject"]["m_PathID"]

        new_smr_tt = copy.deepcopy(donors[ClassIDType.SkinnedMeshRenderer].read_typetree())
        new_smr_tt["m_GameObject"] = make_pptr(0, mesh_gpid)
        new_smr_tt["m_Enabled"] = True
        new_smr_tt["m_CastShadows"] = 1
        new_smr_tt["m_ReceiveShadows"] = 1
        new_smr_tt["m_Materials"] = [make_pptr(0, mp) for mp in mat_pid_by_sub]
        new_smr_tt["m_LightmapIndex"] = 65535
        new_smr_tt["m_LightmapIndexDynamic"] = 65535
        new_smr_tt["m_ProbeAnchor"] = make_pptr(0, 0)
        new_smr_tt["m_LightProbeVolumeOverride"] = make_pptr(0, 0)
        new_smr_tt["m_Quality"] = 0
        new_smr_tt["m_UpdateWhenOffscreen"] = True
        new_smr_tt["m_SkinnedMotionVectors"] = False
        new_smr_tt["m_Mesh"] = make_pptr(0, new_mesh_pid)
        new_smr_tt["m_Bones"] = new_bones
        new_smr_tt["m_BlendShapeWeights"] = []
        new_smr_tt["m_RootBone"] = new_root_bone
        new_smr_tt["m_AABB"] = copy.deepcopy(ab)
        new_smr_tt["m_DirtyAABB"] = False
        new_smr_pid = add_obj(ClassIDType.SkinnedMeshRenderer, new_smr_tt)

        if spec["bone_from_external"]:
            # Create dedicated child GO/Transform for z_w_swim SMR under root Transform
            mg_tt = {
                "m_Component": [{"component": make_pptr(0, mesh_tpid)}, {"component": make_pptr(0, new_smr_pid)}],
                "m_Layer": 0, "m_Name": f"pet_{mid}_body", "m_Tag": 0, "m_IsActive": True,
            }
            add_obj(ClassIDType.GameObject, mg_tt, mesh_gpid)
            new_go_pids.append(mesh_gpid)
            mt_tt = {
                "m_GameObject": make_pptr(0, mesh_gpid),
                "m_LocalRotation": {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0},
                "m_LocalPosition": {"x": 0.0, "y": 0.0, "z": 0.0},
                "m_LocalScale": {"x": 1.0, "y": 1.0, "z": 1.0},
                "m_Children": [],
                "m_Father": make_pptr(0, new_root_tpid),
            }
            add_obj(ClassIDType.Transform, mt_tt, mesh_tpid)
            new_tf_pids.append(mesh_tpid)
            rt_tt = created_tts[new_root_tpid]
            rt_tt["m_Children"].append(make_pptr(0, mesh_tpid))
            sh_p.objects[new_root_tpid].save_typetree(rt_tt)
        else:
            mg_tt = created_tts[mesh_gpid]
            mg_tt["m_Component"].append({"component": make_pptr(0, new_smr_pid)})
            sh_p.objects[mesh_gpid].save_typetree(mg_tt)

        # Optional extra SMR parts sharing the same bone list (e.g. female face for swimsuit)
        extra_obj_pids = []
        for ep in spec.get("extra_parts") or []:
            ep_env = get_env(ep["mesh_bundle"])
            ep_sf = next(f for f in ep_env.file.files.values() if hasattr(f, "objects"))
            ep_mesh_src = next(
                o.read_typetree()
                for o in ep_sf.objects.values()
                if o.type == ClassIDType.Mesh and o.read_typetree().get("m_Name") == ep["mesh_name"]
            )
            sel_subs = [copy.deepcopy(ep_mesh_src["m_SubMeshes"][si]) for si in ep["submesh_indices"]]
            ep_mesh_tt = dict(ep_mesh_src)
            ep_mesh_tt["m_Name"] = f"pet_{mid}_{ep['part_tag']}_mesh"
            ep_mesh_tt["m_SubMeshes"] = sel_subs
            ep_mesh_tt["m_LocalAABB"] = copy.deepcopy(sel_subs[0]["localAABB"])
            ep_mesh_pid = add_obj(ClassIDType.Mesh, ep_mesh_tt)

            ep_tex_env = get_env(ep["tex_bundle"])
            ep_tex_sf = next(f for f in ep_tex_env.file.files.values() if hasattr(f, "objects"))
            ep_tex_tt = inline_tex_stream(ep_tex_sf.objects[ep["tex_pid"]].read_typetree(), ep_tex_env)
            ep_tex_tt["m_Name"] = f"pet_{mid}_{ep['part_tag']}_tex"
            ep_tex_pid = add_obj(ClassIDType.Texture2D, ep_tex_tt)

            ep_mat_tt = build_urp_mat_from_tex(
                urp_mat_tpl, f"pet_{mid}_{ep['part_tag']}", ep_tex_pid, cutout=ep.get("cutout", False)
            )
            ep_mat_pid = add_obj(ClassIDType.Material, ep_mat_tt)

            ep_gpid = alloc_pid()
            ep_tpid = alloc_pid()
            ep_smr_tt = copy.deepcopy(donors[ClassIDType.SkinnedMeshRenderer].read_typetree())
            ep_smr_tt["m_GameObject"] = make_pptr(0, ep_gpid)
            ep_smr_tt["m_Enabled"] = True
            ep_smr_tt["m_CastShadows"] = 1
            ep_smr_tt["m_ReceiveShadows"] = 1
            ep_smr_tt["m_Materials"] = [make_pptr(0, ep_mat_pid)] * len(sel_subs)
            ep_smr_tt["m_LightmapIndex"] = 65535
            ep_smr_tt["m_LightmapIndexDynamic"] = 65535
            ep_smr_tt["m_ProbeAnchor"] = make_pptr(0, 0)
            ep_smr_tt["m_LightProbeVolumeOverride"] = make_pptr(0, 0)
            ep_smr_tt["m_Quality"] = 0
            ep_smr_tt["m_UpdateWhenOffscreen"] = True
            ep_smr_tt["m_SkinnedMotionVectors"] = False
            ep_smr_tt["m_Mesh"] = make_pptr(0, ep_mesh_pid)
            ep_smr_tt["m_Bones"] = new_bones
            ep_smr_tt["m_BlendShapeWeights"] = []
            ep_smr_tt["m_RootBone"] = new_root_bone
            ep_smr_tt["m_AABB"] = copy.deepcopy(sel_subs[0]["localAABB"])
            ep_smr_tt["m_DirtyAABB"] = False
            ep_smr_pid = add_obj(ClassIDType.SkinnedMeshRenderer, ep_smr_tt)

            ep_go_tt = {
                "m_Component": [{"component": make_pptr(0, ep_tpid)}, {"component": make_pptr(0, ep_smr_pid)}],
                "m_Layer": 0, "m_Name": f"pet_{mid}_{ep['part_tag']}", "m_Tag": 0, "m_IsActive": True,
            }
            add_obj(ClassIDType.GameObject, ep_go_tt, ep_gpid)
            ep_tf_tt = {
                "m_GameObject": make_pptr(0, ep_gpid),
                "m_LocalRotation": {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0},
                "m_LocalPosition": {"x": 0.0, "y": 0.0, "z": 0.0},
                "m_LocalScale": {"x": 1.0, "y": 1.0, "z": 1.0},
                "m_Children": [],
                "m_Father": make_pptr(0, new_root_tpid),
            }
            add_obj(ClassIDType.Transform, ep_tf_tt, ep_tpid)
            rt_tt = created_tts[new_root_tpid]
            rt_tt["m_Children"].append(make_pptr(0, ep_tpid))
            sh_p.objects[new_root_tpid].save_typetree(rt_tt)

            new_go_pids.append(ep_gpid)
            new_tf_pids.append(ep_tpid)
            extra_obj_pids.extend([ep_mesh_pid, ep_tex_pid, ep_mat_pid, ep_smr_pid])

        # Compute valid bone paths from created_tts (never re-read donor reader!)
        valid_paths = set()
        def walk_vp(tpid, pref):
            tt = created_tts[tpid]
            for ch in tt["m_Children"]:
                cp = ch["m_PathID"]
                cg = created_tts[created_tts[cp]["m_GameObject"]["m_PathID"]]
                p = f"{pref}/{cg['m_Name']}" if pref else cg["m_Name"]
                valid_paths.add(p)
                walk_vp(cp, p)
        walk_vp(new_root_tpid, "")

        clip_tts = []
        for c_bn, c_name in spec["clip_specs"]:
            c_env = get_env(c_bn)
            c_sf = next(f for f in c_env.file.files.values() if hasattr(f, "objects"))
            c_tt = next(
                o.read_typetree()
                for o in c_sf.objects.values()
                if o.type == ClassIDType.AnimationClip and o.read_typetree().get("m_Name") == c_name
            )
            clip_tts.append(c_tt)

        anim_block, used_bones = build_anim_block_from_generic_clips(clip_tts, valid_paths)
        anim_off = len(anim_blobs)
        anim_blobs.extend(anim_block)

        pet_objs = set(new_go_pids + new_tf_pids + [new_smr_pid, new_mesh_pid] + new_mat_pids + new_tex_pids + extra_obj_pids)
        reachable_global.update(pet_objs)

        pidx0 = len(preload_table)
        for pid in sorted(pet_objs):
            preload_table.append(make_pptr(0, pid))
        preload_table.append(make_pptr(1, SH_GLTF_PBR))
        pcnt = len(preload_table) - pidx0
        custom_containers.append([
            f"pet_{mid}",
            {"preloadIndex": pidx0, "preloadSize": pcnt, "asset": make_pptr(0, new_root_gpid)},
        ])
        custom_records.append((mid, base_scale, anim_off, len(anim_block), disp_name))
        print(f"  [C] pet_{mid:4d} h={h:4.2f} dim={dim:4.2f} scale={base_scale:.3f} bones={len(used_bones):3d} anim={len(anim_block)//1024:3d}KB | {disp_name}")

    # Prepend custom pets to Page 1 (#01..#04)
    pet_container_entries[:0] = custom_containers
    pet_records[:0] = custom_records


def main() -> int:
    print(f"[1/4] Loading donor URP material template from {DONOR_BODY} ...")
    d_env = UnityPy.load(DONOR_BODY)
    d_sf = next(f for f in d_env.file.files.values() if hasattr(f, "objects"))
    shared_mats_ext = None
    for ext in d_sf.externals:
        if SHARED_MATS_CAB in ext.path:
            shared_mats_ext = ext
            break
    if shared_mats_ext is None:
        raise RuntimeError(f"Could not find {SHARED_MATS_CAB} external in {DONOR_BODY}")
    urp_mat_tpl = None
    for o in d_sf.objects.values():
        if o.type == ClassIDType.Material:
            tt = o.read_typetree()
            if tt["m_Shader"]["m_PathID"] == SH_GLTF_PBR:
                urp_mat_tpl = copy.deepcopy(tt)
                break
    if urp_mat_tpl is None:
        raise RuntimeError(f"Could not find SH_GLTF_PBR material template in {DONOR_BODY}")

    print(f"[2/4] Loading source pets bundle {SRC_BUNDLE} ...")
    env = UnityPy.load(SRC_BUNDLE)
    bf = env.file
    sh_p = bf.files["BuildPlayer-PetLib.sharedAssets"]
    sc_p = bf.files["BuildPlayer-PetLib"]

    petlib = next(o.read_typetree() for o in sc_p.objects.values() if o.type == ClassIDType.MonoBehaviour)
    models = list(petlib["Models"])
    prefabs = [p["m_PathID"] for p in petlib["Prefabs"]]
    names = list(petlib["Names"])
    assert len(models) == 40 and len(prefabs) == 40 and len(names) == 40

    # Cache object typetrees for traversal
    objs = sh_p.objects
    gos = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.GameObject}
    tfs = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.Transform}
    smrs = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.SkinnedMeshRenderer}
    meshes = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.Mesh}
    mats = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.Material}
    texs = {o.path_id: o.type for o in objs.values() if o.type == ClassIDType.Texture2D}
    anims = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.Animation}
    clips = {o.path_id: o.read_typetree() for o in objs.values() if o.type == ClassIDType.AnimationClip}

    # Build curated ordering: ICONIC_FIRST, then remaining sorted by model_id
    by_mid = {}
    for i, mid in enumerate(models):
        by_mid[mid] = (mid, prefabs[i], NAME_OVERRIDES.get(mid, names[i]))
    ordered = []
    seen = set()
    for mid in ICONIC_FIRST:
        if mid in by_mid:
            ordered.append(by_mid[mid])
            seen.add(mid)
    for mid in sorted(by_mid.keys()):
        if mid not in seen:
            ordered.append(by_mid[mid])

    print(f"[3/4] Extracting 30Hz animations & cooking 40 Pet prefabs ...")
    reachable_global = set()
    pet_records = []
    anim_blobs = bytearray()
    pet_container_entries = []
    preload_table = []

    def get_bone_paths(root_tf_pid: int) -> set:
        res = set()

        def walk(tpid: int, pref: str):
            for ch in tfs[tpid]["m_Children"]:
                cp = ch["m_PathID"]
                gn = gos[tfs[cp]["m_GameObject"]["m_PathID"]]["m_Name"]
                p = f"{pref}/{gn}" if pref else gn
                res.add(p)
                walk(cp, p)

        walk(root_tf_pid, "")
        return res

    # Track which materials we've already converted to URP
    converted_mats = set()

    for idx, (mid, go_pid, disp_name) in enumerate(ordered):
        root_go = gos[go_pid]
        root_tf_pid = next(c["component"]["m_PathID"] for c in root_go["m_Component"] if c["component"]["m_PathID"] in tfs)
        anim_pid = next(c["component"]["m_PathID"] for c in root_go["m_Component"] if c["component"]["m_PathID"] in anims)

        # Grab clips (idle, walk, run)
        clip_map = {}
        for ar in anims[anim_pid]["m_Animations"]:
            cpid = ar["m_PathID"]
            ct = clips[cpid]
            cname = ct["m_Name"].strip().lower()
            if cname in ("idle", "walk", "run"):
                clip_map[cname] = ct
        if "idle" not in clip_map or "walk" not in clip_map:
            raise RuntimeError(f"pet_{mid} missing idle/walk clip: {list(clip_map.keys())}")
        clip_idle = clip_map["idle"]
        clip_walk = clip_map["walk"]
        clip_run = clip_map.get("run", clip_walk)

        valid_bones = get_bone_paths(root_tf_pid)
        anim_block, used_bones = build_anim_block([clip_idle, clip_walk, clip_run], valid_bones)
        anim_off = len(anim_blobs)
        anim_blobs.extend(anim_block)

        # Traverse reachable subtree objects & measure mesh bounds
        pet_objs = set()
        min_y, max_y, max_dim = 999.0, -999.0, 0.0

        def walk_sub(tpid: int, is_root: bool):
            gpid = tfs[tpid]["m_GameObject"]["m_PathID"]
            pet_objs.add(gpid)
            pet_objs.add(tpid)

            g = gos[gpid]
            g["m_IsActive"] = True
            g["m_Layer"] = 0
            g["m_Tag"] = 0
            if is_root:
                g["m_Name"] = f"pet_{mid}"
                # Remove Animation component entry from root GO
                g["m_Component"] = [c for c in g["m_Component"] if c["component"]["m_PathID"] != anim_pid]
            objs[gpid].save_typetree(g)

            nonlocal min_y, max_y, max_dim
            for c in g["m_Component"]:
                cp = c["component"]["m_PathID"]
                if cp in smrs:
                    pet_objs.add(cp)
                    smr = smrs[cp]
                    mp = smr["m_Mesh"]["m_PathID"]
                    if mp in meshes:
                        pet_objs.add(mp)
                        ab = meshes[mp]["m_LocalAABB"]
                        cy = ab["m_Center"]["y"]
                        ex, ey, ez = ab["m_Extent"]["x"], ab["m_Extent"]["y"], ab["m_Extent"]["z"]
                        min_y = min(min_y, cy - ey)
                        max_y = max(max_y, cy + ey)
                        max_dim = max(max_dim, 2.0 * ex, 2.0 * ey, 2.0 * ez)
                        smr["m_AABB"] = copy.deepcopy(ab)
                    smr["m_UpdateWhenOffscreen"] = True
                    smr["m_LightmapIndex"] = 65535
                    smr["m_LightmapIndexDynamic"] = 65535
                    smr["m_ProbeAnchor"] = make_pptr(0, 0)
                    smr["m_LightProbeVolumeOverride"] = make_pptr(0, 0)
                    objs[cp].save_typetree(smr)

                    for mref in smr.get("m_Materials", []):
                        mpid = mref["m_PathID"]
                        if mpid in mats:
                            pet_objs.add(mpid)
                            sm = mats[mpid]
                            sp = sm.get("m_SavedProperties", {})
                            src_texs = {k: v for k, v in sp.get("m_TexEnvs", [])}
                            src_cols = {k: v for k, v in sp.get("m_Colors", [])}
                            for tkey in ("baseColorTexture", "emissiveTexture", "metallicRoughnessTexture", "normalTexture", "occlusionTexture"):
                                te = src_texs.get(tkey)
                                if te and te["m_Texture"]["m_FileID"] == 0 and te["m_Texture"]["m_PathID"] in texs:
                                    pet_objs.add(te["m_Texture"]["m_PathID"])
                            if mpid not in converted_mats:
                                converted_mats.add(mpid)
                                nt = copy.deepcopy(urp_mat_tpl)
                                nt["m_Name"] = sm.get("m_Name", f"pet_mat_{mpid}")
                                nt["m_Shader"] = make_pptr(1, SH_GLTF_PBR)
                                # Copy textures
                                for k, v in nt["m_SavedProperties"]["m_TexEnvs"]:
                                    if k in src_texs:
                                        se = src_texs[k]
                                        tp = se["m_Texture"]
                                        if tp["m_FileID"] == 0 and tp["m_PathID"] in texs:
                                            v["m_Texture"] = make_pptr(0, tp["m_PathID"])
                                        else:
                                            v["m_Texture"] = make_pptr(0, 0)
                                        v["m_Scale"] = se.get("m_Scale", {"x": 1.0, "y": 1.0})
                                        v["m_Offset"] = se.get("m_Offset", {"x": 0.0, "y": 0.0})
                                    else:
                                        v["m_Texture"] = make_pptr(0, 0)
                                # Preserve cull=0 (double-sided), roughness/metallic, colors
                                flt_map = dict(nt["m_SavedProperties"]["m_Floats"])
                                src_flts = dict(sp.get("m_Floats", []))
                                flt_map["_Cull"] = 0.0
                                flt_map["_BUILTIN_CullMode"] = 0.0
                                for fk in ("alphaCutoff", "metallicFactor", "roughnessFactor", "normalTexture_scale", "occlusionTexture_strength"):
                                    if fk in src_flts:
                                        flt_map[fk] = float(src_flts[fk])
                                nt["m_SavedProperties"]["m_Floats"] = [[k, v] for k, v in flt_map.items()]
                                col_map = dict(nt["m_SavedProperties"]["m_Colors"])
                                for ck in ("baseColorFactor", "emissiveFactor"):
                                    if ck in src_cols:
                                        col_map[ck] = src_cols[ck]
                                nt["m_SavedProperties"]["m_Colors"] = [[k, v] for k, v in col_map.items()]
                                objs[mpid].save_typetree(nt)

            for ch in tfs[tpid]["m_Children"]:
                walk_sub(ch["m_PathID"], False)

        walk_sub(root_tf_pid, True)
        reachable_global.update(pet_objs)

        h = (max_y - min_y) if max_y > min_y else 1.0
        dim = max_dim if max_dim > 0.1 else h
        base_scale = min(1.15, 0.95 / max(h, 0.55))
        if dim * base_scale > 1.50:
            base_scale = 1.50 / dim
        base_scale = max(0.08, min(1.25, base_scale))

        # Record AssetBundle preload & container entry
        pidx0 = len(preload_table)
        for pid in sorted(pet_objs):
            preload_table.append(make_pptr(0, pid))
        preload_table.append(make_pptr(1, SH_GLTF_PBR))
        pcnt = len(preload_table) - pidx0
        pet_container_entries.append([
            f"pet_{mid}",
            {"preloadIndex": pidx0, "preloadSize": pcnt, "asset": make_pptr(0, go_pid)},
        ])

        pet_records.append((mid, base_scale, anim_off, len(anim_block), disp_name))
        print(f"  [{idx:2d}] pet_{mid:4d} h={h:4.2f} dim={dim:4.2f} scale={base_scale:.3f} bones={len(used_bones):2d} anim={len(anim_block)//1024:3d}KB | {disp_name}")

    print(f"[3b/4] Cooking {len(CUSTOM_PETS)} custom Tuyệt Thế pets (Lãnh Mỹ, Bikini, Xà Hạt Mỵ Cơ, Bạch Phát Ma Nữ) ...")
    cook_custom_pets(sh_p, urp_mat_tpl, preload_table, pet_container_entries, pet_records, anim_blobs, reachable_global)

    # Write data_pets_anim.bin
    table_offset = 24
    table_size = len(pet_records) * 80
    data_start = table_offset + table_size
    anim_out = bytearray()
    anim_out.extend(struct.pack("<8sIIII", b"NDPET01\x00", 1, len(pet_records), table_offset, 0))
    for mid, base_scale, rel_off, anim_sz, disp_name in pet_records:
        anim_out.extend(struct.pack("<IfII", mid, base_scale, data_start + rel_off, anim_sz))
        anim_out.extend(clean_utf8_name(disp_name))
    anim_out.extend(anim_blobs)
    with open(OUT_ANIM, "wb") as fp:
        fp.write(anim_out)
    print(f"  Wrote {OUT_ANIM} ({len(anim_out):,} bytes)")

    # Locate AssetBundle object in sh_p before pruning
    ab_obj = next(o for o in objs.values() if o.type == ClassIDType.AssetBundle)
    ab_pid = ab_obj.path_id
    keep_pids = set(reachable_global)
    keep_pids.add(ab_pid)

    # Prune all non-reachable objects (Animation, AnimationClip, Shader, Cubemap, MonoScript, PreloadData, skybox Material)
    del_pids = [pid for pid in list(objs.keys()) if pid not in keep_pids]
    for pid in del_pids:
        del objs[pid]
    print(f"  Kept {len(objs)} objects, pruned {len(del_pids)} stripped/scene objects (converted {len(converted_mats)} materials to URP)")

    # Update AssetBundle metadata
    pet_container_entries.sort(key=lambda kv: kv[0].lower())
    abt = ab_obj.read_typetree()
    abt["m_Name"] = "data_pets"
    abt["m_AssetBundleName"] = "data_pets"
    abt["m_IsStreamedSceneAssetBundle"] = False
    abt["m_PreloadTable"] = preload_table
    abt["m_Container"] = pet_container_entries
    abt["m_MainAsset"] = {"preloadIndex": 0, "preloadSize": 0, "asset": make_pptr(0, 0)}
    abt["m_RuntimeCompatibility"] = 1
    abt["m_Dependencies"] = []
    ab_obj.save_typetree(abt)

    # Set externals to shared_mats_0.bundle ONLY, remove scene subfile, rename sharedAssets -> unique CAB
    sh_p.externals = [shared_mats_ext]
    del bf.files["BuildPlayer-PetLib"]
    del bf.files["BuildPlayer-PetLib.sharedAssets"]
    sh_p.name = NEW_CAB
    bf.files[NEW_CAB] = sh_p

    # Unity SerializedFile::GetObjectInfo binary-searches m_Objects by m_PathID
    sh_p.objects = dict(sorted(sh_p.objects.items(), key=lambda kv: kv[0]))

    out_bytes = bf.save(packer="lz4")
    with open(OUT_BUNDLE, "wb") as fp:
        fp.write(out_bytes)
    print(f"  Wrote {OUT_BUNDLE} ({len(out_bytes):,} bytes)")

    # [4/4] Self-verification
    print("[4/4] Self-verifying cooked bundle & animation binary ...")
    venv = UnityPy.load(OUT_BUNDLE)
    vbf = venv.file
    assert list(vbf.files.keys()) == [NEW_CAB], f"Unexpected subfiles: {list(vbf.files.keys())}"
    vsf = vbf.files[NEW_CAB]
    assert len(vsf.externals) == 1 and SHARED_MATS_CAB in vsf.externals[0].path, f"Bad externals: {[e.path for e in vsf.externals]}"

    vtypes = {}
    vgos = {}
    vtfs = {}
    vab = None
    for o in vsf.objects.values():
        vtypes[o.type.name] = vtypes.get(o.type.name, 0) + 1
        if o.type == ClassIDType.GameObject:
            vgos[o.path_id] = o.read_typetree()
        elif o.type == ClassIDType.Transform:
            vtfs[o.path_id] = o.read_typetree()
        elif o.type == ClassIDType.AssetBundle:
            vab = o.read_typetree()
    assert vab is not None and vab["m_IsStreamedSceneAssetBundle"] is False
    expected_cnt = len(pet_records)
    assert len(vab["m_Container"]) == expected_cnt
    vpids = list(vsf.objects.keys())
    assert vpids == sorted(vpids), "SerializedFile objects not strictly ascending by path_id"
    vkeys = [k for k, _ in vab["m_Container"]]
    assert vkeys == sorted(vkeys, key=str.lower), "AssetBundle m_Container not sorted"
    for forbidden in ("Animation", "AnimationClip", "Shader", "Cubemap", "MonoScript", "PreloadData"):
        assert vtypes.get(forbidden, 0) == 0, f"Forbidden type remained: {forbidden}={vtypes.get(forbidden)}"

    # Check zero broken internal PPtrs across GO, Transform, SMR, Material
    broken = 0
    for o in vsf.objects.values():
        if o.type in (ClassIDType.GameObject, ClassIDType.Transform, ClassIDType.SkinnedMeshRenderer, ClassIDType.Material):
            tt = o.read_typetree()
            def check_ref(val):
                nonlocal broken
                if isinstance(val, dict):
                    if "m_FileID" in val and "m_PathID" in val:
                        fid, pid = val["m_FileID"], val["m_PathID"]
                        if pid != 0:
                            if fid == 0 and pid not in vsf.objects:
                                broken += 1
                            elif fid == 1 and pid != SH_GLTF_PBR:
                                broken += 1
                            elif fid not in (0, 1):
                                broken += 1
                        return
                    for vv in val.values():
                        check_ref(vv)
                elif isinstance(val, list):
                    for vv in val:
                        check_ref(vv)
            check_ref(tt)
    assert broken == 0, f"Found {broken} broken PPtrs in {OUT_BUNDLE}!"

    # Verify anim binary + 100% bone paths match + unit quaternions
    raw = open(OUT_ANIM, "rb").read()
    magic, ver, pcnt, toff, _ = struct.unpack_from("<8sIIII", raw, 0)
    assert magic == b"NDPET01\x00" and ver == 1 and pcnt == expected_cnt and toff == 24
    root_go_by_name = {g["m_Name"]: pid for pid, g in vgos.items()}
    total_quats = 0
    max_q_err = 0.0
    for i in range(pcnt):
        mid, bscale, aoff, asz = struct.unpack_from("<IfII", raw, toff + i * 80)
        pname = f"pet_{mid}"
        assert pname in root_go_by_name, f"Missing {pname} in bundle"
        rg = vgos[root_go_by_name[pname]]
        rtf_pid = next(c["component"]["m_PathID"] for c in rg["m_Component"] if c["component"]["m_PathID"] in vtfs)
        valid_paths = set()
        def wp(tpid, pref):
            for ch in vtfs[tpid]["m_Children"]:
                cp = ch["m_PathID"]
                gn = vgos[vtfs[cp]["m_GameObject"]["m_PathID"]]["m_Name"]
                p = f"{pref}/{gn}" if pref else gn
                valid_paths.add(p)
                wp(cp, p)
        wp(rtf_pid, "")

        cur = aoff
        bcnt, ccnt = struct.unpack_from("<II", raw, cur)
        cur += 8
        assert ccnt == 4, f"{pname}: expected 4 clips, got {ccnt}"
        for _ in range(bcnt):
            blen = struct.unpack_from("<H", raw, cur)[0]
            cur += 2
            bp = raw[cur:cur + blen].decode("utf-8")
            cur += blen
            assert bp in valid_paths, f"{pname}: bone path missing in bundle: {bp}"
        cur = (cur + 3) & ~3
        for _ in range(ccnt):
            dur, sr, fcnt, rcnt, pcnt_tr = struct.unpack_from("<ffIII", raw, cur)
            cur += 20
            cur += rcnt * 2
            cur = (cur + 3) & ~3
            cur += pcnt_tr * 2
            cur = (cur + 3) & ~3
            nq = fcnt * rcnt
            qs = struct.unpack_from(f"<{nq * 4}f", raw, cur)
            cur += nq * 16
            for q0 in range(0, len(qs), 4):
                x, y, z, w = qs[q0], qs[q0 + 1], qs[q0 + 2], qs[q0 + 3]
                assert math.isfinite(x) and math.isfinite(y) and math.isfinite(z) and math.isfinite(w)
                err = abs(math.sqrt(x * x + y * y + z * z + w * w) - 1.0)
                if err > max_q_err:
                    max_q_err = err
            total_quats += nq
            np_ = fcnt * pcnt_tr
            ps = struct.unpack_from(f"<{np_ * 3}f", raw, cur)
            cur += np_ * 12
            for val in ps:
                assert math.isfinite(val)
        cur = (cur + 3) & ~3
        assert cur == aoff + asz, f"{pname}: anim size mismatch {cur} != {aoff + asz}"

    print(f"VERIFIED OK! types={vtypes}")
    print(f"  bundle: {expected_cnt}/{expected_cnt} prefabs, 0 broken PPtrs, 1 subfile ({NEW_CAB}), 1 external ({SHARED_MATS_CAB})")
    print(f"  anim:   {expected_cnt}/{expected_cnt} pets, {total_quats:,} unit quats checked (max norm err={max_q_err:.2e}), 0 NaN/Inf")
    return 0


if __name__ == "__main__":
    sys.exit(main())
