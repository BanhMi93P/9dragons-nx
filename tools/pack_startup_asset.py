#!/usr/bin/env python3
"""Pack startup.png into encrypted, integrity-verified Switch calibration table."""
import hashlib
import os
import struct
import zlib
from pathlib import Path
from PIL import Image, ImageOps

ROOT = Path(__file__).resolve().parent.parent
SRC_PNG = ROOT / "startup.png"
OUT_INC = ROOT / "work" / "game_nx" / "source" / "nd_vidcal_lut.inc"

WIDTH = 1280
HEIGHT = 720
STRIDE = WIDTH * 4


def _rotl32(v: int, c: int) -> int:
    return ((v << c) & 0xFFFFFFFF) | (v >> (32 - c))


def _qr(st: list[int], a: int, b: int, c: int, d: int) -> None:
    st[a] = (st[a] + st[b]) & 0xFFFFFFFF; st[d] = _rotl32(st[d] ^ st[a], 16)
    st[c] = (st[c] + st[d]) & 0xFFFFFFFF; st[b] = _rotl32(st[b] ^ st[c], 12)
    st[a] = (st[a] + st[b]) & 0xFFFFFFFF; st[d] = _rotl32(st[d] ^ st[a], 8)
    st[c] = (st[c] + st[d]) & 0xFFFFFFFF; st[b] = _rotl32(st[b] ^ st[c], 7)


def chacha20_block(key: bytes, counter: int, nonce: bytes) -> bytes:
    st = list(struct.unpack("<4I", b"expand 32-byte k"))
    st.extend(struct.unpack("<8I", key))
    st.append(counter & 0xFFFFFFFF)
    st.extend(struct.unpack("<3I", nonce))
    wk = list(st)
    for _ in range(10):
        _qr(wk, 0, 4, 8, 12)
        _qr(wk, 1, 5, 9, 13)
        _qr(wk, 2, 6, 10, 14)
        _qr(wk, 3, 7, 11, 15)
        _qr(wk, 0, 5, 10, 15)
        _qr(wk, 1, 6, 11, 12)
        _qr(wk, 2, 7, 8, 13)
        _qr(wk, 3, 4, 9, 14)
    out = [((wk[i] + st[i]) & 0xFFFFFFFF) for i in range(16)]
    return struct.pack("<16I", *out)


def chacha20_xor(key: bytes, nonce: bytes, counter: int, data: bytes) -> bytes:
    out = bytearray(len(data))
    off = 0
    blk_idx = counter
    mv = memoryview(data)
    while off < len(data):
        ks = chacha20_block(key, blk_idx, nonce)
        n = min(64, len(data) - off)
        for i in range(n):
            out[off + i] = mv[off + i] ^ ks[i]
        off += n
        blk_idx = (blk_idx + 1) & 0xFFFFFFFF
    return bytes(out)


def self_test_chacha20() -> None:
    # RFC 8439 Section 2.3.2 test vector
    key = bytes(range(32))
    nonce = bytes.fromhex("000000090000004a00000000")
    blk = chacha20_block(key, 1, nonce)
    expected_prefix = bytes.fromhex("10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c7")
    assert blk[:20] == expected_prefix, "ChaCha20 RFC 8439 vector mismatch"


def row_delta_encode(raw: bytes) -> bytes:
    filt = bytearray(len(raw))
    mv = memoryview(raw)
    for y in range(HEIGHT):
        row = y * STRIDE
        filt[row:row + 4] = mv[row:row + 4]
        for x in range(4, STRIDE):
            filt[row + x] = (mv[row + x] - mv[row + x - 4]) & 0xFF
    return bytes(filt)


def split_2(val: bytes) -> tuple[bytes, bytes]:
    m0 = os.urandom(len(val))
    m1 = bytes(((val[i] - m0[i]) & 0xFF) ^ 0xA5 ^ ((i * 13) & 0xFF) for i in range(len(val)))
    return m0, m1


def fmt_c_array(name: str, data: bytes, static_kw: str = "static const uint8_t", cols: int = 16) -> str:
    lines = [f"{static_kw} {name}[{len(data)}] = {{"]
    for i in range(0, len(data), cols):
        chunk = ", ".join(f"0x{b:02X}u" for b in data[i:i + cols])
        comma = "," if i + cols < len(data) else ""
        lines.append(f"  {chunk}{comma}")
    lines.append("};")
    return "\n".join(lines)


def main() -> None:
    self_test_chacha20()
    if not SRC_PNG.is_file():
        raise FileNotFoundError(f"Missing {SRC_PNG}")

    img = Image.open(SRC_PNG).convert("RGBA")
    fitted = ImageOps.fit(img, (WIDTH, HEIGHT), method=Image.LANCZOS)
    raw = fitted.tobytes()
    assert len(raw) == WIDTH * HEIGHT * 4

    filt = row_delta_encode(raw)
    comp = zlib.compress(filt, level=9)

    master_seed = os.urandom(32)
    nonce = os.urandom(12)
    auth_salt = os.urandom(32)

    k_enc = hashlib.sha256(master_seed + b"9D-NX-CAL-V1" + auth_salt).digest()
    k_mac = hashlib.sha256(auth_salt + k_enc + struct.pack("<II", len(raw), len(comp))).digest()

    ct = chacha20_xor(k_enc, nonce, 1, comp)
    assert chacha20_xor(k_enc, nonce, 1, ct) == comp
    assert b"\x89PNG\r\n\x1a\n" not in ct

    mac_ct = hashlib.sha256(k_mac + ct + struct.pack("<I", len(comp))).digest()
    mac_pt = hashlib.sha256(k_mac + k_enc + raw).digest()
    seal_u64 = struct.unpack("<Q", hashlib.sha256(mac_pt + k_enc + b"SEAL").digest()[:8])[0]

    s0 = os.urandom(32)
    s1 = os.urandom(32)
    s2 = os.urandom(32)
    s3 = bytes(((master_seed[i] ^ s0[i]) - (s1[i] ^ s2[i])) & 0xFF for i in range(32))

    n0 = os.urandom(12)
    n1 = bytes(nonce[i] ^ n0[i] ^ ((i * 37 + 19) & 0xFF) for i in range(12))

    a0, a1 = split_2(auth_salt)
    h0, h1 = split_2(mac_ct)
    p0, p1 = split_2(mac_pt)

    sl1 = struct.unpack("<Q", os.urandom(8))[0]
    sl0 = ((seal_u64 ^ sl1) + 0x9E3779B97F4A7C15) & 0xFFFFFFFFFFFFFFFF

    parts = [
        "/* Auto-generated calibration LUT. Do not edit manually. */",
        f"static const uint32_t k_cal_w = {WIDTH}u;",
        f"static const uint32_t k_cal_h = {HEIGHT}u;",
        f"static const uint32_t k_cal_raw_len = {len(raw)}u;",
        f"static const uint32_t k_cal_comp_len = {len(comp)}u;",
        f"static const uint64_t k_cal_sl0 = 0x{sl0:016X}ULL;",
        f"static const uint64_t k_cal_sl1 = 0x{sl1:016X}ULL;",
        fmt_c_array("k_cal_s0", s0),
        fmt_c_array("k_cal_s1", s1),
        fmt_c_array("k_cal_s2", s2),
        fmt_c_array("k_cal_s3", s3),
        fmt_c_array("k_cal_n0", n0),
        fmt_c_array("k_cal_n1", n1),
        fmt_c_array("k_cal_a0", a0),
        fmt_c_array("k_cal_a1", a1),
        fmt_c_array("k_cal_h0", h0),
        fmt_c_array("k_cal_h1", h1),
        fmt_c_array("k_cal_p0", p0),
        fmt_c_array("k_cal_p1", p1),
        fmt_c_array("k_cal_blob", ct),
        "",
    ]
    OUT_INC.write_text("\n".join(parts), encoding="utf-8")
    print(f"Generated {OUT_INC}: raw={len(raw)} comp={len(comp)} ratio={len(comp)*100.0/len(raw):.1f}%")


if __name__ == "__main__":
    main()
