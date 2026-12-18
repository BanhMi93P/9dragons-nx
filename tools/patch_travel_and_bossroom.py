#!/usr/bin/env python3
"""Extract move_village & boss_room_rt from data_pack.bin and write patched loose SD overrides."""
import json
import os
import struct
import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DPK_PATH = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "data_pack.bin")
DATA_DIR = os.path.join(ROOT, "output", "9dragons_nx", "assets", "bin", "Data")

MOVE_VILLAGE_ID = "1268c22e39b53354eba28070940a9bd9"
BOSS_ROOM_RT_ID = "bdc933f098b4ba342a093e97ed4ca325"

NEW_VILLAGE_ROWS = [
    "73\t71\tThanh Đảo\tCổng Thành Thanh Đảo\t*Thanh Đảo:Cổng Thành Thanh Đảo(Lv.1)\t1\t0\t1\t111\t382\tus_minimap_non_pk",
    "74\t71\tThanh Đảo\tBến Cảng Thanh Đảo\t*Thanh Đảo:Bến Cảng Thanh Đảo(Lv.1)\t2\t0\t1\t41\t305\tus_minimap_non_pk",
    "75\t71\tThanh Đảo\tNam Thôn Thanh Đảo\t*Thanh Đảo:Nam Thôn Thanh Đảo(Lv.1)\t3\t0\t1\t42\t454\tus_minimap_non_pk",
    "76\t71\tThanh Đảo\tTrung Tâm Doanh Trại\t*Thanh Đảo:Trung Tâm Doanh Trại(Lv.1)\t4\t0\t1\t115\t349\tus_minimap_non_pk",
    "77\t72\tHải Nam\tĐông Nam Thôn\t*Hải Nam:Đông Nam Thôn(Lv.1)\t1\t0\t1\t359\t340\tus_minimap_non_pk",
    "78\t72\tHải Nam\tTây Bắc Bờ Biển\t*Hải Nam:Tây Bắc Bờ Biển(Lv.1)\t2\t0\t1\t154\t169\tus_minimap_non_pk",
    "79\t72\tHải Nam\tTây Nam Bờ Biển\t*Hải Nam:Tây Nam Bờ Biển(Lv.1)\t3\t0\t1\t148\t327\tus_minimap_non_pk",
    "80\t72\tHải Nam\tĐông Bắc Bờ Biển\t*Hải Nam:Đông Bắc Bờ Biển(Lv.1)\t4\t0\t1\t365\t179\tus_minimap_non_pk",
]


def read_dpk_entries(dpk_path: str, targets: set[str]) -> dict[str, bytes]:
    out = {}
    with open(dpk_path, "rb") as f:
        magic, count, pool_sz = struct.unpack("<8sII", f.read(16))
        assert magic == b"NDPK0001", f"Unexpected magic: {magic!r}"
        entries = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        pool = f.read(pool_sz)
        for off, sz, noff, nlen in entries:
            name = pool[noff : noff + nlen].decode("utf-8")
            if name in targets:
                f.seek(off)
                out[name] = f.read(sz)
    missing = targets - set(out.keys())
    assert not missing, f"Missing entries in data_pack.bin: {missing}"
    return out


def patch_move_village(raw_bytes: bytes, out_path: str):
    env = UnityPy.load(raw_bytes)
    patched = False
    for obj in env.objects:
        if obj.type.name == "TextAsset":
            d = obj.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8")
            lines = [ln for ln in txt.splitlines() if ln.strip()]
            existing_ids = {ln.split("\t")[0] for ln in lines}
            appended = 0
            for row in NEW_VILLAGE_ROWS:
                rid = row.split("\t")[0]
                if rid not in existing_ids:
                    lines.append(row)
                    appended += 1
            new_txt = "\n".join(lines) + "\n"
            d.m_Script = new_txt.encode("utf-8")
            d.save()
            patched = True
            print(f"move_village: lines={len(lines)}, appended={appended}, text_len={len(new_txt)}")
            break
    assert patched, "TextAsset not found in move_village"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(env.file.save())


def patch_boss_room_rt(raw_bytes: bytes, out_path: str):
    env = UnityPy.load(raw_bytes)
    patched = False
    for obj in env.objects:
        if obj.type.name == "TextAsset":
            d = obj.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8")
            data = json.loads(txt)
            fixed_rooms = 0
            for room in data.get("rooms", []):
                if room.get("room_type") in (67, 68):
                    room["exit_scene"] = "ConLon_Play"
                    room["exit_x"] = 352.0
                    room["exit_z"] = -402.0
                    fixed_rooms += 1
            assert fixed_rooms == 2, f"Expected to fix 2 rooms (67, 68), got {fixed_rooms}"
            new_txt = json.dumps(data, ensure_ascii=False, separators=(",", ":"))
            d.m_Script = new_txt.encode("utf-8")
            d.save()
            patched = True
            print(f"boss_room_rt: fixed_rooms={fixed_rooms}, old_len={len(txt)}, minified_len={len(new_txt)}")
            break
    assert patched, "TextAsset not found in boss_room_rt"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(env.file.save())


def verify_outputs(mv_path: str, br_path: str):
    env_mv = UnityPy.load(mv_path)
    mv_lines = []
    for obj in env_mv.objects:
        if obj.type.name == "TextAsset":
            d = obj.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8")
            mv_lines = txt.splitlines()
            break
    zones = {ln.split("\t")[1] for ln in mv_lines if not ln.startswith("#") and "\t" in ln}
    assert "71" in zones and "72" in zones, f"Zones 71/72 missing from move_village: {zones}"
    ids = {ln.split("\t")[0] for ln in mv_lines if not ln.startswith("#") and "\t" in ln}
    for rid in ("73", "74", "75", "76", "77", "78", "79", "80"):
        assert rid in ids, f"Missing row id {rid} in move_village"
    print(f"Verified {mv_path}: {os.path.getsize(mv_path)} B, zones 71 & 72 present (rows 73..80)")

    env_br = UnityPy.load(br_path)
    br_json = None
    for obj in env_br.objects:
        if obj.type.name == "TextAsset":
            d = obj.read()
            txt = d.m_Script if isinstance(d.m_Script, str) else bytes(d.m_Script).decode("utf-8")
            br_json = json.loads(txt)
            break
    assert br_json is not None
    r67 = next(r for r in br_json["rooms"] if r.get("room_type") == 67)
    r68 = next(r for r in br_json["rooms"] if r.get("room_type") == 68)
    assert r67["exit_scene"] == "ConLon_Play" and r67["exit_x"] == 352.0 and r67["exit_z"] == -402.0
    assert r68["exit_scene"] == "ConLon_Play" and r68["exit_x"] == 352.0 and r68["exit_z"] == -402.0
    print(f"Verified {br_path}: {os.path.getsize(br_path)} B, rooms 67 & 68 exit_scene=ConLon_Play (352.0, -402.0)")


def main():
    raws = read_dpk_entries(
        DPK_PATH,
        {f"bin/Data/{MOVE_VILLAGE_ID}", f"bin/Data/{BOSS_ROOM_RT_ID}"},
    )
    mv_out = os.path.join(DATA_DIR, MOVE_VILLAGE_ID)
    br_out = os.path.join(DATA_DIR, BOSS_ROOM_RT_ID)
    patch_move_village(raws[f"bin/Data/{MOVE_VILLAGE_ID}"], mv_out)
    patch_boss_room_rt(raws[f"bin/Data/{BOSS_ROOM_RT_ID}"], br_out)
    verify_outputs(mv_out, br_out)


if __name__ == "__main__":
    main()
