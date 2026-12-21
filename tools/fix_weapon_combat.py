#!/usr/bin/env python3
"""
Extracts bin/Data/73f32383ba07e10409c301aa71edc690 (weapon_combat) from
output/9dragons_nx/assets/bin/data_pack.bin, appends EVERY missing weapon
present in item_db_unity.tsv / equip_rt / item_extra (including 1654..2101
and 6101..6140 Awaken & Dark Soul weapons), and saves the updated Unity
TextAsset as a loose override in:
  output/9dragons_nx/assets/bin/Data/73f32383ba07e10409c301aa71edc690
"""
from __future__ import annotations

import json
import os
import struct

import UnityPy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BASE = os.path.join(ROOT, "output", "9dragons_nx")
DATA = os.path.join(BASE, "assets", "bin", "Data")
DPK_PATH = os.path.join(BASE, "assets", "bin", "data_pack.bin")

WC_GUID = "73f32383ba07e10409c301aa71edc690"
ERT_GUID = "458aabecb6193e1469ae90a7f092bf6a"
IEX_GUID = "ad534b2c11a33604d8d120f70bc022a5"
TSV_PATH = os.path.join(DATA, "item_db_unity.tsv")
OUT_PATH = os.path.join(DATA, WC_GUID)

# Authentic stock weapon_combat sound indices per (b1, wt)
SND_BY_B1_WT = {
    (0, 0): 28,  # Kiếm
    (0, 1): 30,  # Đao
    (0, 2): 24,  # Bổng
    (0, 3): 0,
    (0, 4): 4,   # Quyền
    (0, 5): 18,  # Đoản kiếm
    (0, 6): 13,  # Phủ
    (0, 7): 9,   # Luân
    (1, 1): 21,  # Thương
    (1, 2): 1,   # Côn
    (5, 0): 0,   # Cương
}

DEFAULT_STATS_BY_B1_WT = {
    (0, 0): (1700, 1, 23),
    (0, 1): (1700, 1, 23),
    (0, 2): (2900, 2, 32),
    (0, 3): (1700, 0, 20),
    (0, 4): (1100, -1, 17),
    (0, 5): (1100, -1, 17),
    (0, 6): (1100, -1, 17),
    (0, 7): (2900, 2, 32),
    (1, 1): (700, 0, 12),
    (1, 2): (700, 0, 12),
    (5, 0): (1700, 20, 25),
}

# Infer (b1, wt) from item_db_unity.tsv `type` column if item_extra lacks the row
TYPE_TO_B1_WT = {
    "KIEM": (0, 0),
    "DAO": (0, 1),
    "BONG": (0, 2),
    "QUYEN": (0, 4),
    "DOANKIEM": (0, 5),
    "PHU": (0, 6),
    "LUAN": (0, 7),
    "THUONG": (1, 1),
    "CON": (1, 2),
    "TIEU": (5, 0),
    "CUONG": (5, 0),
}


def extract_from_dpk(dpk_path: str, needle: str) -> bytes:
    with open(dpk_path, "rb") as f:
        magic, cnt, np_sz = struct.unpack("<8sII", f.read(16))
        if magic != b"NDPK0001":
            raise RuntimeError(f"Unexpected data_pack magic: {magic!r}")
        ents = [struct.unpack("<QQII", f.read(24)) for _ in range(cnt)]
        names_raw = f.read(np_sz)
        for off, sz, noff, nlen in ents:
            nm = names_raw[noff : noff + nlen].decode("utf-8", "ignore")
            if needle in nm:
                f.seek(off)
                return f.read(sz)
    raise FileNotFoundError(f"{needle} not found in {dpk_path}")


def load_json_asset(path: str) -> dict:
    raw = open(path, "rb").read().decode("utf-8", "ignore")
    s = raw.find("{")
    e = raw.rfind("}")
    return json.loads(raw[s : e + 1])


def infer_b1_wt_from_tsv_type(tstr: str) -> tuple[int, int]:
    head = (tstr or "").split("/", 1)[0].split("_", 1)[0].strip().upper()
    return TYPE_TO_B1_WT.get(head, (0, 0))


def main() -> None:
    wc_blob = extract_from_dpk(DPK_PATH, WC_GUID)
    env = UnityPy.load(wc_blob)
    ta_obj = next(o for o in env.objects if o.type.name == "TextAsset")
    ta_data = ta_obj.read()
    script_text = ta_data.m_Script
    if isinstance(script_text, memoryview):
        script_text = script_text.tobytes().decode("utf-8")
    elif isinstance(script_text, (bytes, bytearray)):
        script_text = script_text.decode("utf-8")
    wc = json.loads(script_text)

    existing_ids = {int(w["id"]) for w in wc["weapons"]}
    print(f"Loaded stock weapon_combat: {len(wc['weapons'])} weapons (max id={max(existing_ids)})")

    ert = load_json_asset(os.path.join(DATA, ERT_GUID))
    iex = load_json_asset(os.path.join(DATA, IEX_GUID))

    ert_map: dict[int, dict] = {}
    for r in ert.get("rows", []):
        k = r.get("key", "")
        if k.startswith("Weapon:"):
            ert_map[int(k.split(":", 1)[1])] = r

    iex_map: dict[int, dict] = {}
    for r in iex.get("rows", []):
        k = r.get("key", "")
        if k.startswith("Weapon:"):
            iex_map[int(k.split(":", 1)[1])] = r

    tsv_types: dict[int, str] = {}
    with open(TSV_PATH, "r", encoding="utf-8", errors="replace") as f:
        next(f, None)
        for line in f:
            if line.startswith("Weapon\t"):
                parts = line.rstrip("\n").split("\t")
                wid = int(parts[1])
                tsv_types[wid] = parts[3] if len(parts) > 3 else ""

    all_ids = sorted(set(tsv_types.keys()) | set(ert_map.keys()) | set(iex_map.keys()))
    added = 0
    for wid in all_ids:
        if wid in existing_ids:
            continue
        ir = iex_map.get(wid)
        er = ert_map.get(wid)

        if ir is not None and "b1" in ir and "wt" in ir:
            b1 = int(ir["b1"])
            wt = int(ir["wt"])
        elif er is not None and "b1" in er:
            b1 = int(er["b1"])
            _, wt = infer_b1_wt_from_tsv_type(tsv_types.get(wid, ""))
        else:
            b1, wt = infer_b1_wt_from_tsv_type(tsv_types.get(wid, ""))

        def_crit, def_acc, def_bal = DEFAULT_STATS_BY_B1_WT.get((b1, wt), (1700, 20, 25))
        crit = int(er["cri"]) if (er is not None and "cri" in er) else def_crit
        if er is not None and "acc" in er:
            acc = int(er["acc"])
        elif ir is not None and "acc" in ir:
            acc = int(ir["acc"])
        else:
            acc = def_acc
        bal = int(ir["bal"]) if (ir is not None and "bal" in ir) else def_bal
        snd = SND_BY_B1_WT.get((b1, wt), 0)

        wc["weapons"].append({
            "id": wid,
            "crit": crit,
            "acc": acc,
            "bal": bal,
            "b1": b1,
            "snd": snd,
            "wt": wt,
        })
        existing_ids.add(wid)
        added += 1

    wc["weapons"].sort(key=lambda x: int(x["id"]))
    new_json = json.dumps(wc, ensure_ascii=False, separators=(",", ":"))
    ta_data.m_Script = new_json.encode("utf-8")
    ta_data.save()
    saved = env.file.save()
    with open(OUT_PATH, "wb") as f:
        f.write(saved)

    # Round-trip verify with UnityPy
    venv = UnityPy.load(OUT_PATH)
    vta = next(o for o in venv.objects if o.type.name == "TextAsset").read()
    vtxt = vta.m_Script.tobytes().decode("utf-8") if isinstance(vta.m_Script, memoryview) else (vta.m_Script if isinstance(vta.m_Script, str) else vta.m_Script.decode("utf-8"))
    vwc = json.loads(vtxt)
    vmap = {int(w["id"]): w for w in vwc["weapons"]}
    missing_tsv = sorted(set(tsv_types.keys()) - set(vmap.keys()))

    print(f"Wrote {OUT_PATH} ({len(saved)} B): total={len(vwc['weapons'])}, added={added}, missing_from_tsv={len(missing_tsv)}")
    if missing_tsv:
        raise RuntimeError(f"Still missing TSV weapons: {missing_tsv[:20]}")
    for check_id in (21, 1653, 1695, 2073, 6102, 6122, 6132, 6140):
        print(f"  Weapon:{check_id} -> {vmap.get(check_id)}")


if __name__ == "__main__":
    main()
