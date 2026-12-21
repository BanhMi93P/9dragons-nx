from typing import List, Optional, Tuple

from PySide6.QtCore import QAbstractListModel, QModelIndex, QSize, Qt
from PySide6.QtGui import QBrush, QColor, QIcon
from PySide6.QtWidgets import (
    QCheckBox, QComboBox, QGridLayout, QDialog, QFrame, QHBoxLayout, QLabel, QLineEdit,
    QListView, QListWidget, QMessageBox, QPushButton, QScrollArea,
    QSpinBox, QSplitter, QVBoxLayout, QWidget,
)

from gamedb import (
    CLAN_MAP, ITEM_CATS, DbItem, DbSet, GameDB, item_in_cat,
    clan_name, fold_vi, gender_label, rarity_css, rarity_name,
)
from lang import TR
from save_model import SaveStore


_BOOK_SKILL_MAP = {
    399: 9000, 420: 9000, 421: 9000, 422: 9000, 423: 9000, 424: 9000, 425: 9000,
    400: 9001, 426: 9001, 427: 9001, 428: 9001, 429: 9001, 430: 9001, 431: 9001,
    401: 9002, 404: 9003, 484: 9004, 402: 9005, 485: 9006, 403: 9009, 405: 9011,
    501: 9014, 502: 9015, 503: 9016, 504: 9017, 505: 9018, 506: 8390, 507: 8391,
    508: 8395, 509: 9020,
    510: 8392, 511: 8393, 512: 8394,
    513: 707,  514: 708,  515: 709,  516: 710,  517: 711,
    518: 712,  519: 713,  520: 714,  521: 715,  522: 716,
    523: 717,  524: 718,
    525: 101,  526: 201,  527: 301,  528: 401,  529: 501,
    530: 701,  531: 702,  532: 703,  533: 704,  534: 705,  535: 706,
}


def _item_status_tag(store: SaveStore, cat: str, item_id: int) -> str:
    cdoc = getattr(store, "char_doc", None)
    if not cdoc:
        return ""
    bag_cnt = sum(max(1, int(x.get("qty", 1) or 1)) for x in (cdoc.get("bag") or []) if isinstance(x, dict) and x.get("category") == cat and int(x.get("id", 0) or 0) == item_id)
    worn_cnt = sum(1 for x in (cdoc.get("worn") or []) if isinstance(x, dict) and x.get("category") == cat and int(x.get("id", 0) or 0) == item_id)
    adoc = getattr(store, "account_doc", None) or {}
    stor_cnt = sum(max(1, int(x.get("qty", 1) or 1)) for x in (adoc.get("storage") or []) if isinstance(x, dict) and x.get("category") == cat and int(x.get("id", 0) or 0) == item_id)
    learned = False
    if cat == "Book":
        sid = _BOOK_SKILL_MAP.get(item_id, 0)
        if sid:
            learned = sid in {int(s) for s in (cdoc.get("skills") or []) if isinstance(s, (int, float))}
    parts = []
    if learned:
        parts.append(TR("Đã học", "Learned"))
    if worn_cnt > 0:
        parts.append(TR("Đang mặc", "Worn"))
    if bag_cnt > 0:
        parts.append(TR(f"Đã có ×{bag_cnt}", f"In bag ×{bag_cnt}"))
    if stor_cnt > 0:
        parts.append(TR(f"Kho ×{stor_cnt}", f"Storage ×{stor_cnt}"))
    return f" ({' • '.join(parts)})" if parts else ""


class CatalogListModel(QAbstractListModel):
    """Virtual list model decoding icons lazily only for visible rows."""

    def __init__(self, db: GameDB, store: SaveStore, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.db = db
        self.store = store
        self.is_set_mode = False
        self.items: List[DbItem] = []
        self.sets: List[DbSet] = []
        self._icon_cache = {}

    def set_items(self, items: List[DbItem]) -> None:
        self.beginResetModel()
        self.is_set_mode = False
        self.items = items
        self.sets = []
        self.endResetModel()

    def set_sets(self, sets: List[DbSet]) -> None:
        self.beginResetModel()
        self.is_set_mode = True
        self.sets = sets
        self.items = []
        self.endResetModel()

    def rowCount(self, parent: QModelIndex = QModelIndex()) -> int:
        if parent.isValid():
            return 0
        return len(self.sets) if self.is_set_mode else len(self.items)

    def _get_icon(self, icon_idx: int, group: int) -> QIcon:
        key = (icon_idx, group)
        ic = self._icon_cache.get(key)
        if ic is None:
            assert self.db.icons is not None
            ic = QIcon(self.db.icons.get(icon_idx, group))
            self._icon_cache[key] = ic
        return ic

    def data(self, index: QModelIndex, role: int = Qt.DisplayRole):
        if not index.isValid():
            return None
        r = index.row()
        if self.is_set_mode:
            if r < 0 or r >= len(self.sets):
                return None
            st = self.sets[r]
            if role == Qt.DisplayRole:
                sub = (
                    f"Set #{st.id} • {len(st.pieces)} {TR('món', 'pcs')} • Lv.{st.req_level} • "
                    f"{gender_label(st.gender)} • {clan_name(st.clan) if st.clan else TR('Mọi phái', 'All Clans')}"
                )
                return f"{st.name}\n{sub}"
            if role == Qt.ForegroundRole:
                return QBrush(QColor(rarity_css(st.color_hex)))
            if role == Qt.DecorationRole:
                return self._get_icon(st.icon_idx, 7)
            return None

        if r < 0 or r >= len(self.items):
            return None
        it = self.items[r]
        if role == Qt.DisplayRole:
            tag_nick = f"[{it.nick}] " if it.nick else ""
            sub = (
                f"{it.sub_vi or it.category} • Lv.{it.req_level} • #{it.id}"
                f" • {gender_label(it.gender)}"
                f"{(' • ' + clan_name(it.clan)) if it.clan else ''}"
                f"{' • [SET]' if it.is_set else ''}"
            )
            return f"{tag_nick}{it.name}{_item_status_tag(self.store, it.category, it.id)}\n{sub}"
        if role == Qt.ForegroundRole:
            st_tag = _item_status_tag(self.store, it.category, it.id)
            return QBrush(QColor("#2EB25C" if st_tag else rarity_css(it.color_hex)))
        if role == Qt.DecorationRole:
            return self._get_icon(it.icon_idx, it.group)
        return None


class ItemCatalogDialog(QDialog):
    """Searchable 7,797-item & 176-resonance-set catalog with quality colors & filters."""

    def __init__(
        self,
        db: GameDB,
        store: SaveStore,
        initial_target: str = "bag",
        initial_cat: int = 0,
        picker_only: bool = False,
        parent: Optional[QWidget] = None,
    ) -> None:
        super().__init__(parent)
        self.db = db
        self.store = store
        self.picker_only = picker_only
        self.picked_result: Optional[Tuple[str, int, int]] = None
        self.cat_idx = initial_cat
        self._filtered_items: List[DbItem] = []
        self._filtered_sets: List[DbSet] = []

        self.setWindowTitle(
            TR("Kho Vật Phẩm & Set Cộng Hưởng", "Item Catalog & Resonance Sets")
        )
        self.resize(1120, 720)

        root = QVBoxLayout(self)
        root.setSpacing(8)

        # Row 1: Category tabs
        cat_bar = QGridLayout()
        cat_bar.setSpacing(4)
        self.cat_btns = []
        per_row = 10
        for idx, (vi, en) in enumerate(ITEM_CATS):
            btn = QPushButton(TR(vi, en))
            btn.setCheckable(True)
            btn.clicked.connect(lambda _chk=False, k=idx: self._set_cat(k))
            cat_bar.addWidget(btn, idx // per_row, idx % per_row)
            self.cat_btns.append(btn)
        root.addLayout(cat_bar)

        # Row 2: Search + Filters + Target
        flt = QHBoxLayout()
        self.search_edit = QLineEdit()
        self.search_edit.setPlaceholderText(
            TR("Tìm tên, biệt hiệu, hiệu ứng, ID...", "Search name, epithet, effect, ID...")
        )
        self.search_edit.textChanged.connect(self._refresh_list)
        flt.addWidget(self.search_edit, 3)

        self.clan_cb = QComboBox()
        self.clan_cb.addItem(TR("Phái: Tất cả", "Clan: All"), 0)
        for cid in range(1, 7):
            vi, en = CLAN_MAP[cid]
            self.clan_cb.addItem(TR(vi, en), cid)
        self.clan_cb.addItem(TR("Mọi phái", "Any Clan"), 7)
        self.clan_cb.currentIndexChanged.connect(self._refresh_list)
        flt.addWidget(self.clan_cb)

        self.gender_cb = QComboBox()
        self.gender_cb.addItem(TR("Giới: Tất cả", "Sex: All"), 0)
        self.gender_cb.addItem(TR("Nam", "Male"), 1)
        self.gender_cb.addItem(TR("Nữ", "Female"), 2)
        self.gender_cb.addItem(TR("Chung", "Unisex"), 3)
        self.gender_cb.currentIndexChanged.connect(self._refresh_list)
        flt.addWidget(self.gender_cb)

        self.rarity_cb = QComboBox()
        self.rarity_cb.addItem(TR("Phẩm chất: Tất cả", "Quality: All"), "__ALL__")
        for hx in ("FF7800", "FFCC00", "FF4CFF", "3B92EB", "87C9F9", "75B93A", "B4B4B4", ""):
            self.rarity_cb.addItem(rarity_name(hx), hx)
        self.rarity_cb.currentIndexChanged.connect(self._refresh_list)
        flt.addWidget(self.rarity_cb)

        self.noicon_cb = QCheckBox(TR("Hiện món không icon", "Show no-icon items"))
        self.noicon_cb.setToolTip(TR(
            "Món không có icon thường không tồn tại trong game: thêm vào save game sẽ bỏ qua.",
            "Items without an icon usually do not exist in the game; the game ignores them."))
        self.noicon_cb.toggled.connect(self._refresh_list)
        flt.addWidget(self.noicon_cb)

        self.target_cb = QComboBox()
        self.target_cb.addItem(TR("Thêm vào: Hành Trang", "Target: Bag"), "bag")
        self.target_cb.addItem(TR("Thêm vào: Kho TK", "Target: Storage"), "storage")
        idx_t = self.target_cb.findData(initial_target)
        if idx_t >= 0:
            self.target_cb.setCurrentIndex(idx_t)
        self.target_cb.setVisible(not self.picker_only)
        flt.addWidget(self.target_cb)

        reset_btn = QPushButton(TR("Đặt lại", "Reset"))
        reset_btn.clicked.connect(self._reset_filters)
        flt.addWidget(reset_btn)
        root.addLayout(flt)

        self.count_lbl = QLabel("")
        self.count_lbl.setStyleSheet("color: #94A0B2; font-size: 12px;")
        root.addWidget(self.count_lbl)

        # Main split: Virtual ListView left | Detail right
        split = QSplitter(Qt.Horizontal)
        self.model = CatalogListModel(self.db, self.store, self)
        self.list_w = QListView()
        self.list_w.setModel(self.model)
        self.list_w.setIconSize(QSize(40, 40))
        self.list_w.setUniformItemSizes(True)
        self.list_w.setSelectionMode(QListView.ExtendedSelection)  # Ctrl/Shift + click, Ctrl+A
        self.list_w.setSpacing(2)
        self.list_w.selectionModel().currentRowChanged.connect(
            lambda cur, _prev: self._on_row_changed(cur.row() if cur.isValid() else -1)
        )
        self.list_w.doubleClicked.connect(lambda _idx: self._add_selected())
        split.addWidget(self.list_w)

        right_card = QFrame()
        right_card.setObjectName("CardPanel")
        rlay = QVBoxLayout(right_card)
        rlay.setContentsMargins(14, 14, 14, 14)

        self.detail_scroll = QScrollArea()
        scroll = self.detail_scroll
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.NoFrame)
        self._new_detail_host()
        rlay.addWidget(scroll, 1)

        act = QHBoxLayout()
        self.qty_lbl = QLabel(TR("SL:", "Qty:"))
        self.qty_spin = QSpinBox()
        self.qty_spin.setRange(1, 9999)
        self.qty_spin.setValue(1)
        self.ref_lbl = QLabel(TR("Cường hóa:", "Refine:"))
        self.ref_spin = QSpinBox()
        self.ref_spin.setRange(0, 25)
        self.ref_spin.setPrefix("+")
        self.add_btn = QPushButton(TR("Thêm Vào Save", "Add To Save"))
        self.add_btn.setObjectName("PrimaryBtn")
        self.add_btn.clicked.connect(self._add_selected)
        act.addWidget(self.qty_lbl)
        act.addWidget(self.qty_spin)
        act.addWidget(self.ref_lbl)
        act.addWidget(self.ref_spin)
        act.addStretch(1)
        act.addWidget(self.add_btn)
        rlay.addLayout(act)

        split.addWidget(right_card)
        split.setSizes([640, 460])
        root.addWidget(split, 1)

        self._set_cat(initial_cat)

    def _current_row(self) -> int:
        idx = self.list_w.currentIndex()
        return idx.row() if idx.isValid() else -1

    def _set_cat(self, idx: int) -> None:
        self.cat_idx = idx
        for i, b in enumerate(self.cat_btns):
            b.setChecked(i == idx)
        self._refresh_list()

    def _reset_filters(self) -> None:
        self.search_edit.clear()
        self.clan_cb.setCurrentIndex(0)
        self.gender_cb.setCurrentIndex(0)
        self.rarity_cb.setCurrentIndex(0)
        self._set_cat(0)

    def _refresh_list(self) -> None:
        q = fold_vi(self.search_edit.text().strip())
        cflt = self.clan_cb.currentData()
        gflt = self.gender_cb.currentData()
        rflt = self.rarity_cb.currentData()

        is_set_tab = (self.cat_idx == 7)
        self.qty_lbl.setVisible(not is_set_tab)
        self.qty_spin.setVisible(not is_set_tab)
        self.ref_lbl.setVisible(not self.picker_only)
        self.ref_spin.setVisible(not self.picker_only)

        if is_set_tab:
            self._filtered_sets = []
            for st in self.db.sets:
                if 1 <= cflt <= 6 and st.clan != cflt:
                    continue
                if cflt == 7 and st.clan != 0:
                    continue
                if gflt == 1 and st.gender != 1:
                    continue
                if gflt == 2 and st.gender != 2:
                    continue
                if gflt == 3 and st.gender not in (0, 3):
                    continue
                if rflt != "__ALL__" and st.color_hex != rflt:
                    continue
                if q:
                    blob = " ".join([
                        st.name, st.bonuses, str(st.id),
                        " ".join(p.label for p in st.pieces),
                    ])
                    if q not in fold_vi(blob):
                        continue
                self._filtered_sets.append(st)

            self.model.set_sets(self._filtered_sets)
            self.count_lbl.setText(
                TR(f"{len(self._filtered_sets)} Bộ Trang Bị có cộng hưởng", f"{len(self._filtered_sets)} Resonance Sets")
            )
            self.add_btn.setText(TR("Thêm Trọn Bộ", "Add Full Set"))
        else:
            self._filtered_items = []
            for it in self.db.items:
                if not item_in_cat(it, self.cat_idx):
                    continue
                if it.icon_idx < 0 and not self.noicon_cb.isChecked() and self.cat_idx != 20:
                    continue
                if 1 <= cflt <= 6 and it.clan != cflt:
                    continue
                if cflt == 7 and it.clan != 0:
                    continue
                if gflt == 1 and it.gender != 1:
                    continue
                if gflt == 2 and it.gender != 2:
                    continue
                if gflt == 3 and it.gender not in (0, 3):
                    continue
                if rflt != "__ALL__" and it.color_hex != rflt:
                    continue
                if q:
                    blob = f"{it.name} {it.nick} {it.sub_vi} {it.opts} {it.set_bonus} {it.id}"
                    if q not in fold_vi(blob):
                        continue
                self._filtered_items.append(it)

            self.model.set_items(self._filtered_items)
            self.count_lbl.setText(
                TR(f"{len(self._filtered_items)} vật phẩm", f"{len(self._filtered_items)} items")
            )
            self.add_btn.setText(
                TR("Chọn Vật Phẩm", "Select Item") if self.picker_only else TR("Thêm Vào Save", "Add To Save")
            )

        if self.model.rowCount() > 0:
            self.list_w.setCurrentIndex(self.model.index(0, 0))
            self._on_row_changed(0)
        else:
            self._on_row_changed(-1)

    def _new_detail_host(self) -> None:
        self.detail_host = QWidget()
        self.detail_lay = QVBoxLayout(self.detail_host)
        self.detail_lay.setAlignment(Qt.AlignTop)
        self.detail_scroll.setWidget(self.detail_host)  # old host (and all nested children) is deleted

    def _clear_detail(self) -> None:
        self._new_detail_host()

    def _on_row_changed(self, row: int) -> None:
        self._clear_detail()
        if row < 0:
            self.detail_lay.addWidget(QLabel(TR("Không có kết quả phù hợp.", "No matching entry.")))
            return
        if self.cat_idx == 7:
            if row < len(self._filtered_sets):
                self._render_set_detail(self._filtered_sets[row])
        else:
            if row < len(self._filtered_items):
                self._render_item_detail(self._filtered_items[row])

    def _render_item_detail(self, it: DbItem) -> None:
        col = rarity_css(it.color_hex)
        hdr = QHBoxLayout()
        ico = QLabel()
        ico.setPixmap(self.db.icon_for(it).scaled(64, 64, Qt.KeepAspectRatio, Qt.SmoothTransformation))
        ico.setFixedSize(68, 68)
        ico.setAlignment(Qt.AlignCenter)
        ico.setStyleSheet(f"border: 2px solid {col}; border-radius: 6px; background: #141922;")
        hdr.addWidget(ico)

        info = QVBoxLayout()
        st_tag = _item_status_tag(self.store, it.category, it.id)
        ttl = QLabel(it.name + st_tag)
        ttl.setWordWrap(True)
        ttl.setStyleSheet(f"color: {'#2EB25C' if st_tag else col}; font-size: 16px; font-weight: 700;")
        info.addWidget(ttl)
        if it.nick:
            nk = QLabel(f"★ {it.nick}")
            nk.setStyleSheet("color: #E8BA5C; font-size: 12px;")
            info.addWidget(nk)
        new_tag = TR(" • [Mới - 9D TP]", " • [New - 9D TP]") if getattr(it, "is_new", False) else ""
        meta = QLabel(
            f"{it.sub_vi or it.category} • #{it.id} ({it.category}) • {rarity_name(it.color_hex)}{new_tag}"
        )
        meta.setStyleSheet("color: #58A6FF; font-size: 12px;")
        info.addWidget(meta)
        req = QLabel(
            f"Lv.{it.req_level} | {gender_label(it.gender)} | "
            f"{clan_name(it.clan) if it.clan else TR('Mọi phái', 'All Clans')}"
        )
        req.setStyleSheet("color: #2EB25C; font-size: 12px;")
        info.addWidget(req)
        hdr.addLayout(info, 1)
        self.detail_lay.addLayout(hdr)

        stats = []
        if it.phys_min or it.phys_max:
            stats.append((TR("Ngoại công", "Phys Atk"), f"{it.phys_min} ~ {it.phys_max}", "#E8BA5C"))
        if it.chi_min or it.chi_max:
            stats.append((TR("Khí công", "Chi Atk"), f"{it.chi_min} ~ {it.chi_max}", "#58A6FF"))
        if it.def_p or it.def_p_max:
            stats.append((TR("Thủ vật lý", "Phys Def"), f"{it.def_p}~{it.def_p_max}" if it.def_p_max > it.def_p else str(it.def_p), "#2EB25C"))
        if it.def_c or it.def_c_max:
            stats.append((TR("Thủ khí công", "Chi Def"), f"{it.def_c}~{it.def_c_max}" if it.def_c_max > it.def_c else str(it.def_c), "#2EB25C"))
        if it.power:
            stats.append((TR("Lực chiến", "Power"), f"+{it.power}", "#EB943E"))
        if it.sockets:
            stats.append((TR("Lỗ khảm", "Sockets"), str(it.sockets), "#F0ECE1"))
        if it.price_buy or it.price_sell:
            stats.append((TR("Giá mua / bán", "Buy / Sell"), f"{it.price_buy:,} / {it.price_sell:,}", "#94A0B2"))

        pm = self.db.preview_for(it.category, it.id)
        if pm is not None:
            mid = QHBoxLayout()
            left_col = QVBoxLayout()
            left_col.setAlignment(Qt.AlignTop)
            for k, v, vc in stats:
                row = QHBoxLayout()
                lk = QLabel(k + ":")
                lk.setStyleSheet("color: #94A0B2;")
                lv = QLabel(v)
                lv.setStyleSheet(f"color: {vc}; font-weight: 600;")
                lv.setAlignment(Qt.AlignRight)
                row.addWidget(lk)
                row.addWidget(lv)
                left_col.addLayout(row)
            mid.addLayout(left_col, 1)
            prev_lbl = QLabel()
            prev_lbl.setPixmap(pm.scaled(144, 192, Qt.KeepAspectRatio, Qt.SmoothTransformation))
            prev_lbl.setFixedSize(148, 196)
            prev_lbl.setAlignment(Qt.AlignCenter)
            prev_lbl.setStyleSheet(f"border: 2px solid {col}; border-radius: 6px; background: #141922;")
            mid.addWidget(prev_lbl, 0, Qt.AlignTop)
            self.detail_lay.addLayout(mid)
        else:
            for k, v, vc in stats:
                row = QHBoxLayout()
                lk = QLabel(k + ":")
                lk.setStyleSheet("color: #94A0B2;")
                lv = QLabel(v)
                lv.setStyleSheet(f"color: {vc}; font-weight: 600;")
                lv.setAlignment(Qt.AlignRight)
                row.addWidget(lk)
                row.addWidget(lv)
                self.detail_lay.addLayout(row)
            if it.category in ("Clothes", "Weapon"):
                nm_lbl = QLabel(TR("(Vật phẩm này không có model 3D riêng trong game)", "(No dedicated 3D model in game)"))
                nm_lbl.setWordWrap(True)
                nm_lbl.setStyleSheet("color: #6B778C; font-style: italic; margin-top: 4px;")
                self.detail_lay.addWidget(nm_lbl)

        if it.opts:
            oh = QLabel(TR("Chỉ số / Hiệu ứng trang bị:", "Item Stats / Effects:"))
            oh.setStyleSheet("color: #E8BA5C; font-weight: 700; margin-top: 6px;")
            self.detail_lay.addWidget(oh)
            for part in it.opts.split("; "):
                if part.strip():
                    pl = QLabel(f"• {part.strip()}")
                    pl.setWordWrap(True)
                    pl.setStyleSheet("color: #2EB25C;")
                    self.detail_lay.addWidget(pl)

        if it.is_set or it.set_bonus:
            sh = QLabel(TR(f"Cộng hưởng Set #{it.set_id}:", f"Set #{it.set_id} Resonance:"))
            sh.setStyleSheet("color: #E8BA5C; font-weight: 700; margin-top: 6px;")
            self.detail_lay.addWidget(sh)
            sb = QLabel(it.set_bonus)
            sb.setWordWrap(True)
            sb.setStyleSheet("color: #2EB25C;")
            self.detail_lay.addWidget(sb)

        if it.desc:
            dh = QLabel(TR("Mô tả:", "Description:"))
            dh.setStyleSheet("color: #58A6FF; font-weight: 700; margin-top: 6px;")
            self.detail_lay.addWidget(dh)
            dl = QLabel(it.desc)
            dl.setWordWrap(True)
            self.detail_lay.addWidget(dl)

    def _render_set_detail(self, st: DbSet) -> None:
        col = rarity_css(st.color_hex)
        hdr = QHBoxLayout()
        assert self.db.icons is not None
        pm = self.db.icons.get(st.icon_idx, 7)
        ico = QLabel()
        ico.setPixmap(pm.scaled(64, 64, Qt.KeepAspectRatio, Qt.SmoothTransformation))
        ico.setFixedSize(68, 68)
        ico.setAlignment(Qt.AlignCenter)
        ico.setStyleSheet(f"border: 2px solid {col}; border-radius: 6px; background: #141922;")
        hdr.addWidget(ico)

        info = QVBoxLayout()
        ttl = QLabel(st.name)
        ttl.setWordWrap(True)
        ttl.setStyleSheet(f"color: {col}; font-size: 16px; font-weight: 700;")
        info.addWidget(ttl)
        meta = QLabel(
            f"Set #{st.id} • {len(st.pieces)} {TR('món', 'pcs')} • Lv.{st.req_level} • {rarity_name(st.color_hex)}"
        )
        meta.setStyleSheet("color: #58A6FF; font-size: 12px;")
        info.addWidget(meta)
        cg = QLabel(f"{gender_label(st.gender)} | {clan_name(st.clan) if st.clan else TR('Mọi phái', 'All Clans')}")
        cg.setStyleSheet("color: #2EB25C; font-size: 12px;")
        info.addWidget(cg)
        hdr.addLayout(info, 1)
        self.detail_lay.addLayout(hdr)

        set_pm = self.db.preview_for_set(st.id)
        pieces_lay = QVBoxLayout()
        pieces_lay.setAlignment(Qt.AlignTop)
        ph = QLabel(TR("Thành phần trong Set (có thể thêm lẻ từng món):", "Pieces in Set:"))
        ph.setStyleSheet("color: #E8BA5C; font-weight: 700; margin-top: 8px;")
        pieces_lay.addWidget(ph)
        for pc in st.pieces:
            dbi = self.db.find_item(pc.category, pc.id)
            row = QHBoxLayout()
            pico = QLabel()
            pico.setPixmap(self.db.icon_for(dbi).scaled(28, 28, Qt.KeepAspectRatio, Qt.SmoothTransformation))
            row.addWidget(pico)
            pl = QLabel(pc.label + (f" (rec {pc.rec})" if pc.rec else ""))
            pl.setStyleSheet(f"color: {col};")
            pl.setWordWrap(True)
            row.addWidget(pl, 1)
            if not self.picker_only:
                one_btn = QPushButton("+1")
                one_btn.setFixedWidth(40)
                one_btn.clicked.connect(lambda _chk=False, piece=pc: self._add_single_piece(piece))
                row.addWidget(one_btn)
            pieces_lay.addLayout(row)

        if set_pm is not None:
            mid = QHBoxLayout()
            mid.addLayout(pieces_lay, 1)
            prev_lbl = QLabel()
            prev_lbl.setPixmap(set_pm.scaled(144, 192, Qt.KeepAspectRatio, Qt.SmoothTransformation))
            prev_lbl.setFixedSize(148, 196)
            prev_lbl.setAlignment(Qt.AlignCenter)
            prev_lbl.setStyleSheet(f"border: 2px solid {col}; border-radius: 6px; background: #141922;")
            mid.addWidget(prev_lbl, 0, Qt.AlignTop)
            self.detail_lay.addLayout(mid)
        else:
            self.detail_lay.addLayout(pieces_lay)

        bh = QLabel(TR("Cộng hưởng trang bị:", "Set Resonance Bonuses:"))
        bh.setStyleSheet("color: #E8BA5C; font-weight: 700; margin-top: 8px;")
        self.detail_lay.addWidget(bh)
        for tier in st.bonuses.split(" | "):
            if tier.strip():
                tl = QLabel("• " + tier.strip())
                tl.setWordWrap(True)
                tl.setStyleSheet("color: #2EB25C;")
                self.detail_lay.addWidget(tl)

    def _add_single_piece(self, pc) -> None:
        tgt = str(self.target_cb.currentData() or "bag")
        rc = self.store.add_item_ex(tgt, pc.category, pc.id, 1, self.ref_spin.value(), pc.rec, pc.dur_max)
        if rc == -2:
            QMessageBox.warning(self, TR("Đầy túi", "Full"), TR("Không đủ ô trống!", "Not enough free slots!"))
        elif rc == 0:
            QMessageBox.information(self, TR("Thành công", "Added"), TR(f"Đã thêm: {pc.label}", f"Added: {pc.label}"))

    def _add_selected(self) -> None:
        row = self._current_row()
        if row < 0:
            return
        tgt = str(self.target_cb.currentData() or "bag")
        ref = self.ref_spin.value()
        rows = sorted({i.row() for i in self.list_w.selectionModel().selectedRows()}) or [row]

        if len(rows) > 1 and not self.picker_only:
            ok = 0
            full = False
            for r in rows:
                if self.cat_idx == 7:
                    if r >= len(self._filtered_sets):
                        continue
                    rc = self.store.add_set(tgt, self._filtered_sets[r], refine=ref)
                else:
                    if r >= len(self._filtered_items):
                        continue
                    it = self._filtered_items[r]
                    rc = self.store.add_item_ex(tgt, it.category, it.id, self.qty_spin.value(), refine=ref)
                if rc == 0:
                    ok += 1
                elif rc == -2:
                    full = True
                    break
            msg = TR(f"Đã thêm {ok}/{len(rows)} mục đã chọn.", f"Added {ok}/{len(rows)} selected entries.")
            if full:
                msg += "\n" + TR("Dừng lại vì hết ô trống!", "Stopped: no free slots left!")
            QMessageBox.information(self, TR("Thêm nhiều", "Add Multiple"), msg)
            if ok > 0:
                self.accept()
            return

        if self.cat_idx == 7:
            if row >= len(self._filtered_sets):
                return
            st = self._filtered_sets[row]
            if self.picker_only:
                QMessageBox.information(
                    self, TR("Thông báo", "Info"),
                    TR("Vui lòng chọn từng món khi đính kèm thư/sự kiện.", "Please select an individual item for mail/event attachment."),
                )
                return
            rc = self.store.add_set(tgt, st, refine=ref)
            if rc == -2:
                QMessageBox.warning(
                    self, TR("Không đủ chỗ", "Not Enough Slots"),
                    TR(f"Cần ít nhất {len(st.pieces)} ô trống trong túi/kho!", f"Need at least {len(st.pieces)} free slots!"),
                )
            elif rc == 0:
                QMessageBox.information(
                    self, TR("Đã thêm Set", "Set Added"),
                    TR(f"Đã thêm trọn bộ {st.name} ({len(st.pieces)} món)!", f"Added full set {st.name} ({len(st.pieces)} pcs)!"),
                )
                self.accept()
        else:
            if row >= len(self._filtered_items):
                return
            it = self._filtered_items[row]
            qty = self.qty_spin.value()
            if self.picker_only:
                self.picked_result = (it.category, it.id, qty)
                self.accept()
                return
            rc = self.store.add_item_ex(tgt, it.category, it.id, qty, refine=ref)
            if rc == -2:
                QMessageBox.warning(
                    self, TR("Túi đồ đầy", "Container Full"),
                    TR("Túi đồ đã đầy! Hãy gắn thêm balo hoặc chọn Thêm vào Kho TK.", "Container is full! Equip a bag or add to Storage."),
                )
            elif rc == 0:
                QMessageBox.information(
                    self, TR("Đã thêm", "Added"),
                    TR(f"Đã thêm {it.name} (x{qty})!", f"Added {it.name} (x{qty})!"),
                )
                self.accept()


class TitleCatalogDialog(QDialog):
    """Searchable 656-title browser & granter."""

    def __init__(self, db: GameDB, store: SaveStore, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.db = db
        self.store = store
        self._matches = []
        self.setWindowTitle(TR("Kho Danh Hiệu (656 loại)", "Title Catalog (656)"))
        self.resize(780, 560)

        lay = QVBoxLayout(self)
        top = QHBoxLayout()
        self.search = QLineEdit()
        self.search.setPlaceholderText(TR("Tìm danh hiệu hoặc hiệu ứng...", "Search title or effect..."))
        self.search.textChanged.connect(self._refresh)
        top.addWidget(self.search, 1)

        self.clan_cb = QComboBox()
        self.clan_cb.addItem(TR("Phái: Tất cả", "Clan: All"), 0)
        for cid in range(1, 7):
            vi, en = CLAN_MAP[cid]
            self.clan_cb.addItem(TR(vi, en), cid)
        self.clan_cb.addItem(TR("Chung / Khác", "Common / Other"), 7)
        self.clan_cb.currentIndexChanged.connect(self._refresh)
        top.addWidget(self.clan_cb)
        lay.addLayout(top)

        self.list_w = QListWidget()
        self.list_w.itemDoubleClicked.connect(lambda _it: self._grant())
        lay.addWidget(self.list_w, 1)

        foot = QHBoxLayout()
        foot.addStretch(1)
        gbtn = QPushButton(TR("Ban & Gắn Danh Hiệu Đang Chọn", "Grant & Equip Selected"))
        gbtn.setObjectName("PrimaryBtn")
        gbtn.clicked.connect(self._grant)
        foot.addWidget(gbtn)
        lay.addLayout(foot)
        self._refresh()

    def _refresh(self) -> None:
        self.list_w.clear()
        q = fold_vi(self.search.text().strip())
        cflt = self.clan_cb.currentData()
        self._matches = []
        for t in self.db.titles:
            if 1 <= cflt <= 6 and t.clan != cflt:
                continue
            if cflt == 7 and 1 <= t.clan <= 6:
                continue
            if q and q not in fold_vi(f"{t.id} {t.name} {t.eff}"):
                continue
            self._matches.append(t)
            sub = t.eff or clan_name(t.clan)
            self.list_w.addItem(f"#{t.id}  {t.name}  —  {sub}")
        if self.list_w.count() > 0:
            self.list_w.setCurrentRow(0)

    def _grant(self) -> None:
        r = self.list_w.currentRow()
        if r < 0 or r >= len(self._matches):
            return
        t = self._matches[r]
        slot = self.store.grant_title(t)
        self.store.title_doc["applied"] = slot
        self.store.title_doc["display"] = slot
        self.store.dirty_char = True
        QMessageBox.information(self, TR("Thành công", "Granted"), TR(f"Đã ban & gắn: {t.name}", f"Granted & equipped: {t.name}"))
        self.accept()


class MapPickerDialog(QDialog):
    """Map teleport picker dialog."""

    def __init__(self, db: GameDB, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.db = db
        self.picked_map = None
        self.setWindowTitle(TR("Chọn Bản Đồ Dịch Chuyển", "Select Teleport Map"))
        self.resize(520, 500)

        lay = QVBoxLayout(self)
        self.lw = QListWidget()
        for m in db.maps:
            self.lw.addItem(f"{m.name}   ({m.scene})   [{m.x}, {m.z}]")
        self.lw.itemDoubleClicked.connect(lambda _it: self._pick())
        lay.addWidget(self.lw, 1)

        btn = QPushButton(TR("Dịch Chuyển Tới Map Này", "Teleport Here"))
        btn.setObjectName("PrimaryBtn")
        btn.clicked.connect(self._pick)
        lay.addWidget(btn)
        if self.lw.count() > 0:
            self.lw.setCurrentRow(0)

    def _pick(self) -> None:
        r = self.lw.currentRow()
        if 0 <= r < len(self.db.maps):
            self.picked_map = self.db.maps[r]
            self.accept()
