#!/usr/bin/env python3
"""
Port all 33 authentic PC Awaken Dark Soul & Eclipse VFX (9632..9660, 18112..18115)
directly from 9d awaken into output/9dragons_nx/assets/packs/data_fxv4_awaken.bundle:
  - Script:   9d awaken/data/Script/VISUALEFFECT.XES
  - Textures: 9d awaken/data/Texture/TR_VISUALEFFECT.XP (20 new ASTC_6x6 textures)
  - Models:   9d awaken/data/Model/MR_VISUALEFFECT.XP (4 new static X3D meshes)
  - Reuses 105 textures & 12 meshes from shared_fx_0.bundle (m_FileID=2)
  - Reuses matching M4_* materials & shader from shared_mats_0.bundle (m_FileID=1)
  - Registers data_fxv4_awaken in output/9dragons_nx/assets/packs/maps.json
"""
from __future__ import annotations

import copy
import hashlib
import io
import json
import math
import os
import struct
import sys
import zipfile
import UnityPy
from PIL import Image, ImageChops
import astc_encoder

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

import cook_awaken_gear as cag  # noqa: E402

ROOT = os.path.abspath(os.path.join(TOOLS_DIR, ".."))
AWK = os.path.join(ROOT, "9d awaken", "data")
PACKS = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
MAPS_JSON = os.path.join(PACKS, "maps.json")

XES_PATH = os.path.join(AWK, "Script", "VISUALEFFECT.XES")
TR_FX_PATH = os.path.join(AWK, "Texture", "TR_VISUALEFFECT.XP")
MR_FX_PATH = os.path.join(AWK, "Model", "MR_VISUALEFFECT.XP")

SHARED_MATS_BUNDLE = os.path.join(PACKS, "shared_mats_0.bundle")
SHARED_FX_BUNDLE = os.path.join(PACKS, "shared_fx_0.bundle")
TMPL_FX_BUNDLE = os.path.join(PACKS, "data_fxv4_2.bundle")
OUT_BUNDLE = os.path.join(PACKS, "data_fxv4_awaken.bundle")

NEW_CAB = "CAB-9d0000000000000000000000fxawaken"
QUAD_V_PID = 9013844198044572560
FX_SHADER_PID = 4411289670198943948
FX_SCRIPT_PID = 3372873574757315581

TARGET_EIDS = list(range(9632, 9661)) + [18112, 18113, 18114, 18115]

APK_PATH = os.path.join(ROOT, "input", "9D_Mobile_Test_0.3.61.apk")
REFINE_ICON_COLOUR_HASH = "88984088a11a8b44f8392e77feb67eb3"
REFINE_ICON_COLOUR_OUT = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data", REFINE_ICON_COLOUR_HASH)
EXPECTED_EXTERNALS = [
    "archive:/CAB-7672fbc30316eee2e9ff28bc98a3ba3f/CAB-7672fbc30316eee2e9ff28bc98a3ba3f",
    "archive:/CAB-81bab6cb7a0ec55d30e02f0a3b8f1c00/CAB-81bab6cb7a0ec55d30e02f0a3b8f1c00",
]
# 5 stock +20 weapon refine prefabs (read-only) -> +21..+25 clones (eid + 1..5)
REFINE_TEMPLATES = [
    ("data_fxv4_0.bundle", 75103),  # Sword
    ("data_fxv4_1.bundle", 75303),  # Gloves/Bracers
    ("data_fxv4_1.bundle", 75403),  # Dual Weapons
    ("data_fxv4_2.bundle", 75503),  # Spear/Polearm
    ("data_fxv4_2.bundle", 75603),  # Blade/Staff/Axe
]
# Calibrated RGB palettes matching the 5 authentic PC 9Dragons Awaken +21..+25 screenshots
# Tuned for FxV4Settings.additiveGain = 6.0f so colors stay deep & saturated without white-clipping
REFINE_PALETTES: dict[int, dict[str, tuple[tuple[float, float, float], tuple[float, float, float]]]] = {
    1: {  # +21: Deep Fiery Red-Orange flame + Golden-Orange spiral + Pitch-Black smoke
        "smoke":   ((0.00, 0.00, 0.00), (0.00, 0.00, 0.00)),
        "aura":    ((0.85, 0.08, 0.00), (0.70, 0.16, 0.00)),
        "flame1":  ((0.75, 0.16, 0.00), (0.65, 0.06, 0.00)),
        "flame2":  ((0.70, 0.06, 0.00), (0.55, 0.02, 0.00)),
        "ribbon1": ((0.90, 0.36, 0.01), (0.90, 0.36, 0.01)),
        "ribbon2": ((0.95, 0.46, 0.02), (0.95, 0.46, 0.02)),
        "sparks1": ((0.70, 0.12, 0.00), (0.50, 0.04, 0.00)),
        "sparks2": ((0.85, 0.22, 0.00), (0.75, 0.08, 0.00)),
        "sparks3": ((0.95, 0.30, 0.01), (0.80, 0.06, 0.00)),
    },
    2: {  # +22: Deep Crimson-Red/Orange flame & embers + Deep Royal Violet inner hilt core + Warm Golden-Orange spiral + Pitch-Black smoke
        "smoke":   ((0.00, 0.00, 0.00), (0.00, 0.00, 0.00)),
        "aura":    ((0.75, 0.05, 0.02), (0.82, 0.14, 0.01)),
        "flame1":  ((0.42, 0.02, 0.72), (0.32, 0.01, 0.62)),
        "flame2":  ((0.55, 0.02, 0.58), (0.38, 0.01, 0.68)),
        "ribbon1": ((0.92, 0.38, 0.02), (0.92, 0.38, 0.02)),
        "ribbon2": ((0.80, 0.22, 0.02), (0.80, 0.22, 0.02)),
        "sparks1": ((0.48, 0.02, 0.68), (0.65, 0.05, 0.12)),
        "sparks2": ((0.82, 0.10, 0.18), (0.85, 0.18, 0.02)),
        "sparks3": ((0.95, 0.28, 0.02), (0.80, 0.04, 0.04)),
    },
    3: {  # +23: Deep Vivid Emerald Green flame & sparks + Pure Yellow spiral ribbons + Black smoke
        "smoke":   ((0.00, 0.00, 0.00), (0.00, 0.00, 0.00)),
        "aura":    ((0.00, 0.78, 0.02), (0.02, 0.88, 0.04)),
        "flame1":  ((0.00, 0.65, 0.02), (0.00, 0.52, 0.01)),
        "flame2":  ((0.00, 0.60, 0.01), (0.00, 0.48, 0.01)),
        "ribbon1": ((0.96, 0.92, 0.04), (0.96, 0.92, 0.04)),
        "ribbon2": ((0.92, 0.84, 0.02), (0.92, 0.84, 0.02)),
        "sparks1": ((0.02, 0.65, 0.02), (0.00, 0.45, 0.01)),
        "sparks2": ((0.08, 0.88, 0.04), (0.00, 0.72, 0.02)),
        "sparks3": ((0.12, 0.95, 0.04), (0.00, 0.75, 0.02)),
    },
    4: {  # +24: Deep Electric Sapphire Blue flame & sparks + Crisp Pure White spiral ribbons + Black smoke
        "smoke":   ((0.00, 0.00, 0.00), (0.00, 0.00, 0.00)),
        "aura":    ((0.00, 0.12, 0.88), (0.02, 0.24, 0.95)),
        "flame1":  ((0.00, 0.14, 0.72), (0.00, 0.08, 0.60)),
        "flame2":  ((0.00, 0.10, 0.68), (0.00, 0.06, 0.55)),
        "ribbon1": ((0.94, 0.96, 1.00), (0.94, 0.96, 1.00)),
        "ribbon2": ((0.86, 0.90, 0.98), (0.86, 0.90, 0.98)),
        "sparks1": ((0.02, 0.18, 0.72), (0.00, 0.08, 0.55)),
        "sparks2": ((0.12, 0.36, 0.95), (0.02, 0.16, 0.82)),
        "sparks3": ((0.24, 0.50, 1.00), (0.02, 0.18, 0.85)),
    },
    5: {  # +25: Deep Cosmic Galaxy Violet-Black + Dark Space Crimson embers + Pale Ice-Blue-White spiral + Heaviest Black smoke
        "smoke":   ((0.00, 0.00, 0.00), (0.00, 0.00, 0.00)),
        "aura":    ((0.22, 0.02, 0.68), (0.34, 0.00, 0.28)),
        "flame1":  ((0.26, 0.02, 0.72), (0.18, 0.00, 0.52)),
        "flame2":  ((0.38, 0.00, 0.34), (0.20, 0.00, 0.58)),
        "ribbon1": ((0.58, 0.72, 1.00), (0.58, 0.72, 1.00)),
        "ribbon2": ((0.48, 0.56, 0.96), (0.48, 0.56, 0.96)),
        "sparks1": ((0.22, 0.04, 0.65), (0.16, 0.00, 0.42)),
        "sparks2": ((0.42, 0.52, 0.92), (0.38, 0.02, 0.55)),
        "sparks3": ((0.72, 0.06, 0.24), (0.30, 0.02, 0.68)),
    },
}
REFINE_ICON_HEX: dict[int, str] = {
    1: "FF5A1A",
    2: "E03578",
    3: "38FF5A",
    4: "3DA0FF",
    5: "C832FF",
}


def classify_refine_emitter(go_name: str, psr_rmode: int) -> str:
    n = go_name.lower()
    if "blackfog" in n or n.startswith("00_bongcloud02"):
        return "smoke"
    if n.startswith("01_bongcloud02"):
        return "aura"
    if n.startswith("02_bongcloud02"):
        return "flame1"
    if n.startswith("03_bongcloud02") or "pointlightning" in n:
        return "flame2"
    if psr_rmode == 4:
        if "_01" in n or "copy" in n:
            return "ribbon2"
        return "ribbon1"
    if n.startswith("05_particle 9") or "omni_" in n:
        return "sparks1"
    if n.startswith("06_particle 10") or "thunder_" in n:
        return "sparks2"
    if n.startswith("08_particle 10") or "particle 10 copy copy" in n:
        return "sparks3"
    raise ValueError(f"Unclassified refine emitter: {go_name!r} (rmode={psr_rmode})")


def recolor_refine_gradient(ps_tt: dict, c_start: tuple[float, float, float], c_end: tuple[float, float, float]) -> None:
    mg = ps_tt["ColorModule"]["gradient"]["maxGradient"]
    nk = max(1, min(8, int(mg.get("m_NumColorKeys", 8))))
    for k in range(8):
        key = mg[f"key{k}"]
        t = (k / (nk - 1)) if nk > 1 else 0.0
        t = min(1.0, max(0.0, t))
        key["r"] = float(c_start[0] + (c_end[0] - c_start[0]) * t)
        key["g"] = float(c_start[1] + (c_end[1] - c_start[1]) * t)
        key["b"] = float(c_start[2] + (c_end[2] - c_start[2]) * t)
        # Preserve original alpha key["a"], ctime*, atime*, m_NumColorKeys, m_NumAlphaKeys

KNOWN_ACT_SIZES = {
    1: 56, 2: 56, 3: 64, 4: 1, 5: 20, 6: 32, 7: 8, 8: 8,
    9: 12, 10: 88, 11: 5, 12: 8, 13: 0, 14: 36, 15: 29,
    16: 44, 17: 44, 18: 44, 19: 4, 20: 45, 21: 45,
    22: 257, 23: 8, 24: 20, 25: 24, 26: 20, 27: 36, 28: 44, 29: 28,
    30: 12, 31: 12, 32: 12, 33: 4,
}


def fnv64(s: str) -> int:
    h = 1469598103934665603
    for b in s.encode("utf-8"):
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    h &= 0x7FFFFFFFFFFFFFFF
    return h if h != 0 else 1


def pid_alloc(used: set[int], key: str) -> int:
    p = fnv64(key)
    while p in used or p == 0 or p == 1:
        p = (p + 1) & 0x7FFFFFFFFFFFFFFF
        if p == 0:
            p = 2
    used.add(p)
    return p


def parse_domain(buf: bytes, off: int) -> dict:
    # 44-byte McAfee/9D pDomain: type(u32) + 9 floats + 1 u32/float = 44B
    dtype = struct.unpack_from("<I", buf, off)[0]
    p = struct.unpack_from("<10f", buf, off + 4)
    return {"type": dtype, "p": p}


def domain_center(dom: dict) -> tuple[float, float, float]:
    t, p = dom["type"], dom["p"]
    if t == 0:  # Point
        return (p[0], p[1], p[2])
    if t == 1:  # Line
        return ((p[0] + p[3]) * 0.5, (p[1] + p[4]) * 0.5, (p[2] + p[5]) * 0.5)
    if t == 2:  # Triangle / Plane
        return (p[0] + 0.5 * p[3] + 0.5 * p[6], p[1] + 0.5 * p[4] + 0.5 * p[7], p[2] + 0.5 * p[5])
    if t == 4:  # Box
        return ((p[0] + p[3]) * 0.5, (p[1] + p[4]) * 0.5, (p[2] + p[5]) * 0.5)
    if t == 5:  # Sphere
        return (p[0], p[1], p[2])
    if t in (6, 7):  # Cylinder / Cone
        return ((p[0] + p[3]) * 0.5, (p[1] + p[4]) * 0.5, (p[2] + p[5]) * 0.5)
    if t == 8:  # Line / Blob
        return ((p[0] + p[3]) * 0.5, (p[1] + p[4]) * 0.5, (p[2] + p[5]) * 0.5)
    if t == 9:  # Disc
        return (p[0], p[1], p[2])
    # Unrecognized / corrupt domain type (e.g. FX_9653) — clamp safely
    return (
        p[0] if (not math.isnan(p[0]) and abs(p[0]) < 100.0) else 0.0,
        p[1] if (not math.isnan(p[1]) and abs(p[1]) < 100.0) else 0.0,
        p[2] if (not math.isnan(p[2]) and abs(p[2]) < 100.0) else 0.0,
    )


def domain_box_size(dom: dict) -> tuple[float, float, float]:
    t, p = dom["type"], dom["p"]
    if t == 0:
        return (0.0, 0.0, 0.0)
    if t in (1, 4, 8):
        return (abs(p[3] - p[0]), abs(p[4] - p[1]), abs(p[5] - p[2]))
    if t == 2:
        return (max(abs(p[3]), abs(p[6])), max(abs(p[4]), abs(p[7])), abs(p[5]))
    if t == 5:  # Sphere: radius in p[3] or p[6]
        r = max(abs(p[3]), abs(p[6]))
        return (2.0 * r, 2.0 * r, 2.0 * r)
    if t in (6, 7):  # Cylinder / Cone: center p[0..2]->p[3..5], radii p[6..7]
        r = max(abs(p[6]), abs(p[7]))
        h = abs(p[1] - p[4])
        return (2.0 * r, max(0.05, h), 2.0 * r)
    if t == 9:  # Disc: normal p[3..5], radii p[6..7]
        r = max(abs(p[6]), abs(p[7]))
        return (2.0 * r, 0.05, 2.0 * r)
    return (0.2, 0.2, 0.2)


def parse_xes(path: str):
    ves = open(path, "rb").read()
    # Section 1: 129 models
    p = 4
    n_models = struct.unpack_from("<I", ves, p)[0]
    p += 4
    models = []
    for _ in range(n_models):
        sl = struct.unpack_from("<I", ves, p)[0]
        p += 4
        s = ves[p : p + sl].decode("cp949", "replace").rstrip("\x00")
        p += sl
        bl = struct.unpack_from("<I", ves, p)[0]
        p += 4
        if bl > 0:
            p += bl
        ac = struct.unpack_from("<I", ves, p)[0]
        p += 4
        if ac > 0:
            if bl > 0:
                p += 68 * ac
            else:
                p += 4
                for _ in range(ac):
                    asl = struct.unpack_from("<I", ves, p)[0]
                    p += 4 + asl
        models.append(s)

    # Section 3: 1731 RenderStyles at 0x4cb6 (stride 732 bytes)
    base_rs = 0x4CB6
    n_rs = struct.unpack_from("<I", ves, 0x4CB2)[0]
    rs_list = []
    for i in range(n_rs):
        eb = ves[base_rs + i * 732 : base_rs + (i + 1) * 732]
        rname = eb[:40].split(b"\x00")[0].decode("cp949", "replace")
        tex0 = eb[240:304].split(b"\x00")[0].decode("cp949", "replace")
        blend_word = struct.unpack_from("<H", eb, 0x2C8)[0]
        rs_list.append({"name": rname, "tex": tex0, "blend_word": blend_word, "raw": eb})

    # Locate target effects
    effects = {}
    for eid in TARGET_EIDS:
        pat = struct.pack("<I", eid)
        pos = 0x13A24A
        found = None
        while True:
            idx = ves.find(pat, pos)
            if idx < 0:
                break
            v1, v2, v3 = struct.unpack_from("<III", ves, idx + 4)
            if v1 == 0 and v2 == 5 and 1 <= v3 <= 100:
                found = (idx, v3)
                break
            pos = idx + 1
        assert found is not None, f"Effect ID {eid} not found in VISUALEFFECT.XES!"
        off, n_em = found
        cur = off + 16
        ems = []
        for _ei in range(n_em):
            nl = struct.unpack_from("<I", ves, cur)[0]
            nm = ves[cur + 4 : cur + 4 + nl].decode("cp949", "replace")
            p0 = cur + 4 + nl
            en, max_time, life_mode, limit_time, max_p = struct.unpack_from("<IfIfI", ves, p0)
            change_time, n_styles = struct.unpack_from("<fI", ves, p0 + 33)
            rs_ids = [struct.unpack_from("<i", ves, p0 + 41 + si * 4)[0] for si in range(n_styles)]
            pm = p0 + 49 + n_styles * 36
            link = struct.unpack_from("<i", ves, pm - 8)[0]
            limit_rot = struct.unpack_from("<i", ves, pm - 4)[0]
            em_link = struct.unpack_from("<i", ves, pm + 0)[0]
            link_flags = struct.unpack_from("<i", ves, pm + 4)[0]
            mod_id = struct.unpack_from("<i", ves, pm + 8)[0]
            view = struct.unpack_from("<i", ves, pm + 44)[0]
            obj = struct.unpack_from("<i", ves, pm + 48)[0]
            init_rot = struct.unpack_from("<3f", ves, pm + 52)
            rot_anim = struct.unpack_from("<3f", ves, pm + 64)
            arb = struct.unpack_from("<3f", ves, pm + 76)
            init_scale = struct.unpack_from("<3f", ves, pm + 92)
            n_act = struct.unpack_from("<I", ves, pm + 264)[0]
            ap = pm + 268
            acts = []
            for ai in range(n_act):
                at, f1, f2, t0, t1 = struct.unpack_from("<IIIff", ves, ap)
                pay = ves[ap + 20 : ap + 20 + KNOWN_ACT_SIZES[at]]
                if at == 22:
                    ap += 20 + 257
                    if ai + 1 < n_act and struct.unpack_from("<I", ves, ap)[0] == 0:
                        ap += 8
                else:
                    ap += 20 + KNOWN_ACT_SIZES[at]
                acts.append({"type": at, "f1": f1, "f2": f2, "t0": t0, "t1": t1, "pay": pay})
            ems.append({
                "name": nm,
                "en": int(en),
                "max_time": max(0.05, float(max_time)),
                "life_mode": int(life_mode),
                "limit_time": float(limit_time),
                "change_time": float(change_time),
                "ntex": int(n_styles),
                "start_t": 0.0,
                "end_t": max(0.05, float(max_time)),
                "max_p": max(1, min(int(max_p), 500)),
                "rs_id": rs_ids[0] if rs_ids else -1,
                "link": int(link),
                "limit_rot": int(limit_rot),
                "em_link": int(em_link),
                "link_type": int(link),
                "link_flags": int(link_flags),
                "mod_id": mod_id,
                "view": int(view),
                "obj": int(obj),
                "rmode": int(obj),
                "base_rot": [float(x) for x in init_rot],
                "rot_anim": [float(x) for x in rot_anim],
                "arb": [float(x) for x in arb],
                "init_rot": init_rot,
                "init_scale": init_scale,
                "acts": acts,
            })
            cur = ap
        effects[eid] = ems
    return models, rs_list, effects


def parse_static_x3d(raw: bytes) -> dict:
    nlen = struct.unpack_from("<I", raw, 0x4C)[0]
    pos = 0x50 + nlen + 4 + 68
    tlen = struct.unpack_from("<I", raw, pos)[0]
    pos += 4
    tname = raw[pos : pos + tlen].decode("cp949", "replace")
    pos += tlen
    vc = struct.unpack_from("<I", raw, pos)[0]
    pos += 4
    verts = [struct.unpack_from("<8f", raw, pos + i * 32) for i in range(vc)]
    pos += vc * 32
    ic = struct.unpack_from("<I", raw, pos)[0]
    pos += 4
    idxs = struct.unpack_from(f"<{ic}H", raw, pos)
    pos += ic * 2
    assert pos + 4 == len(raw), f"Static X3D EOF mismatch: pos={pos} len={len(raw)}"
    return {"tex": tname, "verts": verts, "idxs": idxs}


def build_static_mesh_tt(tmpl_tt: dict, name: str, parsed: dict) -> dict:
    tt = {k: (v if k in ("m_VertexData", "m_IndexBuffer", "m_SubMeshes", "m_LocalAABB", "m_StreamData") else copy.deepcopy(v)) for k, v in tmpl_tt.items()}
    tt["m_VertexData"] = {k: (bytes(v) if isinstance(v, (bytes, bytearray, memoryview)) else copy.deepcopy(v)) for k, v in tmpl_tt["m_VertexData"].items()}
    tt["m_Name"] = name
    vbuf = bytearray()
    min_p = [1e9, 1e9, 1e9]
    max_p = [-1e9, -1e9, -1e9]
    for px, py, pz, nx, ny, nz, u, v in parsed["verts"]:
        ux, uy, uz = -px, py, pz
        unx, uny, unz = -nx, ny, nz
        vbuf.extend(struct.pack("<8f", ux, uy, uz, unx, uny, unz, u, 1.0 - v))
        if ux < min_p[0]: min_p[0] = ux
        if uy < min_p[1]: min_p[1] = uy
        if uz < min_p[2]: min_p[2] = uz
        if ux > max_p[0]: max_p[0] = ux
        if uy > max_p[1]: max_p[1] = uy
        if uz > max_p[2]: max_p[2] = uz
    ibuf = bytearray()
    idxs = parsed["idxs"]
    icnt = 0
    for t in range(0, len(idxs) - 2, 3):
        ibuf.extend(struct.pack("<3H", idxs[t], idxs[t + 2], idxs[t + 1]))
        icnt += 3
    cx = (min_p[0] + max_p[0]) * 0.5
    cy = (min_p[1] + max_p[1]) * 0.5
    cz = (min_p[2] + max_p[2]) * 0.5
    ex = max(0.01, (max_p[0] - min_p[0]) * 0.5)
    ey = max(0.01, (max_p[1] - min_p[1]) * 0.5)
    ez = max(0.01, (max_p[2] - min_p[2]) * 0.5)
    tt["m_SubMeshes"] = [{
        "firstByte": 0, "indexCount": icnt, "topology": 0,
        "baseVertex": 0, "firstVertex": 0, "vertexCount": len(parsed["verts"]),
        "localAABB": {"m_Center": {"x": cx, "y": cy, "z": cz}, "m_Extent": {"x": ex, "y": ey, "z": ez}},
    }]
    tt["m_IndexFormat"] = 0
    tt["m_IndexBuffer"] = list(ibuf)
    tt["m_VertexData"]["m_VertexCount"] = len(parsed["verts"])
    tt["m_VertexData"]["m_DataSize"] = bytes(vbuf)
    tt["m_LocalAABB"] = {"m_Center": {"x": cx, "y": cy, "z": cz}, "m_Extent": {"x": ex, "y": ey, "z": ez}}
    if "m_MeshCompression" in tt:
        tt["m_MeshCompression"] = 0
    if "m_StreamData" in tt:
        tt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
    return tt


def encode_astc6_tex_tt(tmpl_tt: dict, name: str, raw_tga: bytes, ctx, swiz) -> dict:
    im = Image.open(io.BytesIO(raw_tga)).convert("RGBA")
    # Convert opaque 24-bit additive TGAs (e.g. smalllighting_k01, ma_01) to luma-alpha
    # so ASTC 6x6 block noise on black borders never glows as wide solid boxes under additiveGain=6.0.
    if im.getextrema()[3] == (255, 255):
        r_ch, g_ch, b_ch, _ = im.split()
        a_ch = ImageChops.lighter(ImageChops.lighter(r_ch, g_ch), b_ch)
        im = Image.merge("RGBA", (r_ch, g_ch, b_ch, a_ch))
    if im.width > 512 or im.height > 512:
        im = im.resize((min(512, im.width), min(512, im.height)), Image.Resampling.LANCZOS)
    w, h = im.size
    im_flip = im.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    aimg = astc_encoder.ASTCImage(astc_encoder.ASTCType.U8, w, h, 1, im_flip.tobytes())
    comp = bytes(ctx.compress(aimg, swiz))
    tt = {k: (b"" if k == "image data" else copy.deepcopy(v)) for k, v in tmpl_tt.items()}
    tt["m_Name"] = name
    tt["m_Width"] = w
    tt["m_Height"] = h
    tt["m_CompleteImageSize"] = len(comp)
    tt["m_TextureFormat"] = 50  # ASTC_6x6
    tt["m_MipCount"] = 1
    tt["m_IsReadable"] = False
    tt["image data"] = comp
    tt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
    return tt


def make_flat_curve(val: float = 1.0) -> dict:
    return {
        "m_Curve": [
            {"time": 0.0, "value": val, "inSlope": 0.0, "outSlope": 0.0, "weightedMode": 0, "inWeight": 0.0, "outWeight": 0.33333334},
            {"time": 1.0, "value": val, "inSlope": 0.0, "outSlope": 0.0, "weightedMode": 0, "inWeight": 0.33333334, "outWeight": 0.0},
        ],
        "m_PreInfinity": 2, "m_PostInfinity": 2, "m_RotationOrder": 4,
    }


def make_linear_curve(v0: float, v1: float) -> dict:
    slope = v1 - v0
    return {
        "m_Curve": [
            {"time": 0.0, "value": v0, "inSlope": slope, "outSlope": slope, "weightedMode": 0, "inWeight": 0.0, "outWeight": 0.33333334},
            {"time": 1.0, "value": v1, "inSlope": slope, "outSlope": slope, "weightedMode": 0, "inWeight": 0.33333334, "outWeight": 0.0},
        ],
        "m_PreInfinity": 2, "m_PostInfinity": 2, "m_RotationOrder": 4,
    }


def clamp01(x: float) -> float:
    return 0.0 if (math.isnan(x) or x < 0.0) else (1.0 if x > 1.0 else float(x))


def make_color_gradient(r: float, g: float, b: float, a: float, additive: bool) -> dict:
    # 8-stop smooth fade matching Unity FX_18069 (additive fades RGB & A together)
    ts = [0.0, 0.05, 0.15, 0.30, 0.50, 0.70, 0.88, 1.0]
    fs = [1.0, 1.0, 0.85, 0.65, 0.42, 0.22, 0.08, 0.0]
    grad = {}
    for i, (t, f) in enumerate(zip(ts, fs)):
        if additive:
            grad[f"key{i}"] = {"r": clamp01(r * f), "g": clamp01(g * f), "b": clamp01(b * f), "a": clamp01(a * f)}
        else:
            grad[f"key{i}"] = {"r": clamp01(r), "g": clamp01(g), "b": clamp01(b), "a": clamp01(a * f)}
        grad[f"ctime{i}"] = int(round(t * 65535))
        grad[f"atime{i}"] = int(round(t * 65535))
    grad["m_Mode"] = 0
    grad["m_ColorSpace"] = -1
    grad["m_NumColorKeys"] = 8
    grad["m_NumAlphaKeys"] = 8
    return grad


def main():
    print("=== cook_awaken_vfx.py (33 authentic PC Awaken VFX) ===")
    models, rs_list, effects = parse_xes(XES_PATH)
    print(f"Parsed XES: {len(models)} models, {len(rs_list)} RenderStyles, {len(effects)} target effects")

    tr_fx = cag.XpArchive(TR_FX_PATH)
    mr_fx = cag.XpArchive(MR_FX_PATH)

    # Load shared_fx_0 (m_FileID=2) & shared_mats_0 (m_FileID=1) lookup maps
    sfx_env = UnityPy.load(SHARED_FX_BUNDLE)
    sfx_tex_pids = {}
    sfx_pid_to_stem = {}
    sfx_mesh_pids = {}
    tmpl_tex_tt = None
    tmpl_mesh_tt = None
    for o in sfx_env.objects:
        if o.type.name == "Texture2D":
            tt = o.read_typetree()
            stem_l = tt["m_Name"].lower()
            sfx_tex_pids[stem_l] = o.path_id
            sfx_pid_to_stem[o.path_id] = stem_l
            if tmpl_tex_tt is None and tt["m_TextureFormat"] == 50:
                tmpl_tex_tt = tt
        elif o.type.name == "Mesh":
            tt = o.read_typetree()
            sfx_mesh_pids[tt["m_Name"].lower()] = o.path_id
            if tt["m_Name"] == "stone_001":
                tmpl_mesh_tt = tt
    assert tmpl_tex_tt is not None and tmpl_mesh_tt is not None

    sm_env = UnityPy.load(SHARED_MATS_BUNDLE)
    sm_mats_by_key = {}
    sm_mats_by_stem = {}
    measan_mat_pid = None
    steam_mat_pid = None
    tmpl_mat_tt = None
    for o in sm_env.objects:
        if o.type.name == "Material":
            tt = o.read_typetree()
            nm = tt["m_Name"]
            if nm == "M4_mokwind2_One_One_z0_c0_x2_a1":
                tmpl_mat_tt = tt
            elif nm == "M4_measan_SrcAlpha_OneMinusSrcAlpha_z0_c0_x1_a1":
                measan_mat_pid = o.path_id
            elif nm == "M4_steam_0014_SrcAlpha_OneMinusSrcAlpha_z0_c0_x1_a1":
                steam_mat_pid = o.path_id
            if nm.startswith("M4_"):
                fl = dict(tt["m_SavedProperties"]["m_Floats"])
                sb, db = int(fl.get("_SrcBlend", 1)), int(fl.get("_DstBlend", 1))
                cull = int(fl.get("_Cull", 0))
                mul = float(fl.get("_Mul", 1.0))
                amul = float(fl.get("_AMul", 1.0))
                # Only reuse clean SrcAlpha double-sided 1x materials (avoid One_One / SrcColor / Cull!=0 / Mul>1 blowouts)
                for is_add in (0, 1):
                    want_db = 1 if is_add else 10
                    if sb == 5 and db == want_db and cull == 0 and abs(mul - 1.0) < 0.05 and abs(amul - 1.0) < 0.05:
                        for tk, tv in tt["m_SavedProperties"]["m_TexEnvs"]:
                            if tk == "_MainTex":
                                tpid = tv["m_Texture"]["m_PathID"]
                                sm_mats_by_key.setdefault((tpid, is_add), (o.path_id, nm))
                                if tpid in sfx_pid_to_stem:
                                    sm_mats_by_stem.setdefault((sfx_pid_to_stem[tpid], is_add), (o.path_id, nm))
    assert tmpl_mat_tt is not None
    assert measan_mat_pid == 3971485854175278842, f"Unexpected measan_mat_pid: {measan_mat_pid}"
    assert steam_mat_pid is not None, "Missing M4_steam_0014_SrcAlpha_OneMinusSrcAlpha_z0_c0_x1_a1"

    # Load template objects from data_fxv4_2.bundle (FX_18069)
    t_env = UnityPy.load(TMPL_FX_BUNDLE)
    t_sf = next(v for k, v in t_env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    t_objs = {o.path_id: o for o in t_env.objects}
    t_ab_obj = next(o for o in t_env.objects if o.type.name == "AssetBundle")
    t_ab_tt = t_ab_obj.read_typetree()
    c18069 = next(v for k, v in t_ab_tt["m_Container"] if "fx_18069" in k.lower())
    r_go_o = t_objs[c18069["asset"]["m_PathID"]]
    r_go_tt = r_go_o.read_typetree()
    r_tf_o = next(t_objs[c["component"]["m_PathID"]] for c in r_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "Transform")
    r_ps_o = next(t_objs[c["component"]["m_PathID"]] for c in r_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "ParticleSystem")
    r_psr_o = next(t_objs[c["component"]["m_PathID"]] for c in r_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "ParticleSystemRenderer")

    ch0_tf_tt = t_objs[r_tf_o.read_typetree()["m_Children"][0]["m_PathID"]].read_typetree()
    ch0_go_o = t_objs[ch0_tf_tt["m_GameObject"]["m_PathID"]]
    ch0_go_tt = ch0_go_o.read_typetree()
    ch0_tf_o = next(t_objs[c["component"]["m_PathID"]] for c in ch0_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "Transform")
    ch0_mb_o = next(t_objs[c["component"]["m_PathID"]] for c in ch0_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "MonoBehaviour")
    ch0_ps_o = next(t_objs[c["component"]["m_PathID"]] for c in ch0_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "ParticleSystem")
    ch0_psr_o = next(t_objs[c["component"]["m_PathID"]] for c in ch0_go_tt["m_Component"] if t_objs[c["component"]["m_PathID"]].type.name == "ParticleSystemRenderer")

    # Save exact raw template objects for cloning
    proto = {
        "go": r_go_o, "tf": r_tf_o, "ps": r_ps_o, "psr": r_psr_o,
        "c_go": ch0_go_o, "c_tf": ch0_tf_o, "c_mb": ch0_mb_o, "c_ps": ch0_ps_o, "c_psr": ch0_psr_o,
        "tex": next(o for o in sfx_env.objects if o.type.name == "Texture2D"),
        "mesh": next(o for o in sfx_env.objects if o.type.name == "Mesh" and o.read_typetree()["m_Name"] == "stone_001"),
        "mat": next(o for o in sm_env.objects if o.type.name == "Material" and o.read_typetree()["m_Name"] == "M4_mokwind2_One_One_z0_c0_x2_a1"),
        "ms": next(o for o in t_env.objects if o.type.name == "MonoScript"),
    }

    # Build fresh SerializedFile cloned from t_sf
    out_env = UnityPy.load(TMPL_FX_BUNDLE)
    # Replace bundle CAB key and drop any leftover files (especially .resS) to avoid Unity CAB collisions
    old_cab = next(k for k in list(out_env.file.files.keys()) if k.startswith("CAB-") and not k.endswith(".resS"))
    out_sf = out_env.file.files.pop(old_cab)
    out_sf.name = NEW_CAB
    out_env.file.files[NEW_CAB] = out_sf
    for k in list(out_env.file.files.keys()):
        if k != NEW_CAB:
            out_env.file.files.pop(k, None)
    out_sf.objects.clear()

    # Copy helper using ObjectReader cloning
    from UnityPy.files.ObjectReader import ObjectReader
    from UnityPy.streams import EndianBinaryReader

    used_pids: set[int] = {1}

    def register_type(src_reader):
        st = src_reader.serialized_type
        if st is None:
            return src_reader.type_id
        for idx, t in enumerate(out_sf.types):
            if t.class_id == st.class_id and t.script_type_index == st.script_type_index:
                return idx
        out_sf.types.append(st)
        return len(out_sf.types) - 1

    def clone_reader(src_reader, pid: int, raw_bytes: bytes | None = None):
        obj = object.__new__(ObjectReader)
        obj.__dict__.update(src_reader.__dict__)
        obj.assets_file = out_sf
        obj.path_id = pid
        obj.type_id = register_type(src_reader)
        if raw_bytes is not None:
            obj.data = raw_bytes
            obj.byte_size = len(raw_bytes)
            obj.reader = EndianBinaryReader(raw_bytes, endian=src_reader.reader.endian)
            obj.byte_start = 0
        return obj

    def add_obj(src_reader, pid: int, tt: dict):
        tmp = object.__new__(ObjectReader)
        tmp.__dict__.update(src_reader.__dict__)
        tmp.assets_file = out_sf
        tmp.path_id = pid
        tmp.type_id = register_type(src_reader)
        tmp.save_typetree(tt, src_reader.serialized_type.nodes if src_reader.serialized_type else None)
        out_sf.objects[pid] = tmp
        return tmp

    # Copy MonoScript (path_id MUST stay FX_SCRIPT_PID=3372873574757315581!)
    ms_obj = clone_reader(proto["ms"], FX_SCRIPT_PID, bytes(proto["ms"].get_raw_data()))
    out_sf.objects[FX_SCRIPT_PID] = ms_obj
    used_pids.add(FX_SCRIPT_PID)

    # ASTC 6x6 encoder for 20 new textures
    astc_cfg = astc_encoder.ASTCConfig(astc_encoder.ASTCProfile.LDR, 6, 6, 1, astc_encoder.ASTCQualityPreset.FAST)
    astc_ctx = astc_encoder.ASTCContext(astc_cfg)
    astc_swiz = astc_encoder.ASTCSwizzle.from_str("rgba")

    local_tex_pids: dict[str, int] = {}
    local_mesh_pids: dict[str, int] = {}
    local_mat_pids: dict[tuple[str, int], tuple[int, int]] = {}  # (tex_stem, is_add) -> (file_id, path_id)

    def ensure_tex(tex_file: str) -> tuple[int, int]:
        stem = os.path.splitext(os.path.basename(tex_file))[0].lower()
        if not stem:
            return (0, 0)
        if stem in sfx_tex_pids:
            return (2, sfx_tex_pids[stem])
        if stem in local_tex_pids:
            return (0, local_tex_pids[stem])
        raw = tr_fx.read_by_stem(stem)
        assert raw is not None, f"Missing FX texture {tex_file} in TR_VISUALEFFECT.XP!"
        pid = pid_alloc(used_pids, f"awaken_fx_tex:{stem}")
        tt = encode_astc6_tex_tt(tmpl_tex_tt, stem, raw[1], astc_ctx, astc_swiz)
        add_obj(proto["tex"], pid, tt)
        local_tex_pids[stem] = pid
        return (0, pid)

    def ensure_mesh(mod_file: str) -> tuple[int, int]:
        stem = os.path.splitext(os.path.basename(mod_file))[0].lower()
        if not stem:
            return (2, QUAD_V_PID)
        if stem in sfx_mesh_pids:
            return (2, sfx_mesh_pids[stem])
        if stem in local_mesh_pids:
            return (0, local_mesh_pids[stem])
        raw = mr_fx.read_exact(mod_file.lower())
        assert raw is not None, f"Missing FX mesh {mod_file} in MR_VISUALEFFECT.XP!"
        parsed = parse_static_x3d(raw)
        pid = pid_alloc(used_pids, f"awaken_fx_mesh:{stem}")
        tt = build_static_mesh_tt(tmpl_mesh_tt, stem, parsed)
        add_obj(proto["mesh"], pid, tt)
        local_mesh_pids[stem] = pid
        return (0, pid)

    def ensure_mat(tex_file: str, is_add: int) -> tuple[int, int]:
        stem = os.path.splitext(os.path.basename(tex_file))[0].lower()
        key = (stem, is_add)
        if key in local_mat_pids:
            return local_mat_pids[key]
        tfid, tpid = ensure_tex(tex_file)
        if key in sm_mats_by_stem:
            mpid = sm_mats_by_stem[key][0]
            local_mat_pids[key] = (1, mpid)
            return (1, mpid)
        if tfid == 2 and (tpid, is_add) in sm_mats_by_key:
            mpid = sm_mats_by_key[(tpid, is_add)][0]
            local_mat_pids[key] = (1, mpid)
            return (1, mpid)
        # Create local material using original shader FX_SHADER_PID (m_FileID=1)
        pid = pid_alloc(used_pids, f"awaken_fx_mat:{stem}:{is_add}")
        tt = copy.deepcopy(tmpl_mat_tt)
        tt["m_Name"] = f"MAW_{stem}_{'Add' if is_add else 'Alpha'}"
        tt["m_Shader"] = {"m_FileID": 1, "m_PathID": FX_SHADER_PID}
        tt["m_SavedProperties"]["m_TexEnvs"] = [
            ("_MainTex", {"m_Texture": {"m_FileID": tfid, "m_PathID": tpid}, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}})
        ]
        sb = 5.0
        db = 1.0 if is_add else 10.0
        tt["m_SavedProperties"]["m_Floats"] = [
            ("_AMul", 1.0), ("_Additive", 1.0 if is_add else 0.0), ("_Cull", 0.0),
            ("_DstBlend", db), ("_Mul", 1.0), ("_SrcBlend", sb),
            ("_ZTest", 4.0), ("_ZWrite", 0.0),
        ]
        add_obj(proto["mat"], pid, tt)
        local_mat_pids[key] = (0, pid)
        return (0, pid)

    # Pre-warm templates as dicts once
    tmpl_r_go = proto["go"].read_typetree()
    tmpl_r_tf = proto["tf"].read_typetree()
    tmpl_r_ps = proto["ps"].read_typetree()
    tmpl_r_psr = proto["psr"].read_typetree()
    tmpl_c_go = proto["c_go"].read_typetree()
    tmpl_c_tf = proto["c_tf"].read_typetree()
    tmpl_c_mb = proto["c_mb"].read_typetree()
    tmpl_c_ps = proto["c_ps"].read_typetree()
    tmpl_c_psr = proto["c_psr"].read_typetree()

    preload_table = []
    containers = []
    addrs = []

    for eid in sorted(effects.keys()):
        ems = effects[eid]
        prefab_pids = []
        r_go_pid = pid_alloc(used_pids, f"fx_{eid}:go")
        r_tf_pid = pid_alloc(used_pids, f"fx_{eid}:tf")
        r_ps_pid = pid_alloc(used_pids, f"fx_{eid}:ps")
        r_psr_pid = pid_alloc(used_pids, f"fx_{eid}:psr")

        child_tf_refs = []
        max_end = 0.5
        for ei, em in enumerate(ems):
            if em["end_t"] > max_end:
                max_end = em["end_t"]
            rs = rs_list[em["rs_id"]] if 0 <= em["rs_id"] < len(rs_list) else {"name": "", "tex": "", "blend_word": 0x8424}
            is_add = 0 if rs["blend_word"] == 0x8423 else 1
            mfid, mpid = ensure_mat(rs["tex"], is_add)

            # Decode actions from XES
            pos = (0.0, 0.0, 0.0)
            box = (0.0, 0.0, 0.0)
            vel = (0.0, 0.0, 0.0)
            sz0 = (1.0, 1.0, 1.0)
            sz1 = None
            col = (1.0, 1.0, 1.0, 1.0)
            rate = 10.0
            life = max(0.05, em["end_t"] - em["start_t"])
            grav_y = 0.0
            rot_z_deg = 0.0
            for act in em["acts"]:
                at, pay = act["type"], act["pay"]
                if at == 22 and len(pay) >= 228:
                    pdom = parse_domain(pay, 0)
                    vdom = parse_domain(pay, 44)
                    sdom = parse_domain(pay, 88)
                    cdom = parse_domain(pay, 176)
                    pos = domain_center(pdom)
                    box = domain_box_size(pdom)
                    vel = domain_center(vdom)
                    sc = domain_center(sdom)
                    sz0 = (max(0.01, abs(sc[0])), max(0.01, abs(sc[1])), max(0.01, abs(sc[2])))
                    cc = domain_center(cdom)
                    ca = struct.unpack_from("<f", pay, 220)[0]
                    col = (clamp01(cc[0]), clamp01(cc[1]), clamp01(cc[2]), clamp01(ca if ca > 0.01 else 1.0))
                    rval = struct.unpack_from("<f", pay, 224)[0]
                    if 0.01 < rval < 500.0:
                        rate = float(rval)
                elif at == 11 and len(pay) >= 4:
                    al = struct.unpack_from("<f", pay, 0)[0]
                    if 0.05 <= al <= 30.0:
                        life = float(al)
                elif at == 9 and len(pay) >= 12:
                    grav_y = float(struct.unpack_from("<f", pay, 4)[0])
                elif at == 25 and len(pay) >= 12:
                    tx, ty, tz = struct.unpack_from("<3f", pay, 0)
                    sz1 = (max(0.01, abs(tx)), max(0.01, abs(ty)), max(0.01, abs(tz)))

            # Center FX_18112 (Thiên Phạt Kiếm Vũ) around (0, Y, 0) so SpawnMotionFx lands dead-center on target
            if eid == 18112:
                pos = (pos[0], pos[1], pos[2] + 6.5)

            # RenderMode matching stock FxV4Sim prefabs (obj==5 Mesh, view==3 VerticalBillboard, etc.)
            rx, ry, rz = float(em["init_rot"][1]), float(em["init_rot"][0]), float(em["init_rot"][2])
            has_3d_rot = abs(rx) > 0.001 or abs(ry) > 0.001
            is_mesh = (em["obj"] == 5 and 0 <= em["mod_id"] < len(models))
            if is_mesh:
                mesh_ref = ensure_mesh(models[em["mod_id"]])
                psr_rmode = 4
                mb_rmode = "Mesh"
            elif em["view"] == 3:
                mesh_ref = (0, 0)
                psr_rmode = 3
                mb_rmode = "VerticalBillboard"
            elif em["obj"] in (3, 9) or em["view"] in (0, 5, 9) or has_3d_rot:
                mesh_ref = (2, QUAD_V_PID)
                psr_rmode = 4
                mb_rmode = "Plane"
            else:
                mesh_ref = (0, 0)
                psr_rmode = 0
                mb_rmode = "Billboard"

            c_go_pid = pid_alloc(used_pids, f"fx_{eid}:c{ei}:go")
            c_tf_pid = pid_alloc(used_pids, f"fx_{eid}:c{ei}:tf")
            c_mb_pid = pid_alloc(used_pids, f"fx_{eid}:c{ei}:mb")
            c_ps_pid = pid_alloc(used_pids, f"fx_{eid}:c{ei}:ps")
            c_psr_pid = pid_alloc(used_pids, f"fx_{eid}:c{ei}:psr")

            c_go = copy.deepcopy(tmpl_c_go)
            c_go["m_Name"] = f"{ei:02d}_{em['name']}"
            c_go["m_Component"] = [
                {"component": {"m_FileID": 0, "m_PathID": c_tf_pid}},
                {"component": {"m_FileID": 0, "m_PathID": c_mb_pid}},
                {"component": {"m_FileID": 0, "m_PathID": c_ps_pid}},
                {"component": {"m_FileID": 0, "m_PathID": c_psr_pid}},
            ]
            c_tf = copy.deepcopy(tmpl_c_tf)
            c_tf["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
            c_tf["m_Father"] = {"m_FileID": 0, "m_PathID": r_tf_pid}
            c_tf["m_Children"] = []
            c_tf["m_LocalPosition"] = {"x": 0.0, "y": 0.0, "z": 0.0}
            c_tf["m_LocalRotation"] = {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0}
            c_tf["m_LocalScale"] = {"x": 1.0, "y": 1.0, "z": 1.0}

            c_mb = copy.deepcopy(tmpl_c_mb)
            c_mb["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
            c_mb["m_Script"] = {"m_FileID": 0, "m_PathID": FX_SCRIPT_PID}
            c_mb["linkType"] = max(0, int(em["link"]))
            c_mb["limitRotation"] = int(em["limit_rot"])
            c_mb["renderMode"] = mb_rmode
            c_mb["flags"] = "PC_AWAKEN_XES"

            c_ps = copy.deepcopy(tmpl_c_ps)
            c_ps["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
            dur = max(0.05, em["end_t"] - em["start_t"])
            c_ps["lengthInSec"] = dur
            c_ps["looping"] = False
            c_ps["playOnAwake"] = True
            c_ps["moveWithTransform"] = 1
            c_ps["startDelay"]["minMaxState"] = 0
            c_ps["startDelay"]["scalar"] = float(em["start_t"])
            im = c_ps["InitialModule"]
            im["startLifetime"]["minMaxState"] = 0
            im["startLifetime"]["scalar"] = life
            im["startSize"]["minMaxState"] = 0
            im["startSize"]["scalar"] = 1.0
            im["startSpeed"]["minMaxState"] = 0
            im["startSpeed"]["scalar"] = 0.0
            if has_3d_rot:
                im["rotation3D"] = True
                im["startRotationX"]["minMaxState"] = 0
                im["startRotationX"]["scalar"] = rx
                im["startRotationY"]["minMaxState"] = 0
                im["startRotationY"]["scalar"] = ry
                im["startRotation"]["minMaxState"] = 0
                im["startRotation"]["scalar"] = rz
            else:
                im["rotation3D"] = False
                im["startRotation"]["minMaxState"] = 0
                im["startRotation"]["scalar"] = rz
            im["maxNumParticles"] = int(em["max_p"])
            im["gravityModifier"]["minMaxState"] = 0
            im["gravityModifier"]["scalar"] = float(-grav_y / 9.81) if abs(grav_y) > 0.01 else 0.0
            em_mod = c_ps["EmissionModule"]
            em_mod["enabled"] = True
            em_mod["rateOverTime"]["minMaxState"] = 0
            em_mod["rateOverTime"]["scalar"] = rate
            em_mod["m_Bursts"] = []
            sh = c_ps["ShapeModule"]
            sh["enabled"] = True
            sh["type"] = 5 if max(box) > 0.05 else 0
            sh["m_Position"] = {"x": float(pos[0]), "y": float(pos[1]), "z": float(pos[2])}
            sh["m_Scale"] = {"x": max(0.05, float(box[0])), "y": max(0.05, float(box[1])), "z": max(0.05, float(box[2]))}
            vm = c_ps["VelocityModule"]
            vm["enabled"] = (abs(vel[0]) + abs(vel[1]) + abs(vel[2])) > 0.01
            vm["x"]["minMaxState"] = 0; vm["x"]["scalar"] = float(vel[0])
            vm["y"]["minMaxState"] = 0; vm["y"]["scalar"] = float(vel[1])
            vm["z"]["minMaxState"] = 0; vm["z"]["scalar"] = float(vel[2])
            sm_mod = c_ps["SizeModule"]
            sm_mod["enabled"] = True
            sm_mod["separateAxes"] = True
            end_sz = sz1 if sz1 is not None else sz0
            for ax, s0v, s1v in (("curve", sz0[0], end_sz[0]), ("y", sz0[1], end_sz[1]), ("z", sz0[2], end_sz[2])):
                top = max(0.01, s0v, s1v)
                sm_mod[ax]["minMaxState"] = 1
                sm_mod[ax]["scalar"] = top
                sm_mod[ax]["maxCurve"] = make_linear_curve(s0v / top, s1v / top) if abs(s1v - s0v) > 0.02 else make_flat_curve(s0v / top)
            cm = c_ps["ColorModule"]
            cm["enabled"] = True
            cm["gradient"]["minMaxState"] = 1
            cm["gradient"]["maxGradient"] = make_color_gradient(col[0], col[1], col[2], col[3], bool(is_add))
            rm = c_ps["RotationModule"]
            if abs(rot_z_deg) > 0.1:
                rm["enabled"] = True
                rm["curve"]["minMaxState"] = 0
                rm["curve"]["scalar"] = math.radians(rot_z_deg)
            else:
                rm["enabled"] = False
            # Disable force module inherited from template
            c_ps["ForceModule"]["enabled"] = False

            c_psr = copy.deepcopy(tmpl_c_psr)
            c_psr["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
            c_psr["m_RenderMode"] = psr_rmode
            c_psr["m_RenderAlignment"] = 2 if psr_rmode == 4 else 0
            c_psr["m_Materials"] = [{"m_FileID": mfid, "m_PathID": mpid}]
            c_psr["m_Mesh"] = {"m_FileID": mesh_ref[0], "m_PathID": mesh_ref[1]}

            add_obj(proto["c_go"], c_go_pid, c_go)
            add_obj(proto["c_tf"], c_tf_pid, c_tf)
            add_obj(proto["c_mb"], c_mb_pid, c_mb)
            add_obj(proto["c_ps"], c_ps_pid, c_ps)
            add_obj(proto["c_psr"], c_psr_pid, c_psr)
            child_tf_refs.append({"m_FileID": 0, "m_PathID": c_tf_pid})
            prefab_pids.extend([c_go_pid, c_tf_pid, c_mb_pid, c_ps_pid, c_psr_pid])

        r_go = copy.deepcopy(tmpl_r_go)
        r_go["m_Name"] = f"FX_{eid}"
        r_go["m_Component"] = [
            {"component": {"m_FileID": 0, "m_PathID": r_tf_pid}},
            {"component": {"m_FileID": 0, "m_PathID": r_ps_pid}},
            {"component": {"m_FileID": 0, "m_PathID": r_psr_pid}},
        ]
        r_tf = copy.deepcopy(tmpl_r_tf)
        r_tf["m_GameObject"] = {"m_FileID": 0, "m_PathID": r_go_pid}
        r_tf["m_Children"] = child_tf_refs
        r_ps = copy.deepcopy(tmpl_r_ps)
        r_ps["m_GameObject"] = {"m_FileID": 0, "m_PathID": r_go_pid}
        r_ps["lengthInSec"] = max_end
        r_psr = copy.deepcopy(tmpl_r_psr)
        r_psr["m_GameObject"] = {"m_FileID": 0, "m_PathID": r_go_pid}

        add_obj(proto["go"], r_go_pid, r_go)
        add_obj(proto["tf"], r_tf_pid, r_tf)
        add_obj(proto["ps"], r_ps_pid, r_ps)
        add_obj(proto["psr"], r_psr_pid, r_psr)
        prefab_pids = [r_go_pid, r_tf_pid, r_ps_pid, r_psr_pid] + prefab_pids

        addr = f"a:assets/9d/vfx/effectsv4/fx_{eid}.prefab"
        pidx = len(preload_table)
        preload_table.extend({"m_FileID": 0, "m_PathID": p} for p in prefab_pids)
        containers.append((addr, {"preloadIndex": pidx, "preloadSize": len(prefab_pids), "asset": {"m_FileID": 0, "m_PathID": r_go_pid}}))
        addrs.append(addr)

    # Clone 25 authentic +21..+25 weapon refine VFX prefabs from stock +20 templates (read-only)
    print("  Cloning 25 authentic +21..+25 weapon refine VFX prefabs...")
    src_envs: dict[str, tuple[object, dict[int, object], dict]] = {}
    refine_eids_added: list[int] = []
    for bundle_name, base_eid in REFINE_TEMPLATES:
        if bundle_name not in src_envs:
            bpath = os.path.join(PACKS, bundle_name)
            s_env = UnityPy.load(bpath)
            s_by = {o.path_id: o for o in s_env.objects}
            s_ab_obj = next(o for o in s_env.objects if o.type.name == "AssetBundle")
            s_exts = [e.path for e in s_ab_obj.assets_file.externals]
            assert s_exts == EXPECTED_EXTERNALS, f"Unexpected externals in {bundle_name}: {s_exts}"
            s_ab = s_ab_obj.read()
            src_envs[bundle_name] = (s_env, s_by, s_ab.m_Container)
        _, s_by, s_container = src_envs[bundle_name]
        key = f"a:assets/9d/vfx/effectsv4/fx_{base_eid}.prefab"
        assert key in s_container, f"Missing template {key} in {bundle_name}"
        src_root_go_pid = s_container[key].asset.path_id
        src_root_go = s_by[src_root_go_pid].read_typetree()
        src_root_tf = next(
            s_by[c["component"]["m_PathID"]].read_typetree()
            for c in src_root_go["m_Component"]
            if s_by[c["component"]["m_PathID"]].type.name == "Transform"
        )

        # Gather source object hierarchy (root + direct children)
        src_child_go_pids = []
        for ch in src_root_tf["m_Children"]:
            ctf = s_by[ch["m_PathID"]].read_typetree()
            src_child_go_pids.append(ctf["m_GameObject"]["m_PathID"])

        for tier in range(1, 6):
            new_eid = base_eid + tier
            palette = REFINE_PALETTES[tier]
            pid_map: dict[int, int] = {}
            prefab_pids: list[int] = []

            def map_pid(old_pid: int, tag: str) -> int:
                if old_pid not in pid_map:
                    pid_map[old_pid] = pid_alloc(used_pids, f"refine_{new_eid}:{tag}:{old_pid}")
                return pid_map[old_pid]

            r_go_pid = map_pid(src_root_go_pid, "r_go")
            r_comp_entries = []
            r_objs_to_add = []
            for c in src_root_go["m_Component"]:
                opid = c["component"]["m_PathID"]
                co = s_by[opid]
                ctype = co.type.name
                npid = map_pid(opid, f"r_{ctype}")
                r_comp_entries.append((ctype, npid, co.read_typetree()))

            # Clone children first to populate child Transform PIDs
            new_child_tf_refs = []
            child_objs_to_add = []
            for ci, src_cgo_pid in enumerate(src_child_go_pids):
                src_cgo = s_by[src_cgo_pid].read_typetree()
                c_go_pid = map_pid(src_cgo_pid, f"c{ci}_go")
                c_go_name = src_cgo["m_Name"]

                # Determine render mode from ParticleSystemRenderer first
                psr_rmode = 0
                c_comp_data = []
                for c in src_cgo["m_Component"]:
                    opid = c["component"]["m_PathID"]
                    co = s_by[opid]
                    ctype = co.type.name
                    tt = co.read_typetree()
                    if ctype == "ParticleSystemRenderer":
                        psr_rmode = int(tt.get("m_RenderMode", 0))
                    c_comp_data.append((ctype, opid, tt))

                role = classify_refine_emitter(c_go_name, psr_rmode)
                c_start, c_end = palette[role]

                c_comp_refs = []
                for ctype, opid, tt in c_comp_data:
                    npid = map_pid(opid, f"c{ci}_{ctype}")
                    ntt = copy.deepcopy(tt)
                    if ctype == "Transform":
                        ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                        r_tf_old_pid = next(c["component"]["m_PathID"] for c in src_root_go["m_Component"] if s_by[c["component"]["m_PathID"]].type.name == "Transform")
                        ntt["m_Father"] = {"m_FileID": 0, "m_PathID": map_pid(r_tf_old_pid, "r_Transform")}
                        assert not ntt.get("m_Children"), f"Unexpected nested children under {c_go_name} in FX_{base_eid}"
                        new_child_tf_refs.append({"m_FileID": 0, "m_PathID": npid})
                        child_objs_to_add.append((proto["c_tf"], npid, ntt))
                    elif ctype == "MonoBehaviour":
                        ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                        ntt["m_Script"] = {"m_FileID": 0, "m_PathID": FX_SCRIPT_PID}
                        child_objs_to_add.append((proto["c_mb"], npid, ntt))
                    elif ctype == "ParticleSystem":
                        ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                        recolor_refine_gradient(ntt, c_start, c_end)
                        if tier == 5 and role == "smoke":
                            ss = ntt["InitialModule"]["startSize"]
                            ss["scalar"] = float(ss["scalar"]) * 1.12
                            ss["minScalar"] = float(ss["minScalar"]) * 1.12
                        child_objs_to_add.append((proto["c_ps"], npid, ntt))
                    elif ctype == "ParticleSystemRenderer":
                        ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                        for mat_ref in ntt.get("m_Materials", []):
                            assert mat_ref["m_FileID"] in (0, 1, 2), f"Unexpected mat m_FileID={mat_ref['m_FileID']} in FX_{base_eid}"
                            if mat_ref["m_FileID"] == 1 and mat_ref["m_PathID"] == steam_mat_pid:
                                mat_ref["m_PathID"] = measan_mat_pid
                        mesh_ref = ntt.get("m_Mesh", {"m_FileID": 0, "m_PathID": 0})
                        assert mesh_ref["m_FileID"] in (0, 1, 2), f"Unexpected mesh m_FileID={mesh_ref['m_FileID']} in FX_{base_eid}"
                        child_objs_to_add.append((proto["c_psr"], npid, ntt))
                    else:
                        raise ValueError(f"Unexpected component type {ctype} on child {c_go_name} of FX_{base_eid}")
                    c_comp_refs.append({"component": {"m_FileID": 0, "m_PathID": npid}})
                    prefab_pids.append(npid)

                new_cgo = copy.deepcopy(src_cgo)
                new_cgo["m_Component"] = c_comp_refs
                add_obj(proto["c_go"], c_go_pid, new_cgo)
                prefab_pids.append(c_go_pid)

            for src_proto, npid, ntt in child_objs_to_add:
                add_obj(src_proto, npid, ntt)

            # Add root components & root GameObject
            r_comp_refs = []
            for ctype, npid, tt in r_comp_entries:
                ntt = copy.deepcopy(tt)
                ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": r_go_pid}
                if ctype == "Transform":
                    ntt["m_Children"] = new_child_tf_refs
                    ntt["m_Father"] = {"m_FileID": 0, "m_PathID": 0}
                    r_objs_to_add.append((proto["tf"], npid, ntt))
                elif ctype == "ParticleSystem":
                    r_objs_to_add.append((proto["ps"], npid, ntt))
                elif ctype == "ParticleSystemRenderer":
                    r_objs_to_add.append((proto["psr"], npid, ntt))
                else:
                    raise ValueError(f"Unexpected root component type {ctype} on FX_{base_eid}")
                r_comp_refs.append({"component": {"m_FileID": 0, "m_PathID": npid}})
                prefab_pids.append(npid)

            new_rgo = copy.deepcopy(src_root_go)
            new_rgo["m_Name"] = f"FX_{new_eid}"
            new_rgo["m_Component"] = r_comp_refs
            add_obj(proto["go"], r_go_pid, new_rgo)
            for src_proto, npid, ntt in r_objs_to_add:
                add_obj(src_proto, npid, ntt)
            prefab_pids = [r_go_pid] + prefab_pids

            addr = f"a:assets/9d/vfx/effectsv4/fx_{new_eid}.prefab"
            pidx = len(preload_table)
            preload_table.extend({"m_FileID": 0, "m_PathID": p} for p in prefab_pids)
            containers.append((addr, {"preloadIndex": pidx, "preloadSize": len(prefab_pids), "asset": {"m_FileID": 0, "m_PathID": r_go_pid}}))
            addrs.append(addr)
            refine_eids_added.append(new_eid)

    assert len(refine_eids_added) == 25, f"Expected 25 refine prefabs, got {len(refine_eids_added)}"

    # Clone & fix FX_3146 (Tu La Ma Hậu Y / Clothes:3111 / SetBonus 226) from read-only data_fxv4_1.bundle
    # into data_fxv4_awaken.bundle so the ground ring prefab matches fixed FxSim/3146 (flat circle on ground).
    b3146_name = "data_fxv4_1.bundle"
    if b3146_name not in src_envs:
        s_env = UnityPy.load(os.path.join(PACKS, b3146_name))
        s_by = {o.path_id: o for o in s_env.objects}
        s_ab_obj = next(o for o in s_env.objects if o.type.name == "AssetBundle")
        s_ab = s_ab_obj.read()
        src_envs[b3146_name] = (s_env, s_by, s_ab.m_Container)
    _, s_by, s_container = src_envs[b3146_name]
    k3146 = "a:assets/9d/vfx/effectsv4/fx_3146.prefab"
    assert k3146 in s_container, f"Missing {k3146} in {b3146_name}"
    src_rgo_pid = s_container[k3146].asset.path_id
    src_rgo = s_by[src_rgo_pid].read_typetree()
    src_rtf_old_pid = next(
        c["component"]["m_PathID"]
        for c in src_rgo["m_Component"]
        if s_by[c["component"]["m_PathID"]].type.name == "Transform"
    )
    src_rtf = s_by[src_rtf_old_pid].read_typetree()
    src_child_go_pids = [
        s_by[ch["m_PathID"]].read_typetree()["m_GameObject"]["m_PathID"]
        for ch in src_rtf["m_Children"]
    ]
    pid_map_3146: dict[int, int] = {}
    prefab_pids_3146: list[int] = []

    def map_pid_3146(old_pid: int, tag: str) -> int:
        if old_pid not in pid_map_3146:
            pid_map_3146[old_pid] = pid_alloc(used_pids, f"fx3146:{tag}:{old_pid}")
        return pid_map_3146[old_pid]

    r_go_pid_3146 = map_pid_3146(src_rgo_pid, "r_go")
    r_comp_entries_3146 = []
    for c in src_rgo["m_Component"]:
        opid = c["component"]["m_PathID"]
        co = s_by[opid]
        ctype = co.type.name
        npid = map_pid_3146(opid, f"r_{ctype}")
        r_comp_entries_3146.append((ctype, npid, co.read_typetree()))

    # Local _ZTest=8.0 clones of FX_3146 ground-ring materials (same 9D/FxFixed shader & shared_fx_0 textures)
    # so sloped terrain does not clip the uphill half of the flat ground ring via _CameraDepthTexture check.
    m3146_ring_pid = pid_alloc(used_pids, "fx3146:mat:mabi_001:noztest")
    m3146_ring_tt = copy.deepcopy(tmpl_mat_tt)
    m3146_ring_tt["m_Name"] = "MAW_mabi_001_NoZTest"
    m3146_ring_tt["m_Shader"] = {"m_FileID": 1, "m_PathID": FX_SHADER_PID}
    m3146_ring_tt["m_SavedProperties"]["m_TexEnvs"] = [
        ("_MainTex", {"m_Texture": {"m_FileID": 2, "m_PathID": -3526167708194297779}, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}})
    ]
    m3146_ring_tt["m_SavedProperties"]["m_Floats"] = [
        ("_AMul", 1.0), ("_Additive", 1.0), ("_Cull", 0.0),
        ("_DstBlend", 1.0), ("_Mul", 1.0), ("_SrcBlend", 5.0),
        ("_ZTest", 8.0), ("_ZWrite", 0.0),
    ]
    add_obj(proto["mat"], m3146_ring_pid, m3146_ring_tt)

    m3146_swing_pid = pid_alloc(used_pids, "fx3146:mat:figure033:noztest")
    m3146_swing_tt = copy.deepcopy(tmpl_mat_tt)
    m3146_swing_tt["m_Name"] = "MAW_figure033_NoZTest"
    m3146_swing_tt["m_Shader"] = {"m_FileID": 1, "m_PathID": FX_SHADER_PID}
    m3146_swing_tt["m_SavedProperties"]["m_TexEnvs"] = [
        ("_MainTex", {"m_Texture": {"m_FileID": 2, "m_PathID": 5065731794778287423}, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}})
    ]
    m3146_swing_tt["m_SavedProperties"]["m_Floats"] = [
        ("_AMul", 1.0), ("_Additive", 1.0), ("_Cull", 0.0),
        ("_DstBlend", 1.0), ("_Mul", 1.0), ("_SrcBlend", 5.0),
        ("_ZTest", 8.0), ("_ZWrite", 0.0),
    ]
    add_obj(proto["mat"], m3146_swing_pid, m3146_swing_tt)
    prefab_pids_3146.extend([m3146_ring_pid, m3146_swing_pid])

    new_child_tf_refs_3146 = []
    child_objs_3146 = []
    for ci, src_cgo_pid in enumerate(src_child_go_pids):
        src_cgo = s_by[src_cgo_pid].read_typetree()
        c_go_pid = map_pid_3146(src_cgo_pid, f"c{ci}_go")
        c_go_name = src_cgo["m_Name"]
        c_comp_refs = []
        for c in src_cgo["m_Component"]:
            opid = c["component"]["m_PathID"]
            co = s_by[opid]
            ctype = co.type.name
            ntt = copy.deepcopy(co.read_typetree())
            npid = map_pid_3146(opid, f"c{ci}_{ctype}")
            if ctype == "Transform":
                ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                ntt["m_Father"] = {"m_FileID": 0, "m_PathID": map_pid_3146(src_rtf_old_pid, "r_Transform")}
                assert not ntt.get("m_Children"), f"Unexpected nested children under {c_go_name} in FX_3146"
                new_child_tf_refs_3146.append({"m_FileID": 0, "m_PathID": npid})
                child_objs_3146.append((proto["c_tf"], npid, ntt))
            elif ctype == "MonoBehaviour":
                ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                ntt["m_Script"] = {"m_FileID": 0, "m_PathID": FX_SCRIPT_PID}
                child_objs_3146.append((proto["c_mb"], npid, ntt))
            elif ctype == "ParticleSystem":
                ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                if c_go_name.startswith("04_"):
                    sm = ntt["SizeModule"]
                    sm["enabled"] = True
                    sm["separateAxes"] = True
                    sm["curve"]["scalar"] = 1.5
                    sm["y"]["scalar"] = 1.5
                    sm["z"]["scalar"] = 1.5
                    ntt["ShapeModule"]["m_Position"] = {"x": 0.0, "y": 0.04, "z": 0.0}
                elif c_go_name.startswith("05_"):
                    sm = ntt["SizeModule"]
                    sm["enabled"] = True
                    sm["separateAxes"] = True
                    sm["curve"]["scalar"] = 1.1
                    sm["y"]["scalar"] = 1.1
                    sm["z"]["scalar"] = 1.1
                    ntt["ShapeModule"]["m_Position"] = {"x": 0.0, "y": 0.03, "z": 0.0}
                child_objs_3146.append((proto["c_ps"], npid, ntt))
            elif ctype == "ParticleSystemRenderer":
                ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": c_go_pid}
                if c_go_name.startswith("04_"):
                    ntt["m_Materials"] = [{"m_FileID": 0, "m_PathID": m3146_ring_pid}]
                elif c_go_name.startswith("05_"):
                    ntt["m_Materials"] = [{"m_FileID": 0, "m_PathID": m3146_swing_pid}]
                for mat_ref in ntt.get("m_Materials", []):
                    assert mat_ref["m_FileID"] in (0, 1, 2), f"Unexpected mat m_FileID={mat_ref['m_FileID']} in FX_3146"
                mesh_ref = ntt.get("m_Mesh", {"m_FileID": 0, "m_PathID": 0})
                assert mesh_ref["m_FileID"] in (0, 1, 2), f"Unexpected mesh m_FileID={mesh_ref['m_FileID']} in FX_3146"
                child_objs_3146.append((proto["c_psr"], npid, ntt))
            else:
                raise ValueError(f"Unexpected component type {ctype} on child {c_go_name} of FX_3146")
            c_comp_refs.append({"component": {"m_FileID": 0, "m_PathID": npid}})
            prefab_pids_3146.append(npid)
        new_cgo = copy.deepcopy(src_cgo)
        new_cgo["m_Component"] = c_comp_refs
        add_obj(proto["c_go"], c_go_pid, new_cgo)
        prefab_pids_3146.append(c_go_pid)

    for src_proto, npid, ntt in child_objs_3146:
        add_obj(src_proto, npid, ntt)

    r_comp_refs_3146 = []
    r_objs_3146 = []
    for ctype, npid, tt in r_comp_entries_3146:
        ntt = copy.deepcopy(tt)
        ntt["m_GameObject"] = {"m_FileID": 0, "m_PathID": r_go_pid_3146}
        if ctype == "Transform":
            ntt["m_Children"] = new_child_tf_refs_3146
            ntt["m_Father"] = {"m_FileID": 0, "m_PathID": 0}
            r_objs_3146.append((proto["tf"], npid, ntt))
        elif ctype == "ParticleSystem":
            r_objs_3146.append((proto["ps"], npid, ntt))
        elif ctype == "ParticleSystemRenderer":
            r_objs_3146.append((proto["psr"], npid, ntt))
        else:
            raise ValueError(f"Unexpected root component type {ctype} on FX_3146")
        r_comp_refs_3146.append({"component": {"m_FileID": 0, "m_PathID": npid}})
        prefab_pids_3146.append(npid)

    new_rgo_3146 = copy.deepcopy(src_rgo)
    new_rgo_3146["m_Name"] = "FX_3146"
    new_rgo_3146["m_Component"] = r_comp_refs_3146
    add_obj(proto["go"], r_go_pid_3146, new_rgo_3146)
    for src_proto, npid, ntt in r_objs_3146:
        add_obj(src_proto, npid, ntt)
    prefab_pids_3146 = [r_go_pid_3146] + prefab_pids_3146

    pidx_3146 = len(preload_table)
    preload_table.extend({"m_FileID": 0, "m_PathID": p} for p in prefab_pids_3146)
    containers.append((k3146, {"preloadIndex": pidx_3146, "preloadSize": len(prefab_pids_3146), "asset": {"m_FileID": 0, "m_PathID": r_go_pid_3146}}))
    addrs.append(k3146)
    print(f"  Cloned & fixed {k3146} ({len(prefab_pids_3146)} objects) into data_fxv4_awaken.bundle")

    # AssetBundle object (path_id = 1)
    ab_tt = copy.deepcopy(t_ab_tt)
    ab_tt["m_Name"] = "data_fxv4_awaken"
    ab_tt["m_AssetBundleName"] = "data_fxv4_awaken"
    ab_tt["m_PreloadTable"] = preload_table
    ab_tt["m_Container"] = containers
    add_obj(t_ab_obj, 1, ab_tt)

    out_sf.objects = dict(sorted(out_sf.objects.items(), key=lambda kv: kv[0]))
    out_bytes = out_env.file.save(packer="lz4")
    with open(OUT_BUNDLE, "wb") as f:
        f.write(out_bytes)
    md5 = hashlib.md5(out_bytes).hexdigest()
    expected_total = len(TARGET_EIDS) + 25 + 1
    print(f"SAVED {OUT_BUNDLE} ({len(out_bytes):,} B, md5={md5})")
    print(f"  {expected_total} prefabs ({len(TARGET_EIDS)} skill VFX + 25 +21..+25 weapon refine VFX + FX_3146), {len(local_tex_pids)} new ASTC6 textures, {len(local_mesh_pids)} new meshes, {len(local_mat_pids)} mat refs ({sum(1 for f,_ in local_mat_pids.values() if f==0)} new local mats)")

    # Round-trip reload verification
    chk = UnityPy.load(OUT_BUNDLE)
    assert list(chk.file.files.keys()) == [NEW_CAB], f"Unexpected bundle internal files: {list(chk.file.files.keys())}"
    c_ab = next(o.read_typetree() for o in chk.objects if o.type.name == "AssetBundle")
    assert len(c_ab["m_Container"]) == expected_total, f"Container count mismatch: {len(c_ab['m_Container'])} != {expected_total}"
    c_by = {o.path_id: o for o in chk.objects}
    c_map = {k: v["asset"]["m_PathID"] for k, v in c_ab["m_Container"]}
    for reid in refine_eids_added:
        raddr = f"a:assets/9d/vfx/effectsv4/fx_{reid}.prefab"
        assert raddr in c_map, f"Missing {raddr}"
        rg = c_by[c_map[raddr]].read_typetree()
        assert rg["m_Name"] == f"FX_{reid}", f"Bad root name {rg['m_Name']}"
        rtf = next(c_by[c["component"]["m_PathID"]].read_typetree() for c in rg["m_Component"] if c_by[c["component"]["m_PathID"]].type.name == "Transform")
        for ch in rtf["m_Children"]:
            ctf = c_by[ch["m_PathID"]].read_typetree()
            cgo = c_by[ctf["m_GameObject"]["m_PathID"]].read_typetree()
            for c in cgo["m_Component"]:
                co = c_by[c["component"]["m_PathID"]]
                if co.type.name == "MonoBehaviour":
                    mb = co.read_typetree()
                    assert mb["m_Script"] == {"m_FileID": 0, "m_PathID": FX_SCRIPT_PID}, f"Bad m_Script in {reid}/{cgo['m_Name']}"
    print(f"  Round-trip UnityPy reload OK: {len(chk.objects)} objects, {len(c_ab['m_Container'])} containers, files={list(chk.file.files.keys())}")

    # Patch refine_icon_colour (88984088a11a8b44f8392e77feb67eb3) from APK -> output/9dragons_nx/assets/bin/Data/
    with zipfile.ZipFile(APK_PATH) as z:
        ric_raw = z.read(f"assets/bin/Data/{REFINE_ICON_COLOUR_HASH}")
    ric_env = UnityPy.load(ric_raw)
    ric_obj = ric_env.objects[0]
    ric_tt = ric_obj.read_typetree()
    assert ric_tt["m_Name"] == "refine_icon_colour"
    ric_lines = [ln for ln in ric_tt["m_Script"].splitlines() if ln.strip()]
    existing_eids = {ln.split("\t")[0] for ln in ric_lines if not ln.startswith("#")}
    appended = 0
    for _, base_eid in REFINE_TEMPLATES:
        for tier in range(1, 6):
            new_eid = str(base_eid + tier)
            if new_eid not in existing_eids:
                ric_lines.append(f"{new_eid}\t{REFINE_ICON_HEX[tier]}")
                appended += 1
    ric_tt["m_Script"] = "\n".join(ric_lines) + "\n"
    ric_obj.save_typetree(ric_tt)
    os.makedirs(os.path.dirname(REFINE_ICON_COLOUR_OUT), exist_ok=True)
    ric_bytes = ric_env.file.save()
    with open(REFINE_ICON_COLOUR_OUT, "wb") as f:
        f.write(ric_bytes)
    # Round-trip check refine_icon_colour
    ric_chk = UnityPy.load(REFINE_ICON_COLOUR_OUT)
    ric_chk_txt = ric_chk.objects[0].read_typetree()["m_Script"]
    for _, base_eid in REFINE_TEMPLATES:
        for tier in range(1, 6):
            assert f"{base_eid + tier}\t{REFINE_ICON_HEX[tier]}" in ric_chk_txt
    print(f"  Patched refine_icon_colour (+{appended} entries) -> {REFINE_ICON_COLOUR_OUT} ({len(ric_bytes):,} B)")

    # Generate 25 authentic FxSim/75104..75608 JSONs from stock +20 FxSim TextAssets in APK
    fxsim_dir = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data", "fxsim_awaken")
    os.makedirs(fxsim_dir, exist_ok=True)
    FXSIM_STOCK_HASHES = {
        75103: "039db83495867aa489f7d6911bc4bd5c",  # Sword (9 emitters)
        75303: "20643507707265443b91d92dd47f5814",  # Gloves/Bracers (12 emitters)
        75403: "1a36c812baf8ceb4fa8b96cf66b4b853",  # Dual Weapons (15 emitters)
        75503: "aa23384d0f7448e40b45d56a6e402094",  # Spear/Polearm (9 emitters)
        75603: "1a43df07a88f47c49b22605a1831c74e",  # Blade/Staff/Axe (9 emitters)
    }
    FXSIM_ROLES = {
        75103: {0: "smoke", 1: "aura", 2: "flame1", 3: "flame2", 4: "ribbon1", 5: "sparks1", 6: "sparks2", 7: "ribbon2", 8: "sparks3"},
        75503: {0: "smoke", 1: "aura", 2: "flame1", 3: "flame2", 4: "ribbon1", 5: "sparks1", 6: "sparks2", 7: "ribbon2", 8: "sparks3"},
        75603: {0: "smoke", 1: "aura", 2: "flame1", 3: "flame2", 4: "ribbon1", 5: "sparks1", 6: "sparks2", 7: "ribbon2", 8: "sparks3"},
        75303: {0: "smoke", 1: "flame2", 2: "ribbon1", 3: "sparks2", 4: "smoke", 5: "flame2", 6: "ribbon1", 7: "sparks2", 8: "ribbon2", 9: "ribbon2", 10: "sparks3", 11: "sparks3"},
        75403: {0: "smoke", 1: "flame2", 2: "ribbon1", 3: "sparks1", 4: "sparks2", 5: "smoke", 6: "flame2", 7: "ribbon1", 8: "sparks1", 9: "sparks2", 10: "flame2", 11: "ribbon2", 12: "ribbon2", 13: "sparks3", 14: "sparks3"},
    }
    # Helper: fix blocky black smoke (port exact +16 75101 smoke to +20..+25 and gloves/dual),
    # narrow k_dragonobj spiral width further (keeping length), and tame hilt halo.
    SPIRAL_FIX_TABLE = {
        751: {4: ([-0.38, 0.71, -0.84], [0.17, 0.39, 0.17]), 7: ([-0.38, 0.71, -0.88], [0.19, 0.42, 0.19])},
        756: {4: ([-0.38, 0.71, -0.84], [0.17, 0.39, 0.17]), 7: ([-0.38, 0.71, -0.88], [0.19, 0.42, 0.19])},
        758: {4: ([-0.38, 0.71, -0.84], [0.17, 0.39, 0.17]), 7: ([-0.38, 0.71, -0.88], [0.19, 0.42, 0.19])},
        752: {4: ([-0.38, 0.71, -0.78], [0.17, 0.36, 0.17]), 7: ([-0.38, 0.71, -0.82], [0.19, 0.38, 0.19])},
        757: {4: ([-0.38, 0.71, -1.04], [0.17, 0.48, 0.17]), 7: ([-0.38, 0.71, -1.08], [0.19, 0.50, 0.19])},
        755: {4: ([-0.38, 0.71, -1.20], [0.17, 0.55, 0.17]), 7: ([-0.38, 0.71, -1.26], [0.19, 0.58, 0.19])},
    }
    BLADE_GROUPS = (751, 752, 755, 756, 757, 758)
    SMOKE_BILLOW_A16 = {
        "t": 16,
        "ts": [0.0, 5.0],
        "f": [],
        "i": [],
        "d": [{"t": 8, "f": [0.0, 0.0, -0.01, 0.05, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]}],
    }

    def fix_refine_fxsim_emitters(sim: dict, group_id: int, is_tier25: bool, is_plus21_25: bool = False) -> None:
        for em in sim["em"]:
            idx = int(em["idx"])
            is_smoke = (not is_plus21_25) and (em.get("tfC") == 1 and int(em.get("obj", 0)) <= 4)
            if is_smoke:
                # Disable tfC=1 gray override (0x80808080) so black shadow smoke stays pure black
                em["tfC"] = 0
                em["tf"] = 0xFF000000
                if group_id in BLADE_GROUPS:
                    em["maxTime"] = 5.0
                    em["limitTime"] = 5.0
                    for act in em["acts"]:
                        act["ts"] = [0.0, 5.0]
            has_a16 = any(a.get("t") == 16 for a in em["acts"])
            for act in em["acts"]:
                at = act.get("t")
                if at == 22:
                    dlist = act.get("d", [])
                    if is_smoke:
                        afl = act.get("f", [])
                        if len(afl) > 0:
                            afl[0] = 0.85
                        if group_id in BLADE_GROUPS:
                            if len(afl) > 1:
                                afl[1] = 20.0
                            if len(dlist) > 1:
                                dlist[1] = {"t": 0, "f": [0.0] * 10}
                    elif em.get("obj") == 5 and group_id in SPIRAL_FIX_TABLE and idx in SPIRAL_FIX_TABLE[group_id]:
                        pos_fix, sz_fix = SPIRAL_FIX_TABLE[group_id][idx]
                        if len(dlist) > 2:
                            dlist[0]["f"][0:3] = list(pos_fix)
                            dlist[2]["f"][0:3] = list(sz_fix)
                    elif idx == 5 and group_id in BLADE_GROUPS and em.get("obj") == 2 and len(dlist) > 2:
                        if [round(x, 2) for x in dlist[2]["f"][0:3]] == [0.8, 0.8, 0.8]:
                            dlist[2]["f"][0:3] = [0.55, 0.55, 0.55]
                elif at == 24 and is_smoke:
                    fl = act.get("f", [])
                    if group_id in BLADE_GROUPS:
                        act["f"] = [0.0, 0.0, 0.0, 0.0, 1.5]
                    elif len(fl) >= 5:
                        fl[4] = 1.5
                elif at == 25 and is_smoke:
                    fl = act.get("f", [])
                    if group_id in BLADE_GROUPS:
                        for fi in range(min(3, len(fl))):
                            fl[fi] = 0.4
            if is_smoke and not has_a16:
                em["acts"].append(copy.deepcopy(SMOKE_BILLOW_A16))

    fxsim_written = 0
    with zipfile.ZipFile(APK_PATH) as z:
        s466_env = UnityPy.load(z.read("assets/bin/Data/8a8f78b235270a843a0d7d668b137b75"))
        s466 = json.loads(s466_env.objects[0].read_typetree()["m_Script"])
        assert int(s466["id"]) == 466
        smoke16_em = copy.deepcopy(s466["em"][0])

        for base_eid, src_hash in FXSIM_STOCK_HASHES.items():
            src_env = UnityPy.load(z.read(f"assets/bin/Data/{src_hash}"))
            base_sim = json.loads(src_env.objects[0].read_typetree()["m_Script"])
            role_map = FXSIM_ROLES[base_eid]
            assert len(base_sim["em"]) == len(role_map), f"Emitter count mismatch in FxSim/{base_eid}: {len(base_sim['em'])} vs {len(role_map)}"
            for tier in range(1, 6):
                new_eid = base_eid + tier
                sim = copy.deepcopy(base_sim)
                sim["id"] = new_eid
                palette = REFINE_PALETTES[tier]
                for ei, em in enumerate(sim["em"]):
                    idx = int(em["idx"])
                    role = role_map[idx]
                    if role == "smoke":
                        # Port EXACT authentic +16 FxSim/466 em[0] black smoke (M4_measan)
                        orig_idx = em["idx"]
                        orig_link = em["link"]
                        orig_emlink = em["emLink"]
                        orig_lf = em["linkFlags"]
                        orig_d0 = copy.deepcopy(next(a for a in em["acts"] if a["t"] == 22)["d"][0])
                        new_em = copy.deepcopy(smoke16_em)
                        new_em["idx"] = orig_idx
                        new_em["link"] = orig_link
                        new_em["emLink"] = orig_emlink
                        new_em["linkFlags"] = orig_lf
                        for act in new_em["acts"]:
                            if act["t"] == 22:
                                act["d"][0] = orig_d0
                                if base_eid in (75303, 75403):
                                    act["f"][0] = 0.80
                                    act["d"][2]["f"][0:3] = [0.2, 0.2, 0.2]
                            elif act["t"] == 25 and base_eid in (75303, 75403):
                                act["f"][0:3] = [0.65, 0.65, 0.65]
                        sim["em"][ei] = new_em
                        continue
                    c_start, c_end = palette[role]
                    for act in em["acts"]:
                        at = act.get("t")
                        if at == 22:
                            dlist = act.get("d", [])
                            assert len(dlist) > 4, f"Missing A22.d[4] in FxSim/{base_eid} em[{idx}]"
                            dlist[4]["f"][0] = float(round(c_start[0], 4))
                            dlist[4]["f"][1] = float(round(c_start[1], 4))
                            dlist[4]["f"][2] = float(round(c_start[2], 4))
                        elif at == 24:
                            fl = act.get("f", [])
                            if len(fl) >= 3:
                                fl[0] = float(round(c_end[0], 4))
                                fl[1] = float(round(c_end[1], 4))
                                fl[2] = float(round(c_end[2], 4))
                fix_refine_fxsim_emitters(sim, base_eid // 100, tier == 5, is_plus21_25=True)
                out_json = os.path.join(fxsim_dir, f"{new_eid}.json")
                with open(out_json, "w", encoding="utf-8", newline="\n") as jf:
                    json.dump(sim, jf, ensure_ascii=False, separators=(",", ":"))
                # Round-trip parse verification
                chk_sim = json.load(open(out_json, encoding="utf-8"))
                assert chk_sim["id"] == new_eid and len(chk_sim["em"]) == len(role_map)
                fxsim_written += 1

        # Fix all 24 stock +16..+20 refine FxSim JSONs (preserving exact authentic stock colors!)
        FXSIM_STOCK_16_20_HASHES = {
            75101: "fea72a00d3b1f7a4cad75e0fcfb9372f",
            75102: "50e6858dbd91acd4b93f03da1ed7e06f",
            75103: "039db83495867aa489f7d6911bc4bd5c",
            75201: "10fcc7e4dc2f3ae4eb14c6a6cf285984",
            75202: "8ec33d4daae670a40bfb09e2da89f42a",
            75203: "107f11021abc3964f9756a962608d1bc",
            75301: "e24d2e35dabbafe4784eb526a80c461d",
            75302: "110abfabaa4b6a64ea65735756a45e7b",
            75303: "20643507707265443b91d92dd47f5814",
            75401: "1c6247c2790583346b0465f7a2880188",
            75402: "ea4fae465951f3c4cbfbd2579f3c40ac",
            75403: "1a36c812baf8ceb4fa8b96cf66b4b853",
            75501: "3e16a63ce048fd34583dd4ca60d37701",
            75502: "a6a39e35689edd941b83bf0a89255f45",
            75503: "aa23384d0f7448e40b45d56a6e402094",
            75601: "b5b0f4f5fd89870429123ee3a9f50a1c",
            75602: "2fad8f31fcf28f44d88367f227eb50ed",
            75603: "1a43df07a88f47c49b22605a1831c74e",
            75701: "22a65dc1266524546ae4dbbec93bd08c",
            75702: "cef770b87020add4e8616be91b74b86f",
            75703: "239193520ce484a4c9a9449571dcf388",
            75801: "01892356fd0e82d428e954f42bdf8ec0",
            75802: "ee14246652e934c48a93ecfa5387af05",
            75803: "ed197845672102546ad37dc5b2f4fd8d",
        }
        for eid, src_hash in FXSIM_STOCK_16_20_HASHES.items():
            src_env = UnityPy.load(z.read(f"assets/bin/Data/{src_hash}"))
            sim = json.loads(src_env.objects[0].read_typetree()["m_Script"])
            assert int(sim["id"]) == eid, f"Stock FxSim ID mismatch: {sim['id']} != {eid}"
            fix_refine_fxsim_emitters(sim, eid // 100, False)
            out_json = os.path.join(fxsim_dir, f"{eid}.json")
            with open(out_json, "w", encoding="utf-8", newline="\n") as jf:
                json.dump(sim, jf, ensure_ascii=False, separators=(",", ":"))
            chk_sim = json.load(open(out_json, encoding="utf-8"))
            assert chk_sim["id"] == eid and len(chk_sim["em"]) == len(sim["em"])
            fxsim_written += 1
    print(f"  Generated {fxsim_written} authentic weapon-refine FxSim JSONs (25 +21..+25 & 24 +16..+20) -> {fxsim_dir}")

    # Generate 33 authentic FxSim JSONs directly from PC VISUALEFFECT.XES for all Awaken skill VFX
    # (9632..9660 & 18112..18115) so FxV4Sim runs exact timings, view=3 vertical pillars, and velocities.
    def _clean_f(v: float) -> float:
        return 0.0 if (math.isnan(v) or math.isinf(v)) else round(float(v), 6)

    def _dom_to_json(buf: bytes, off: int) -> dict:
        dt = int(struct.unpack_from("<I", buf, off)[0])
        pf = [_clean_f(v) for v in struct.unpack_from("<10f", buf, off + 4)]
        return {"t": dt, "f": pf}

    def _act_to_json(act: dict, eid: int, c0: tuple[float, float, float] | None = None):
        at = int(act["type"])
        pay = act["pay"]
        ts = [_clean_f(act["t0"]), _clean_f(act["t1"])]
        if at == 33:
            return None
        if at == 2:
            return {"t": at, "ts": ts, "f": [_clean_f(v) for v in struct.unpack_from("<3f", pay, 44)], "i": [], "d": [_dom_to_json(pay, 0)]}
        if at == 3:
            return {"t": at, "ts": ts, "f": [], "i": [int(v) for v in struct.unpack_from("<5i", pay, 0)], "d": [_dom_to_json(pay, 20)]}
        if at == 9:
            return {"t": at, "ts": ts, "f": [_clean_f(v) for v in struct.unpack_from("<3f", pay, 0)], "i": [], "d": []}
        if at == 11:
            return {"t": at, "ts": ts, "f": [_clean_f(struct.unpack_from("<f", pay, 0)[0])], "i": [int(pay[4])], "d": []}
        if at == 13:
            return {"t": at, "ts": ts, "f": [], "i": [], "d": []}
        if at == 15:
            return {"t": at, "ts": ts, "f": [_clean_f(v) for v in struct.unpack_from("<6f", pay, 0)], "i": [int(struct.unpack_from("<i", pay, 24)[0]), int(pay[28])], "d": []}
        if at in (16, 17, 18):
            return {"t": at, "ts": ts, "f": [], "i": [], "d": [_dom_to_json(pay, 0)]}
        if at == 22:
            d0 = _dom_to_json(pay, 0)
            if eid == 18112:
                d0["f"][2] = round(d0["f"][2] + 6.5, 6)
                if d0["t"] in (1, 4, 6, 7, 8):
                    d0["f"][5] = round(d0["f"][5] + 6.5, 6)
            dlist = [d0, _dom_to_json(pay, 44), _dom_to_json(pay, 88), _dom_to_json(pay, 132), _dom_to_json(pay, 176)]
            a0, r0, ag0, ags0 = struct.unpack_from("<4f", pay, 220)
            f4 = struct.unpack_from("<f", pay, 245)[0]
            i1, i2 = struct.unpack_from("<2i", pay, 237)
            i3, i0 = struct.unpack_from("<2i", pay, 249)
            return {
                "t": at, "ts": ts,
                "f": [_clean_f(a0), _clean_f(r0), _clean_f(ag0), _clean_f(ags0), _clean_f(f4)],
                "i": [int(i0), int(i1), int(i2), int(i3)],
                "d": dlist,
            }
        if at == 23:
            return {"t": at, "ts": ts, "f": [_clean_f(v) for v in struct.unpack_from("<2f", pay, 0)], "i": [], "d": []}
        if at == 24:
            r, g, b, al, sc = [_clean_f(v) for v in struct.unpack_from("<5f", pay, 0)]
            # Strip leftover green fade-to-zero artifact on warm orange/red PC XES emitters (e.g. FX_9637)
            if c0 is not None and al < 0.01 and r < 0.05 and 0.25 <= g <= 0.45 and b < 0.05 and c0[0] > 0.4 and c0[1] < 0.6:
                r, g, b = 0.0, 0.0, 0.0
            return {"t": at, "ts": ts, "f": [r, g, b, al, sc], "i": [], "d": []}
        if at == 25:
            return {"t": at, "ts": ts, "f": [_clean_f(v) for v in struct.unpack_from("<6f", pay, 0)], "i": [], "d": []}
        if at == 27:
            return {"t": at, "ts": ts, "f": [_clean_f(v) for v in struct.unpack_from("<9f", pay, 0)], "i": [], "d": []}
        raise ValueError(f"Unhandled XES action type {at} in FX_{eid}")

    skill_fxsim_written = 0
    for eid in sorted(effects.keys()):
        em_out = []
        for ei, em in enumerate(effects[eid]):
            rs = rs_list[em["rs_id"]] if 0 <= em["rs_id"] < len(rs_list) else None
            tf = int(struct.unpack_from("<I", rs["raw"], 0x2B8)[0]) if rs else 0x80808080
            r2d0 = int(struct.unpack_from("<I", rs["raw"], 0x2D0)[0]) & 0xFFFF if rs else 0x96D9
            tfC = 1 if (em["obj"] == 5 and (r2d0 & 0xF000) in (0xA000, 0xB000)) else 0
            tfA = 1 if (em["obj"] == 5 and (r2d0 & 0xF) == 0xA) else 0
            c0 = None
            for a in em["acts"]:
                if int(a["type"]) == 22 and len(a["pay"]) >= 192:
                    c0 = tuple(_clean_f(v) for v in struct.unpack_from("<3f", a["pay"], 180))
                    break
            acts_j = [aj for aj in (_act_to_json(a, eid, c0) for a in em["acts"]) if aj is not None]
            em_out.append({
                "idx": ei,
                "en": em["en"],
                "maxTime": _clean_f(em["max_time"]),
                "life": em["life_mode"],
                "limitTime": _clean_f(em["limit_time"]),
                "maxP": em["max_p"],
                "link": em["link"],
                "limitRot": em["limit_rot"],
                "emLink": em["em_link"],
                "linkFlags": em["link_flags"],
                "view": em["view"],
                "obj": em["obj"],
                "baseRot": [_clean_f(x) for x in em["base_rot"]],
                "rotAnim": [_clean_f(x) for x in em["rot_anim"]],
                "arb": [_clean_f(x) for x in em["arb"]],
                "changeTime": _clean_f(em["change_time"]),
                "ntex": em["ntex"],
                "tfC": tfC,
                "tfA": tfA,
                "tf": tf,
                "acts": acts_j,
            })
        # Fix oversized Dark Soul lightning/beam VerticalBillboard widths in FxSim/9635 & FxSim/9637
        if eid == 9635:
            for em in em_out:
                if em["idx"] == 0:
                    for a in em["acts"]:
                        if a["t"] == 22:
                            a["d"][2]["f"][0:3] = [1.5, 6.5, 1.5]
                        elif a["t"] == 25:
                            a["f"][0:3] = [1.0, 8.0, 1.0]
                elif em["idx"] == 1:
                    for a in em["acts"]:
                        if a["t"] == 22:
                            a["d"][2]["f"][0:3] = [1.4, 5.0, 1.4]
                        elif a["t"] == 25:
                            a["f"][0:3] = [1.0, 6.0, 1.0]
                elif em["idx"] in (3, 4):
                    for a in em["acts"]:
                        if a["t"] == 22:
                            a["d"][2]["f"][0:3] = [1.1, 5.5, 1.1]
        elif eid == 9637:
            for em in em_out:
                if em["idx"] == 5:
                    for a in em["acts"]:
                        if a["t"] == 22:
                            a["d"][3]["f"][1] = 2.0
                        elif a["t"] == 25:
                            a["f"][0:3] = [2.4, 20.0, 2.4]
                elif em["idx"] == 6:
                    for a in em["acts"]:
                        if a["t"] == 22:
                            a["d"][3]["f"][1] = 2.0
                        elif a["t"] == 25:
                            a["f"][0:3] = [3.0, 20.0, 3.0]

        sim_obj = {"id": int(eid), "em": em_out}
        out_json = os.path.join(fxsim_dir, f"{eid}.json")
        raw_txt = json.dumps(sim_obj, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
        with open(out_json, "w", encoding="utf-8", newline="\n") as jf:
            jf.write(raw_txt)
        chk_sim = json.load(open(out_json, encoding="utf-8"))
        assert chk_sim["id"] == eid and len(chk_sim["em"]) == len(effects[eid])
        skill_fxsim_written += 1
    print(f"  Generated {skill_fxsim_written} authentic Awaken skill FxSim JSONs -> {fxsim_dir} (total {fxsim_written + skill_fxsim_written})")

    # Fix Tu La Ma Hậu Y (Clothes:3111 / SetBonus 226) ground ring aura FxSim/3146 (8842cd2087adf8048921e172e4f2f4a1)
    # Stock em[4] (M4_mabi_001) was a 2:1 oval floating at y=0.27 with upward velocity; flatten into a perfect circle on ground.
    fx3146_hash = "8842cd2087adf8048921e172e4f2f4a1"
    fx3146_out = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data", fx3146_hash)
    with zipfile.ZipFile(APK_PATH) as z:
        fx3146_raw = z.read(f"assets/bin/Data/{fx3146_hash}")
    fx3146_env = UnityPy.load(fx3146_raw)
    fx3146_obj = fx3146_env.objects[0]
    fx3146_tt = fx3146_obj.read_typetree()
    assert fx3146_tt["m_Name"] == "3146"
    fx3146_sim = json.loads(fx3146_tt["m_Script"])
    for em in fx3146_sim["em"]:
        if em["idx"] == 4:
            for a in em["acts"]:
                if a["t"] == 22:
                    a["d"][0] = {"t": 0, "f": [0.0, 0.04, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]}
                    a["d"][1] = {"t": 0, "f": [0.0] * 10}
                    a["d"][2] = {"t": 0, "f": [1.5, 1.5, 1.5, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]}
                    a["d"][3] = {"t": 0, "f": [0.0] * 10}
        elif em["idx"] == 5:
            for a in em["acts"]:
                if a["t"] == 22:
                    a["d"][0] = {"t": 0, "f": [0.0, 0.03, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]}
                    a["d"][1] = {"t": 0, "f": [0.0] * 10}
                    a["d"][2] = {"t": 0, "f": [1.1, 1.1, 1.1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]}
                    a["d"][3] = {"t": 0, "f": [0.0] * 10}
    fx3146_json_txt = json.dumps(fx3146_sim, ensure_ascii=False, separators=(",", ":"))
    fx3146_tt["m_Script"] = fx3146_json_txt
    fx3146_obj.save_typetree(fx3146_tt)
    os.makedirs(os.path.dirname(fx3146_out), exist_ok=True)
    fx3146_bytes = fx3146_env.file.save()
    with open(fx3146_out, "wb") as f:
        f.write(fx3146_bytes)
    fx3146_json_out = os.path.join(fxsim_dir, "3146.json")
    with open(fx3146_json_out, "w", encoding="utf-8", newline="\n") as jf:
        jf.write(fx3146_json_txt)
    chk_3146 = json.loads(UnityPy.load(fx3146_out).objects[0].read_typetree()["m_Script"])
    c4 = next(a for a in chk_3146["em"][4]["acts"] if a["t"] == 22)
    c5 = next(a for a in chk_3146["em"][5]["acts"] if a["t"] == 22)
    assert c4["d"][0]["f"][:3] == [0.0, 0.04, 0.0] and c4["d"][2]["f"][:3] == [1.5, 1.5, 1.5]
    assert c5["d"][0]["f"][:3] == [0.0, 0.03, 0.0] and c5["d"][2]["f"][:3] == [1.1, 1.1, 1.1]
    assert json.load(open(fx3146_json_out, encoding="utf-8")) == chk_3146
    print(f"  Patched FxSim/3146 (Tu La Ma Hậu Y ground ring aura) -> {fx3146_out} ({len(fx3146_bytes):,} B) + {fx3146_json_out}")

    # Fix refine_blade_points (465388cf03dd1a243b4aca2141f8a815) for Dark Soul / Eclipse weapons 6121..6140
    # using exact cooked mesh AABBs from data_res_weapons_1.bundle so glow hugs the actual blade.
    data_dir = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
    bp_path = os.path.join(data_dir, "465388cf03dd1a243b4aca2141f8a815")
    im_path = os.path.join(data_dir, "5b79ec29e7ce1b84db87babe70b17a12")
    w1_path = os.path.join(PACKS, "data_res_weapons_1.bundle")
    im_env = UnityPy.load(im_path)
    im_json = json.loads(bytes(im_env.objects[0].read().m_Script).decode("utf-8", "replace"))
    im_by_id = {
        int(it["key"].split(":")[1]): (it["model"], it["female"])
        for it in im_json["items"]
        if it["key"].startswith("Weapon:")
    }
    w1_env = UnityPy.load(w1_path)
    w1_by = {o.path_id: o for o in w1_env.objects}
    w1_ab = next(o.read() for o in w1_env.objects if o.type.name == "AssetBundle")
    w1_aabb: dict[str, dict] = {}
    for k, info in w1_ab.m_Container.items():
        stem = k.split("/")[-1].lower()
        o = w1_by[info.asset.path_id]
        if o.type.name == "GameObject":
            go = o.read_typetree()
            tf = next(w1_by[c["component"]["m_PathID"]].read_typetree() for c in go["m_Component"] if w1_by[c["component"]["m_PathID"]].type.name == "Transform")
            for ch in tf["m_Children"]:
                cgo = w1_by[w1_by[ch["m_PathID"]].read_typetree()["m_GameObject"]["m_PathID"]].read_typetree()
                for c in cgo["m_Component"]:
                    co = w1_by[c["component"]["m_PathID"]]
                    if co.type.name == "MeshFilter":
                        mo = w1_by.get(co.read_typetree()["m_Mesh"]["m_PathID"])
                        if mo:
                            w1_aabb[stem] = mo.read_typetree()["m_LocalAABB"]

    def bp_from_aabb(aabb: dict, fallback_x: float) -> list[str]:
        c = aabb["m_Center"]
        e = aabb["m_Extent"]
        cx, cy, cz = float(c["x"]), float(c["y"]), float(c["z"])
        ez = float(e["z"])
        ax = (-cx) if abs(cx) >= 0.15 else fallback_x
        ay = cy
        zmax = cz + ez
        zmin = cz - ez
        span = zmax - zmin
        if span < 0.15:
            za, zb = zmin - 0.15, zmax + 0.15
        else:
            za = zmax - span * 0.12
            zb = zmin + span * 0.05
        return [f"{ax:.3f}", f"{ay:.3f}", f"{za:.3f}", f"{ax:.3f}", f"{ay:.3f}", f"{zb:.3f}"]

    bp_env = UnityPy.load(bp_path)
    bp_obj = bp_env.objects[0]
    bp_tt = bp_obj.read_typetree()
    bp_lines = bp_tt["m_Script"].splitlines()
    bp_updated = 0
    new_bp_lines = [bp_lines[0]]
    for ln in bp_lines[1:]:
        if not ln.strip():
            continue
        parts = ln.split("\t")
        if parts[0].isdigit():
            wid = int(parts[0])
            if 6121 <= wid <= 6140 and wid in im_by_id:
                m_st, f_st = im_by_id[wid]
                ma = w1_aabb.get(m_st.lower())
                fa = w1_aabb.get(f_st.lower())
                if ma and fa:
                    mp = bp_from_aabb(ma, -0.383)
                    fp = bp_from_aabb(fa, -0.377)
                    new_bp_lines.append("\t".join([str(wid)] + mp + fp))
                    bp_updated += 1
                    continue
        new_bp_lines.append(ln)
    if bp_updated > 0:
        bp_tt["m_Script"] = "\n".join(new_bp_lines) + "\n"
        bp_obj.save_typetree(bp_tt)
        bp_bytes = bp_env.file.save()
        with open(bp_path, "wb") as bf:
            bf.write(bp_bytes)
        bp_chk = UnityPy.load(bp_path)
        bp_chk_lines = bp_chk.objects[0].read_typetree()["m_Script"].splitlines()
        assert len(bp_chk_lines) == len(new_bp_lines)
    print(f"  Updated refine_blade_points for {bp_updated} Dark Soul weapons (6121..6140)")

    # Update maps.json (and re-route fx_3146.prefab from data_fxv4_1 -> data_fxv4_awaken)
    mj = json.load(open(MAPS_JSON, encoding="utf-8"))
    for pk in mj["packs"]:
        if pk["name"] == "data_fxv4_1":
            pk["addr"] = [a for a in pk.get("addr", []) if a != "a:assets/9d/vfx/effectsv4/fx_3146.prefab"]
        elif pk["name"] != "data_fxv4_awaken":
            assert "a:assets/9d/vfx/effectsv4/fx_3146.prefab" not in pk.get("addr", []), f"Unexpected fx_3146 in pack {pk['name']}"
    mj["packs"] = [pk for pk in mj["packs"] if pk["name"] != "data_fxv4_awaken"]
    mj["packs"].append({
        "name": "data_fxv4_awaken",
        "md5": md5,
        "size": len(out_bytes),
        "scenes": [],
        "deps": ["shared_fx_0", "shared_mats_0"],
        "addr": addrs,
        "req": [],
    })
    with open(MAPS_JSON, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, separators=(",", ":"))
    print("  Updated maps.json with data_fxv4_awaken!")


if __name__ == "__main__":
    main()
