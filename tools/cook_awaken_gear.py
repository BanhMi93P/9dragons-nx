#!/usr/bin/env python3
"""
Phase 3: Convert 9D Awaken PC .X3D meshes + .DDS(.tga) textures from:
  - 9d awaken/data/Model/MR_BASEMODEL.XP
  - 9d awaken/data/Texture/TR_CHARACTER.XP
into isolated, self-contained Unity AssetBundles (ASTC_6x6 fmt=50, inline data):
  1. output/9dragons_nx/assets/packs/data_parts_2.bundle
       - All recovered missing outfit/armor stems from item_visual_rt (~192)
       - Missing Hàn Tích stems (z_mask_w_25, z_mask_m_26, z_mask_m/w_27, z_mask_m/w_28)
       - 20 brand-new Awaken costumes (Clothes:6001..6020, M+F pairs)
  2. output/9dragons_nx/assets/packs/data_res_weapons_1.bundle
       - 20 brand-new Awaken supreme weapons (Weapon:6101..6120 across w1..w7, w9, w10)

And idempotently updates metadata (WITHOUT touching data_parts_0/1 or data_res_weapons_0):
  - assets/bin/Data/8380fff4a1afdc24098db7b906603a38 (item_visual_rt)
  - assets/bin/Data/5b79ec29e7ce1b84db87babe70b17a12 (item_models)
  - assets/bin/Data/2dee7bb94fa47a240a23f3897cb3308d (equip_slot_rt)
  - assets/bin/Data/458aabecb6193e1469ae90a7f092bf6a (equip_rt)
  - assets/bin/Data/735853279d2c8904dbd81bf05f3af7ac (ItemIcons)
  - assets/bin/Data/item_db_unity.tsv
  - assets/packs/shared_text_0.bundle (item_db_unity TextAsset inside bundle)
  - assets/packs/maps.json (data_parts_2, data_res_weapons_1, shared_text_0)
  - tools/tp_new_items.json
"""
import copy
import hashlib
import io
import json
import os
import re
import struct
import sys
import UnityPy
from UnityPy.enums import ClassIDType
from UnityPy.files.BundleFile import BundleFile
from PIL import Image
import astc_encoder

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PACKS_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "packs")
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")
DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
AWAKEN_DIR = os.path.join(ROOT, "9d awaken", "data")
XP_MODELS = os.path.join(AWAKEN_DIR, "Model", "MR_BASEMODEL.XP")
XP_TEX_DIR = os.path.join(AWAKEN_DIR, "Texture")
ITEM_DB_TSV = os.path.join(DATA_DIR, "item_db_unity.tsv")
MAPS_JSON = os.path.join(PACKS_DIR, "maps.json")
TP_MANIFEST = os.path.join(ROOT, "tools", "tp_new_items.json")

VIS_GUID = "8380fff4a1afdc24098db7b906603a38"
MOD_GUID = "5b79ec29e7ce1b84db87babe70b17a12"
ESL_GUID = "2dee7bb94fa47a240a23f3897cb3308d"
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
IIC_GUID = "735853279d2c8904dbd81bf05f3af7ac"
IEX_GUID = "ad534b2c11a33604d8d120f70bc022a5"
DATA_TEXT_BUNDLE = os.path.join(PACKS_DIR, "data_text_0.bundle")
DATA_TEXT_BAK = os.path.join(ROOT, "temp", "data_text_0.bundle.bak")
SHARED_TEXT_BUNDLE = os.path.join(PACKS_DIR, "shared_text_0.bundle")

OUT_PARTS_2 = os.path.join(PACKS_DIR, "data_parts_2.bundle")
OUT_WEAP_1 = os.path.join(PACKS_DIR, "data_res_weapons_1.bundle")

SHADER_EXT = "archive:/CAB-7672fbc30316eee2e9ff28bc98a3ba3f/CAB-7672fbc30316eee2e9ff28bc98a3ba3f"
SHADER_PID = 1632444612906188811

COSTUME_NAMES = [
    "Thiên Long Huyễn Y", "Hắc Nhật Ma Bào", "Bích Ngọc Tiên Y", "Tử Tiêu Hoàng Bào",
    "Huyết Nguyệt Chiến Y", "Xích Hỏa Thần Bào", "Thanh Phong Du Hiệp", "Bạch Hổ Đế Y",
    "Kim Lân Hoàng Phục", "U Minh Huyền Y", "Băng Tuyết Tiên Bào", "Vô Cực Tông Sư Phục",
    "Đông Hải Long Phục", "Lôi Đình Chiến Giáp", "Thiên Vũ Hoàng Y", "Huyền Thiên Đạo Bào",
    "Cửu U Ma Giáp", "Ngạo Thế Quần Hùng", "Thịnh Hạ Du Long", "Thương Khung Chiến Bào",
]

WEAPON_TYPE_META = {
    1:  ("KIEM/Sword",     "Kiếm",    3141, 15),
    2:  ("DAO/Saber",      "Đao",     3140, 15),
    3:  ("BONG/Staff-Cudgel", "Bổng", 3163, 16),
    5:  ("QUYEN/Fist",     "Quyền",   3360, 17),
    6:  ("DOANKIEM_TRUY/Dagger", "Đoản Kiếm", 3204, 18),
    7:  ("PHU/Axe",        "Phủ",     3373, 19),
    9:  ("LUAN/Ring-blade","Luân",    3303, 26),
    10: ("THUONG/Spear",   "Thương",  3146, 27),
}


WEAPON_RANK_BINDINGS = {
    6101: 15, 6102: 15, 6103: 16, 6104: 16,
    6105: 17, 6106: 17, 6107: 18, 6108: 18,
    6109: 19, 6110: 19, 6111: 26, 6112: 26,
    6113: 26, 6114: 27, 6115: 27, 6116: 27,
    6117: 31, 6118: 31, 6119: 31, 6120: 15,
}

RANK_SKILL_NAMES = {
    15: "Nhất Đại Tông Sư",
    16: "Bạch Long Khí",
    17: "Vạn Tượng Minh Hồn",
    18: "Vạn Tượng Tỳ Sa Môn Thiên",
    19: "Vạn Tượng Chi Vương",
    26: "Lôi Thần Cương Khí",
    27: "Hắc Huyết Nghịch Lưu Cương Khí",
    31: "Hắc Khí Hộ Thân",
}

WEAPON_INDEX_META = {
    1:  (0, "kiem (sword)", "sword", "Kiếm"),
    2:  (1, "dao (saber) / thuong (spear)", "short", "Đao"),
    3:  (2, "bong (staff) / con (long staff)", "short", "Bổng"),
    5:  (4, "quyen (fist)", "fist", "Quyền"),
    6:  (5, "doan kiem (dagger)", "short", "Đoản kiếm"),
    7:  (6, "phu (axe)", "axe", "Phủ"),
    9:  (7, "luan (ring)", "long", "Luân"),
    10: (1, "dao (saber) / thuong (spear)", "long", "Thương"),
}


def infer_sex(stem: str, fallback_sex: str) -> str:
    sl = stem.lower().strip()
    if "_w_" in sl or sl.startswith(("z_w_", "w_")):
        return "female"
    if "_m_" in sl or sl.startswith(("z_m_", "m_")):
        return "male"
    return fallback_sex


def al16(n: int) -> int:
    return (n + 15) & ~15


def fnv64(s: str) -> int:
    h = 1469598103934665603
    for b in s.encode("utf-8"):
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    # Keep signed positive non-zero 63-bit integer for Unity path_id safety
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


class XpArchive:
    def __init__(self, path: str):
        self.path = path
        self.index: dict[str, tuple[int, int]] = {}
        self.stem_index: dict[str, str] = {}
        with open(path, "rb") as f:
            magic, cnt = struct.unpack("<II", f.read(8))
            names = []
            for _ in range(cnt):
                nlen = struct.unpack("<H", f.read(2))[0]
                names.append(bytes(b ^ 0xEF for b in f.read(nlen)).decode("cp949", errors="replace"))
            offs = list(struct.unpack(f"<{cnt}I", f.read(4 * cnt)))
            f.seek(0, 2)
            offs.append(f.tell())
            for i, nm in enumerate(names):
                nl = nm.lower()
                self.index[nl] = (offs[i], offs[i + 1] - offs[i])
                stem = os.path.splitext(os.path.basename(nl))[0]
                if stem not in self.stem_index:
                    self.stem_index[stem] = nl
        self._fp = open(path, "rb")

    def read_exact(self, name_lower: str) -> bytes | None:
        ent = self.index.get(name_lower)
        if not ent:
            return None
        self._fp.seek(ent[0])
        return self._fp.read(ent[1])

    def read_by_stem(self, stem_lower: str) -> tuple[str, bytes] | None:
        nm = self.stem_index.get(stem_lower)
        if not nm:
            return None
        return nm, self.read_exact(nm)

    def close(self):
        self._fp.close()


def parse_x3d(raw: bytes, verify_eof: bool = False) -> list[dict]:
    """Parse 9D Awaken PC .X3D (magic 0xAE01). Returns list of submesh dicts."""
    magic = struct.unpack_from("<I", raw, 0)[0]
    if magic != 0xAE01:
        raise ValueError(f"Bad X3D magic {magic:#x}")
    sub_cnt = struct.unpack_from("<I", raw, 0x44)[0]
    if sub_cnt == 0 or sub_cnt > 128:
        raise ValueError(f"Bad sub_cnt={sub_cnt}")
    nlen = struct.unpack_from("<I", raw, 0x4C)[0]
    pos = 0x50 + nlen + 4 + 68
    subs = []
    for si in range(sub_cnt):
        tlen = struct.unpack_from("<I", raw, pos)[0]
        pos += 4
        if tlen > 200:
            raise ValueError(f"sub {si}: bad tex_len={tlen} at 0x{pos-4:x}")
        tname = raw[pos : pos + tlen].decode("cp949", errors="replace")
        pos += tlen
        vc = struct.unpack_from("<I", raw, pos)[0]
        pos += 4
        if vc > 65000:
            raise ValueError(f"sub {si}: bad vc={vc}")
        verts = []
        for _ in range(vc):
            px, py, pz, nx, ny, nz, u, v = struct.unpack_from("<8f", raw, pos)
            pos += 32
            verts.append((px, py, pz, nx, ny, nz, u, v))
        ic = struct.unpack_from("<I", raw, pos)[0]
        pos += 4
        idxs = struct.unpack_from(f"<{ic}H", raw, pos)
        pos += ic * 2
        sc = struct.unpack_from("<I", raw, pos)[0]
        pos += 4
        if sc == 0:
            skin = [[(1.0, 0)] for _ in range(vc)]
        elif sc != vc:
            raise ValueError(f"sub {si}: sc={sc} != vc={vc}")
        else:
            skin = []
            for _ in range(sc):
                nw = struct.unpack_from("<I", raw, pos)[0]
                pos += 4
                if nw > 16:
                    raise ValueError(f"sub {si}: bad nw={nw}")
                ws = []
                for _k in range(nw):
                    w = struct.unpack_from("<f", raw, pos)[0]
                    b = raw[pos + 4]
                    pos += 8
                    if w > 0.0:
                        ws.append((w, b))
                skin.append(ws)
        pcnt = struct.unpack_from("<I", raw, pos)[0]
        pos += 4
        if pcnt > 512:
            raise ValueError(f"sub {si}: bad palette_cnt={pcnt}")
        pos += pcnt * 2
        subs.append({"tex": tname, "verts": verts, "idxs": idxs, "skin": skin})
        if si < sub_cnt - 1:
            # Advance past next submesh's node header: parent_idx(4) + nlen(4) + name + parent2(4) + 68B
            # Note: observed exact layout between submeshes is: 4B + 4B nlen + name + 4B + 68B
            nnlen = struct.unpack_from("<I", raw, pos + 4)[0]
            if nnlen > 200:
                raise ValueError(f"sub {si}: bad next node nlen={nnlen} at 0x{pos+4:x}")
            pos += 4 + 4 + nnlen + 4 + 68
    if verify_eof:
        assert pos == len(raw), f"X3D EOF mismatch: pos=0x{pos:x} len=0x{len(raw):x} (diff={len(raw)-pos})"
    return subs


ASTC_CACHE_DIR = os.path.join(ROOT, "temp", "awaken_astc_cache")


class AstcPacker:
    def __init__(self, tex_xp: XpArchive, extra_xps: list[XpArchive]):
        self.tex_xp = tex_xp
        self.extra_xps = extra_xps
        self.cfg = astc_encoder.ASTCConfig(
            astc_encoder.ASTCProfile.LDR, 6, 6, 1, astc_encoder.ASTCQualityPreset.FAST
        )
        self.ctx = astc_encoder.ASTCContext(self.cfg)
        self.swiz = astc_encoder.ASTCSwizzle.from_str("rgba")
        self.cache: dict[str, tuple[int, int, bytes, str]] = {}
        self.missing: set[str] = set()
        os.makedirs(ASTC_CACHE_DIR, exist_ok=True)

    def get_astc(self, tex_name: str) -> tuple[int, int, bytes, str] | None:
        stem = os.path.splitext(os.path.basename(tex_name.strip()))[0].lower()
        if not stem:
            return None
        if stem in self.cache:
            return self.cache[stem]
        if stem in self.missing:
            return None
        # Check persistent disk cache first (makes rebuilds instant!)
        safe_fn = re.sub(r"[^a-z0-9_\-]", "_", stem)
        cpath = os.path.join(ASTC_CACHE_DIR, f"{safe_fn}.astc6")
        if os.path.exists(cpath):
            blob = open(cpath, "rb").read()
            if len(blob) >= 8:
                w, h = struct.unpack_from("<II", blob, 0)
                res = (w, h, blob[8:], stem)
                self.cache[stem] = res
                return res
        raw = None
        for xp in [self.tex_xp] + self.extra_xps:
            hit = xp.read_by_stem(stem)
            if hit is not None:
                raw = hit[1]
                break
        if raw is None:
            self.missing.add(stem)
            return None
        try:
            im = Image.open(io.BytesIO(raw)).convert("RGBA")
        except Exception:
            self.missing.add(stem)
            return None
        # Clamp oversized textures to 512 max for fast Switch memory/FPS hygiene
        if im.width > 512 or im.height > 512:
            im = im.resize((min(512, im.width), min(512, im.height)), Image.Resampling.LANCZOS)
        w, h = im.size
        # CRITICAL verified orientation: PC DDS is top-down; Unity Texture2D raw image data is bottom-up!
        im_flip = im.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        aimg = astc_encoder.ASTCImage(astc_encoder.ASTCType.U8, w, h, 1, im_flip.tobytes())
        comp = bytes(self.ctx.compress(aimg, self.swiz))
        with open(cpath, "wb") as cf:
            cf.write(struct.pack("<II", w, h) + comp)
        res = (w, h, comp, stem)
        self.cache[stem] = res
        return res


def make_mesh_buffers(subs: list[dict], skinned: bool, max_bones: int):
    all_pos, all_norm, all_uv, all_wb = [], [], [], []
    submeshes = []
    idx_buf = bytearray()
    min_p = [1e9, 1e9, 1e9]
    max_p = [-1e9, -1e9, -1e9]
    byte_off = 0

    for sub in subs:
        base_v = len(all_pos)
        for vi, (px, py, pz, nx, ny, nz, u, v) in enumerate(sub["verts"]):
            ux, uy, uz = -px, py, pz
            unx, uny, unz = -nx, ny, nz
            uu, uv = u, 1.0 - v
            all_pos.append((ux, uy, uz))
            all_norm.append((unx, uny, unz))
            all_uv.append((uu, uv))
            if ux < min_p[0]: min_p[0] = ux
            if uy < min_p[1]: min_p[1] = uy
            if uz < min_p[2]: min_p[2] = uz
            if ux > max_p[0]: max_p[0] = ux
            if uy > max_p[1]: max_p[1] = uy
            if uz > max_p[2]: max_p[2] = uz
            if skinned:
                ws = sorted(sub["skin"][vi], key=lambda x: -x[0])[:4]
                if not ws:
                    ws = [(1.0, 0)]
                tot = sum(w for w, _ in ws) or 1.0
                wf = [0.0, 0.0, 0.0, 0.0]
                bi = [0, 0, 0, 0]
                for k, (w, b) in enumerate(ws):
                    wf[k] = w / tot
                    bi[k] = b if 0 <= b < max_bones else 0
                all_wb.append((wf, bi))

        idxs = sub["idxs"]
        sub_idx_cnt = 0
        sub_min_x, sub_min_y, sub_min_z = 1e9, 1e9, 1e9
        sub_max_x, sub_max_y, sub_max_z = -1e9, -1e9, -1e9
        for t in range(0, len(idxs) - 2, 3):
            # Flip winding (i0, i2, i1) for X-negate
            i0, i1, i2 = base_v + idxs[t], base_v + idxs[t + 2], base_v + idxs[t + 1]
            idx_buf += struct.pack("<III", i0, i1, i2)
            sub_idx_cnt += 3
            for ii in (i0, i1, i2):
                p = all_pos[ii]
                if p[0] < sub_min_x: sub_min_x = p[0]
                if p[1] < sub_min_y: sub_min_y = p[1]
                if p[2] < sub_min_z: sub_min_z = p[2]
                if p[0] > sub_max_x: sub_max_x = p[0]
                if p[1] > sub_max_y: sub_max_y = p[1]
                if p[2] > sub_max_z: sub_max_z = p[2]

        if sub_idx_cnt == 0:
            sub_min_x = sub_min_y = sub_min_z = sub_max_x = sub_max_y = sub_max_z = 0.0
        submeshes.append({
            "firstByte": byte_off,
            "indexCount": sub_idx_cnt,
            "topology": 0,
            "baseVertex": 0,
            "firstVertex": base_v,
            "vertexCount": len(sub["verts"]),
            "localAABB": {
                "m_Center": {"x": (sub_min_x + sub_max_x) * 0.5, "y": (sub_min_y + sub_max_y) * 0.5, "z": (sub_min_z + sub_max_z) * 0.5},
                "m_Extent": {"x": (sub_max_x - sub_min_x) * 0.5, "y": (sub_max_y - sub_min_y) * 0.5, "z": (sub_max_z - sub_min_z) * 0.5},
            },
        })
        byte_off += sub_idx_cnt * 4

    vc = len(all_pos)
    if vc == 0:
        raise ValueError("Empty mesh (0 verts)")
    s0 = bytearray(vc * 24)
    s1 = bytearray(vc * 8)
    for i in range(vc):
        struct.pack_into("<6f", s0, i * 24, *all_pos[i], *all_norm[i])
        struct.pack_into("<2f", s1, i * 8, *all_uv[i])
    vd = bytearray()
    vd += s0
    vd += b"\x00" * (al16(len(s0)) - len(s0))
    vd += s1
    if skinned:
        vd += b"\x00" * (al16(len(s1)) - len(s1))
        s2 = bytearray(vc * 32)
        for i in range(vc):
            wf, bi = all_wb[i]
            struct.pack_into("<4f4i", s2, i * 32, wf[0], wf[1], wf[2], wf[3], bi[0], bi[1], bi[2], bi[3])
        vd += s2

    aabb = {
        "m_Center": {"x": (min_p[0] + max_p[0]) * 0.5, "y": (min_p[1] + max_p[1]) * 0.5, "z": (min_p[2] + max_p[2]) * 0.5},
        "m_Extent": {"x": (max_p[0] - min_p[0]) * 0.5, "y": (max_p[1] - min_p[1]) * 0.5, "z": (max_p[2] - min_p[2]) * 0.5},
    }
    return vc, bytes(vd), bytes(idx_buf), submeshes, aabb


def sanitize_mv(obj):
    if isinstance(obj, memoryview):
        return obj.tobytes()
    if isinstance(obj, dict):
        return {k: sanitize_mv(v) for k, v in obj.items()}
    if isinstance(obj, list):
        return [sanitize_mv(v) for v in obj]
    if isinstance(obj, tuple):
        return tuple(sanitize_mv(v) for v in obj)
    return obj


def ensure_type_id(sf, src_obj) -> int:
    cid = src_obj.class_id
    for idx, t in enumerate(sf.types):
        if t.class_id == cid:
            return idx
    new_t = copy.copy(src_obj.serialized_type)
    sf.types.append(new_t)
    return len(sf.types) - 1


def clone_object(sf, src_obj, new_pid: int, typetree: dict):
    """Add a new SerializedFile object cloned cleanly from src_obj and registered in sf.types."""
    from UnityPy.files.ObjectReader import ObjectReader
    tidx = ensure_type_id(sf, src_obj)
    new_o = object.__new__(ObjectReader)
    new_o.__dict__.update(src_obj.__dict__)
    new_o.path_id = new_pid
    new_o.assets_file = sf
    new_o.type_id = tidx
    new_o.serialized_type = sf.types[tidx]
    new_o.data = b""
    new_o.save_typetree(typetree)
    sf.objects[new_pid] = new_o
    return new_o


def read_dpk_entries(dpk_path: str, targets: set[str]) -> dict[str, bytes]:
    out = {}
    with open(dpk_path, "rb") as f:
        magic, count, pool_sz = struct.unpack("<8sII", f.read(16))
        assert magic == b"NDPK0001"
        entries = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        pool = f.read(pool_sz)
        for off, sz, noff, nlen in entries:
            name = pool[noff : noff + nlen].decode("utf-8")
            if name in targets:
                f.seek(off)
                out[name] = f.read(sz)
    return out


def load_json_asset(guid: str) -> tuple:
    p = os.path.join(DATA_DIR, guid)
    if os.path.exists(p):
        raw = open(p, "rb").read()
    else:
        raw = read_dpk_entries(DPK_PATH, {f"bin/Data/{guid}"})[f"bin/Data/{guid}"]
    ev = UnityPy.load(io.BytesIO(raw))
    d = next(o.read() for o in ev.objects if o.type.name == "TextAsset")
    txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8")
    return ev, d, json.loads(txt)


def save_json_asset(ev, d, obj: dict, guid: str):
    txt = json.dumps(obj, ensure_ascii=False, separators=(",", ":"))
    d.m_Script = txt.encode("utf-8")
    d.save()
    out_p = os.path.join(DATA_DIR, guid)
    with open(out_p, "wb") as f:
        f.write(ev.file.save())
    # Round-trip verify
    ev2 = UnityPy.load(io.BytesIO(open(out_p, "rb").read()))
    d2 = next(o.read() for o in ev2.objects if o.type.name == "TextAsset")
    t2 = d2.m_Script if isinstance(d2.m_Script, str) else bytes(d2.m_Script).decode("utf-8")
    assert json.loads(t2) == obj, f"JSON round-trip mismatch for {guid}"
    print(f"  OK JSON {guid} -> {os.path.getsize(out_p):,} B")


def parse_item_icons(ii_bytes: bytes):
    env = UnityPy.load(ii_bytes)
    obj = next(o for o in env.objects if o.type == ClassIDType.MonoBehaviour)
    raw = bytes(obj.get_raw_data())
    p = 44
    n_spr = struct.unpack_from("<I", raw, p)[0]
    hdr_end = 44 + 4 + 12 * n_spr
    p = hdr_end
    n_keys = struct.unpack_from("<I", raw, p)[0]
    p += 4
    keys = []
    for _ in range(n_keys):
        sl = struct.unpack_from("<I", raw, p)[0]
        p += 4
        keys.append(raw[p : p + sl].decode("utf-8", "replace"))
        p += (sl + 3) & ~3
    n_vals = struct.unpack_from("<I", raw, p)[0]
    p += 4
    vals = list(struct.unpack_from(f"<{n_vals}i", raw, p))
    p += 4 * n_vals
    trailing = raw[p:]
    return env, obj, raw[:hdr_end], keys, vals, trailing


def save_item_icons(env, obj, prefix: bytes, keys: list[str], vals: list[int], trailing: bytes, out_path: str):
    buf = bytearray(prefix)
    buf += struct.pack("<I", len(keys))
    for k in keys:
        kb = k.encode("utf-8")
        buf += struct.pack("<I", len(kb))
        buf += kb
        buf += b"\x00" * (((len(kb) + 3) & ~3) - len(kb))
    buf += struct.pack("<I", len(vals))
    buf += struct.pack(f"<{len(vals)}i", *vals)
    buf += trailing
    obj.set_raw_data(bytes(buf))
    with open(out_path, "wb") as f:
        f.write(env.file.save())
    print(f"  OK ItemIcons -> {os.path.getsize(out_path):,} B (keys={len(keys)})")


def extract_skeleton_template(bundle_path: str, container_substr: str):
    env = UnityPy.load(bundle_path)
    by_id = {o.path_id: o for o in env.objects}
    ab = next(o.read_typetree() for o in env.objects if o.type.name == "AssetBundle")
    root_pid = next(
        v["asset"]["m_PathID"]
        for k, v in ab["m_Container"]
        if container_substr in k.lower() and by_id[v["asset"]["m_PathID"]].type.name == "GameObject"
    )
    # Walk full hierarchy collecting GO & Transform objects
    nodes = {}
    smr_obj = None
    mesh_obj = None
    mat_obj = None

    def walk(go_pid):
        nonlocal smr_obj, mesh_obj, mat_obj
        go_o = by_id[go_pid]
        go_tt = go_o.read_typetree()
        tf_pid = None
        for c in go_tt["m_Component"]:
            co = by_id[c["component"]["m_PathID"]]
            if co.type.name == "Transform":
                tf_pid = co.path_id
                nodes[go_pid] = (go_o, go_tt, co, co.read_typetree())
            elif co.type.name == "SkinnedMeshRenderer":
                smr_obj = co
                smr_tt = co.read_typetree()
                mesh_obj = by_id[smr_tt["m_Mesh"]["m_PathID"]]
                mat_obj = by_id[smr_tt["m_Materials"][0]["m_PathID"]]
        if tf_pid is not None:
            for ch in nodes[go_pid][3]["m_Children"]:
                cpid = ch["m_PathID"]
                cgo = by_id[cpid].read_typetree()["m_GameObject"]["m_PathID"]
                walk(cgo)

    walk(root_pid)
    return env, by_id, root_pid, nodes, smr_obj, mesh_obj, mat_obj


def build_parts_2_bundle(
    xp_m: XpArchive,
    packer: AstcPacker,
    stems_to_cook: list[tuple[str, str]],  # (stem, "male"|"female")
    tex_template_obj,
) -> tuple[set[str], list[str]]:
    print(f"\n[Bundle 1] Building data_parts_2.bundle ({len(stems_to_cook)} stems)...")
    f_env, f_by, f_root, f_nodes, f_smr, f_mesh, f_mat = extract_skeleton_template(
        os.path.join(PACKS_DIR, "data_parts_0.bundle"), "z_w_swim.glb"
    )
    m_env, m_by, m_root, m_nodes, m_smr, m_mesh, m_mat = extract_skeleton_template(
        os.path.join(PACKS_DIR, "data_parts_1.bundle"), "/male/a_m_00_b.glb"
    )
    f_mesh_tt_tpl = sanitize_mv(f_mesh.read_typetree())
    m_mesh_tt_tpl = sanitize_mv(m_mesh.read_typetree())
    mat_tt_tpl = sanitize_mv(f_mat.read_typetree())
    tex_tt_tpl = sanitize_mv(tex_template_obj.read_typetree())

    # Load a clean container AssetBundle file from data_parts_0 as base container shell
    base_env = UnityPy.load(os.path.join(PACKS_DIR, "data_parts_0.bundle"))
    bf = base_env.file
    sf = next(v for k, v in bf.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    # Rename CAB to unique ID so Unity NEVER collides with data_parts_0!
    old_cab = next(k for k, v in bf.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    new_cab = "CAB-9d2a7e4f11084c35b6a0c8f32e7d0002"
    # Keep only AssetBundle object and strip externals to ONLY shared_mats_0
    ab_obj = next(o for o in sf.objects.values() if o.type.name == "AssetBundle")
    ab_tt = ab_obj.read_typetree()
    sf.objects = {ab_obj.path_id: ab_obj}
    # Clear .resS file if present
    for k in list(bf.files.keys()):
        if k.endswith(".resS"):
            del bf.files[k]
    bf.files[new_cab] = bf.files.pop(old_cab)
    # Single external: shared_mats_0 (file_id = 1)
    if sf.externals:
        ext0 = copy.copy(sf.externals[0])
        ext0.path = SHADER_EXT
        sf.externals = [ext0]

    used_pids = {ab_obj.path_id}
    tex_pid_by_stem: dict[str, int] = {}
    container_entries: list[tuple[str, dict]] = []
    preload_table: list[dict] = []
    cooked_ok: set[str] = set()
    addrs: list[str] = []

    def get_or_create_tex(tex_name: str) -> int | None:
        info = packer.get_astc(tex_name)
        if info is None:
            return None
        w, h, comp, stem = info
        if stem in tex_pid_by_stem:
            return tex_pid_by_stem[stem]
        tpid = pid_alloc(used_pids, f"tex2d:parts2:{stem}")
        ttt = copy.deepcopy(tex_tt_tpl)
        ttt["m_Name"] = f"aw_{stem}"
        ttt["m_Width"] = w
        ttt["m_Height"] = h
        ttt["m_CompleteImageSize"] = len(comp)
        ttt["m_TextureFormat"] = 50  # ASTC_6x6
        ttt["m_MipCount"] = 1
        ttt["m_ImageCount"] = 1
        ttt["m_IsReadable"] = False
        ttt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
        ttt["image data"] = comp
        ttt["m_ColorSpace"] = 1
        clone_object(sf, tex_template_obj, tpid, ttt)
        tex_pid_by_stem[stem] = tpid
        return tpid

    # Keep a fallback 4x4 white ASTC texture for any missing submesh tex
    def get_fallback_tex() -> int:
        if "__white__" in tex_pid_by_stem:
            return tex_pid_by_stem["__white__"]
        im = Image.new("RGBA", (16, 16), (220, 220, 220, 255))
        aimg = astc_encoder.ASTCImage(astc_encoder.ASTCType.U8, 16, 16, 1, im.tobytes())
        comp = bytes(packer.ctx.compress(aimg, packer.swiz))
        tpid = pid_alloc(used_pids, "tex2d:parts2:__white__")
        ttt = copy.deepcopy(tex_tt_tpl)
        ttt["m_Name"] = "aw_white"
        ttt["m_Width"] = 16
        ttt["m_Height"] = 16
        ttt["m_CompleteImageSize"] = len(comp)
        ttt["m_TextureFormat"] = 50
        ttt["m_MipCount"] = 1
        ttt["m_ImageCount"] = 1
        ttt["m_IsReadable"] = False
        ttt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
        ttt["image data"] = comp
        clone_object(sf, tex_template_obj, tpid, ttt)
        tex_pid_by_stem["__white__"] = tpid
        return tpid

    seen_stems = set()
    for stem, sex in stems_to_cook:
        sl = stem.lower()
        sex = infer_sex(sl, sex)
        if (sl, sex) in seen_stems:
            continue
        seen_stems.add((sl, sex))
        raw = xp_m.read_exact(f"{sl}.x3d")
        if raw is None:
            continue
        try:
            subs = parse_x3d(raw, verify_eof=False)
            if sex == "female":
                t_root, t_nodes, t_smr, t_mesh, t_mesh_tpl, max_b = f_root, f_nodes, f_smr, f_mesh, f_mesh_tt_tpl, 54
            else:
                t_root, t_nodes, t_smr, t_mesh, t_mesh_tpl, max_b = m_root, m_nodes, m_smr, m_mesh, m_mesh_tt_tpl, 58
            vc, vd, ib, submeshes, aabb = make_mesh_buffers(subs, skinned=True, max_bones=max_b)
        except Exception as e:
            print(f"  SKIP {sl} ({sex}): {e}")
            continue

        # Create Mesh
        mesh_pid = pid_alloc(used_pids, f"mesh:parts2:{sex}:{sl}")
        mtt = copy.deepcopy(t_mesh_tpl)
        mtt["m_Name"] = sl
        mtt["m_SubMeshes"] = submeshes
        mtt["m_IndexFormat"] = 1  # uint32
        mtt["m_IndexBuffer"] = ib
        mtt["m_VertexData"]["m_VertexCount"] = vc
        mtt["m_VertexData"]["m_DataSize"] = vd
        mtt["m_LocalAABB"] = aabb
        mtt["m_IsReadable"] = False
        clone_object(sf, t_mesh, mesh_pid, mtt)

        # Create Materials per submesh
        mat_refs = []
        mat_pids = []
        for si, sub in enumerate(subs):
            tpid = get_or_create_tex(sub["tex"])
            if tpid is None:
                tpid = get_fallback_tex()
            mpid = pid_alloc(used_pids, f"mat:parts2:{sex}:{sl}:{si}")
            mttt = copy.deepcopy(mat_tt_tpl)
            mttt["m_Name"] = f"{sl}_{si}"
            mttt["m_Shader"] = {"m_FileID": 1, "m_PathID": SHADER_PID}
            mttt["m_CustomRenderQueue"] = 2450
            new_envs = []
            found_bc = False
            for k, v in mttt["m_SavedProperties"]["m_TexEnvs"]:
                if k == "baseColorTexture":
                    v = copy.deepcopy(v)
                    v["m_Texture"] = {"m_FileID": 0, "m_PathID": tpid}
                    found_bc = True
                else:
                    v = copy.deepcopy(v)
                    v["m_Texture"] = {"m_FileID": 0, "m_PathID": 0}
                new_envs.append((k, v))
            if not found_bc:
                new_envs.append(("baseColorTexture", {"m_Texture": {"m_FileID": 0, "m_PathID": tpid}, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}}))
            mttt["m_SavedProperties"]["m_TexEnvs"] = new_envs
            clone_object(sf, f_mat, mpid, mttt)
            mat_refs.append({"m_FileID": 0, "m_PathID": mpid})
            mat_pids.append(mpid)

        # Clone full skeleton GameObject/Transform hierarchy with remapped path_ids
        go_remap = {}
        tf_remap = {}
        for old_go, (go_o, go_tt, tf_o, tf_tt) in t_nodes.items():
            go_remap[old_go] = pid_alloc(used_pids, f"go:parts2:{sex}:{sl}:{old_go}")
            tf_remap[tf_o.path_id] = pid_alloc(used_pids, f"tf:parts2:{sex}:{sl}:{tf_o.path_id}")

        smr_pid = pid_alloc(used_pids, f"smr:parts2:{sex}:{sl}")
        old_smr_tt = sanitize_mv(t_smr.read_typetree())

        for old_go, (go_o, go_tt, tf_o, tf_tt) in t_nodes.items():
            ngo = copy.deepcopy(go_tt)
            if old_go == t_root:
                ngo["m_Name"] = sl
            new_comps = []
            for c in ngo["m_Component"]:
                cpid = c["component"]["m_PathID"]
                if cpid == tf_o.path_id:
                    new_comps.append({"component": {"m_FileID": 0, "m_PathID": tf_remap[cpid]}})
                elif cpid == t_smr.path_id:
                    new_comps.append({"component": {"m_FileID": 0, "m_PathID": smr_pid}})
            ngo["m_Component"] = new_comps
            clone_object(sf, go_o, go_remap[old_go], ngo)

            ntf = copy.deepcopy(tf_tt)
            ntf["m_GameObject"] = {"m_FileID": 0, "m_PathID": go_remap[old_go]}
            ntf["m_Father"] = {"m_FileID": 0, "m_PathID": tf_remap[ntf["m_Father"]["m_PathID"]]} if ntf["m_Father"]["m_PathID"] in tf_remap else {"m_FileID": 0, "m_PathID": 0}
            ntf["m_Children"] = [{"m_FileID": 0, "m_PathID": tf_remap[ch["m_PathID"]]} for ch in ntf["m_Children"] if ch["m_PathID"] in tf_remap]
            clone_object(sf, tf_o, tf_remap[tf_o.path_id], ntf)

        nsmr = copy.deepcopy(old_smr_tt)
        nsmr["m_GameObject"] = {"m_FileID": 0, "m_PathID": go_remap[old_smr_tt["m_GameObject"]["m_PathID"]]}
        nsmr["m_Mesh"] = {"m_FileID": 0, "m_PathID": mesh_pid}
        nsmr["m_Materials"] = mat_refs
        nsmr["m_Bones"] = [{"m_FileID": 0, "m_PathID": tf_remap.get(b["m_PathID"], 0)} for b in old_smr_tt["m_Bones"]]
        rb = old_smr_tt["m_RootBone"]["m_PathID"]
        nsmr["m_RootBone"] = {"m_FileID": 0, "m_PathID": tf_remap.get(rb, 0)} if rb else {"m_FileID": 0, "m_PathID": 0}
        nsmr["m_AABB"] = aabb
        clone_object(sf, t_smr, smr_pid, nsmr)

        ckey = f"a:assets/9d/player/parts/equip/{sex}/{sl}.glb"
        preload_idx = len(preload_table)
        plist = [
            {"m_FileID": 0, "m_PathID": go_remap[t_root]},
            {"m_FileID": 0, "m_PathID": mesh_pid},
        ] + [{"m_FileID": 0, "m_PathID": mp} for mp in mat_pids]
        preload_table.extend(plist)
        container_entries.append((ckey, {"preloadIndex": preload_idx, "preloadSize": len(plist), "asset": {"m_FileID": 0, "m_PathID": go_remap[t_root]}}))
        container_entries.append((ckey, {"preloadIndex": preload_idx, "preloadSize": len(plist), "asset": {"m_FileID": 0, "m_PathID": mesh_pid}}))
        addrs.append(ckey)
        cooked_ok.add(sl)

    # CRITICAL: sort m_Container alphabetically and sf.objects ascending by path_id!
    container_entries.sort(key=lambda kv: kv[0].lower())
    ab_tt["m_Name"] = "data_parts_2"
    ab_tt["m_AssetBundleName"] = "data_parts_2"
    ab_tt["m_PreloadTable"] = preload_table
    ab_tt["m_Container"] = container_entries
    ab_tt["m_MainAsset"] = {"preloadIndex": 0, "preloadSize": 0, "asset": {"m_FileID": 0, "m_PathID": 0}}
    ab_tt["m_Dependencies"] = ["shared_mats_0"]
    ab_obj.save_typetree(ab_tt)

    sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
    out_bytes = bf.save(packer="lz4")
    with open(OUT_PARTS_2, "wb") as f:
        f.write(out_bytes)
    print(f"  Wrote {OUT_PARTS_2}: {len(out_bytes):,} B ({len(cooked_ok)} stems, {len(tex_pid_by_stem)} unique ASTC textures)")

    # Reload verification
    chk = UnityPy.load(OUT_PARTS_2)
    chk_ab = next(o.read_typetree() for o in chk.objects if o.type.name == "AssetBundle")
    pids = [o.path_id for o in chk.objects]
    assert len(chk_ab["m_Container"]) == len(container_entries)
    chk_set = set(pids)
    for k, v in chk_ab["m_Container"]:
        assert v["asset"]["m_PathID"] in chk_set, f"Broken container PPtr: {k}"
    # Verify ASTC sizes
    for o in chk.objects:
        if o.type.name == "Texture2D":
            t = o.read_typetree()
            exp = ((t["m_Width"] + 5) // 6) * ((t["m_Height"] + 5) // 6) * 16
            assert len(t["image data"]) == exp, f"ASTC size mismatch on {t['m_Name']}: {len(t['image data'])} != {exp}"
    print("  VERIFIED data_parts_2.bundle (reload OK, 0 broken PPtrs, all ASTC_6x6 valid!)")
    return cooked_ok, sorted(set(addrs))


def build_weapons_1_bundle(
    xp_m: XpArchive,
    packer: AstcPacker,
    weap_specs: list[dict],
    tex_template_obj,
) -> tuple[list[dict], list[str]]:
    print(f"\n[Bundle 2] Building data_res_weapons_1.bundle ({len(weap_specs)} weapons)...")
    w_env = UnityPy.load(os.path.join(PACKS_DIR, "data_res_weapons_0.bundle"))
    w_by = {o.path_id: o for o in w_env.objects}
    go_tpl = next(o for o in w_env.objects if o.type.name == "GameObject" and any(w_by[c["component"]["m_PathID"]].type.name == "MeshFilter" for c in o.read_typetree()["m_Component"]))
    tf_tpl = next(w_by[c["component"]["m_PathID"]] for c in go_tpl.read_typetree()["m_Component"] if w_by[c["component"]["m_PathID"]].type.name == "Transform")
    mf_tpl = next(w_by[c["component"]["m_PathID"]] for c in go_tpl.read_typetree()["m_Component"] if w_by[c["component"]["m_PathID"]].type.name == "MeshFilter")
    mr_tpl = next(w_by[c["component"]["m_PathID"]] for c in go_tpl.read_typetree()["m_Component"] if w_by[c["component"]["m_PathID"]].type.name == "MeshRenderer")
    mesh_tpl = w_by[mf_tpl.read_typetree()["m_Mesh"]["m_PathID"]]
    mat_tpl = w_by[mr_tpl.read_typetree()["m_Materials"][0]["m_PathID"]]
    tex_tt_tpl = sanitize_mv(tex_template_obj.read_typetree())

    mesh_tt_tpl = sanitize_mv(mesh_tpl.read_typetree())
    mat_tt_tpl = sanitize_mv(mat_tpl.read_typetree())

    base_env = UnityPy.load(os.path.join(PACKS_DIR, "data_res_weapons_0.bundle"))
    bf = base_env.file
    old_cab = next(k for k, v in bf.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    new_cab = "CAB-9d2a7e4f11084c35b6a0c8f32e7d0003"
    sf = bf.files[old_cab]
    ab_obj = next(o for o in sf.objects.values() if o.type.name == "AssetBundle")
    ab_tt = ab_obj.read_typetree()
    sf.objects = {ab_obj.path_id: ab_obj}
    for k in list(bf.files.keys()):
        if k.endswith(".resS"):
            del bf.files[k]
    bf.files[new_cab] = bf.files.pop(old_cab)
    if sf.externals:
        ext0 = copy.copy(sf.externals[0])
        ext0.path = SHADER_EXT
        sf.externals = [ext0]

    used_pids = {ab_obj.path_id}
    tex_pid_by_stem: dict[str, int] = {}
    container_entries = []
    preload_table = []
    addrs = []
    cooked = []

    def get_or_create_tex(tex_name: str) -> int:
        info = packer.get_astc(tex_name)
        if info is None:
            stem = "__white__"
            if stem not in tex_pid_by_stem:
                im = Image.new("RGBA", (16, 16), (220, 220, 220, 255))
                aimg = astc_encoder.ASTCImage(astc_encoder.ASTCType.U8, 16, 16, 1, im.tobytes())
                comp = bytes(packer.ctx.compress(aimg, packer.swiz))
                tpid = pid_alloc(used_pids, "tex2d:weap1:__white__")
                ttt = copy.deepcopy(tex_tt_tpl)
                ttt["m_Name"] = "aw_w_white"
                ttt["m_Width"] = 16; ttt["m_Height"] = 16
                ttt["m_CompleteImageSize"] = len(comp)
                ttt["m_TextureFormat"] = 50; ttt["m_MipCount"] = 1; ttt["m_ImageCount"] = 1
                ttt["m_IsReadable"] = False
                ttt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
                ttt["image data"] = comp
                clone_object(sf, tex_template_obj, tpid, ttt)
                tex_pid_by_stem[stem] = tpid
            return tex_pid_by_stem[stem]
        w, h, comp, stem = info
        if stem in tex_pid_by_stem:
            return tex_pid_by_stem[stem]
        tpid = pid_alloc(used_pids, f"tex2d:weap1:{stem}")
        ttt = copy.deepcopy(tex_tt_tpl)
        ttt["m_Name"] = f"aw_w_{stem}"
        ttt["m_Width"] = w; ttt["m_Height"] = h
        ttt["m_CompleteImageSize"] = len(comp)
        ttt["m_TextureFormat"] = 50; ttt["m_MipCount"] = 1; ttt["m_ImageCount"] = 1
        ttt["m_IsReadable"] = False
        ttt["m_StreamData"] = {"offset": 0, "size": 0, "path": ""}
        ttt["image data"] = comp
        clone_object(sf, tex_template_obj, tpid, ttt)
        tex_pid_by_stem[stem] = tpid
        return tpid

    for sp in weap_specs:
        sl = sp["stem"].lower()
        fem_stem = ("witem_" + sl[6:]) if sl.startswith("mitem_") else sl
        variants = [(sl, sl)]
        if fem_stem != sl:
            variants.append((fem_stem, sl))

        sp_out = dict(sp)
        sp_out["fem_stem"] = fem_stem
        male_cooked = False

        for var_idx, (vstem, fallback_stem) in enumerate(variants):
            raw = xp_m.read_exact(f"{vstem}.x3d")
            if raw is None and vstem != fallback_stem:
                print(f"  WARN weapon {vstem}: not in XP, falling back to {fallback_stem}.x3d")
                raw = xp_m.read_exact(f"{fallback_stem}.x3d")
            if raw is None:
                print(f"  SKIP weapon {vstem}: not in XP")
                continue
            subs = parse_x3d(raw, verify_eof=False)
            vc, vd, ib, submeshes, aabb = make_mesh_buffers(subs, skinned=False, max_bones=0)
            assert vc > 0 and sum(sm["indexCount"] for sm in submeshes) > 0, f"Empty weapon mesh: {vstem}"

            mesh_pid = pid_alloc(used_pids, f"mesh:weap1:{vstem}")
            mtt = copy.deepcopy(mesh_tt_tpl)
            mtt["m_Name"] = vstem
            mtt["m_SubMeshes"] = submeshes
            mtt["m_IndexFormat"] = 1
            mtt["m_IndexBuffer"] = ib
            mtt["m_VertexData"]["m_VertexCount"] = vc
            mtt["m_VertexData"]["m_DataSize"] = vd
            mtt["m_LocalAABB"] = aabb
            mtt["m_BindPose"] = []
            mtt["m_IsReadable"] = True
            clone_object(sf, mesh_tpl, mesh_pid, mtt)

            mat_refs = []
            mat_pids = []
            tex_pids = []
            seen_tex_pids = set()
            for si, sub in enumerate(subs):
                tpid = get_or_create_tex(sub["tex"])
                if tpid not in seen_tex_pids:
                    tex_pids.append(tpid)
                    seen_tex_pids.add(tpid)
                mpid = pid_alloc(used_pids, f"mat:weap1:{vstem}:{si}")
                mttt = copy.deepcopy(mat_tt_tpl)
                mttt["m_Name"] = f"{vstem}_{si}"
                mttt["m_Shader"] = {"m_FileID": 1, "m_PathID": SHADER_PID}
                mttt["m_CustomRenderQueue"] = 2000
                new_envs = []
                found_bc = False
                for k, v in mttt["m_SavedProperties"]["m_TexEnvs"]:
                    v = copy.deepcopy(v)
                    if k == "baseColorTexture":
                        v["m_Texture"] = {"m_FileID": 0, "m_PathID": tpid}
                        found_bc = True
                    else:
                        v["m_Texture"] = {"m_FileID": 0, "m_PathID": 0}
                    new_envs.append((k, v))
                if not found_bc:
                    new_envs.append(("baseColorTexture", {"m_Texture": {"m_FileID": 0, "m_PathID": tpid}, "m_Scale": {"x": 1.0, "y": 1.0}, "m_Offset": {"x": 0.0, "y": 0.0}}))
                mttt["m_SavedProperties"]["m_TexEnvs"] = new_envs
                clone_object(sf, mat_tpl, mpid, mttt)
                mat_refs.append({"m_FileID": 0, "m_PathID": mpid})
                mat_pids.append(mpid)

            # Match data_res_weapons_0 hierarchy: root GO (Transform only) -> child GO (obj0_bo05 / obj0_bo01) with MeshFilter+MeshRenderer
            if sp["wc"] in (9, 10):
                child_name, bone, bone_full = "obj0_bo01", "bo01", "Bip01 bo01"
            else:
                child_name, bone, bone_full = "obj0_bo05", "bo05", "Bip01 bo05"

            root_go_pid = pid_alloc(used_pids, f"go:weap1:root:{vstem}")
            root_tf_pid = pid_alloc(used_pids, f"tf:weap1:root:{vstem}")
            ch_go_pid = pid_alloc(used_pids, f"go:weap1:ch:{vstem}")
            ch_tf_pid = pid_alloc(used_pids, f"tf:weap1:ch:{vstem}")
            mf_pid = pid_alloc(used_pids, f"mf:weap1:{vstem}")
            mr_pid = pid_alloc(used_pids, f"mr:weap1:{vstem}")

            rgo = copy.deepcopy(go_tpl.read_typetree())
            rgo["m_Name"] = vstem
            rgo["m_Component"] = [{"component": {"m_FileID": 0, "m_PathID": root_tf_pid}}]
            clone_object(sf, go_tpl, root_go_pid, rgo)

            rtf = copy.deepcopy(tf_tpl.read_typetree())
            rtf["m_GameObject"] = {"m_FileID": 0, "m_PathID": root_go_pid}
            rtf["m_Father"] = {"m_FileID": 0, "m_PathID": 0}
            rtf["m_Children"] = [{"m_FileID": 0, "m_PathID": ch_tf_pid}]
            rtf["m_LocalPosition"] = {"x": 0.0, "y": 0.0, "z": 0.0}
            rtf["m_LocalRotation"] = {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0}
            rtf["m_LocalScale"] = {"x": 1.0, "y": 1.0, "z": 1.0}
            clone_object(sf, tf_tpl, root_tf_pid, rtf)

            cgo = copy.deepcopy(go_tpl.read_typetree())
            cgo["m_Name"] = child_name
            cgo["m_Component"] = [
                {"component": {"m_FileID": 0, "m_PathID": ch_tf_pid}},
                {"component": {"m_FileID": 0, "m_PathID": mf_pid}},
                {"component": {"m_FileID": 0, "m_PathID": mr_pid}},
            ]
            clone_object(sf, go_tpl, ch_go_pid, cgo)

            ctf = copy.deepcopy(tf_tpl.read_typetree())
            ctf["m_GameObject"] = {"m_FileID": 0, "m_PathID": ch_go_pid}
            ctf["m_Father"] = {"m_FileID": 0, "m_PathID": root_tf_pid}
            ctf["m_Children"] = []
            ctf["m_LocalPosition"] = {"x": 0.0, "y": 0.0, "z": 0.0}
            ctf["m_LocalRotation"] = {"x": 0.0, "y": 0.0, "z": 0.0, "w": 1.0}
            ctf["m_LocalScale"] = {"x": 1.0, "y": 1.0, "z": 1.0}
            clone_object(sf, tf_tpl, ch_tf_pid, ctf)

            nmf = copy.deepcopy(mf_tpl.read_typetree())
            nmf["m_GameObject"] = {"m_FileID": 0, "m_PathID": ch_go_pid}
            nmf["m_Mesh"] = {"m_FileID": 0, "m_PathID": mesh_pid}
            clone_object(sf, mf_tpl, mf_pid, nmf)

            nmr = copy.deepcopy(mr_tpl.read_typetree())
            nmr["m_GameObject"] = {"m_FileID": 0, "m_PathID": ch_go_pid}
            nmr["m_Materials"] = mat_refs
            clone_object(sf, mr_tpl, mr_pid, nmr)

            ckey = f"r:weapons/{vstem}"
            pidx = len(preload_table)
            plist = [
                {"m_FileID": 0, "m_PathID": mesh_pid},
                {"m_FileID": 0, "m_PathID": mr_pid},
                {"m_FileID": 0, "m_PathID": mf_pid},
                {"m_FileID": 0, "m_PathID": ch_tf_pid},
                {"m_FileID": 0, "m_PathID": root_tf_pid},
                {"m_FileID": 0, "m_PathID": root_go_pid},
                {"m_FileID": 0, "m_PathID": ch_go_pid},
            ] + [{"m_FileID": 0, "m_PathID": mp} for mp in mat_pids] \
              + [{"m_FileID": 0, "m_PathID": tp} for tp in tex_pids] \
              + [{"m_FileID": 1, "m_PathID": SHADER_PID}]
            preload_table.extend(plist)
            container_entries.append((ckey, {"preloadIndex": pidx, "preloadSize": len(plist), "asset": {"m_FileID": 0, "m_PathID": root_go_pid}}))
            addrs.append(ckey)
            if var_idx == 0:
                sp_out["vc"] = vc
                sp_out["tris"] = sum(sm["indexCount"] for sm in submeshes) // 3
                sp_out["child_name"] = child_name
                sp_out["bone"] = bone
                sp_out["bone_full"] = bone_full
                male_cooked = True
        if male_cooked:
            cooked.append(sp_out)

    container_entries.sort(key=lambda kv: kv[0].lower())
    ab_tt["m_Name"] = "data_res_weapons_1"
    ab_tt["m_AssetBundleName"] = "data_res_weapons_1"
    ab_tt["m_PreloadTable"] = preload_table
    ab_tt["m_Container"] = container_entries
    ab_tt["m_MainAsset"] = {"preloadIndex": 0, "preloadSize": 0, "asset": {"m_FileID": 0, "m_PathID": 0}}
    ab_tt["m_Dependencies"] = ["shared_mats_0"]
    ab_obj.save_typetree(ab_tt)

    sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
    out_bytes = bf.save(packer="lz4")
    with open(OUT_WEAP_1, "wb") as f:
        f.write(out_bytes)
    print(f"  Wrote {OUT_WEAP_1}: {len(out_bytes):,} B ({len(cooked)} weapons, {len(container_entries)} M+F prefabs, {len(tex_pid_by_stem)} unique ASTC textures)")

    chk = UnityPy.load(OUT_WEAP_1)
    chk_ab = next(o.read_typetree() for o in chk.objects if o.type.name == "AssetBundle")
    chk_by_pid = {o.path_id: o for o in chk.objects}
    chk_set = set(chk_by_pid.keys())
    for k, v in chk_ab["m_Container"]:
        assert v["asset"]["m_PathID"] in chk_set, f"Broken container PPtr: {k}"
        pl = chk_ab["m_PreloadTable"][v["preloadIndex"]:v["preloadIndex"] + v["preloadSize"]]
        ptypes = {chk_by_pid[p["m_PathID"]].type.name if p["m_FileID"] == 0 else f"ext:{p['m_PathID']}" for p in pl}
        for req_t in ("GameObject", "Transform", "MeshFilter", "MeshRenderer", "Mesh", "Material", "Texture2D", f"ext:{SHADER_PID}"):
            assert req_t in ptypes, f"Container {k} preload missing {req_t}: {ptypes}"
    for o in chk.objects:
        if o.type.name == "Mesh":
            mt = o.read_typetree()
            assert mt["m_IsReadable"] is True, f"Mesh {mt['m_Name']} is not readable!"
            assert mt["m_VertexData"]["m_VertexCount"] > 0, f"Mesh {mt['m_Name']} has 0 verts!"
    print(f"  VERIFIED data_res_weapons_1.bundle (reload OK, {len(chk_ab['m_Container'])} containers, all meshes readable, complete preloadTable, 0 broken PPtrs!)")
    return cooked, sorted(set(addrs))


def update_data_text_weapon_index(cooked_weaps: list[dict]):
    import shutil
    if not os.path.exists(DATA_TEXT_BAK):
        os.makedirs(os.path.dirname(DATA_TEXT_BAK), exist_ok=True)
        shutil.copy2(DATA_TEXT_BUNDLE, DATA_TEXT_BAK)
        print(f"  Backed up data_text_0.bundle -> {DATA_TEXT_BAK}")
    env = UnityPy.load(DATA_TEXT_BUNDLE)
    sf = next(v for k, v in env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    patched = False
    for o in env.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if d.m_Name == "weapon_index":
                raw_txt = bytes(d.m_Script).decode("utf-8") if not isinstance(d.m_Script, str) else d.m_Script
                rows = json.loads(raw_txt)
                weap_ids = {w["id"] for w in cooked_weaps}
                rows = [r for r in rows if r.get("item_id") not in weap_ids]
                for idx, w in enumerate(cooked_weaps):
                    t_idx, t_name, mset, _wname = WEAPON_INDEX_META[w["wc"]]
                    stem = w["stem"].lower()
                    rows.append({
                        "item_cat": "Weapon",
                        "item_id": w["id"],
                        "name_vi": w["name"],
                        "type": t_idx,
                        "type_name": t_name,
                        "class": 0,
                        "model_index": 900 + idx,
                        "cluster_comment_kr": "AWAKEN",
                        "sids": [],
                        "sources": ["Awaken PC"],
                        "motion_set": mset,
                        "file": f"{stem}.x3d",
                        "female_file": f"{w.get('fem_stem', stem)}.x3d",
                        "glb": f"{stem}.glb",
                        "objects": [{
                            "name": w["child_name"],
                            "bone": w["bone"],
                            "verts": w["vc"],
                            "bone_full": w["bone_full"],
                            "tris": w["tris"],
                        }],
                    })
                d.m_Script = json.dumps(rows, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
                d.save()
                patched = True
                print(f"  Updated weapon_index inside data_text_0.bundle: +{len(cooked_weaps)} Awaken weapons (total {len(rows)})")
                break
    assert patched, "Could not find weapon_index TextAsset in data_text_0.bundle"
    sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
    out_bytes = env.file.save(packer="lz4")
    with open(DATA_TEXT_BUNDLE, "wb") as f:
        f.write(out_bytes)
    print(f"  OK data_text_0.bundle -> {len(out_bytes):,} B")


def update_shared_text_bundle():
    tsv_text = open(ITEM_DB_TSV, encoding="utf-8").read()
    env = UnityPy.load(SHARED_TEXT_BUNDLE)
    sf = next(v for k, v in env.file.files.items() if k.startswith("CAB-") and not k.endswith(".resS"))
    patched = False
    for o in env.objects:
        if o.type.name == "TextAsset":
            d = o.read()
            if "item_db" in d.m_Name.lower():
                d.m_Script = tsv_text.encode("utf-8")
                d.save()
                patched = True
                print(f"  Updated TextAsset {d.m_Name!r} inside shared_text_0.bundle")
                break
    assert patched, "Could not find item_db TextAsset in shared_text_0.bundle"
    sf.objects = dict(sorted(sf.objects.items(), key=lambda kv: kv[0]))
    out_bytes = env.file.save(packer="lz4")
    with open(SHARED_TEXT_BUNDLE, "wb") as f:
        f.write(out_bytes)
    print(f"  Saved {SHARED_TEXT_BUNDLE}: {len(out_bytes):,} B")
    return out_bytes


def main():
    weapons_only = "--weapons-only" in sys.argv[1:]
    xp_m = XpArchive(XP_MODELS)
    xp_t = XpArchive(os.path.join(XP_TEX_DIR, "TR_CHARACTER.XP"))
    extra_xps = []
    for fn in sorted(os.listdir(XP_TEX_DIR)):
        fl = fn.lower()
        if fl.startswith("tr_") and fl.endswith(".xp") and fl not in ("tr_character.xp", "tr_maininterface.xp", "tr_minimap.xp", "tr_map.xp", "tr_effect.xp"):
            try:
                extra_xps.append(XpArchive(os.path.join(XP_TEX_DIR, fn)))
            except Exception:
                pass
    packer = AstcPacker(xp_t, extra_xps)

    # 0. Self-verify X3D EOF parsing on z_w_swim.x3d and mitem_wea_w1_001.x3d!
    for sample in ("z_w_swim.x3d", "mitem_wea_w1_001.x3d"):
        raw = xp_m.read_exact(sample)
        subs = parse_x3d(raw, verify_eof=True)
        print(f"Self-test X3D EOF OK: {sample} ({len(subs)} subs, total_v={sum(len(s['verts']) for s in subs)})")

    # Grab a clean Texture2D template from data_res_weapons_0.bundle
    w0_env = UnityPy.load(os.path.join(PACKS_DIR, "data_res_weapons_0.bundle"))
    tex_tpl = next(o for o in w0_env.objects if o.type.name == "Texture2D")

    if weapons_only:
        existing_weaps = set()
        w0_ab = next(o.read_typetree() for o in w0_env.objects if o.type.name == "AssetBundle")
        for k, _ in w0_ab["m_Container"]:
            existing_weaps.add(os.path.splitext(os.path.basename(k))[0].lower())
        weap_specs = []
        pref_suffixes = ["_r32", "_r26", "_033", "_032", "_027_01"]
        weapon_classes = [1, 2, 3, 5, 6, 7, 9, 10]
        wid = 6101
        for suff in pref_suffixes:
            for wc in weapon_classes:
                if len(weap_specs) >= 20:
                    break
                stem = f"mitem_wea_w{wc}{suff}"
                if f"{stem}.x3d" in xp_m.index and stem not in existing_weaps:
                    type_str, type_vn, icon_idx, _old_rank = WEAPON_TYPE_META[wc]
                    real_rank = WEAPON_RANK_BINDINGS.get(wid, _old_rank)
                    tier_lbl = {"_r32": "Chí Tôn R32", "_r26": "Huyết Long R26", "_033": "Thần Binh 33", "_032": "Ma Hoàng 32", "_027_01": "Kỳ Lân 27"}[suff]
                    weap_specs.append({
                        "id": wid, "wc": wc, "stem": stem,
                        "name": f"[Awaken] {tier_lbl} {type_vn}",
                        "type": type_str, "icon": icon_idx, "rank": real_rank,
                    })
                    wid += 1
        print(f"[--weapons-only] Rebuilding {len(weap_specs)} Awaken weapons (M+F = up to {len(weap_specs)*2} prefabs)")
        cooked_weaps, weaps_addrs = build_weapons_1_bundle(xp_m, packer, weap_specs, tex_tpl)

        mod_ev, mod_d, mod_json = load_json_asset(MOD_GUID)
        mod_items = mod_json["items"]
        mod_by_key = {r["key"]: r for r in mod_items}
        for w in cooked_weaps:
            key = f"Weapon:{w['id']}"
            row = {"key": key, "model": w["stem"], "female": w.get("fem_stem", w["stem"]), "cluster": "WEAPON"}
            if key in mod_by_key:
                mod_by_key[key].update(row)
            else:
                mod_items.append(row)
                mod_by_key[key] = row
        save_json_asset(mod_ev, mod_d, mod_json, MOD_GUID)

        update_data_text_weapon_index(cooked_weaps)

        mj = json.load(open(MAPS_JSON, encoding="utf-8"))
        def upsert_pack_wo(name: str, fpath: str, addrs: list[str] | None):
            raw = open(fpath, "rb").read()
            md5 = hashlib.md5(raw).hexdigest()
            for pk in mj["packs"]:
                if pk["name"] == name:
                    pk["md5"] = md5
                    pk["size"] = len(raw)
                    if addrs is not None:
                        pk["addr"] = addrs
                    return
            mj["packs"].append({
                "name": name, "md5": md5, "size": len(raw),
                "scenes": [], "deps": ["shared_mats_0"],
                "addr": addrs or [], "req": False,
            })
        upsert_pack_wo("data_res_weapons_1", OUT_WEAP_1, weaps_addrs)
        upsert_pack_wo("data_text_0", DATA_TEXT_BUNDLE, None)
        if "data_res_weapons_1" not in mj["inapp"]:
            mj["inapp"].append("data_res_weapons_1")
        with open(MAPS_JSON, "w", encoding="utf-8") as f:
            json.dump(mj, f, ensure_ascii=False, indent=2)
            f.write("\n")
        print("  OK maps.json updated (data_res_weapons_1, data_text_0)")

        xp_m.close(); xp_t.close()
        for ex in extra_xps:
            ex.close()
        print("\nWEAPONS-ONLY REBUILD & VERIFICATION COMPLETE!")
        return

    # Existing stems in data_parts_0/1
    existing_parts = set()
    for bn in ("data_parts_0.bundle", "data_parts_1.bundle"):
        ev = UnityPy.load(os.path.join(PACKS_DIR, bn))
        ab = next(o.read_typetree() for o in ev.objects if o.type.name == "AssetBundle")
        for k, _ in ab["m_Container"]:
            existing_parts.add(os.path.splitext(os.path.basename(k))[0].lower())

    # 1. Load item_visual_rt & item_models
    vis_ev, vis_d, vis_json = load_json_asset(VIS_GUID)
    mod_ev, mod_d, mod_json = load_json_asset(MOD_GUID)

    # Gather missing stems from item_visual_rt (dedupe by (stem, inferred_sex)!)
    stems_to_cook: list[tuple[str, str]] = []
    seen_s = set()
    for r in vis_json["rows"]:
        for side, sex in (("m", "male"), ("w", "female")):
            for s in r.get(side, []):
                sl = s.lower().strip()
                if not sl or sl in existing_parts or f"{sl}.x3d" not in xp_m.index:
                    continue
                real_sex = infer_sex(sl, sex)
                if (sl, real_sex) not in seen_s:
                    stems_to_cook.append((sl, real_sex))
                    seen_s.add((sl, real_sex))
                # Also cook under requested slot sex if mismatched so both lookups hit
                if real_sex != sex and (sl, sex) not in seen_s:
                    stems_to_cook.append((sl, sex))
                    seen_s.add((sl, sex))
    print(f"Recovered missing (stem, sex) pairs from item_visual_rt: {len(stems_to_cook)}")

    # Ensure Hàn Tích stems (1942..1949)
    ht_fixes = [
        (1942, "z_mask_m_25", "z_mask_w_25"),
        (1943, "z_mask_m_26", "z_mask_w_26"),
        (1944, "z_mask_m_27", "z_mask_w_27"),
        (1945, "z_mask_m_27", "z_mask_w_27"),
        (1946, "z_mask_m_28", "z_mask_w_28"),
        (1947, "z_mask_m_28", "z_mask_w_28"),
        (1948, "z_mask_m_29", "z_mask_w_29"),
        (1949, "z_mask_m_29", "z_mask_w_29"),
    ]
    for _, ms, ws in ht_fixes:
        for s, sex in ((ms, "male"), (ws, "female")):
            if s not in existing_parts and (s, sex) not in seen_s and f"{s}.x3d" in xp_m.index:
                stems_to_cook.append((s, sex))
                seen_s.add((s, sex))

    # Pick 20 brand-new Awaken full-body costumes (Clothes:6001..6020)
    def is_lod(s):
        return bool(re.search(r"_(?:m|s)\d*$", s.lower()))

    vis_used = set()
    for r in vis_json["rows"]:
        for side in ("m", "w"):
            for s in r.get(side, []):
                if s: vis_used.add(s.lower().strip())
    costume_candidates = []
    # Prefer highest-numbered z_mask_m/w pairs NOT in existing_parts AND NOT already used in item_visual_rt!
    all_zm = sorted(
        (n[:-4] for n in xp_m.index if n.startswith("z_mask_m_") and "_h_" not in n and not is_lod(n[:-4]) and n[:-4] not in existing_parts),
        reverse=True,
    )
    for pass_i in (0, 1):
        for ms in all_zm:
            if len(costume_candidates) >= 18:
                break
            if any(ms == x[0] for x in costume_candidates):
                continue
            if pass_i == 0 and ms in vis_used:
                continue
            ws = ms.replace("z_mask_m_", "z_mask_w_", 1)
            if f"{ws}.x3d" in xp_m.index and ws not in existing_parts and (pass_i == 1 or ws not in vis_used):
                try:
                    sm = parse_x3d(xp_m.read_exact(f"{ms}.x3d"))
                    sw = parse_x3d(xp_m.read_exact(f"{ws}.x3d"))
                    if sm and sw and packer.get_astc(sm[0]["tex"]) is not None and packer.get_astc(sw[0]["tex"]) is not None:
                        costume_candidates.append((ms, ws))
                except Exception as exc:
                    print(f"  costume skip {ms}: {exc}")
                    continue
    for ms, ws in (("z_swim_m_75", "z_swim_w_75"), ("z_m_mob_c4_r1", "z_w_mob_c4_r1")):
        if f"{ms}.x3d" in xp_m.index and f"{ws}.x3d" in xp_m.index and len(costume_candidates) < 20:
            costume_candidates.append((ms, ws))

    new_clothes = []
    for idx, (ms, ws) in enumerate(costume_candidates[:20]):
        cid = 6001 + idx
        c_icons = [1443, 1444, 1441, 1442, 1439, 1440, 1435, 1436, 1438, 1437, 1445, 1446, 1451, 1453, 1454, 1425, 1426, 1427, 1428, 1443]
        new_clothes.append({"id": cid, "name": f"{COSTUME_NAMES[idx]} (Awaken)", "m": ms, "w": ws, "icon": c_icons[idx % len(c_icons)]})
        for s, sex in ((ms, "male"), (ws, "female")):
            if (s, sex) not in seen_s:
                stems_to_cook.append((s, sex))
                seen_s.add((s, sex))
    print(f"Selected {len(new_clothes)} brand-new Awaken costumes (Clothes:6001..{6000+len(new_clothes)})")

    # Pick 20 brand-new supreme Awaken weapons (Weapon:6101..6120) across w1..w7, w9, w10
    existing_weaps = set()
    w0_ab = next(o.read_typetree() for o in w0_env.objects if o.type.name == "AssetBundle")
    for k, _ in w0_ab["m_Container"]:
        existing_weaps.add(os.path.splitext(os.path.basename(k))[0].lower())

    weap_specs = []
    pref_suffixes = ["_r32", "_r26", "_033", "_032", "_027_01"]
    weapon_classes = [1, 2, 3, 5, 6, 7, 9, 10]
    wid = 6101
    for suff in pref_suffixes:
        for wc in weapon_classes:
            if len(weap_specs) >= 20:
                break
            stem = f"mitem_wea_w{wc}{suff}"
            if f"{stem}.x3d" in xp_m.index and stem not in existing_weaps:
                type_str, type_vn, icon_idx, _old_rank = WEAPON_TYPE_META[wc]
                real_rank = WEAPON_RANK_BINDINGS.get(wid, _old_rank)
                tier_lbl = {"_r32": "Chí Tôn R32", "_r26": "Huyết Long R26", "_033": "Thần Binh 33", "_032": "Ma Hoàng 32", "_027_01": "Kỳ Lân 27"}[suff]
                weap_specs.append({
                    "id": wid, "wc": wc, "stem": stem,
                    "name": f"[Awaken] {tier_lbl} {type_vn}",
                    "type": type_str, "icon": icon_idx, "rank": real_rank,
                })
                wid += 1
    print(f"Selected {len(weap_specs)} brand-new Awaken weapons (Weapon:6101..{6100+len(weap_specs)})")

    # 2. Build both isolated AssetBundles!
    cooked_parts, parts_addrs = build_parts_2_bundle(xp_m, packer, stems_to_cook, tex_tpl)
    cooked_weaps, weaps_addrs = build_weapons_1_bundle(xp_m, packer, weap_specs, tex_tpl)
    all_avail_parts = existing_parts | cooked_parts

    # 3. Update item_visual_rt
    vis_rows = vis_json["rows"]
    vis_by_key = {r["key"]: r for r in vis_rows}
    # Unlock recovered stems
    unlocked = 0
    for r in vis_rows:
        m_ok = all(s.lower() in all_avail_parts for s in r.get("m", []) if s)
        w_ok = all(s.lower() in all_avail_parts for s in r.get("w", []) if s)
        if m_ok and not r.get("mOk", False) and any(r.get("m", [])):
            r["mOk"] = True; unlocked += 1
        if w_ok and not r.get("wOk", False) and any(r.get("w", [])):
            r["wOk"] = True; unlocked += 1
    # Fix Hàn Tích 1942..1949
    for cid, ms, ws in ht_fixes:
        key = f"Clothes:{cid}"
        r = vis_by_key.get(key)
        if r is not None:
            r["m"] = [ms] if ms in all_avail_parts else r["m"]
            r["w"] = [ws] if ws in all_avail_parts else r["w"]
            r["mOk"] = all(s.lower() in all_avail_parts for s in r["m"] if s)
            r["wOk"] = all(s.lower() in all_avail_parts for s in r["w"] if s)
    # Add Clothes:6001..6020
    for c in new_clothes:
        if c["m"] in cooked_parts or c["w"] in cooked_parts:
            key = f"Clothes:{c['id']}"
            row = {"key": key, "part": "costume", "b1": 8,
                   "m": [c["m"]], "mOk": c["m"] in all_avail_parts,
                   "w": [c["w"]], "wOk": c["w"] in all_avail_parts, "mShaolin": ""}
            if key in vis_by_key:
                vis_by_key[key].update(row)
            else:
                vis_rows.append(row)
                vis_by_key[key] = row
    print(f"item_visual_rt: unlocked {unlocked} recovered entries, fixed Hàn Tích 1942..1949, added {len(new_clothes)} costumes")
    save_json_asset(vis_ev, vis_d, vis_json, VIS_GUID)

    # 4. Update item_models (MUST be cluster="WEAPON" so WeaponAttach recognizes it!)
    mod_items = mod_json["items"]
    mod_by_key = {r["key"]: r for r in mod_items}
    for w in cooked_weaps:
        key = f"Weapon:{w['id']}"
        row = {"key": key, "model": w["stem"], "female": w.get("fem_stem", w["stem"]), "cluster": "WEAPON"}
        if key in mod_by_key:
            mod_by_key[key].update(row)
        else:
            mod_items.append(row)
            mod_by_key[key] = row
    save_json_asset(mod_ev, mod_d, mod_json, MOD_GUID)

    # 4b. Patch data_text_0.bundle -> weapon_index so WeaponAttach.Lookup finds Weapon:6101..6120!
    update_data_text_weapon_index(cooked_weaps)

    # 4c. Patch item_extra (ad534b2c11a33604d8d120f70bc022a5) so in-game tooltips show full stats!
    iex_ev, iex_d, iex_json = load_json_asset(IEX_GUID)
    iex_rows = iex_json["rows"]
    iex_by_key = {r.get("key"): r for r in iex_rows}
    iex_updated = 0
    for c in new_clothes:
        key = f"Clothes:{c['id']}"
        row = {
            "key": key, "name": c["name"], "pre": "", "col": "0xffff4cff", "nick": "",
            "b1": -1, "wt": -1, "wname": "", "chi": False,
            "dmin": 0, "dmax": 0, "bal": 0, "acc": 0, "dur": 1,
            "rlv": 0, "rstr": 0, "rdex": 0, "rzen": 0, "rint": 0,
            "clan": "Lãng nhân", "smax": 0, "holes": 4, "comb": True,
            "eff": [
                "Sinh mệnh tối đa +1500.",
                "Nội công tối đa +1000.",
                "Phòng thủ vật lý/khí công +250.",
                "Tăng 10% tốc độ di chuyển",
                "Ngũ khí +10.",
            ],
            "period": 0, "cidx": 5, "ptype": 1, "sg": 2, "series": 0,
            "crank": 0, "ccost": 40000, "rb1": 8, "hermit": 0,
        }
        if key in iex_by_key:
            iex_by_key[key].update(row)
        else:
            iex_rows.append(row)
            iex_by_key[key] = row
        iex_updated += 1
    for w in cooked_weaps:
        key = f"Weapon:{w['id']}"
        wt_idx, _tname, _mset, wname = WEAPON_INDEX_META[w["wc"]]
        rk = w["rank"]
        sk_name = RANK_SKILL_NAMES.get(rk, f"Rank {rk}")
        row = {
            "key": key, "name": w["name"], "pre": "", "col": "0xffffaa00", "nick": "Awaken",
            "b1": 0, "wt": wt_idx, "wname": wname, "chi": False,
            "dmin": 1950, "dmax": 2950, "bal": 25, "acc": 180, "dur": 680,
            "rlv": 1, "rstr": 0, "rdex": 0, "rzen": 0, "rint": 0,
            "clan": "Lãng nhân", "smax": 4, "holes": 4, "comb": True,
            "eff": [
                "Sinh mệnh tối đa +2000.",
                "Sức sát thương vật lý/khí công +600.",
                "Tăng 15% sát thương khi ra đòn chí mạng thành công",
                "Ngũ khí +15.",
                f"Tuyệt kỹ: {sk_name} (Rank {rk}) — Hỗ trợ cường hóa +20 & Cực Hạn +5.",
            ],
            "period": 0, "cidx": 5, "ptype": 0, "sg": 2, "series": 2,
            "crank": rk, "ccost": 1600000, "rb1": 0, "hermit": 0,
        }
        if key in iex_by_key:
            iex_by_key[key].update(row)
        else:
            iex_rows.append(row)
            iex_by_key[key] = row
        iex_updated += 1
    print(f"item_extra: upserted {iex_updated} Awaken rows (total {len(iex_rows)})")
    save_json_asset(iex_ev, iex_d, iex_json, IEX_GUID)

    # 5. Update equip_slot_rt (add C 6001..6020)
    esl_p = os.path.join(DATA_DIR, ESL_GUID)
    esl_raw = open(esl_p, "rb").read() if os.path.exists(esl_p) else read_dpk_entries(DPK_PATH, {f"bin/Data/{ESL_GUID}"})[f"bin/Data/{ESL_GUID}"]
    esl_ev = UnityPy.load(io.BytesIO(esl_raw))
    esl_d = next(o.read() for o in esl_ev.objects if o.type.name == "TextAsset")
    esl_txt = esl_d.m_Script if isinstance(esl_d.m_Script, str) else bytes(esl_d.m_Script).decode("utf-8")
    esl_lines = [l for l in esl_txt.splitlines() if l.strip()]
    has_c = {int(l.split("\t")[1]) for l in esl_lines if l.startswith("C\t") and len(l.split("\t")) >= 3 and l.split("\t")[2] == "0"}
    for c in new_clothes:
        if c["id"] not in has_c:
            esl_lines.append(f"C\t{c['id']}\t0\t8\t0\t0")
    esl_d.m_Script = ("\n".join(esl_lines) + "\n").encode("utf-8")
    esl_d.save()
    open(esl_p, "wb").write(esl_ev.file.save())
    print(f"  OK equip_slot_rt -> {os.path.getsize(esl_p):,} B")

    # 6. Update equip_rt (add Clothes:6001..6020 & Weapon:6101..6120 so they equip cleanly with real stats!)
    ert_ev, ert_d, ert_json = load_json_asset(ERT_GUID)
    er_rows = ert_json["rows"]
    er_keys = {str(r.get("key", "")) for r in er_rows}
    for c in new_clothes:
        key = f"Clothes:{c['id']}"
        if key not in er_keys:
            er_rows.append({"key": key, "rec": f"awaken_c_{c['id']}", "b1": 8, "dm": 20000, "rlv": 0, "g": 3, "cs": 0, "pr": 0, "opt": [130, 1500, 100, 131, 1000, 100, 147, 250, 100]})
            er_keys.add(key)
    for w in cooked_weaps:
        key = f"Weapon:{w['id']}"
        if key not in er_keys:
            er_rows.append({"key": key, "rec": f"awaken_w_{w['id']}", "b1": 0, "dm": 60000, "rlv": 1, "r90": 0, "r92": 0, "fame": 0, "acc": 180, "cri": 2400, "opt": [130, 2000, 100, 140, 600, 100, 134, 25, 100]})
            er_keys.add(key)
    save_json_asset(ert_ev, ert_d, ert_json, ERT_GUID)

    # 7. Update item_db_unity.tsv (Clothes:6001..6020, Weapon:6101..6120 — idempotent upsert!)
    tsv_lines = open(ITEM_DB_TSV, encoding="utf-8").read().splitlines()
    drop_keys = {("Clothes", str(c["id"])) for c in new_clothes} | {("Weapon", str(w["id"])) for w in cooked_weaps}
    kept_lines = [tsv_lines[0]]
    for l in tsv_lines[1:]:
        p = l.split("\t")
        if len(p) >= 2 and (p[0], p[1]) in drop_keys:
            continue
        kept_lines.append(l)
    tsv_lines = kept_lines
    added_tsv = 0
    for c in new_clothes:
        row = ["Clothes", str(c["id"]), c["name"], "CLOTH_PHUC/Costume", "0", "200000", "40000", "gold",
               "", "", "", "", "180", "180", "", "", "", str(c["icon"]), "0", "0",
               "Ngoại trang tuyệt phẩm trích xuất từ 9Dragons Awaken PC. Sinh lực +1500, Nội công +1000, Phòng thủ +250.",
               "220", "220", "4", ""]
        assert len(row) == 25
        tsv_lines.append("\t".join(row)); added_tsv += 1
    for w in cooked_weaps:
        sk_name = RANK_SKILL_NAMES.get(w["rank"], f"Rank {w['rank']}")
        row = ["Weapon", str(w["id"]), w["name"], w["type"], "1", "8000000", "1600000", "gold",
               "1950", "2950", "1750", "2650", "", "", "", "", "", str(w["icon"]), "0", "0",
               f"Thần binh 9Dragons Awaken PC (WeaponSkill Rank {w['rank']}: {sk_name}, hỗ trợ cường hóa +20 & Cực Hạn +5).",
               "", "", "4", ""]
        assert len(row) == 25
        tsv_lines.append("\t".join(row)); added_tsv += 1
    with open(ITEM_DB_TSV, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(tsv_lines) + "\n")
    print(f"item_db_unity.tsv: upserted {added_tsv} Awaken gear rows (total {len(tsv_lines)} lines)")

    # 8. Update shared_text_0.bundle with new item_db_unity.tsv
    st_bytes = update_shared_text_bundle()

    # 9. Update ItemIcons (preserving existing patched Potion:451, Resource:2529, Life:102!)
    iic_path = os.path.join(DATA_DIR, IIC_GUID)
    env_ii, obj_ii, ii_pref, ii_keys, ii_vals, ii_trail = parse_item_icons(open(iic_path, "rb").read())
    ii_map = {k: i for i, k in enumerate(ii_keys)}
    def set_icon(k: str, idx: int):
        if k in ii_map:
            ii_vals[ii_map[k]] = idx
        else:
            ii_map[k] = len(ii_keys)
            ii_keys.append(k)
            ii_vals.append(idx)
    for c in new_clothes:
        set_icon(f"Clothes:{c['id']}", c["icon"])
    for w in cooked_weaps:
        set_icon(f"Weapon:{w['id']}", w["icon"])
    for bid in range(501, 510):
        set_icon(f"Book:{bid}", 348)
    save_item_icons(env_ii, obj_ii, ii_pref, ii_keys, ii_vals, ii_trail, iic_path)

    # 10. Update maps.json (data_parts_2, data_res_weapons_1, shared_text_0)
    mj = json.load(open(MAPS_JSON, encoding="utf-8"))
    def upsert_pack(name: str, fpath: str, addrs: list[str] | None):
        raw = open(fpath, "rb").read()
        md5 = hashlib.md5(raw).hexdigest()
        for pk in mj["packs"]:
            if pk["name"] == name:
                pk["md5"] = md5
                pk["size"] = len(raw)
                if addrs is not None:
                    pk["addr"] = addrs
                return
        mj["packs"].append({
            "name": name, "md5": md5, "size": len(raw),
            "scenes": [], "deps": ["shared_mats_0"],
            "addr": addrs or [], "req": False,
        })
    upsert_pack("data_parts_2", OUT_PARTS_2, parts_addrs)
    upsert_pack("data_res_weapons_1", OUT_WEAP_1, weaps_addrs)
    upsert_pack("data_text_0", DATA_TEXT_BUNDLE, None)
    upsert_pack("shared_text_0", SHARED_TEXT_BUNDLE, None)
    for nm in ("data_parts_2", "data_res_weapons_1"):
        if nm not in mj["inapp"]:
            mj["inapp"].append(nm)
    with open(MAPS_JSON, "w", encoding="utf-8") as f:
        json.dump(mj, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print("  OK maps.json updated (data_parts_2, data_res_weapons_1, data_text_0, shared_text_0)")

    # Final verification assertions
    chk_p2 = UnityPy.load(OUT_PARTS_2)
    chk_p2_ab = next(o.read_typetree() for o in chk_p2.objects if o.type.name == "AssetBundle")
    p2_keys = {k.lower() for k, _ in chk_p2_ab["m_Container"]}
    assert "a:assets/9d/player/parts/equip/female/z_mask_w_70_1.glb" in p2_keys, "Missing female z_mask_w_70_1.glb in data_parts_2!"
    mj_p2 = next(pk for pk in mj["packs"] if pk["name"] == "data_parts_2")
    assert "a:assets/9d/player/parts/equip/female/z_mask_w_70_1.glb" in {a.lower() for a in mj_p2["addr"]}, "Missing female z_mask_w_70_1.glb in maps.json!"
    chk_dt = UnityPy.load(DATA_TEXT_BUNDLE)
    chk_wi = next(o.read() for o in chk_dt.objects if o.type.name == "TextAsset" and o.read().m_Name == "weapon_index")
    wi_ids = {r["item_id"] for r in json.loads(bytes(chk_wi.m_Script).decode("utf-8"))}
    assert 6118 in wi_ids and 6110 in wi_ids, "Missing 6118/6110 in data_text_0/weapon_index!"
    _, _, chk_iex = load_json_asset(IEX_GUID)
    iex_keys_chk = {r["key"] for r in chk_iex["rows"]}
    assert "Weapon:6118" in iex_keys_chk and "Clothes:6017" in iex_keys_chk, "Missing Weapon:6118/Clothes:6017 in item_extra!"
    print("  ALL SELF-CHECKS PASSED: female z_mask_w_70_1, weapon_index 6118/6110, item_extra Weapon:6118/Clothes:6017!")

    # 11. Update tools/tp_new_items.json so Vật Phẩm Mới lists them all!
    tp = json.load(open(TP_MANIFEST, encoding="utf-8"))
    nk = tp.get("new_keys", [])
    nset = set(nk)
    added_tp = 0
    for k in (
        [f"Clothes:{c['id']}" for c in new_clothes]
        + [f"Weapon:{w['id']}" for w in cooked_weaps]
        + [f"Book:{bid}" for bid in range(501, 510)]
    ):
        if k not in nset:
            nk.append(k); nset.add(k); added_tp += 1
    tp["new_keys"] = nk
    tp["count"] = len(nk)
    with open(TP_MANIFEST, "w", encoding="utf-8") as f:
        json.dump(tp, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"  OK tp_new_items.json: +{added_tp} keys (total {len(nk)})")

    xp_m.close(); xp_t.close()
    for ex in extra_xps:
        ex.close()
    print("\nALL PHASE 3 AWAKEN GEAR CONVERSIONS & METADATA COMPLETE!")


if __name__ == "__main__":
    main()
