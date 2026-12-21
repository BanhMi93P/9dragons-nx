import json
import os
import shutil
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

from gamedb import DbSet, DbTitle, clan_name
from lang import TR


DEFAULT_RATES = {
    "monster_exp_pct": 100,
    "skill_exp_pct": 100,
    "drop_rate_pct": 100,
    "gold_drop_pct": 100,
    "weapon_refine_rate_pct": 100,
    "refine_no_break": False,
    "refine_no_downgrade": False,
    "enable_gm_panel": False,
    "gm_max_damage": False,
    "gm_no_cooldown": False,
    "gm_god_mode": False,
    "gm_lock_hp_mp": False,
    "gm_clock_speed": 1.0,
    "server_phase": 99,
    "level_cap": 300,
    "mob_respawn_pct": 100,
    "boss_respawn_sec": 0,
    "boss_drop_pct": 100,
    "boss_room_extra_sec": 0,
    "boss_room_no_timeout": False,
    "title_no_cooldown": False,
    "no_elixir_tox": False,
    "auto_pickup": False,
    "move_speed_pct": 100,
    "unlock_all_privilege": False,
}

DEFAULT_EVENTS = [
    {"id": 1001, "enabled": True, "type": "milestone", "name": "Quà Tân Thủ Giang Hồ", "level": 1, "gold": 500000, "itemCat": "Elixir", "itemId": 1, "itemQty": 5, "coupon": "", "phaseKey": "ev_newbie", "claimed": False},
    {"id": 1002, "enabled": True, "type": "milestone", "name": "Phúc Lợi Khai Mở Server", "level": 12, "gold": 2000000, "itemCat": "Socket", "itemId": 1, "itemQty": 3, "coupon": "", "phaseKey": "ev_open", "claimed": False},
    {"id": 1003, "enabled": True, "type": "milestone", "name": "Mốc Cấp 36 - Huyết Long", "level": 36, "gold": 5000000, "itemCat": "Potion", "itemId": 1, "itemQty": 10, "coupon": "", "phaseKey": "ev_lv36", "claimed": False},
    {"id": 1004, "enabled": True, "type": "milestone", "name": "Mốc Cấp 72 - Cao Thủ", "level": 72, "gold": 15000000, "itemCat": "Elixir", "itemId": 5, "itemQty": 5, "coupon": "", "phaseKey": "ev_lv72", "claimed": False},
    {"id": 1005, "enabled": True, "type": "milestone", "name": "Mốc Cấp 108 - Nhất Tông", "level": 108, "gold": 50000000, "itemCat": "Elixir", "itemId": 10, "itemQty": 5, "coupon": "", "phaseKey": "ev_lv108", "claimed": False},
    {"id": 1006, "enabled": True, "type": "boss", "name": "Săn Boss Thế Giới Cuối Tuần", "level": 1, "gold": 10000000, "itemCat": "Box", "itemId": 1, "itemQty": 2, "coupon": "", "phaseKey": "ev_world_boss", "claimed": False},
    {"id": 1007, "enabled": True, "type": "festival", "name": "Lễ Hội Trung Thu Võ Lâm", "level": 1, "gold": 3000000, "itemCat": "Clothes", "itemId": 1, "itemQty": 1, "coupon": "", "phaseKey": "ev_festival", "claimed": False},
    {"id": 1008, "enabled": True, "type": "refine", "name": "Tuần Lễ Cường Hóa Vũ Khí", "level": 1, "gold": 5000000, "itemCat": "Resource", "itemId": 1, "itemQty": 10, "coupon": "", "phaseKey": "ev_refine", "claimed": False},
    {"id": 1009, "enabled": True, "type": "coupon", "name": "Giftcode Bánh Mì Admin", "level": 1, "gold": 20000000, "itemCat": "Elixir", "itemId": 1, "itemQty": 10, "coupon": "BANHMI01", "phaseKey": "ev_coupon_banhmi", "claimed": False},
    {"id": 1010, "enabled": False, "type": "pk", "name": "Đại Hội Tỷ Võ Giang Hồ", "level": 50, "gold": 30000000, "itemCat": "Weapon", "itemId": 1, "itemQty": 1, "coupon": "", "phaseKey": "ev_pk_war", "claimed": False},
]


def _atomic_write_text(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8", newline="\n")
    os.replace(tmp, path)


def _atomic_write_json(path: Path, obj: Any) -> None:
    _atomic_write_text(path, json.dumps(obj, ensure_ascii=False, indent=2) + "\n")


def _read_json(path: Path) -> Optional[Any]:
    if not path.is_file():
        return None
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except Exception:
        return None


def make_starter_char(cid: int, name: str, female: bool, clan: int) -> Dict[str, Any]:
    return {
        "version": 2,
        "savedAtUnix": int(time.time()),
        "name": name,
        "female": bool(female),
        "face": 0,
        "hair": 0,
        "outfit": 0,
        "clan": int(clan),
        "clanName": clan_name(int(clan)),
        "classId": 0,
        "grade": 1,
        "level": 1,
        "exp": 0,
        "freePoints": 5,
        "masteryPoints": 0,
        "allocStr": 8,
        "allocDex": 8,
        "allocInt": 8,
        "allocZen": 8,
        "allocCon": 8,
        "hp": 200,
        "mp": 120,
        "externalInjury": 0,
        "internalInjury": 0,
        "elixirBonus": [0] * 50,
        "elixirMaxGrade": [0] * 5,
        "wornLayout": 2,
        "elixirTox": 0,
        "scene": "TruongTruc_Play",
        "x": 165.0,
        "y": 10.0,
        "z": 145.0,
        "rotY": 0.0,
        "respawnScene": "TruongTruc_Play",
        "respawnName": "Thôn Thường Trúc",
        "respawnX": 165.0,
        "respawnZ": 145.0,
        "gold": 10000,
        "bagCapacity": 125,
        "bag": [],
        "worn": [],
        "contribution": 0,
        "bloodPoint": 0,
        "masterPoints": 0,
        "luck": 0,
        "furyVal": 0,
        "furyMode": 0,
        "fameBook": '{"fame":0,"infamy":0,"kills":0}',
        "titleBook": json.dumps({
            "slot": [0] * 100,
            "expiry": [0] * 100,
            "applied": -1,
            "cooldown": 0,
            "display": -1,
            "displayCooldown": 0,
        }),
        "pkRecord": '{"wins":0,"losses":0}',
        "dress": default_dress_state(),
    }


def default_dress_state() -> Dict[str, Any]:
    return {
        "slots": 6,
        "ids": [],
        "show": -1,
        "fabric": 0,
        "abOpen": 0,
        "abState": [0, 0, 0, 0, 0],
        "abStep": [0, 0, 0, 0, 0],
    }


def format_dur_ui(item: Dict[str, Any]) -> str:
    dc = int(item.get("durCur", 0) or 0)
    dm = int(item.get("durMax", 0) or 0)
    if dm <= 0:
        return "Auto"
    if dm == 100:
        return f"{max(0, min(100, dc))}%"
    return f"{(dc + 99) // 100 if dc > 0 else 0}/{(dm + 99) // 100}"


class SaveStore:
    """Loads, edits, backs up, and atomically saves a 9Dragons Switch save directory."""

    def __init__(self) -> None:
        self.root_dir: Optional[Path] = None
        self.saves_dir: Optional[Path] = None

        self.meta_doc: Dict[str, Any] = {}
        self.characters_doc: Dict[str, Any] = {"characters": []}
        self.account_doc: Dict[str, Any] = {}
        self.char_doc: Optional[Dict[str, Any]] = None
        self.fame_doc: Dict[str, Any] = {}
        self.title_doc: Dict[str, Any] = {}
        self.pk_doc: Dict[str, Any] = {}

        self.rates: Dict[str, Any] = dict(DEFAULT_RATES)
        self.events: List[Dict[str, Any]] = []
        self.mail_next_id: int = 1
        self.mails: List[Dict[str, Any]] = []
        self.debug_cfg: Dict[str, Any] = {"verbose": False, "trace_io": False, "nxlink": False, "fps": 60}
        self.backups: List[str] = []

        self.active_char_idx: int = -1
        self.active_char_id: int = 0
        self.char_load_note: str = ""

        self.dirty_char = False
        self.dirty_account = False
        self.dirty_rates = False
        self.dirty_events = False
        self.dirty_mail = False
        self.dirty_debug = False

    def is_loaded(self) -> bool:
        return self.saves_dir is not None and self.saves_dir.is_dir()

    def any_dirty(self) -> bool:
        return any([
            self.dirty_char, self.dirty_account, self.dirty_rates,
            self.dirty_events, self.dirty_mail, self.dirty_debug,
        ])

    @staticmethod
    def resolve_dirs(folder: Path) -> Tuple[Path, Path]:
        folder = folder.resolve()
        if (folder / "characters.json").is_file() or any(folder.glob("char_*.json")):
            return folder.parent, folder
        if (folder / "saves").is_dir():
            return folder, folder / "saves"
        if folder.name.lower() == "saves":
            return folder.parent, folder
        return folder, folder

    def open_folder(self, folder: Path) -> None:
        self.root_dir, self.saves_dir = self.resolve_dirs(folder)
        self.reload_all()

    def reload_all(self) -> None:
        if not self.saves_dir:
            return
        self.meta_doc = _read_json(self.saves_dir / "meta.json") or {
            "nextId": 1, "accountRevision": 1, "account": "offline"
        }
        cdoc = _read_json(self.saves_dir / "characters.json")
        if not isinstance(cdoc, dict) or not isinstance(cdoc.get("characters"), list):
            # Synthesize from char_*.json if characters.json is absent
            chars = []
            for p in sorted(self.saves_dir.glob("char_*.json")):
                stem = p.stem
                if stem[5:].isdigit():
                    cid = int(stem[5:])
                    d = _read_json(p)
                    if isinstance(d, dict):
                        chars.append({
                            "id": cid,
                            "name": d.get("name", f"Char{cid}"),
                            "female": bool(d.get("female", False)),
                            "face": int(d.get("face", 0)),
                            "hair": int(d.get("hair", 0)),
                            "outfit": int(d.get("outfit", 0)),
                            "level": int(d.get("level", 1)),
                            "clan": str(d.get("clan", "0")),
                            "scene": d.get("scene", "TruongTruc_Play"),
                            "revision": 1,
                            "updatedAt": int(d.get("savedAtUnix", 0)),
                        })
            cdoc = {"characters": chars}
        self.characters_doc = cdoc

        adoc = _read_json(self.saves_dir / "account.json")
        if not isinstance(adoc, dict):
            adoc = {"version": 1, "storageSlots": 60, "storageGold": 0, "kimLong": 0, "storage": []}
        self.account_doc = adoc

        r = dict(DEFAULT_RATES)
        rdoc = _read_json(self.saves_dir / "mod_rates.json")
        if isinstance(rdoc, dict):
            r.update(rdoc)
        if float(r.get("gm_clock_speed", 1.0)) <= 0.05:
            r["gm_clock_speed"] = 1.0
        self.rates = r

        edoc = _read_json(self.saves_dir / "admin_events.json")
        if isinstance(edoc, dict) and isinstance(edoc.get("events"), list):
            self.events = [dict(x) for x in edoc["events"] if isinstance(x, dict)]
        else:
            self.events = [dict(x) for x in DEFAULT_EVENTS]

        mdoc = _read_json(self.saves_dir / "admin_mail.json")
        if isinstance(mdoc, dict):
            self.mail_next_id = int(mdoc.get("nextId", 1))
            self.mails = [dict(x) for x in mdoc.get("mails", []) if isinstance(x, dict)]
        else:
            self.mail_next_id = 1
            self.mails = []

        self._load_debug_cfg()
        self.scan_backups()

        chars = self.characters_doc.get("characters", [])
        best_idx = 0
        if len(chars) > 1:
            best_idx = max(range(len(chars)), key=lambda i: int(chars[i].get("updatedAt", 0) or 0))
        if chars:
            self.select_character(best_idx)
        else:
            self.char_doc = None
            self.active_char_idx = -1
            self.active_char_id = 0
            self.char_load_note = TR("Chưa có nhân vật trong thư mục save.", "No characters in save folder.")
            self._parse_nested_books()

        self.dirty_char = self.dirty_account = self.dirty_rates = False
        self.dirty_events = self.dirty_mail = self.dirty_debug = False

    def _load_debug_cfg(self) -> None:
        self.debug_cfg = {"verbose": False, "trace_io": False, "nxlink": False, "fps": 60}
        if not self.root_dir:
            return
        p = self.root_dir / "debug.cfg"
        if not p.is_file():
            return
        try:
            for ln in p.read_text(encoding="utf-8", errors="replace").splitlines():
                ln = ln.strip()
                if not ln or ln.startswith("#") or "=" not in ln:
                    continue
                k, v = ln.split("=", 1)
                iv = int(v.strip())
                if "verbose" in k:
                    self.debug_cfg["verbose"] = iv != 0
                elif "trace_io" in k:
                    self.debug_cfg["trace_io"] = iv != 0
                elif "nxlink" in k:
                    self.debug_cfg["nxlink"] = iv != 0
                elif "fps" in k and iv > 0:
                    self.debug_cfg["fps"] = iv
        except Exception:
            pass

    def _parse_nested_books(self) -> None:
        self.fame_doc = {"fame": 0, "infamy": 0, "kills": 0}
        self.title_doc = {
            "slot": [0] * 100, "expiry": [0] * 100,
            "applied": -1, "cooldown": 0, "display": -1, "displayCooldown": 0,
        }
        self.pk_doc = {"wins": 0, "losses": 0}
        if not self.char_doc:
            return
        for key, target in (("fameBook", "fame_doc"), ("titleBook", "title_doc"), ("pkRecord", "pk_doc")):
            raw = self.char_doc.get(key)
            if isinstance(raw, str) and raw.strip():
                try:
                    parsed = json.loads(raw)
                    if isinstance(parsed, dict):
                        setattr(self, target, parsed)
                except Exception:
                    pass
            elif isinstance(raw, dict):
                setattr(self, target, raw)

    def _sync_nested_books_back(self) -> None:
        if not self.char_doc:
            return
        self.char_doc["fameBook"] = json.dumps(self.fame_doc, ensure_ascii=False, separators=(",", ":"))
        self.char_doc["titleBook"] = json.dumps(self.title_doc, ensure_ascii=False, separators=(",", ":"))
        self.char_doc["pkRecord"] = json.dumps(self.pk_doc, ensure_ascii=False, separators=(",", ":"))

    def get_dress_fabric(self) -> int:
        if not self.char_doc:
            return 0
        dr = self.char_doc.get("dress")
        if isinstance(dr, dict):
            return int(dr.get("fabric", 0) or 0)
        return 0

    def set_dress_fabric(self, val: int) -> None:
        if not self.char_doc:
            return
        dr = self.char_doc.get("dress")
        if not isinstance(dr, dict):
            dr = default_dress_state()
            self.char_doc["dress"] = dr
        dr["fabric"] = max(0, min(999999, int(val)))
        self.dirty_char = True

    def select_character(self, idx: int) -> bool:
        chars = self.characters_doc.get("characters", [])
        if not self.saves_dir or idx < 0 or idx >= len(chars):
            self.char_doc = None
            self.active_char_idx = -1
            self.active_char_id = 0
            self._parse_nested_books()
            return False

        cs = chars[idx]
        cid = int(cs.get("id", 0))
        self.active_char_idx = idx
        self.active_char_id = cid

        cpath = self.saves_dir / f"char_{cid}.json"
        tpath = self.saves_dir / f"char_{cid}.json.tmp"
        doc = _read_json(cpath)
        src_tag = ""
        if not isinstance(doc, dict):
            doc = _read_json(tpath)
            if isinstance(doc, dict):
                src_tag = ".tmp"
        if not isinstance(doc, dict):
            try:
                cl_i = int(str(cs.get("clan", "0")))
            except ValueError:
                cl_i = 0
            doc = make_starter_char(cid, str(cs.get("name", "HiepKhach")), bool(cs.get("female", False)), cl_i)
            self.char_load_note = TR(f"Chưa có char_{cid}.json (dùng mẫu)", f"Missing char_{cid}.json (starter)")
        else:
            bag_n = len(doc.get("bag", []) or [])
            worn_n = len(doc.get("worn", []) or [])
            self.char_load_note = f"char_{cid}.json{src_tag} (Bag:{bag_n} | Worn:{worn_n})"

        self.char_doc = doc
        self._parse_nested_books()
        self.dirty_char = False
        return True

    def create_character(self, name: str, female: bool, clan: int) -> bool:
        if not self.saves_dir or not name.strip():
            return False
        chars = self.characters_doc.setdefault("characters", [])
        cid = int(self.meta_doc.get("nextId", 1))
        self.meta_doc["nextId"] = cid + 1
        now = int(time.time())
        chars.append({
            "id": cid, "name": name.strip(), "female": bool(female),
            "face": 0, "hair": 0, "outfit": 0, "level": 1,
            "clan": str(clan), "scene": "TruongTruc_Play", "revision": 1,
            "createdAt": now, "updatedAt": now, "deletePendingUntil": 0, "pickLook": False,
        })
        doc = make_starter_char(cid, name.strip(), female, clan)
        _atomic_write_json(self.saves_dir / f"char_{cid}.json", doc)
        self.select_character(len(chars) - 1)
        self.dirty_char = True
        return True

    def clone_active_character(self, new_name: str) -> bool:
        if not self.saves_dir or not self.char_doc or not new_name.strip():
            return False
        chars = self.characters_doc.setdefault("characters", [])
        cid = int(self.meta_doc.get("nextId", 1))
        self.meta_doc["nextId"] = cid + 1
        self._sync_nested_books_back()
        clone_doc = json.loads(json.dumps(self.char_doc))
        clone_doc["name"] = new_name.strip()
        _atomic_write_json(self.saves_dir / f"char_{cid}.json", clone_doc)

        src_cs = chars[self.active_char_idx] if 0 <= self.active_char_idx < len(chars) else {}
        cs = json.loads(json.dumps(src_cs))
        cs["id"] = cid
        cs["name"] = new_name.strip()
        cs["updatedAt"] = int(time.time())
        chars.append(cs)
        self.select_character(len(chars) - 1)
        self.dirty_char = True
        return True

    def delete_active_character(self) -> bool:
        if not self.saves_dir or self.active_char_idx < 0:
            return False
        chars = self.characters_doc.get("characters", [])
        if self.active_char_idx >= len(chars):
            return False
        cid = self.active_char_id
        cpath = self.saves_dir / f"char_{cid}.json"
        if cpath.is_file():
            cpath.unlink()
        chars.pop(self.active_char_idx)
        if chars:
            self.select_character(0)
        else:
            self.char_doc = None
            self.active_char_idx = -1
            self.active_char_id = 0
            self._parse_nested_books()
        self.dirty_char = True
        return True

    def scan_backups(self) -> None:
        self.backups = []
        if not self.saves_dir:
            return
        bdir = self.saves_dir / "backups"
        if not bdir.is_dir():
            return
        self.backups = sorted([p.name for p in bdir.iterdir() if p.is_dir()], reverse=True)

    def create_backup(self) -> str:
        if not self.saves_dir:
            return ""
        stamp = time.strftime("bk_%Y%m%d_%H%M%S")
        bdir = self.saves_dir / "backups" / stamp
        bdir.mkdir(parents=True, exist_ok=True)
        for p in self.saves_dir.glob("*.json"):
            shutil.copy2(p, bdir / p.name)
        self.scan_backups()
        return stamp

    def restore_backup(self, name: str) -> bool:
        if not self.saves_dir:
            return False
        bdir = self.saves_dir / "backups" / name
        if not bdir.is_dir():
            return False
        for p in bdir.glob("*.json"):
            shutil.copy2(p, self.saves_dir / p.name)
        self.reload_all()
        return True

    def save_all(self, force: bool = False) -> str:
        if not self.saves_dir:
            return TR("Chưa mở thư mục save.", "No save folder loaded.")
        if not force and not self.any_dirty():
            return TR("Không có thay đổi nào.", "No pending changes.")

        self.create_backup()
        now = int(time.time())

        if (self.dirty_char or force) and self.char_doc is not None and self.active_char_id > 0:
            self._sync_nested_books_back()
            self.char_doc["savedAtUnix"] = now
            _atomic_write_json(self.saves_dir / f"char_{self.active_char_id}.json", self.char_doc)
            chars = self.characters_doc.get("characters", [])
            if 0 <= self.active_char_idx < len(chars):
                cs = chars[self.active_char_idx]
                cs["name"] = self.char_doc.get("name", "HiepKhach")
                cs["female"] = bool(self.char_doc.get("female", False))
                cs["face"] = int(self.char_doc.get("face", 0))
                cs["hair"] = int(self.char_doc.get("hair", 0))
                cs["outfit"] = int(self.char_doc.get("outfit", 0))
                cs["level"] = int(self.char_doc.get("level", 1))
                cs["clan"] = str(self.char_doc.get("clan", 0))
                cs["scene"] = self.char_doc.get("scene", "TruongTruc_Play")
                cs["revision"] = int(cs.get("revision", 1)) + 1
                cs["updatedAt"] = now

        if self.dirty_char or force:
            _atomic_write_json(self.saves_dir / "characters.json", self.characters_doc)
            _atomic_write_json(self.saves_dir / "meta.json", self.meta_doc)

        if self.dirty_account or force:
            self.account_doc["savedAtUnix"] = now
            _atomic_write_json(self.saves_dir / "account.json", self.account_doc)

        if self.dirty_rates or force:
            _atomic_write_json(self.saves_dir / "mod_rates.json", self.rates)

        if self.dirty_events or force:
            _atomic_write_json(self.saves_dir / "admin_events.json", {"events": self.events})

        if self.dirty_mail or force:
            _atomic_write_json(self.saves_dir / "admin_mail.json", {"nextId": self.mail_next_id, "mails": self.mails})

        if (self.dirty_debug or force) and self.root_dir:
            txt = (
                "# 9dragons_nx debug configuration (edited by 9D Save Editor PC)\n"
                f"verbose={1 if self.debug_cfg.get('verbose') else 0}\n"
                f"nxlink={1 if self.debug_cfg.get('nxlink') else 0}\n"
                "skip_boot_test=1\n"
                "force_applet_ok=0\n"
                "selftest_only=0\n"
                f"trace_io={1 if self.debug_cfg.get('trace_io') else 0}\n"
                "log=1\n"
                f"fps={int(self.debug_cfg.get('fps', 60))}\n"
            )
            _atomic_write_text(self.root_dir / "debug.cfg", txt)

        self.dirty_char = self.dirty_account = self.dirty_rates = False
        self.dirty_events = self.dirty_mail = self.dirty_debug = False
        return TR("Đã tự động backup & lưu toàn bộ thay đổi!", "Auto-backed up & saved all changes!")

    def _open_bag_slots(self) -> List[int]:
        if not self.char_doc:
            return []
        bag = self.char_doc.get("bag", []) or []
        used = {int(it.get("slot", -1)) for it in bag if isinstance(it, dict) and int(it.get("qty", 0)) > 0}
        page_open = [True, False, False, False, False]
        for wi in (self.char_doc.get("worn", []) or []):
            if not isinstance(wi, dict):
                continue
            ws = int(wi.get("slot", -1))
            if int(wi.get("qty", 0)) < 1 or not wi.get("category"):
                continue
            if ws == 23: page_open[1] = True
            elif ws == 24: page_open[2] = True
            elif ws == 21: page_open[3] = True
            elif ws == 22: page_open[4] = True
        return [s for s in range(125) if page_open[s // 25] and s not in used]

    def _next_free_slot(self, target_list: str) -> int:
        if target_list == "bag":
            free = self._open_bag_slots()
            return free[0] if free else -2
        root = self.account_doc if target_list == "storage" else self.char_doc
        if not root:
            return -1
        arr = root.get(target_list, []) or []
        used = {int(it.get("slot", -1)) for it in arr if isinstance(it, dict)}
        for s in range(255):
            if s not in used:
                return s
        return -2

    @staticmethod
    def _clean_empty_slots(arr: List[Dict[str, Any]]) -> None:
        arr[:] = [it for it in arr if isinstance(it, dict) and it.get("category") and int(it.get("qty", 0)) > 0]

    def add_item_ex(
        self, target_list: str, cat: str, item_id: int, qty: int = 1, refine: int = 0, rec: int = 0, dur_max: int = 0
    ) -> int:
        if not cat or cat.lower() == "cashshop":
            return -1
        root = self.account_doc if target_list == "storage" else self.char_doc
        if root is None:
            return -1
        arr = root.setdefault(target_list, [])
        self._clean_empty_slots(arr)
        free_slot = self._next_free_slot(target_list)
        if free_slot < 0:
            return free_slot

        arr.append({
            "slot": free_slot,
            "category": cat,
            "id": int(item_id),
            "qty": max(1, int(qty)),
            "rec": max(0, int(rec)),
            "refine": max(0, min(25, int(refine))),
            "extreme": 0,
            "holes": 0,
            "reduction": 0,
            "strCur": 0,
            "strMax": 0,
            "longle": 0,
            "durCur": max(0, int(dur_max)),
            "durMax": max(0, int(dur_max)),
            "gems": [0, 0, 0, 0],
            "gemRec": [0, 0, 0, 0],
            "optState": [0] * 12,
            "optValue": [0] * 12,
            "optGrade": [0] * 12,
            "optLevel": [0] * 12,
            "optRefine": 0,
            "optLock": 0,
            "restoreFlag": 0,
            "optKindP1": 0,
            "expireUtc": 0,
            "expireAt": 0,
            "uid": 0,
            "cbranch": 0,
            "sealSlots": 0,
            "bound": 0,
            "cuuThan": 0,
        })
        if target_list == "storage":
            self.dirty_account = True
        else:
            self.dirty_char = True
        return 0

    def add_set(self, target_list: str, db_set: DbSet, refine: int = 0) -> int:
        if not db_set or not db_set.pieces:
            return -1
        if target_list == "bag":
            if self.char_doc is None:
                return -1
            self._clean_empty_slots(self.char_doc.setdefault("bag", []))
            if len(self._open_bag_slots()) < len(db_set.pieces):
                return -2
        elif target_list == "storage":
            arr = self.account_doc.setdefault("storage", [])
            self._clean_empty_slots(arr)
            used = {int(it.get("slot", -1)) for it in arr if isinstance(it, dict)}
            if sum(1 for s in range(255) if s not in used) < len(db_set.pieces):
                return -2
        else:
            return -1

        for pc in db_set.pieces:
            rc = self.add_item_ex(target_list, pc.category, pc.id, 1, refine, pc.rec, pc.dur_max)
            if rc < 0:
                return rc
        return 0

    def repair_all_items(self, target_list: str) -> int:
        root = self.account_doc if target_list == "storage" else self.char_doc
        if not root:
            return 0
        n = 0
        for it in root.get(target_list, []) or []:
            if not isinstance(it, dict):
                continue
            dm = int(it.get("durMax", 0) or 0)
            if dm <= 100 and dm > 0:
                it["durCur"] = 0
                it["durMax"] = 0
                n += 1
            elif dm > 100:
                it["durCur"] = dm
                n += 1
        if n > 0:
            if target_list == "storage":
                self.dirty_account = True
            else:
                self.dirty_char = True
        return n

    def grant_title(self, title: DbTitle) -> int:
        slots = self.title_doc.setdefault("slot", [0] * 100)
        exp = self.title_doc.setdefault("expiry", [0] * 100)
        need = max(100, title.slot_first + max(1, title.slot_count))
        while len(slots) < need:
            slots.append(0)
        while len(exp) < need:
            exp.append(0)
        for i, v in enumerate(slots):
            if v == title.id:
                return i
        target = -1
        lo = max(0, title.slot_first)
        hi = min(len(slots), lo + max(1, title.slot_count))
        for i in range(lo, hi):
            if int(slots[i]) <= 0:
                target = i
                break
        if target < 0:
            for i in range(len(slots)):
                if int(slots[i]) <= 0:
                    target = i
                    break
        if target < 0:
            target = lo
        slots[target] = title.id
        exp[target] = 0
        self.dirty_char = True
        return target

    def read_log_tail(self, max_lines: int = 200) -> List[str]:
        if not self.root_dir:
            return []
        for cand in (self.root_dir / "logs" / "latest.log", self.root_dir / "latest.log"):
            if cand.is_file():
                try:
                    lines = cand.read_text(encoding="utf-8", errors="replace").splitlines()
                    return lines[-max_lines:]
                except Exception:
                    pass
        return []
