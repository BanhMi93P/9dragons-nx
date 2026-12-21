import os
import struct
import sys
import unicodedata
import zlib
from collections import OrderedDict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Tuple

from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QImage, QPainter, QPixmap

from lang import TR


RARITY_INFO = {
    "FF7800": ("#FF7800", "Cam (Thần Binh)", "Orange (Mythic)"),
    "FFCC00": ("#FFCC00", "Vàng (Truyền Thuyết)", "Gold (Legendary)"),
    "FF4CFF": ("#FF4CFF", "Tím (Linh Bảo)", "Purple (Epic)"),
    "3B92EB": ("#3B92EB", "Lam Đậm (Kỳ Bảo)", "Deep Blue (Rare+)"),
    "87C9F9": ("#87C9F9", "Lam Nhạt (Hiếm)", "Light Blue (Rare)"),
    "75B93A": ("#75B93A", "Lục (Tinh Phẩm)", "Green (Uncommon)"),
    "B4B4B4": ("#B4B4B4", "Xám (Thường)", "Gray (Common)"),
    "":       ("#F0ECE1", "Trắng (Cơ Bản)", "White (Standard)"),
}

ITEM_CATS = [
    ("Tất Cả", "All"),
    ("Vũ Khí", "Weapon"),
    ("Áo", "Coat"),
    ("Quần", "Pants"),
    ("Đai", "Bracers"),
    ("Giày", "Boots"),
    ("Phụ Kiện", "Accessory"),
    ("Set Trang Bị", "Gear Sets"),
    ("Ngoại Trang", "Costumes"),
    ("Item", "Item"),
    ("Công Cụ", "Tools"),
    ("Bí Kíp", "Manuals"),
    ("Đan Dược", "Elixirs"),
    ("Đá Khảm", "Gems"),
    ("Linh Dược", "Potions"),
    ("Nhiệm Vụ", "Quest Items"),
    ("Nguyên Liệu", "Materials"),
    ("Túi Đeo", "Bags"),
    ("Vật Phẩm Mới", "New Items"),
    ("Skill Đặc Biệt", "Special Skills"),
    ("Linh Thú & Đồ Giám", "Pets & Gallery"),
]

# idx >= 11 are filtered by DB category (idx 7 = virtual Gear Sets tab)
CAT_BY_IDX = {11: "book", 12: "elixir", 13: "socket", 14: "potion", 15: "quest", 16: "resource"}


def item_in_cat(it, idx: int) -> bool:
    if idx <= 0:
        return True
    if idx <= 10:
        return it.group == idx
    if idx == 17:
        return it.sub_vi.startswith("Túi Đeo")
    if idx == 18:
        return getattr(it, "is_new", False)
    if idx == 19:
        return it.category.lower() == "book" and (
            (399 <= it.id <= 405) or (420 <= it.id <= 431) or (501 <= it.id <= 535) or it.id in (484, 485)
        )
    if idx == 20:
        cl = it.category.lower()
        return (cl == "potion" and it.id == 451) or (cl == "resource" and it.id == 2529) or (cl == "life" and it.id == 102)
    return it.category.lower() == CAT_BY_IDX.get(idx, "")

CLAN_MAP = {
    0: ("Lãng Nhân", "Vagabond"),
    1: ("Cái Bang", "The League of Beggars"),
    2: ("Bí Cung", "Sacred Flower"),
    3: ("Thiếu Lâm", "Shaolin"),
    4: ("Lục Lâm", "Brotherhood of Thieves"),
    5: ("Võ Đang", "Wu-Tang"),
    6: ("Ma Giáo", "Heavenly Demon"),
}

CLASS_IDS_BY_CLAN = {
    6: [
        (0, "Chưa chọn (0)", "None (0)"),
        (1, "Huyết Chiến Ma (1)", "Blood Demon (1)"),
        (2, "Huyết Ma (2)", "Blood Sutra (2)"),
        (3, "Cuồng Bạo Ma (3)", "Berserk Demon (3)"),
        (4, "Quỷ Hồn Ma (4)", "Phantom Demon (4)"),
    ],
}
DEFAULT_CLASS_IDS = [
    (0, "Chưa chọn (0)", "None (0)"),
    (1, "Chiến đấu (1)", "Warrior (1)"),
    (2, "Chữa trị (2)", "Healer (2)"),
    (3, "Hoàn hảo (3)", "Hybrid (3)"),
    (4, "Khí công (4)", "Chi Kung (4)"),
    (7, "Chú thuật (7)", "Spellcaster (7)"),
    (8, "Ngoại công (8)", "External (8)"),
]


def fold_vi(s: str) -> str:
    if not s:
        return ""
    s = s.replace("đ", "d").replace("Đ", "d")
    nfd = unicodedata.normalize("NFD", s)
    return "".join(ch for ch in nfd if unicodedata.category(ch) != "Mn").lower()


def resolve_data_dir() -> Path:
    candidates = []
    if getattr(sys, "frozen", False):
        meipass = getattr(sys, "_MEIPASS", None)
        if meipass:
            candidates.append(Path(meipass) / "data")
        candidates.append(Path(sys.executable).resolve().parent / "data")
    here = Path(__file__).resolve().parent
    candidates.append(here / "data")
    candidates.append(here.parent / "savemod_nx" / "romfs")
    for p in candidates:
        if (p / "items_vi.tsv").is_file():
            return p
    return candidates[0]


def rarity_css(color_hex: str) -> str:
    return RARITY_INFO.get(color_hex.upper(), RARITY_INFO[""])[0] if color_hex else "#F0ECE1"


def rarity_name(color_hex: str) -> str:
    info = RARITY_INFO.get((color_hex or "").upper(), RARITY_INFO[""])
    return info[2] if TR("a", "b") == "b" else info[1]


def clan_name(clan: int) -> str:
    vi, en = CLAN_MAP.get(clan, ("Khác", "Other"))
    return TR(vi, en)


def class_name(clan: int, class_id: int) -> str:
    opts = CLASS_IDS_BY_CLAN.get(clan, DEFAULT_CLASS_IDS)
    for cid, vi, en in opts:
        if cid == class_id:
            return TR(vi, en)
    return TR(f"Chức trách #{class_id}", f"Role #{class_id}")


def gender_label(g: int) -> str:
    if g == 1:
        return TR("Nam", "Male")
    if g == 2:
        return TR("Nữ", "Female")
    if g == 3:
        return TR("Nam / Nữ", "Male / Female")
    return TR("Chung", "Any")


def worn_slot_name(slot: int) -> str:
    slots = {
        0: ("Áo", "Coat"),
        1: ("Quần", "Pants"),
        2: ("Đai / Bao tay", "Bracers"),
        3: ("Giày", "Boots"),
        4: ("Mũ / Nón", "Headgear"),
        5: ("Ngoại trang / Hồ lô", "Costume / Gourd"),
        6: ("Trang sức", "Accessory"),
        7: ("Túi / Balo", "Bag / Pouch"),
        8: ("Ngoại trang", "Costume"),
        9: ("Vũ khí chính", "Main Weapon"),
        10: ("Vũ khí phụ", "Sub Weapon"),
        21: ("Balo trang 4", "Bag Pack #4"),
        22: ("Balo trang 5", "Bag Pack #5"),
        23: ("Balo trang 2", "Bag Pack #2"),
        24: ("Balo trang 3", "Bag Pack #3"),
    }
    if slot in slots:
        vi, en = slots[slot]
        return TR(vi, en)
    return f"Slot {slot}"


@dataclass
class DbItem:
    category: str
    id: int
    group: int
    is_set: bool
    req_level: int
    icon_idx: int
    phys_min: int
    phys_max: int
    chi_min: int
    chi_max: int
    def_p: int
    def_p_max: int
    def_c: int
    def_c_max: int
    power: int
    sockets: int
    set_id: int
    price_buy: int
    price_sell: int
    cash_price: int
    sub_vi: str
    name: str
    set_bonus: str
    desc: str
    gender: int
    clan: int
    opts: str
    color_hex: str
    nick: str
    is_new: bool = False


@dataclass
class DbSetPiece:
    category: str
    id: int
    rec: int
    dur_max: int
    label: str


@dataclass
class DbSet:
    id: int
    name: str
    color_hex: str
    req_level: int
    gender: int
    clan: int
    icon_idx: int
    pieces: List[DbSetPiece] = field(default_factory=list)
    bonuses: str = ""


@dataclass
class DbRecMeta:
    category: str
    id: int
    rec: int
    name: str
    nick: str
    color_hex: str
    set_id: int


@dataclass
class DbTitle:
    id: int
    slot_first: int
    slot_count: int
    clan: int
    name: str
    eff: str


@dataclass
class DbFameTier:
    tier: int
    fame_need: int
    fame_vi: str
    infamy_need: int
    infamy_vi: str


@dataclass
class DbMap:
    scene: str
    name: str
    x: int
    z: int


class IconPack:
    """Lazy QPixmap loader over NDIC icons.bin (48x48 RGB565 zlib)."""

    def __init__(self, bin_path: Path) -> None:
        self._fp = None
        self._tbl: List[Tuple[int, int]] = []
        self._w = 48
        self._h = 48
        self._cache: Dict[int, QPixmap] = {}
        self._fallbacks: Dict[int, QPixmap] = {}
        if bin_path.is_file():
            try:
                fp = open(bin_path, "rb")
                hdr = fp.read(12)
                if len(hdr) == 12 and hdr[:4] == b"NDIC":
                    cnt, w, h = struct.unpack("<IHH", hdr[4:12])
                    raw_tbl = fp.read(cnt * 8)
                    if len(raw_tbl) == cnt * 8:
                        self._fp = fp
                        self._w = w
                        self._h = h
                        self._tbl = [
                            struct.unpack_from("<II", raw_tbl, i * 8) for i in range(cnt)
                        ]
                        return
                fp.close()
            except Exception:
                pass

    def get(self, icon_idx: int, group: int = 0) -> QPixmap:
        if 0 <= icon_idx < len(self._tbl) and self._fp is not None:
            px = self._cache.get(icon_idx)
            if px is not None:
                return px
            off, csz = self._tbl[icon_idx]
            try:
                self._fp.seek(off)
                raw = zlib.decompress(self._fp.read(csz))
                rgb = bytearray(self._w * self._h * 3)
                j = 0
                for i in range(0, len(raw), 2):
                    v = raw[i] | (raw[i + 1] << 8)
                    rgb[j] = ((v >> 11) & 0x1F) * 255 // 31
                    rgb[j + 1] = ((v >> 5) & 0x3F) * 255 // 63
                    rgb[j + 2] = (v & 0x1F) * 255 // 31
                    j += 3
                img = QImage(bytes(rgb), self._w, self._h, self._w * 3, QImage.Format_RGB888)
                px = QPixmap.fromImage(img.copy())
                self._cache[icon_idx] = px
                return px
            except Exception:
                pass
        return self.fallback(group)

    def fallback(self, group: int) -> QPixmap:
        px = self._fallbacks.get(group)
        if px is not None:
            return px
        tags = {
            1: ("#582424", "VK"),
            2: ("#264262", "ÁO"),
            3: ("#2A4A56", "QN"),
            4: ("#4A3A5C", "ĐAI"),
            5: ("#38445C", "GY"),
            6: ("#544222", "PK"),
            7: ("#583456", "SET"),
            8: ("#4E2C58", "NT"),
            9: ("#224E38", "VP"),
            10: ("#3E3E48", "CC"),
        }
        col, txt = tags.get(group, ("#283040", "?"))
        pm = QPixmap(48, 48)
        pm.fill(QColor(col))
        p = QPainter(pm)
        p.setPen(QColor("#E8BA5C"))
        p.drawText(pm.rect(), Qt.AlignCenter, txt)
        p.end()
        self._fallbacks[group] = pm
        return pm


class PreviewPack:
    """Lazy LRU QPixmap loader over NDPV v1 previews.bin (144x192 RGB565 zlib)."""

    CACHE_CAP = 64

    def __init__(self, bin_path: Path) -> None:
        self._fp = None
        self._tbl: List[Tuple[int, int]] = []
        self._map: Dict[Tuple[int, int], int] = {}
        self._w = 144
        self._h = 192
        self._cache: "OrderedDict[int, QPixmap]" = OrderedDict()
        if bin_path.is_file():
            try:
                fp = open(bin_path, "rb")
                hdr = fp.read(16)
                if len(hdr) == 16 and hdr[:4] == b"NDPV":
                    cnt, mcnt, w, h = struct.unpack("<IIHH", hdr[4:16])
                    raw_tbl = fp.read(cnt * 8)
                    raw_map = fp.read(mcnt * 8)
                    if cnt > 0 and len(raw_tbl) == cnt * 8 and len(raw_map) == mcnt * 8:
                        self._fp = fp
                        self._w = w
                        self._h = h
                        self._tbl = [
                            struct.unpack_from("<II", raw_tbl, i * 8) for i in range(cnt)
                        ]
                        kmap: Dict[Tuple[int, int], int] = {}
                        for i in range(mcnt):
                            kind, _pad, img_idx, item_id = struct.unpack_from("<BBHi", raw_map, i * 8)
                            kmap[(kind, item_id)] = img_idx
                        self._map = kmap
                        return
                fp.close()
            except Exception:
                pass

    def _get_idx(self, img_idx: int) -> Optional[QPixmap]:
        if not (0 <= img_idx < len(self._tbl)) or self._fp is None:
            return None
        px = self._cache.get(img_idx)
        if px is not None:
            self._cache.move_to_end(img_idx)
            return px
        off, csz = self._tbl[img_idx]
        try:
            self._fp.seek(off)
            raw = zlib.decompress(self._fp.read(csz))
            if len(raw) != self._w * self._h * 2:
                return None
            img = QImage(raw, self._w, self._h, self._w * 2, QImage.Format_RGB16)
            if img.isNull():
                return None
            px = QPixmap.fromImage(img.copy())
            self._cache[img_idx] = px
            while len(self._cache) > self.CACHE_CAP:
                self._cache.popitem(last=False)
            return px
        except Exception:
            return None

    def get_item(self, cat: str, item_id: int) -> Optional[QPixmap]:
        if item_id <= 0 or not self._map:
            return None
        low = (cat or "").lower()
        if low == "weapon":
            kind = 1
        elif low in ("clothes", "cloth"):
            kind = 2
        else:
            return None
        idx = self._map.get((kind, item_id))
        return self._get_idx(idx) if idx is not None else None

    def get_set(self, set_id: int) -> Optional[QPixmap]:
        if set_id <= 0 or not self._map:
            return None
        idx = self._map.get((3, set_id))
        return self._get_idx(idx) if idx is not None else None


class GameDB:
    def __init__(self, data_dir: Optional[Path] = None) -> None:
        self.data_dir = data_dir or resolve_data_dir()
        self.items: List[DbItem] = []
        self._item_map: Dict[Tuple[str, int], DbItem] = {}
        self.sets: List[DbSet] = []
        self._set_map: Dict[int, DbSet] = {}
        self.rec_map: Dict[Tuple[str, int, int], DbRecMeta] = {}
        self.titles: List[DbTitle] = []
        self._title_map: Dict[int, DbTitle] = {}
        self.fame_tiers: List[DbFameTier] = []
        self.maps: List[DbMap] = []
        self.icons: Optional[IconPack] = None
        self.previews: Optional[PreviewPack] = None
        self.load()

    def load(self) -> None:
        self.icons = IconPack(self.data_dir / "icons.bin")
        self.previews = PreviewPack(self.data_dir / "previews.bin")
        self._load_items()
        self._load_sets()
        self._load_rec_meta()
        self._load_titles()
        self._load_fame()
        self._load_maps()

    @staticmethod
    def _int(s: str) -> int:
        try:
            return int(s) if s else 0
        except ValueError:
            return 0

    def _load_items(self) -> None:
        p = self.data_dir / "items_vi.tsv"
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) < 22:
                    continue
                while len(c) < 30:
                    c.append("")
                it = DbItem(
                    category=c[0],
                    id=self._int(c[1]),
                    group=self._int(c[2]),
                    is_set=self._int(c[3]) != 0,
                    req_level=self._int(c[4]),
                    icon_idx=self._int(c[5]) if c[5] else -1,
                    phys_min=self._int(c[6]),
                    phys_max=self._int(c[7]),
                    chi_min=self._int(c[8]),
                    chi_max=self._int(c[9]),
                    def_p=self._int(c[10]),
                    def_p_max=self._int(c[11]),
                    def_c=self._int(c[12]),
                    def_c_max=self._int(c[13]),
                    power=self._int(c[14]),
                    sockets=self._int(c[15]),
                    set_id=self._int(c[16]),
                    price_buy=self._int(c[17]),
                    price_sell=self._int(c[18]),
                    cash_price=self._int(c[19]),
                    sub_vi=c[20],
                    name=c[21],
                    set_bonus=c[22],
                    desc=c[23],
                    gender=self._int(c[24]),
                    clan=self._int(c[25]),
                    opts=c[26],
                    color_hex=c[27].upper(),
                    nick=c[28],
                    is_new=self._int(c[29]) != 0,
                )
                self.items.append(it)
                self._item_map[(it.category.lower(), it.id)] = it

    def _load_sets(self) -> None:
        p = self.data_dir / "sets_vi.tsv"
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) < 10:
                    continue
                pieces: List[DbSetPiece] = []
                specs = [x for x in c[7].split(";") if x]
                lbls = [x for x in c[8].split(";") if x]
                for idx, sp in enumerate(specs):
                    parts = sp.split(":")
                    if len(parts) >= 2:
                        pieces.append(
                            DbSetPiece(
                                category=parts[0],
                                id=self._int(parts[1]),
                                rec=self._int(parts[2]) if len(parts) > 2 else 0,
                                dur_max=self._int(parts[3]) if len(parts) > 3 else 0,
                                label=lbls[idx] if idx < len(lbls) else sp,
                            )
                        )
                st = DbSet(
                    id=self._int(c[0]),
                    name=c[1],
                    color_hex=c[2].upper(),
                    req_level=self._int(c[3]),
                    gender=self._int(c[4]),
                    clan=self._int(c[5]),
                    icon_idx=self._int(c[6]) if c[6] else -1,
                    pieces=pieces,
                    bonuses=c[9],
                )
                self.sets.append(st)
                self._set_map[st.id] = st

    def _load_rec_meta(self) -> None:
        p = self.data_dir / "rec_meta.tsv"
        if not p.is_file():
            alt = Path(__file__).resolve().parent / "data" / "rec_meta.tsv"
            if alt.is_file():
                p = alt
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) >= 7:
                    rm = DbRecMeta(
                        category=c[0],
                        id=self._int(c[1]),
                        rec=self._int(c[2]),
                        name=c[3],
                        nick=c[4],
                        color_hex=c[5].upper(),
                        set_id=self._int(c[6]),
                    )
                    self.rec_map[(rm.category.lower(), rm.id, rm.rec)] = rm

    def _load_titles(self) -> None:
        p = self.data_dir / "titles_vi.tsv"
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) >= 6:
                    t = DbTitle(
                        id=self._int(c[0]),
                        slot_first=self._int(c[1]),
                        slot_count=self._int(c[2]),
                        clan=self._int(c[3]),
                        name=c[4],
                        eff=c[5],
                    )
                    self.titles.append(t)
                    self._title_map[t.id] = t

    def _load_fame(self) -> None:
        p = self.data_dir / "fame_vi.tsv"
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) >= 5:
                    self.fame_tiers.append(
                        DbFameTier(
                            tier=self._int(c[0]),
                            fame_need=self._int(c[1]),
                            fame_vi=c[2],
                            infamy_need=self._int(c[3]),
                            infamy_vi=c[4],
                        )
                    )

    def _load_maps(self) -> None:
        p = self.data_dir / "maps_vi.tsv"
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) >= 4:
                    self.maps.append(DbMap(scene=c[0], name=c[1], x=self._int(c[2]), z=self._int(c[3])))

    @staticmethod
    def _alias_cats(cat: str) -> List[str]:
        low = (cat or "").lower()
        res = [low]
        aliases = {
            "cloth": "clothes",
            "clothes": "cloth",
            "cash": "cashshop",
            "costume": "cashshop",
            "consumable": "consuming",
            "consuming": "consumable",
            "material": "resource",
            "resource": "material",
        }
        if low in aliases:
            res.append(aliases[low])
        return res

    def find_item(self, cat: str, item_id: int) -> Optional[DbItem]:
        for c in self._alias_cats(cat):
            it = self._item_map.get((c, item_id))
            if it is not None:
                return it
        return None

    def find_set(self, set_id: int) -> Optional[DbSet]:
        return self._set_map.get(set_id)

    def find_title(self, title_id: int) -> Optional[DbTitle]:
        return self._title_map.get(title_id)

    def fame_tier_name(self, val: int) -> str:
        res = TR("Vô Danh (Cấp 0)", "Nameless (Tier 0)")
        for ft in self.fame_tiers:
            if val >= ft.fame_need:
                res = ft.fame_vi
        return res

    def infamy_tier_name(self, val: int) -> str:
        res = TR("Trong Sạch (Cấp 0)", "Pure (Tier 0)")
        for ft in self.fame_tiers:
            if val >= ft.infamy_need:
                res = ft.infamy_vi
        return res

    def resolve_item_display(self, cat: str, item_id: int, rec: int = 0) -> Tuple[Optional[DbItem], str, str, str, int]:
        """Return (db_item, display_name, nick, color_hex, set_id)."""
        db = self.find_item(cat, item_id)
        name = db.name if db else f"{cat} #{item_id}"
        nick = db.nick if db else ""
        color_hex = db.color_hex if db else ""
        set_id = db.set_id if db else 0
        if rec > 0:
            for c in self._alias_cats(cat):
                rm = self.rec_map.get((c, item_id, rec))
                if rm is not None:
                    if rm.name:
                        name = rm.name
                    if rm.nick:
                        nick = rm.nick
                    if rm.color_hex:
                        color_hex = rm.color_hex
                    if rm.set_id > 0:
                        set_id = rm.set_id
                    break
        return db, name, nick, color_hex, set_id

    def icon_for(self, db: Optional[DbItem]) -> QPixmap:
        assert self.icons is not None
        if db is None:
            return self.icons.fallback(0)
        return self.icons.get(db.icon_idx, db.group)

    def preview_for(self, cat: str, item_id: int) -> Optional[QPixmap]:
        if self.previews is None:
            return None
        return self.previews.get_item(cat, item_id)

    def preview_for_set(self, set_id: int) -> Optional[QPixmap]:
        if self.previews is None:
            return None
        return self.previews.get_set(set_id)
