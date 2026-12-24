"""Offline 9Dragons NX Unity 6000.3 URP GLSL ES 3.x -> GLSL 460 -> uam.exe DKPK v2 packer.

Extracts every GLES3 (platform == 9) vertex & fragment shader variant from:
  1. output/9dragons_nx/assets/bin/data_pack.bin (NDPK0001 archive)
  2. output/9dragons_nx/assets/packs/*.bundle
  3. output/9dragons_nx/logs/shaders/sh_*.glsl (optional runtime-dumped shaders)

Transpiles Unity 6000.3 URP GLSL ES 3.00/3.10/3.20 to uam-compatible GLSL 460:
  - Named std140 UBO blocks (UNITY_BINDING(x) uniform Block { ... };) -> binding = 1..15
  - Bare non-UBO uniforms -> _DK_UBO at binding = 0
  - Up to 32 samplers (incl. sampler2DArray, samplerCube, sampler2DShadow, etc.)
  - Explicit varying locations (preserving existing layout(location = N) & flat/centroid)
  - MRT SV_Target0..3 outputs

Compiles all unique shaders in parallel with devkitPro uam.exe and writes DKPK v2:
  output/9dragons_nx/shaders.dkpack
"""

import concurrent.futures
import glob
import hashlib
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from collections import Counter, defaultdict

import lz4.block
import UnityPy

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UAM_EXE = os.path.join(REPO_ROOT, "tools", "bin", "uam_patched.exe")
UAM_ENV = dict(os.environ)
UAM_ENV["UAM_BANJO_FLAGS"] = "0"
DATA_PACK = os.path.join(REPO_ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
LOOSE_DATA_DIR = os.path.join(REPO_ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
PACKS_DIR = os.path.join(REPO_ROOT, "output", "9dragons_nx", "assets", "packs")
DUMP_DIR = os.path.join(REPO_ROOT, "output", "9dragons_nx", "logs", "shaders")
EXTRA_DUMP_DIR = os.path.join(REPO_ROOT, "work", "game_nx", "runtime_shaders")
OUT_PACK = os.path.join(REPO_ROOT, "output", "9dragons_nx", "shaders.dkpack")
WORK_DIR = os.path.join(tempfile.gettempdir(), "9d_dksh_build_nodual")

# GL type constants
GL_FLOAT = 0x1406
GL_FLOAT_VEC2 = 0x8B50
GL_FLOAT_VEC3 = 0x8B51
GL_FLOAT_VEC4 = 0x8B52
GL_INT = 0x1404
GL_INT_VEC2 = 0x8B53
GL_INT_VEC3 = 0x8B54
GL_INT_VEC4 = 0x8B55
GL_UNSIGNED_INT = 0x1405
GL_FLOAT_MAT3 = 0x8B5B
GL_FLOAT_MAT4 = 0x8B5C
GL_SAMPLER_2D = 0x8B5E
GL_SAMPLER_3D = 0x8B5F
GL_SAMPLER_CUBE = 0x8B60
GL_SAMPLER_2D_SHADOW = 0x8B62
GL_SAMPLER_2D_ARRAY = 0x8DC1

# (base_align, base_size, array_stride, gl_type) in std140
TYPE_INFO = {
    "float": (4, 4, 16, GL_FLOAT),
    "int": (4, 4, 16, GL_INT),
    "uint": (4, 4, 16, GL_UNSIGNED_INT),
    "bool": (4, 4, 16, GL_INT),
    "vec2": (8, 8, 16, GL_FLOAT_VEC2),
    "ivec2": (8, 8, 16, GL_INT_VEC2),
    "uvec2": (8, 8, 16, GL_INT_VEC2),
    "bvec2": (8, 8, 16, GL_INT_VEC2),
    "vec3": (16, 12, 16, GL_FLOAT_VEC3),
    "ivec3": (16, 12, 16, GL_INT_VEC3),
    "uvec3": (16, 12, 16, GL_INT_VEC3),
    "bvec3": (16, 12, 16, GL_INT_VEC3),
    "vec4": (16, 16, 16, GL_FLOAT_VEC4),
    "ivec4": (16, 16, 16, GL_INT_VEC4),
    "uvec4": (16, 16, 16, GL_INT_VEC4),
    "bvec4": (16, 16, 16, GL_INT_VEC4),
    "mat3": (16, 48, 48, GL_FLOAT_MAT3),
    "mat4": (16, 64, 64, GL_FLOAT_MAT4),
}

SAMPLER_TYPES = {
    "sampler2D": GL_SAMPLER_2D,
    "isampler2D": GL_SAMPLER_2D,
    "usampler2D": GL_SAMPLER_2D,
    "samplerCube": GL_SAMPLER_CUBE,
    "samplerCubeShadow": GL_SAMPLER_CUBE,
    "sampler2DShadow": GL_SAMPLER_2D_SHADOW,
    "sampler3D": GL_SAMPLER_3D,
    "isampler3D": GL_SAMPLER_3D,
    "usampler3D": GL_SAMPLER_3D,
    "sampler2DArray": GL_SAMPLER_2D_ARRAY,
    "sampler2DArrayShadow": GL_SAMPLER_2D_ARRAY,
    "isampler2DArray": GL_SAMPLER_2D_ARRAY,
    "usampler2DArray": GL_SAMPLER_2D_ARRAY,
}

CANONICAL_VARYING_LOC = {
    "vs_COLOR0": 0,
    "vs_COLOR1": 1,
    "vs_TEXCOORD0": 2,
    "vs_TEXCOORD1": 3,
    "vs_TEXCOORD2": 4,
    "vs_TEXCOORD3": 5,
    "vs_TEXCOORD4": 6,
    "vs_TEXCOORD5": 7,
    "vs_TEXCOORD6": 8,
    "vs_TEXCOORD7": 9,
    "vs_TEXCOORD8": 10,
    "vs_TEXCOORD9": 11,
    "vs_TEXCOORD10": 12,
    "vs_TEXCOORD11": 13,
    "vs_TEXCOORD12": 14,
    "vs_TEXCOORD13": 15,
    "vs_TEXCOORD14": 16,
    "vs_TEXCOORD15": 17,
    "texCoord": 0,
}

# Pre-build deterministic hash fallback for unusual varyings so VS & FS agree
def varying_loc(name: str, used_locs: set) -> int:
    if name in CANONICAL_VARYING_LOC and CANONICAL_VARYING_LOC[name] not in used_locs:
        loc = CANONICAL_VARYING_LOC[name]
        used_locs.add(loc)
        return loc
    # Deterministic slot in 18..31 based on name hash
    h = int(hashlib.md5(name.encode("utf-8")).hexdigest()[:4], 16)
    loc = 18 + (h % 14)
    for _ in range(32):
        if loc not in used_locs:
            used_locs.add(loc)
            return loc
        loc = (loc + 1) % 32
    return 0


def fnv1a_64(data: bytes) -> int:
    h = 14695981039346656037
    for b in data:
        h ^= b
        h = (h * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def align_up(v: int, a: int) -> int:
    return (v + a - 1) & ~(a - 1)


def parse_shader_blobs(raw: bytes):
    out = []
    n = len(raw)
    for p in range(0, n - 40, 4):
        np_ = struct.unpack_from("<I", raw, p)[0]
        if not (1 <= np_ <= 8):
            continue
        plats = struct.unpack_from(f"<{np_}I", raw, p + 4)
        if 9 not in plats or any(x > 30 for x in plats):
            continue
        cur = p + 4 + np_ * 4

        def rv(pos):
            if pos + 4 > n:
                return None, pos
            outer = struct.unpack_from("<I", raw, pos)[0]
            pos += 4
            if outer != np_:
                return None, pos
            r = []
            for _ in range(outer):
                if pos + 4 > n:
                    return None, pos
                inner = struct.unpack_from("<I", raw, pos)[0]
                pos += 4
                if inner > 4096 or pos + inner * 4 > n:
                    return None, pos
                r.append(struct.unpack_from(f"<{inner}I", raw, pos))
                pos += inner * 4
            return r, pos

        offs, cur = rv(cur)
        if offs is None:
            continue
        clens, cur = rv(cur)
        if clens is None:
            continue
        dlens, cur = rv(cur)
        if dlens is None:
            continue
        if cur + 4 > n:
            continue
        bl = struct.unpack_from("<I", raw, cur)[0]
        cur += 4
        if bl == 0 or cur + bl > n:
            continue
        blob = raw[cur : cur + bl]
        pi = plats.index(9)
        ok = True
        for o, cl, dl in zip(offs[pi], clens[pi], dlens[pi]):
            if o + cl > bl or dl > 64 * 1024 * 1024:
                ok = False
                break
            try:
                out.append(lz4.block.decompress(blob[o : o + cl], uncompressed_size=dl))
            except Exception:
                ok = False
                break
        if ok and out:
            return out
    return out


def extract_subprograms_from_env(env, source_tag: str, variants: dict):
    sh_objs = [o for o in env.objects if o.type.name == "Shader"]
    for o in sh_objs:
        try:
            raw_obj = bytes(o.get_raw_data())
        except Exception:
            continue
        blobs = parse_shader_blobs(raw_obj)
        for dec in blobs:
            for kind, tag in (("vs", b"#ifdef VERTEX\n"), ("fs", b"#ifdef FRAGMENT\n")):
                pos = 0
                while True:
                    i = dec.find(tag, pos)
                    if i == -1:
                        break
                    s0 = i + len(tag)
                    depth = 1
                    cur = s0
                    end = -1
                    while cur < len(dec):
                        nl = dec.find(b"\n", cur)
                        if nl == -1:
                            nl = len(dec)
                        line = dec[cur:nl].strip()
                        if line.startswith(b"#if"):
                            depth += 1
                        elif line.startswith(b"#endif"):
                            depth -= 1
                            if depth == 0:
                                end = cur
                                break
                        cur = nl + 1
                    pos = (end + 1) if end != -1 else (s0 + 1)
                    if end == -1:
                        continue
                    raw_body = dec[s0:end].rstrip(b"\r\n")
                    if b"void main" not in raw_body:
                        continue
                    # Canonical #version 320 es form (matches dk_glShaderSource fallback too)
                    canon = re.sub(rb"^#version\s+3\d0\s+es", b"#version 320 es", raw_body, count=1)
                    h = fnv1a_64(canon)
                    if (h, kind) not in variants:
                        variants[(h, kind)] = (canon, source_tag)
                    # Keep original form too for ATTRIBUTE_IN / exact 300/310 es probes
                    if b"ATTRIBUTE_IN" in raw_body:
                        h0 = fnv1a_64(raw_body)
                        if (h0, kind) not in variants:
                            variants[(h0, kind)] = (raw_body, source_tag + "_raw")
    return len(sh_objs)


def scan_bundle(bp: str):
    out = {}
    try:
        # Fast pre-check? Bundles are LZ4-compressed UnityFS, so load with UnityPy directly.
        env = UnityPy.load(bp)
        n = extract_subprograms_from_env(env, os.path.basename(bp), out)
        return os.path.basename(bp), n, out
    except Exception:
        return os.path.basename(bp), 0, out


def std140_member_layout(mtype: str, mcount: int, cur_off: int):
    info = TYPE_INFO.get(mtype)
    if not info:
        return cur_off, 16, 16, GL_FLOAT_VEC4
    base_align, base_size, arr_stride, gl_t = info
    if mcount > 1:
        al = align_up(base_align, 16)
        off = align_up(cur_off, al)
        stride = arr_stride
        total = stride * mcount
    else:
        al = base_align
        off = align_up(cur_off, al)
        stride = base_size
        total = base_size
    return off, total, stride, gl_t


def transpile_glsl(src: str, is_vs: bool):
    """Return (glsl460_text, attribs, uniforms, samplers, ubo_blocks, ubo_size)."""
    lines = src.splitlines()
    body_start = 0
    for i, l in enumerate(lines):
        if l.startswith("// type:") or l.startswith("// hash:") or l.startswith("// len:"):
            body_start = i + 1
        else:
            break
    raw_src = "\n".join(lines[body_start:])

    raw_src = re.sub(r"^\s*#version\s+.*$", "#version 460", raw_src, count=1, flags=re.M)
    # Strip ES-only extension guards and precision statements
    raw_src = re.sub(
        r"^\s*#ifdef\s+(?:GL_EXT_\w+|GL_OES_\w+|GL_ARB_shader_storage_buffer_object|GL_ARB_shader_image_load_store)\s*\n\s*#extension[^\n]*\n\s*#endif\s*$",
        "",
        raw_src,
        flags=re.M,
    )
    raw_src = re.sub(r"^\s*#extension\s+GL_(?:EXT|OES)_[^\n]*$", "", raw_src, flags=re.M)
    raw_src = re.sub(r"^\s*precision\s+(?:highp|mediump|lowp)\s+\w+\s*;\s*$", "", raw_src, flags=re.M)

    # Expand InternalBlit macros if present
    if "#define ATTRIBUTE_IN" in raw_src:
        raw_src = raw_src.replace("#define ATTRIBUTE_IN in", "")
        raw_src = raw_src.replace("#define VARYING_IN in", "")
        raw_src = raw_src.replace("#define VARYING_OUT out", "")
        raw_src = raw_src.replace("#define DECLARE_FRAG_COLOR out vec4 fragColor", "")
        raw_src = raw_src.replace("#define FRAG_COLOR fragColor", "")
        raw_src = raw_src.replace("#define SAMPLE_TEXTURE_2D texture", "")
        raw_src = raw_src.replace("#ifdef DECLARE_FRAG_COLOR", "")
        raw_src = raw_src.replace("DECLARE_FRAG_COLOR;", "out vec4 fragColor;")
        raw_src = raw_src.replace("#endif", "")
        raw_src = re.sub(r"\bATTRIBUTE_IN\b", "in", raw_src)
        raw_src = re.sub(r"\bVARYING_IN\b", "in", raw_src)
        raw_src = re.sub(r"\bVARYING_OUT\b", "out", raw_src)
        raw_src = re.sub(r"\bFRAG_COLOR\b", "fragColor", raw_src)
        raw_src = re.sub(r"\bSAMPLE_TEXTURE_2D\b", "texture", raw_src)

    attribs = []     # (name, loc, gl_type)
    uniforms = []    # (name, offset, count, stride, gl_type)
    samplers = []    # (name, binding, gl_type)
    ubo_blocks = []  # (name, dk_slot, gl_binding, size)
    ubo_members = [] # (name, block_idx, offset, count, stride, gl_type)
    ubo_decls = []
    ubo_offset = 0
    used_sampler_bindings = set()
    used_vs_in_locs = set()
    used_var_locs = set()
    used_fs_out_locs = set()
    next_dk_ubo_slot = 1

    out_lines = []
    in_main = False
    ubo_emitted = False
    in_func_body = False
    func_brace_depth = 0
    in_ubo_block = False
    cur_blk_idx = 0
    cur_blk_name = ""
    cur_blk_gl_bind = 0
    cur_blk_dk_slot = 0
    cur_blk_off = 0
    cur_blk_lines = []
    skip_pp_else_depth = 0
    in_ssbo = False
    ssbo_brace_depth = 0
    ssbo_buf_names = set()
    in_struct = False

    skip_pp_stack = []  # stack of bool: True if matching #else/#endif belong to stripped Unity macro guard

    def is_unity_macro_def(line_s: str):
        return any(
            line_s.startswith(p)
            for p in (
                "#define HLSLCC_",
                "#define UNITY_UNIFORM",
                "#define UNITY_SUPPORTS_UNIFORM_LOCATION",
                "#define UNITY_LOCATION",
                "#define UNITY_BINDING",
            )
        )

    def handle_pp(line_s: str):
        """Return True if this preprocessor line should be skipped (matching Unity macro guard)."""
        if line_s.startswith(("#if HLSLCC_", "#if UNITY_SUPPORTS_UNIFORM_LOCATION")):
            skip_pp_stack.append(True)
            return True
        if line_s.startswith(("#if", "#ifdef", "#ifndef")):
            skip_pp_stack.append(False)
            return False
        if line_s.startswith("#else") or line_s.startswith("#elif"):
            return bool(skip_pp_stack and skip_pp_stack[-1])
        if line_s.startswith("#endif"):
            if skip_pp_stack:
                return skip_pp_stack.pop()
            return True
        return False

    def emit_ubo():
        nonlocal ubo_emitted
        if not ubo_emitted and ubo_decls:
            out_lines.append("layout(std140, binding = 0) uniform _DK_UBO {")
            for d in ubo_decls:
                out_lines.append("    " + d)
            out_lines.append("};")
            ubo_emitted = True

    def clean_body_line(ln: str) -> str:
        l2 = re.sub(r"\btexture2D\s*\(", "texture(", ln)
        l2 = re.sub(r"\btextureCube\s*\(", "texture(", l2)
        l2 = re.sub(r"\btexture2DLodEXT\s*\(", "textureLod(", l2)
        l2 = re.sub(r"\b(?:highp|mediump|lowp)\s+", "", l2)
        if not is_vs and "textureGrad(" in l2:
            l2 = re.sub(
                r"textureGrad\(\s*(_L\d+)\s*,\s*([^,]+)\s*,\s*vec4\([^)]+\)\.xy\s*,\s*vec4\([^)]+\)\.xy\s*\)",
                r"texture(\1, \2)",
                l2,
            )
        return l2

    func_sig_re = re.compile(
        r"^(?:void|bool|int|uint|float|[iub]?vec[234]|mat[234](?:x[234])?)\s+\w+\s*\("
    )

    for line in raw_src.splitlines():
        s = line.strip()

        if in_main:
            out_lines.append(clean_body_line(line))
            continue

        if in_func_body:
            out_lines.append(clean_body_line(line))
            func_brace_depth += line.count("{") - line.count("}")
            if func_brace_depth <= 0:
                in_func_body = False
                func_brace_depth = 0
            continue

        if re.match(r"^void\s+main\s*\(", s):
            in_main = True
            emit_ubo()
            out_lines.append(line)
            continue

        if not s:
            continue

        # Inside named UBO block (e.g. UnityPerDraw, UnityPerMaterial, urp_ZBinBuffer, ...)
        if in_ubo_block:
            if is_unity_macro_def(s) or handle_pp(s):
                continue
            if s.startswith("};"):
                blk_sz = align_up(cur_blk_off, 16)
                out_lines.append(f"layout(std140, binding = {cur_blk_dk_slot}) uniform {cur_blk_name} {{")
                for bl in cur_blk_lines:
                    out_lines.append("    " + bl)
                out_lines.append("};")
                ubo_blocks.append((cur_blk_name, cur_blk_dk_slot, cur_blk_gl_bind, blk_sz))
                in_ubo_block = False
                cur_blk_lines = []
                continue
            # Parse member line inside UBO block
            mm = re.match(
                r"^(?:UNITY_UNIFORM\s+)?(?:(?:highp|mediump|lowp)\s+)?(\w+)\s+(\w+)(?:\s*\[\s*(\d+)\s*\])?\s*;",
                s,
            )
            if mm:
                mt, mn = mm.group(1), mm.group(2)
                mc = int(mm.group(3)) if mm.group(3) else 1
                off, total, stride, gl_t = std140_member_layout(mt, mc, cur_blk_off)
                cur_blk_off = off + total
                if not mn.startswith("Xhlslcc_UnusedX"):
                    ubo_members.append((mn, cur_blk_idx, off, mc, stride, gl_t))
                arr = f"[{mc}]" if mm.group(3) else ""
                cur_blk_lines.append(f"{mt} {mn}{arr};")
            else:
                cur_blk_lines.append(re.sub(r"\b(?:UNITY_UNIFORM|highp|mediump|lowp)\s+", "", s))
            continue

        # Skip Unity macro boilerplate lines outside blocks (tracking #if/#endif balance)
        if is_unity_macro_def(s) or handle_pp(s):
            continue

        # Helper function definition (emit _DK_UBO before first function so helpers can read it)
        if func_sig_re.match(s) and not s.endswith(";"):
            emit_ubo()
            out_lines.append(clean_body_line(line))
            in_func_body = True
            func_brace_depth = line.count("{") - line.count("}")
            if func_brace_depth < 0:
                func_brace_depth = 0
            continue

        # Start of named UBO block: UNITY_BINDING(x) uniform BlockName {
        mb = re.match(
            r"^(?:UNITY_BINDING\s*\(\s*(\d+)\s*\)|layout\s*\(\s*(?:binding\s*=\s*(\d+)\s*,\s*)?std140\s*\))\s*uniform\s+(\w+)\s*\{\s*$",
            s,
        )
        if mb and next_dk_ubo_slot <= 15:
            cur_blk_idx = len(ubo_blocks)
            cur_blk_gl_bind = int(mb.group(1) or mb.group(2) or 0)
            cur_blk_name = mb.group(3)
            cur_blk_dk_slot = next_dk_ubo_slot
            next_dk_ubo_slot += 1
            cur_blk_off = 0
            cur_blk_lines = []
            in_ubo_block = True
            continue

        # Sampler uniform
        ms = re.match(
            r"^(?:UNITY_LOCATION\s*\(\s*(\d+)\s*\)\s*)?(?:layout\s*\([^)]*\)\s*)?uniform\s+(?:(?:highp|mediump|lowp)\s+)?((?:u|i)?sampler\w+)\s+(\w+)\s*;",
            s,
        )
        if ms:
            explicit_b = int(ms.group(1)) if ms.group(1) is not None else None
            stype, sname = ms.group(2), ms.group(3)
            if explicit_b is not None and explicit_b not in used_sampler_bindings and explicit_b < 32:
                b = explicit_b
            else:
                b = 0
                while b in used_sampler_bindings:
                    b += 1
            used_sampler_bindings.add(b)
            gl_t = SAMPLER_TYPES.get(stype, GL_SAMPLER_2D)
            samplers.append((sname, b, gl_t))
            out_lines.append(f"layout(binding = {b}) uniform {stype} {sname};")
            continue

        # Bare non-UBO uniform (supports arrays [N])
        mu = re.match(
            r"^(?:UNITY_LOCATION\s*\(\s*\d+\s*\)\s*)?uniform\s+(?:(?:highp|mediump|lowp)\s+)?(\w+)\s+(\w+)(?:\s*\[\s*(\d+)\s*\])?\s*;",
            s,
        )
        if mu:
            utype, uname = mu.group(1), mu.group(2)
            ucount = int(mu.group(3)) if mu.group(3) else 1
            if utype in TYPE_INFO:
                off, total, stride, gl_t = std140_member_layout(utype, ucount, ubo_offset)
                ubo_offset = off + total
                arr = f"[{ucount}]" if mu.group(3) else ""
                ubo_decls.append(f"{utype} {uname}{arr};")
                uniforms.append((uname, off, ucount, stride, gl_t))
                continue

        # Shader I/O: in / out (preserve explicit layout(location=N) and flat/centroid/noperspective/smooth)
        mio = re.match(
            r"^(?:layout\s*\(\s*location\s*=\s*(\d+)\s*\)\s*)?((?:flat|centroid|noperspective|smooth)\s+)*(in|out)\s+(?:(?:highp|mediump|lowp)\s+)?(\w+)\s+(\w+)(?:\s*\[\s*(\d+)\s*\])?\s*;",
            s,
        )
        if mio:
            exp_loc = int(mio.group(1)) if mio.group(1) is not None else None
            interp = (mio.group(2) or "").strip()
            qual, vtype, vname, varr = mio.group(3), mio.group(4), mio.group(5), mio.group(6)
            interp_prefix = (interp + " ") if interp else ""
            arr_sfx = f"[{varr}]" if varr else ""

            if is_vs and qual == "in":
                if exp_loc is not None:
                    loc = exp_loc
                else:
                    loc = 0
                    while loc in used_vs_in_locs:
                        loc += 1
                used_vs_in_locs.add(loc)
                gl_t = TYPE_INFO.get(vtype, (4, 4, 16, GL_FLOAT_VEC4))[3]
                attribs.append((vname, loc, gl_t))
                out_lines.append(f"layout(location = {loc}) {interp_prefix}in {vtype} {vname}{arr_sfx};")
                continue

            if not is_vs and qual == "out":
                msv = re.match(r"^SV_Target(\d+)$", vname)
                if exp_loc is not None:
                    loc = exp_loc
                elif msv:
                    loc = int(msv.group(1))
                else:
                    loc = 0
                    while loc in used_fs_out_locs:
                        loc += 1
                used_fs_out_locs.add(loc)
                out_lines.append(f"layout(location = {loc}) {interp_prefix}out {vtype} {vname}{arr_sfx};")
                continue

            # Varying (VS out / FS in)
            if exp_loc is not None:
                loc = exp_loc
                used_var_locs.add(loc)
            else:
                loc = varying_loc(vname, used_var_locs)
            out_lines.append(f"layout(location = {loc}) {interp_prefix}{qual} {vtype} {vname}{arr_sfx};")
            continue

        # Pass through SSBOs, structs, globals, temp vars (stripping precision qualifiers)
        cleaned = re.sub(r"\b(?:highp|mediump|lowp)\s+", "", line)
        out_lines.append(cleaned)

    ubo_size = align_up(ubo_offset, 16) if ubo_decls else 0
    return "\n".join(out_lines) + "\n", attribs, uniforms, samplers, ubo_blocks, ubo_members, ubo_size


def patch_dksh_dfdy_cb1(dksh: bytes) -> bytes:
    """Patch uam's all-zero cb1 (c[1][0x0] = 0.0f) to 1.0f for OriginLowerLeft dFdy()."""
    if len(dksh) < 24 or dksh[:4] != b"DKSH":
        return dksh
    magic, hdr_sz, ctrl_sz, code_sz, prog_off, num_progs = struct.unpack_from("<4sIIIII", dksh, 0)
    if num_progs < 1 or prog_off + 24 > len(dksh):
        return dksh
    ptype, entry, gprs, cb1_off, cb1_sz, scratch = struct.unpack_from("<IIIIII", dksh, prog_off)
    abs_off = ctrl_sz + cb1_off
    if cb1_sz >= 4 and abs_off + cb1_sz <= len(dksh) and dksh[abs_off : abs_off + cb1_sz] == b"\x00" * cb1_sz:
        buf = bytearray(dksh)
        struct.pack_into("<f", buf, abs_off, 1.0)
        return bytes(buf)
    return dksh


def compile_one(args):
    h, kind, raw_bytes, tag = args
    is_vs = kind == "vs"
    stage_flag = "vert" if is_vs else "frag"
    try:
        src = raw_bytes.decode("utf-8", "replace")
        gl460, attribs, uniforms, samplers, ubo_blocks, ubo_members, ubo_size = transpile_glsl(src, is_vs)
    except Exception as ex:
        return (h, kind, None, f"transpile_exc: {ex}", None)

    in_path = os.path.join(WORK_DIR, f"{h:016x}_{kind}.glsl")
    out_path = os.path.join(WORK_DIR, f"{h:016x}_{kind}.dksh")
    meta = (attribs, uniforms, samplers, ubo_blocks, ubo_members, ubo_size)
    if os.path.exists(in_path) and os.path.exists(out_path):
        try:
            with open(in_path, "r", encoding="utf-8") as cf:
                if cf.read() == gl460:
                    with open(out_path, "rb") as of:
                        return (h, kind, patch_dksh_dfdy_cb1(of.read()), None, meta)
        except Exception:
            pass
    with open(in_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(gl460)
    try:
        r = subprocess.run(
            [UAM_EXE, "-s", stage_flag, "-o", out_path, in_path],
            capture_output=True,
            text=True,
            timeout=15,
            env=UAM_ENV,
        )
    except Exception as ex:
        return (h, kind, None, f"uam_exc: {ex}", None)
    if r.returncode != 0 or not os.path.exists(out_path):
        err = (r.stderr or r.stdout or "unknown").strip().splitlines()
        msg = err[-1] if err else "unknown"
        return (h, kind, None, msg[:120], None)
    with open(out_path, "rb") as f:
        dksh = patch_dksh_dfdy_cb1(f.read())
    return (h, kind, dksh, None, meta)


def build_fallback_shaders():
    vs_src = (
        "#version 460\n"
        "layout(location = 0) in vec4 in_POSITION0;\n"
        "layout(location = 0) out vec4 vs_COLOR0;\n"
        "void main() {\n"
        "    gl_Position = in_POSITION0;\n"
        "    vs_COLOR0 = vec4(1.0, 0.0, 1.0, 1.0);\n"
        "}\n"
    )
    fs_src = (
        "#version 460\n"
        "layout(location = 0) in vec4 vs_COLOR0;\n"
        "layout(location = 0) out vec4 SV_Target0;\n"
        "void main() {\n"
        "    SV_Target0 = vs_COLOR0;\n"
        "}\n"
    )
    results = []
    for h, stage, sflag, text in ((0, 0, "vert", vs_src), (1, 4, "frag", fs_src)):
        ip = os.path.join(WORK_DIR, f"fallback_{sflag}.glsl")
        op = os.path.join(WORK_DIR, f"fallback_{sflag}.dksh")
        with open(ip, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        r = subprocess.run([UAM_EXE, "-s", sflag, "-o", op, ip], capture_output=True, text=True, env=UAM_ENV)
        if r.returncode != 0:
            raise RuntimeError(f"fallback {sflag} compile failed: {r.stderr}")
        with open(op, "rb") as f:
            dksh = f.read()
        attribs = [("in_POSITION0", 0, GL_FLOAT_VEC4)] if stage == 0 else []
        results.append((h, stage, dksh, (attribs, [], [], [], [], 0)))
    return results


def pack_str64(s: str) -> bytes:
    b = s.encode("utf-8", "replace")[:63]
    return b + b"\x00" * (64 - len(b))


def write_dkpk_v3(entries, out_path: str):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sIII", b"DKPK", 3, len(entries), 0))
        for h, stage, dksh, meta in entries:
            attribs, uniforms, samplers, ubo_blocks, ubo_members, ubo_size = meta
            attribs = attribs[:16]
            uniforms = uniforms[:128]
            samplers = samplers[:32]
            ubo_blocks = ubo_blocks[:15]
            ubo_members = ubo_members[:128]
            f.write(
                struct.pack(
                    "<QIIIIIIII",
                    h,
                    stage,
                    ubo_size,
                    len(attribs),
                    len(uniforms),
                    len(samplers),
                    len(ubo_blocks),
                    len(ubo_members),
                    len(dksh),
                )
            )
            for nm, loc, glt in attribs:
                f.write(struct.pack("<64sII", pack_str64(nm), loc, glt))
            for nm, off, cnt, st, glt in uniforms:
                f.write(struct.pack("<64sIIII", pack_str64(nm), off, cnt, st, glt))
            for nm, b, glt in samplers:
                f.write(struct.pack("<64sII", pack_str64(nm), b, glt))
            for nm, dk_slot, gl_bind, bsz in ubo_blocks:
                f.write(struct.pack("<64sIII", pack_str64(nm), dk_slot, gl_bind, bsz))
            for nm, bidx, off, cnt, st, glt in ubo_members:
                f.write(struct.pack("<64sIIIII", pack_str64(nm), bidx, off, cnt, st, glt))
            f.write(dksh)
            pad = (8 - (f.tell() % 8)) % 8
            if pad:
                f.write(b"\x00" * pad)


def main():
    t0 = time.time()
    if not os.path.exists(UAM_EXE):
        print(f"ERROR: missing uam.exe at {UAM_EXE}")
        sys.exit(1)
    os.makedirs(WORK_DIR, exist_ok=True)

    variants = {}

    skip_exts = (
        ".resS", ".resource", ".tsv", ".json", ".jpg", ".png", ".txt", ".dat",
        ".config", ".bytes", ".xml", ".bank", ".ogg", ".wav", ".mp3", ".mp4",
        ".ttf", ".otf",
    )

    # 1. Scan data_pack.bin (NDPK0001) -- reassemble ALL .split0..N groups + ALL non-split asset files
    print(f"[1/5] Scanning {DATA_PACK} ...")
    dp_sh = 0
    split_sh = 0
    with open(DATA_PACK, "rb") as f:
        magic, count, name_pool_sz = struct.unpack("<8sII", f.read(16))
        assert magic == b"NDPK0001", f"Bad NDPK magic: {magic}"
        ents = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        names_raw = f.read(name_pool_sz)
        splits = defaultdict(list)
        singles = []
        for off, sz, noff, nlen in ents:
            nm = names_raw[noff : noff + nlen].decode("utf-8", "replace")
            m = re.match(r"^(.*)\.split(\d+)$", nm)
            if m:
                splits[m.group(1)].append((int(m.group(2)), off, sz))
            else:
                singles.append((nm, off, sz))

        # 1a. Reassemble split asset groups (globalgamemanagers.assets, sharedassets1/2.assets, level2, ...)
        for base, parts in sorted(splits.items()):
            parts.sort()
            buf = bytearray()
            for _, off, sz in parts:
                f.seek(off)
                buf.extend(f.read(sz))
            try:
                env = UnityPy.load(io.BytesIO(bytes(buf)))
                n = extract_subprograms_from_env(env, f"dpk_split:{base}", variants)
                split_sh += n
                print(f"  split {base} ({len(parts)} parts, {len(buf)/1048576:.1f} MB): {n} Shader objs -> {len(variants)} variants")
            except Exception as ex:
                print(f"  split {base} skipped: {ex}")

        # 1b. Non-split entries (NO b'Shader' keyword filter!)
        for nm, off, sz in singles:
            if sz < 512 or nm.endswith(skip_exts):
                continue
            f.seek(off)
            data = f.read(sz)
            try:
                env = UnityPy.load(io.BytesIO(data))
                dp_sh += extract_subprograms_from_env(env, f"dpk:{nm}", variants)
            except Exception:
                pass
    print(f"  data_pack.bin: {split_sh} split + {dp_sh} single Shader objs -> {len(variants)} unique variants so far")

    # 2. Scan loose files in assets/bin/Data/ (reassembling any loose .splitN groups too)
    loose_sh = 0
    if os.path.isdir(LOOSE_DATA_DIR):
        print(f"[2/5] Scanning loose files in {LOOSE_DATA_DIR} ...")
        loose_splits = defaultdict(list)
        loose_singles = []
        for fn in sorted(os.listdir(LOOSE_DATA_DIR)):
            fp = os.path.join(LOOSE_DATA_DIR, fn)
            if not os.path.isfile(fp) or fn.endswith(skip_exts):
                continue
            m = re.match(r"^(.*)\.split(\d+)$", fn)
            if m:
                loose_splits[m.group(1)].append((int(m.group(2)), fp))
            else:
                loose_singles.append((fn, fp))
        for base, parts in sorted(loose_splits.items()):
            parts.sort()
            buf = bytearray()
            for _, fp in parts:
                with open(fp, "rb") as lf:
                    buf.extend(lf.read())
            try:
                env = UnityPy.load(io.BytesIO(bytes(buf)))
                loose_sh += extract_subprograms_from_env(env, f"loose_split:{base}", variants)
            except Exception:
                pass
        for fn, fp in loose_singles:
            if os.path.getsize(fp) < 512:
                continue
            try:
                env = UnityPy.load(fp)
                loose_sh += extract_subprograms_from_env(env, f"loose:{fn}", variants)
            except Exception:
                pass
        print(f"  loose bin/Data: {loose_sh} Shader objs -> {len(variants)} unique variants so far")

    # 3. Scan packs/*.bundle in parallel
    bundles = sorted(glob.glob(os.path.join(PACKS_DIR, "*.bundle")))
    print(f"[3/5] Scanning {len(bundles)} asset bundles ...")
    b_sh = 0
    b_hits = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as ex:
        for bn, n, sub in ex.map(scan_bundle, bundles):
            if n > 0:
                b_sh += n
                b_hits += 1
                for k, v in sub.items():
                    variants.setdefault(k, v)
    print(f"  packs/*.bundle: {b_hits}/{len(bundles)} had shaders ({b_sh} Shader objs) -> {len(variants)} unique variants")

    # 3. Optional runtime-dumped shaders in logs/shaders/ and work/game_nx/runtime_shaders/
    dumped = 0
    for ddir in (DUMP_DIR, EXTRA_DUMP_DIR):
        if os.path.isdir(ddir):
            for p in sorted(glob.glob(os.path.join(ddir, "sh_*.glsl"))):
                bn = os.path.basename(p)
                m = re.match(r"sh_([0-9a-fA-F]{16})_(vs|fs)\.glsl$", bn)
                if not m:
                    continue
                h = int(m.group(1), 16)
                kind = m.group(2)
                with open(p, "rb") as f:
                    raw = f.read()
                lines = raw.splitlines(True)
                body_idx = 0
                for idx, ln in enumerate(lines):
                    if ln.startswith((b"// type:", b"// hash:", b"// len:")):
                        body_idx = idx + 1
                    else:
                        break
                body = b"".join(lines[body_idx:])
                if (h, kind) not in variants:
                    variants[(h, kind)] = (body, f"dump:{bn}")
                    dumped += 1
    if dumped:
        print(f"  runtime dumps: merged {dumped} shaders -> {len(variants)} total")

    # 5. Compile in parallel with uam.exe
    vs_cnt = sum(1 for _, k in variants if k == "vs")
    fs_cnt = sum(1 for _, k in variants if k == "fs")
    print(f"[4/5] Compiling {len(variants)} unique shaders ({vs_cnt} VS, {fs_cnt} FS) with uam.exe ...")

    entries = build_fallback_shaders()
    ok_cnt = 0
    fail_cnt = 0
    fail_reasons = Counter()
    tasks = [(h, k, raw, tag) for (h, k), (raw, tag) in sorted(variants.items())]

    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        for h, kind, dksh, err, meta in ex.map(compile_one, tasks):
            if dksh is not None:
                stage = 0 if kind == "vs" else 4
                entries.append((h, stage, dksh, meta))
                ok_cnt += 1
            else:
                fail_cnt += 1
                # Bucket error line cleanly
                bucket = re.sub(r"\bline\s+\d+\b", "line N", err or "unknown")
                bucket = re.sub(r"^\d+\(\d+\)\s*:\s*", "", bucket)
                fail_reasons[bucket[:90]] += 1

    print(f"  Compile done: OK={ok_cnt} FAIL={fail_cnt} ({100.0*ok_cnt/max(1,ok_cnt+fail_cnt):.1f}%)")
    if fail_reasons:
        print("  Top failure reasons:")
        for r, c in fail_reasons.most_common(12):
            print(f"    {c:4d}x  {r}")

    # 6. Write DKPK v3
    tot_members = sum(len(m[4]) for _, _, _, m in entries)
    print(f"[5/5] Writing DKPK v3 to {OUT_PACK} ({len(entries)} entries incl. 2 fallbacks, {tot_members} UBO members) ...")
    write_dkpk_v3(entries, OUT_PACK)
    sz_mb = os.path.getsize(OUT_PACK) / (1024 * 1024)
    print(f"  DONE in {time.time() - t0:.1f}s -> {OUT_PACK} ({sz_mb:.2f} MB)")


if __name__ == "__main__":
    main()
