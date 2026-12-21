import json
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

from PySide6.QtCore import Qt, QSize
from PySide6.QtGui import QAction, QBrush, QColor, QDragEnterEvent, QDropEvent, QIcon, QKeySequence, QShortcut
from PySide6.QtWidgets import (
    QAbstractItemView, QCheckBox, QComboBox, QDialog, QDoubleSpinBox,
    QFileDialog, QFormLayout, QFrame, QGridLayout, QGroupBox, QHBoxLayout,
    QHeaderView, QInputDialog, QLabel, QLineEdit, QListWidget, QMainWindow,
    QMessageBox, QPlainTextEdit, QPushButton, QScrollArea, QSpinBox,
    QSplitter, QStatusBar, QTabWidget, QTableWidget, QTableWidgetItem,
    QVBoxLayout, QWidget,
)

from gamedb import (
    CLAN_MAP, CLASS_IDS_BY_CLAN, DEFAULT_CLASS_IDS, GameDB, clan_name,
    fold_vi, rarity_css, rarity_name, worn_slot_name,
)
from lang import LANG, TR
from save_model import DEFAULT_RATES, SaveStore, format_dur_ui
from ui_catalog import ItemCatalogDialog, MapPickerDialog, TitleCatalogDialog


QSS_DARK = """
QMainWindow, QDialog {
    background-color: #0D1117;
    color: #F0ECE1;
    font-family: "Segoe UI", "Roboto", sans-serif;
    font-size: 13px;
}
QWidget {
    color: #F0ECE1;
}
QFrame#HeaderBar {
    background-color: #131922;
    border-bottom: 2px solid #E8BA5C;
}
QFrame#CardPanel, QGroupBox {
    background-color: #161B24;
    border: 1px solid #384458;
    border-radius: 6px;
}
QGroupBox {
    margin-top: 10px;
    padding-top: 14px;
    font-weight: 700;
    color: #E8BA5C;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 10px;
    padding: 0 6px;
}
QTabWidget::pane {
    border: 1px solid #384458;
    background-color: #11161F;
    border-radius: 4px;
}
QTabBar::tab {
    background-color: #1D2430;
    color: #94A0B2;
    padding: 8px 16px;
    margin-right: 3px;
    border-top-left-radius: 5px;
    border-top-right-radius: 5px;
    font-weight: 600;
}
QTabBar::tab:selected {
    background-color: #E8BA5C;
    color: #0D1117;
}
QPushButton {
    background-color: #1D2430;
    color: #F0ECE1;
    border: 1px solid #384458;
    border-radius: 4px;
    padding: 6px 12px;
    font-weight: 600;
}
QPushButton:hover {
    border-color: #E8BA5C;
    background-color: #243042;
}
QPushButton:checked {
    background-color: #E8BA5C;
    color: #0D1117;
    border-color: #E8BA5C;
}
QPushButton#PrimaryBtn {
    background-color: #225834;
    border-color: #2EB25C;
    color: #E8BA5C;
}
QPushButton#PrimaryBtn:hover {
    background-color: #2A6E41;
}
QPushButton#SaveDirtyBtn {
    background-color: #E8BA5C;
    color: #0D1117;
    border-color: #FFD97D;
}
QPushButton#DangerBtn {
    background-color: #5C2222;
    border-color: #E04848;
    color: #F0ECE1;
}
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit {
    background-color: #1D2430;
    border: 1px solid #384458;
    border-radius: 4px;
    padding: 5px 8px;
    color: #F0ECE1;
    selection-background-color: #2A4365;
}
QTableWidget, QListWidget {
    background-color: #131820;
    alternate-background-color: #171E28;
    border: 1px solid #384458;
    gridline-color: #252E3D;
    selection-background-color: #22334A;
}
QHeaderView::section {
    background-color: #1D2430;
    color: #E8BA5C;
    border: 1px solid #2A3446;
    padding: 5px;
    font-weight: 700;
}
QStatusBar {
    background-color: #131922;
    border-top: 1px solid #384458;
    color: #94A0B2;
}
"""


class MailComposeDialog(QDialog):
    def __init__(self, db: GameDB, store: SaveStore, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.db = db
        self.store = store
        self.attach_cat = ""
        self.attach_id = 0
        self.setWindowTitle(TR("Soạn & Gửi Thư Hệ Thống", "Compose System Gift Mail"))
        self.resize(500, 380)

        lay = QVBoxLayout(self)
        form = QFormLayout()

        self.to_cb = QComboBox()
        self.to_cb.addItem(TR("Tất Cả Nhân Vật (0)", "All Characters (0)"), 0)
        if store.active_char_id > 0 and store.char_doc:
            nm = store.char_doc.get("name", "")
            self.to_cb.addItem(f"{nm} (ID #{store.active_char_id})", store.active_char_id)
        form.addRow(TR("Người nhận:", "Recipient:"), self.to_cb)

        self.subj_ed = QLineEdit(TR("Quà Tặng Từ Admin", "Gift From Admin"))
        form.addRow(TR("Tiêu đề:", "Subject:"), self.subj_ed)

        self.body_ed = QLineEdit(TR("Chúc đại hiệp hành tẩu giang hồ vui vẻ!", "Have a great journey!"))
        form.addRow(TR("Nội dung:", "Body:"), self.body_ed)

        self.gold_sp = QSpinBox()
        self.gold_sp.setRange(0, 2_000_000_000)
        self.gold_sp.setSingleStep(500000)
        form.addRow(TR("Đính kèm Bạc:", "Silver:"), self.gold_sp)

        arow = QHBoxLayout()
        self.item_lbl = QLabel(TR("Chưa chọn vật phẩm", "No item attached"))
        pick_btn = QPushButton(TR("Chọn Quà...", "Pick Item..."))
        pick_btn.clicked.connect(self._pick_item)
        arow.addWidget(self.item_lbl, 1)
        arow.addWidget(pick_btn)
        form.addRow(TR("Vật phẩm:", "Item:"), arow)

        self.qty_sp = QSpinBox()
        self.qty_sp.setRange(1, 9999)
        form.addRow(TR("Số lượng:", "Quantity:"), self.qty_sp)
        lay.addLayout(form)

        send_btn = QPushButton(TR("Gửi Thư Vào Save", "Send Mail"))
        send_btn.setObjectName("PrimaryBtn")
        send_btn.clicked.connect(self._send)
        lay.addWidget(send_btn)

    def _pick_item(self) -> None:
        dlg = ItemCatalogDialog(self.db, self.store, picker_only=True, parent=self)
        if dlg.exec() == QDialog.Accepted and dlg.picked_result:
            cat, iid, qty = dlg.picked_result
            self.attach_cat = cat
            self.attach_id = iid
            self.qty_sp.setValue(qty)
            dbi = self.db.find_item(cat, iid)
            self.item_lbl.setText(f"{dbi.name if dbi else cat} (#{iid})")

    def _send(self) -> None:
        import time
        mid = self.store.mail_next_id
        self.store.mail_next_id += 1
        self.store.mails.append({
            "id": mid,
            "toChar": int(self.to_cb.currentData()),
            "fromChar": 0,
            "sentAt": int(time.time()),
            "readAt": 0,
            "fromName": "Admin Bánh Mì",
            "subject": self.subj_ed.text().strip() or TR("Quà Admin", "Admin Gift"),
            "body": self.body_ed.text().strip() or TR("Chúc vui vẻ!", "Enjoy!"),
            "gold": int(self.gold_sp.value()),
            "itemCat": self.attach_cat,
            "itemId": int(self.attach_id),
            "itemQty": int(self.qty_sp.value()) if self.attach_id > 0 else 0,
            "claimed": False,
        })
        self.store.dirty_mail = True
        self.accept()


class MainWindow(QMainWindow):
    def __init__(self, db: GameDB, store: SaveStore, auto_open: bool = True) -> None:
        super().__init__()
        self.db = db
        self.store = store
        self._reloading = False
        self._item_subtab = "bag"
        self._inv_row_indices: List[int] = []

        self.setAcceptDrops(True)
        self.resize(1340, 820)
        self._build_ui()
        self._bind_shortcuts()

        # Auto-open last folder or bundled workspace saves if present (unless already loaded)
        if auto_open and not self.store.is_loaded():
            candidates = []
            if LANG.last_dir:
                candidates.append(Path(LANG.last_dir))
            ws_saves = Path(__file__).resolve().parents[2] / "output" / "9dragons_nx" / "logs" / "saves"
            if ws_saves.is_dir():
                candidates.append(ws_saves)
            for c in candidates:
                if c.is_dir():
                    self.load_folder(c)
                    break
        self._refresh_all()

    def _bind_shortcuts(self) -> None:
        QShortcut(QKeySequence("Ctrl+S"), self, self._on_save)
        QShortcut(QKeySequence("Ctrl+O"), self, self._on_open_folder)
        QShortcut(QKeySequence("F5"), self, self._on_reload)

    def dragEnterEvent(self, event: QDragEnterEvent) -> None:
        if event.mimeData().hasUrls():
            for u in event.mimeData().urls():
                if Path(u.toLocalFile()).is_dir():
                    event.acceptProposedAction()
                    return

    def dropEvent(self, event: QDropEvent) -> None:
        for u in event.mimeData().urls():
            p = Path(u.toLocalFile())
            if p.is_dir():
                self.load_folder(p)
                break

    def _build_ui(self) -> None:
        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(0)

        # Header Bar
        hdr = QFrame()
        hdr.setObjectName("HeaderBar")
        hl = QHBoxLayout(hdr)
        hl.setContentsMargins(12, 8, 12, 8)
        hl.setSpacing(8)

        self.title_lbl = QLabel("9DRAGONS SAVE EDITOR PC")
        self.title_lbl.setStyleSheet("color: #E8BA5C; font-size: 16px; font-weight: 800;")
        hl.addWidget(self.title_lbl)

        self.open_btn = QPushButton()
        self.open_btn.clicked.connect(self._on_open_folder)
        hl.addWidget(self.open_btn)

        self.path_lbl = QLabel()
        self.path_lbl.setStyleSheet("color: #94A0B2; max-width: 300px;")
        hl.addWidget(self.path_lbl)

        hl.addStretch(1)

        self.char_cb = QComboBox()
        self.char_cb.setMinimumWidth(210)
        self.char_cb.currentIndexChanged.connect(self._on_char_combo_changed)
        hl.addWidget(self.char_cb)

        self.new_char_btn = QPushButton()
        self.new_char_btn.clicked.connect(self._on_new_char)
        hl.addWidget(self.new_char_btn)

        self.clone_char_btn = QPushButton()
        self.clone_char_btn.clicked.connect(self._on_clone_char)
        hl.addWidget(self.clone_char_btn)

        self.del_char_btn = QPushButton()
        self.del_char_btn.setObjectName("DangerBtn")
        self.del_char_btn.clicked.connect(self._on_del_char)
        hl.addWidget(self.del_char_btn)

        self.reload_btn = QPushButton()
        self.reload_btn.clicked.connect(self._on_reload)
        hl.addWidget(self.reload_btn)

        self.save_btn = QPushButton()
        self.save_btn.clicked.connect(self._on_save)
        hl.addWidget(self.save_btn)

        self.lang_btn = QPushButton()
        self.lang_btn.clicked.connect(self._on_toggle_lang)
        hl.addWidget(self.lang_btn)

        root.addWidget(hdr)

        # Tabs
        self.tabs = QTabWidget()
        self.tab_char = self._build_tab_char()
        self.tab_titles = self._build_tab_titles()
        self.tab_items = self._build_tab_items()
        self.tab_server = self._build_tab_server()
        self.tab_admin = self._build_tab_admin()
        self.tab_events = self._build_tab_events()
        self.tab_system = self._build_tab_system()

        self.tabs.addTab(self.tab_char, "")
        self.tabs.addTab(self.tab_titles, "")
        self.tabs.addTab(self.tab_items, "")
        self.tabs.addTab(self.tab_server, "")
        self.tabs.addTab(self.tab_admin, "")
        self.tabs.addTab(self.tab_events, "")
        self.tabs.addTab(self.tab_system, "")
        root.addWidget(self.tabs, 1)

        self.setStatusBar(QStatusBar())
        self._apply_lang_texts()

    def _spin(self, lo: int, hi: int, step: int = 1) -> QSpinBox:
        s = QSpinBox()
        s.setRange(lo, hi)
        s.setSingleStep(step)
        return s

    # ---------------- Tab 0: Character ----------------
    def _build_tab_char(self) -> QWidget:
        scr = QScrollArea()
        scr.setWidgetResizable(True)
        scr.setFrameShape(QFrame.NoFrame)
        w = QWidget()
        grid = QGridLayout(w)
        grid.setSpacing(12)
        grid.setContentsMargins(14, 14, 14, 14)

        self.gb_identity = QGroupBox()
        fl1 = QFormLayout(self.gb_identity)
        self.c_name = QLineEdit()
        self.c_name.textEdited.connect(lambda txt: self._set_char("name", txt))
        self.c_gender = QComboBox()
        self.c_gender.currentIndexChanged.connect(lambda _i: self._set_char("female", bool(self.c_gender.currentData())))
        self.c_clan = QComboBox()
        self.c_clan.currentIndexChanged.connect(self._on_clan_changed)
        self.c_class = QComboBox()
        self.c_class.currentIndexChanged.connect(lambda _i: self._set_char("classId", int(self.c_class.currentData() or 0)))
        self.c_grade = self._spin(0, 2)
        self.c_grade.valueChanged.connect(lambda v: self._set_char("grade", v))
        self.c_level = self._spin(1, 300)
        self.c_level.valueChanged.connect(lambda v: self._set_char("level", v))
        self.c_exp = QDoubleSpinBox()
        self.c_exp.setDecimals(0)
        self.c_exp.setRange(0, 9e15)
        self.c_exp.valueChanged.connect(lambda v: self._set_char("exp", int(v)))
        self.c_gold = QDoubleSpinBox()
        self.c_gold.setDecimals(0)
        self.c_gold.setRange(0, 2_000_000_000)
        self.c_gold.setSingleStep(100000)
        self.c_gold.valueChanged.connect(lambda v: self._set_char("gold", int(v)))
        self.c_contrib = self._spin(0, 999_999_999, 100)
        self.c_contrib.valueChanged.connect(lambda v: self._set_char("contribution", v))
        self.c_blood = self._spin(0, 999_999_999, 100)
        self.c_blood.valueChanged.connect(lambda v: self._set_char("bloodPoint", v))
        self.c_fabric = self._spin(0, 999_999, 100)
        self.c_fabric.valueChanged.connect(self._set_dress_fabric)

        fl1.addRow(TR("Tên nhân vật:", "Name:"), self.c_name)
        fl1.addRow(TR("Giới tính:", "Gender:"), self.c_gender)
        fl1.addRow(TR("Môn phái:", "Clan:"), self.c_clan)
        fl1.addRow(TR("Chức trách:", "Class Role:"), self.c_class)
        fl1.addRow(TR("Bậc chức vị:", "Grade:"), self.c_grade)
        fl1.addRow(TR("Cấp độ (Level):", "Level:"), self.c_level)
        fl1.addRow(TR("Kinh nghiệm (EXP):", "EXP:"), self.c_exp)
        fl1.addRow(TR("Bạc (Gold):", "Silver:"), self.c_gold)
        fl1.addRow(TR("Đóng góp môn phái:", "Contribution:"), self.c_contrib)
        fl1.addRow(TR("Huyết điểm:", "Blood Point:"), self.c_blood)
        fl1.addRow(TR("Vải Đồ Giám:", "Dress Fabric:"), self.c_fabric)

        self.gb_stats = QGroupBox()
        fl2 = QFormLayout(self.gb_stats)
        self.c_str = self._spin(0, 99999)
        self.c_dex = self._spin(0, 99999)
        self.c_int = self._spin(0, 99999)
        self.c_zen = self._spin(0, 99999)
        self.c_con = self._spin(0, 99999)
        self.c_free = self._spin(0, 999999)
        self.c_mastery = self._spin(0, 999999)
        self.c_hp = self._spin(1, 99_999_999, 500)
        self.c_mp = self._spin(0, 99_999_999, 500)
        self.c_fury_val = self._spin(0, 10000, 500)
        self.c_fury_mode = self._spin(0, 3)

        self.c_str.valueChanged.connect(lambda v: self._set_char("allocStr", v))
        self.c_dex.valueChanged.connect(lambda v: self._set_char("allocDex", v))
        self.c_int.valueChanged.connect(lambda v: self._set_char("allocInt", v))
        self.c_zen.valueChanged.connect(lambda v: self._set_char("allocZen", v))
        self.c_con.valueChanged.connect(lambda v: self._set_char("allocCon", v))
        self.c_free.valueChanged.connect(lambda v: self._set_char("freePoints", v))
        self.c_mastery.valueChanged.connect(lambda v: self._set_char("masteryPoints", v))
        self.c_hp.valueChanged.connect(lambda v: self._set_char("hp", v))
        self.c_mp.valueChanged.connect(lambda v: self._set_char("mp", v))
        self.c_fury_val.valueChanged.connect(lambda v: self._set_char("furyVal", v))
        self.c_fury_mode.valueChanged.connect(lambda v: self._set_char("furyMode", v))

        fl2.addRow(TR("Cân lực (Str):", "Strength:"), self.c_str)
        fl2.addRow(TR("Mẫn tiệp (Dex):", "Agility:"), self.c_dex)
        fl2.addRow(TR("Trí tuệ (Int):", "Wisdom:"), self.c_int)
        fl2.addRow(TR("Chân khí (Zen):", "Essence:"), self.c_zen)
        fl2.addRow(TR("Sinh lực (Con):", "Constitution:"), self.c_con)
        fl2.addRow(TR("Điểm tiềm năng dư:", "Free Points:"), self.c_free)
        fl2.addRow(TR("Điểm thành tựu:", "Mastery Points:"), self.c_mastery)
        fl2.addRow("HP / Sinh mệnh:", self.c_hp)
        fl2.addRow("MP / Nội công:", self.c_mp)
        fl2.addRow(TR("Thanh Nộ (0..10000):", "Fury (0..10000):"), self.c_fury_val)
        fl2.addRow(TR("Trạng thái Nộ (0/1):", "Fury Mode:"), self.c_fury_mode)

        self.gb_world = QGroupBox()
        fl3 = QFormLayout(self.gb_world)
        self.c_inj_lbl = QLabel()
        self.heal_btn = QPushButton(TR("Chữa Nội/Ngoại Thương & Tẩy Độc", "Heal All Injuries & Detox"))
        self.heal_btn.setObjectName("PrimaryBtn")
        self.heal_btn.clicked.connect(self._on_heal_all)
        self.c_scene = QLineEdit()
        self.c_scene.textEdited.connect(lambda v: self._set_char("scene", v))
        self.c_x = QDoubleSpinBox()
        self.c_x.setRange(-2000, 2000)
        self.c_x.valueChanged.connect(lambda v: self._set_char("x", v))
        self.c_z = QDoubleSpinBox()
        self.c_z.setRange(-2000, 2000)
        self.c_z.valueChanged.connect(lambda v: self._set_char("z", v))
        self.pick_map_btn = QPushButton(TR("Chọn Bản Đồ Dịch Chuyển...", "Pick Teleport Map..."))
        self.pick_map_btn.clicked.connect(self._on_pick_map)
        self.c_bagcap = self._spin(25, 250, 25)
        self.c_bagcap.valueChanged.connect(lambda v: self._set_char("bagCapacity", v))

        self.a_kimlong = QDoubleSpinBox()
        self.a_kimlong.setDecimals(0)
        self.a_kimlong.setRange(0, 2_000_000_000)
        self.a_kimlong.valueChanged.connect(lambda v: self._set_acc("kimLong", int(v)))
        self.a_sgold = QDoubleSpinBox()
        self.a_sgold.setDecimals(0)
        self.a_sgold.setRange(0, 2_000_000_000)
        self.a_sgold.valueChanged.connect(lambda v: self._set_acc("storageGold", int(v)))
        self.a_sslots = self._spin(20, 240, 10)
        self.a_sslots.valueChanged.connect(lambda v: self._set_acc("storageSlots", v))

        fl3.addRow(TR("Thương tích / Độc tố:", "Injuries / Tox:"), self.c_inj_lbl)
        fl3.addRow("", self.heal_btn)
        fl3.addRow("Scene:", self.c_scene)
        pos_row = QHBoxLayout()
        pos_row.addWidget(QLabel("X:"))
        pos_row.addWidget(self.c_x)
        pos_row.addWidget(QLabel("Z:"))
        pos_row.addWidget(self.c_z)
        fl3.addRow(TR("Tọa độ (X / Z):", "Coordinates:"), pos_row)
        fl3.addRow("", self.pick_map_btn)
        fl3.addRow(TR("Số ô Hành Trang:", "Bag Capacity:"), self.c_bagcap)
        fl3.addRow(TR("Kim Long TK:", "Account Kim Long:"), self.a_kimlong)
        fl3.addRow(TR("Bạc Kho TK:", "Storage Silver:"), self.a_sgold)
        fl3.addRow(TR("Số ô Kho TK:", "Storage Slots:"), self.a_sslots)

        grid.addWidget(self.gb_identity, 0, 0)
        grid.addWidget(self.gb_stats, 0, 1)
        grid.addWidget(self.gb_world, 1, 0, 1, 2)
        scr.setWidget(w)
        return scr

    # ---------------- Tab 1: Titles & Fame ----------------
    def _build_tab_titles(self) -> QWidget:
        w = QWidget()
        lay = QVBoxLayout(w)
        lay.setContentsMargins(14, 14, 14, 14)

        top = QGroupBox(TR("Thiện Danh / Ác Danh / PK", "Fame / Infamy / PK"))
        gl = QGridLayout(top)
        self.t_fame = QDoubleSpinBox()
        self.t_fame.setDecimals(0)
        self.t_fame.setRange(0, 999_999_999)
        self.t_fame.setSingleStep(10000)
        self.t_fame.valueChanged.connect(self._on_fame_changed)
        self.t_fame_tier = QLabel()
        self.t_infamy = QDoubleSpinBox()
        self.t_infamy.setDecimals(0)
        self.t_infamy.setRange(0, 999_999_999)
        self.t_infamy.setSingleStep(1000)
        self.t_infamy.valueChanged.connect(self._on_infamy_changed)
        self.t_infamy_tier = QLabel()
        self.t_wins = self._spin(0, 999_999)
        self.t_wins.valueChanged.connect(lambda v: self._set_pk("wins", v))
        self.t_losses = self._spin(0, 999_999)
        self.t_losses.valueChanged.connect(lambda v: self._set_pk("losses", v))

        clr_inf = QPushButton(TR("Rửa Ác Danh -> 0", "Clear Infamy"))
        clr_inf.clicked.connect(lambda: self.t_infamy.setValue(0))
        clr_cd = QPushButton(TR("Xóa Cooldown Đổi Danh Hiệu", "Clear Title Cooldown"))
        clr_cd.clicked.connect(self._on_clear_title_cd)

        gl.addWidget(QLabel(TR("Thiện Danh (Fame):", "Fame:")), 0, 0)
        gl.addWidget(self.t_fame, 0, 1)
        gl.addWidget(self.t_fame_tier, 0, 2)
        gl.addWidget(QLabel(TR("Ác Danh (Infamy):", "Infamy:")), 1, 0)
        gl.addWidget(self.t_infamy, 1, 1)
        gl.addWidget(self.t_infamy_tier, 1, 2)
        gl.addWidget(clr_inf, 1, 3)
        gl.addWidget(QLabel(TR("PK Thắng / Thua:", "PK Wins / Losses:")), 2, 0)
        pk_row = QHBoxLayout()
        pk_row.addWidget(self.t_wins)
        pk_row.addWidget(self.t_losses)
        gl.addLayout(pk_row, 2, 1)
        gl.addWidget(clr_cd, 2, 2, 1, 2)
        lay.addWidget(top)

        bar = QHBoxLayout()
        self.grant_title_btn = QPushButton(TR("+ Ban Danh Hiệu (656 loại)...", "+ Grant Title (656)..."))
        self.grant_title_btn.setObjectName("PrimaryBtn")
        self.grant_title_btn.clicked.connect(self._on_grant_title)
        self.equip_title_btn = QPushButton(TR("Kích Hoạt & Hiển Thị", "Activate & Display"))
        self.equip_title_btn.clicked.connect(self._on_equip_title)
        self.rem_title_btn = QPushButton(TR("Gỡ Danh Hiệu", "Remove Title"))
        self.rem_title_btn.setObjectName("DangerBtn")
        self.rem_title_btn.clicked.connect(self._on_remove_title)
        bar.addWidget(self.grant_title_btn)
        bar.addWidget(self.equip_title_btn)
        bar.addWidget(self.rem_title_btn)
        bar.addStretch(1)
        lay.addLayout(bar)

        self.title_tbl = QTableWidget(0, 5)
        self.title_tbl.setHorizontalHeaderLabels(["Slot", "ID", TR("Danh Hiệu", "Title"), TR("Hiệu Ứng", "Effect"), TR("Trạng Thái", "Status")])
        self.title_tbl.horizontalHeader().setSectionResizeMode(3, QHeaderView.Stretch)
        self.title_tbl.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.title_tbl.setEditTriggers(QAbstractItemView.NoEditTriggers)
        lay.addWidget(self.title_tbl, 1)
        return w

    # ---------------- Tab 2: Inventory & Sets ----------------
    def _build_tab_items(self) -> QWidget:
        w = QWidget()
        lay = QVBoxLayout(w)
        lay.setContentsMargins(14, 14, 14, 14)

        top = QHBoxLayout()
        self.inv_sub_btns = {}
        for key, lbl in (("bag", TR("Hành Trang", "Bag")), ("worn", TR("Đang Mặc", "Worn")), ("storage", TR("Kho TK", "Storage"))):
            b = QPushButton(lbl)
            b.setCheckable(True)
            b.clicked.connect(lambda _chk=False, k=key: self._set_item_subtab(k))
            top.addWidget(b)
            self.inv_sub_btns[key] = b

        self.inv_search = QLineEdit()
        self.inv_search.setPlaceholderText(TR("Lọc đồ đang có theo tên, phẩm chất, ID...", "Filter owned items..."))
        self.inv_search.textChanged.connect(self._refresh_tab_items)
        top.addWidget(self.inv_search, 1)

        add_item_btn = QPushButton(TR("+ Thêm Vật Phẩm...", "+ Add Item..."))
        add_item_btn.setObjectName("PrimaryBtn")
        add_item_btn.clicked.connect(lambda: self._open_catalog(0))
        add_set_btn = QPushButton(TR("+ Thêm Set Cộng Hưởng...", "+ Add Gear Set..."))
        add_set_btn.setObjectName("PrimaryBtn")
        add_set_btn.clicked.connect(lambda: self._open_catalog(7))
        rep_all_btn = QPushButton(TR("Sửa Bền Tất Cả", "Repair All"))
        rep_all_btn.clicked.connect(self._on_repair_all)
        top.addWidget(add_item_btn)
        top.addWidget(add_set_btn)
        top.addWidget(rep_all_btn)
        lay.addLayout(top)

        split = QSplitter(Qt.Horizontal)
        self.inv_tbl = QTableWidget(0, 7)
        self.inv_tbl.setIconSize(QSize(32, 32))
        self.inv_tbl.setHorizontalHeaderLabels([
            TR("Ô", "Slot"), TR("Tên Vật Phẩm (Phẩm Chất)", "Item Name (Quality)"),
            TR("Loại", "Type"), "SL", "+CH", TR("Lỗ", "Sock"), TR("Độ Bền", "Dur"),
        ])
        self.inv_tbl.horizontalHeader().setSectionResizeMode(1, QHeaderView.Stretch)
        self.inv_tbl.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.inv_tbl.setSelectionMode(QAbstractItemView.ExtendedSelection)  # Ctrl/Shift, Ctrl+A
        self.inv_tbl.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.inv_tbl.currentCellChanged.connect(lambda r, *_a: self._on_inv_selected(r))
        split.addWidget(self.inv_tbl)

        right = QFrame()
        right.setObjectName("CardPanel")
        rlay = QVBoxLayout(right)
        rlay.setContentsMargins(12, 12, 12, 12)

        self.ed_header = QHBoxLayout()
        self.ed_ico = QLabel()
        self.ed_ico.setFixedSize(64, 64)
        self.ed_ico.setAlignment(Qt.AlignCenter)
        self.ed_title = QLabel(TR("Chọn một vật phẩm", "Select an item"))
        self.ed_title.setWordWrap(True)
        self.ed_sub = QLabel("")
        self.ed_sub.setWordWrap(True)
        ti = QVBoxLayout()
        ti.addWidget(self.ed_title)
        ti.addWidget(self.ed_sub)
        self.ed_header.addWidget(self.ed_ico)
        self.ed_header.addLayout(ti, 1)
        rlay.addLayout(self.ed_header)

        desc_row = QHBoxLayout()
        self.ed_desc = QPlainTextEdit()
        self.ed_desc.setReadOnly(True)
        self.ed_desc.setMaximumHeight(170)
        desc_row.addWidget(self.ed_desc, 1)
        self.ed_prev = QLabel()
        self.ed_prev.setFixedSize(128, 170)
        self.ed_prev.setAlignment(Qt.AlignCenter)
        self.ed_prev.setVisible(False)
        desc_row.addWidget(self.ed_prev, 0, Qt.AlignTop)
        rlay.addLayout(desc_row)

        ef = QFormLayout()
        self.ed_qty = self._spin(1, 9999)
        self.ed_ref = self._spin(0, 25)
        self.ed_ext = self._spin(0, 5)
        self.ed_holes = self._spin(0, 4)
        self.ed_rec = self._spin(0, 999999)
        self.ed_cuuthan = QCheckBox(TR("Trang bị Cửu Thần", "9God Blessed"))
        self.ed_bound = QCheckBox(TR("Khóa giao dịch (Bound)", "Bound"))

        for sp, k in ((self.ed_qty, "qty"), (self.ed_ref, "refine"), (self.ed_ext, "extreme"), (self.ed_holes, "holes"), (self.ed_rec, "rec")):
            sp.valueChanged.connect(lambda v, key=k: self._edit_cur_item(key, v))
        self.ed_cuuthan.toggled.connect(lambda v: self._edit_cur_item("cuuThan", 1 if v else 0))
        self.ed_bound.toggled.connect(lambda v: self._edit_cur_item("bound", 1 if v else 0))

        ef.addRow(TR("Số lượng:", "Quantity:"), self.ed_qty)
        ef.addRow(TR("Cường hóa (+0..+25):", "Refine (+0..+25):"), self.ed_ref)
        ef.addRow(TR("Cực hạn (Extreme 0..5):", "Extreme (0..5):"), self.ed_ext)
        ef.addRow(TR("Lỗ khảm ngọc (0..4):", "Socket Holes:"), self.ed_holes)
        ef.addRow(TR("Rec ID (Biến thể Set):", "Rec ID:"), self.ed_rec)
        ef.addRow("", self.ed_cuuthan)
        ef.addRow("", self.ed_bound)
        rlay.addLayout(ef)

        btns = QHBoxLayout()
        sel_all = QPushButton(TR("Chọn Tất Cả", "Select All"))
        sel_all.clicked.connect(self.inv_tbl.selectAll)
        btns.addWidget(sel_all)
        rep1 = QPushButton(TR("Sửa Bền", "Repair"))
        rep1.clicked.connect(self._on_repair_cur_item)
        self.move_btn = QPushButton(TR("Chuyển Kho ↔ Túi", "Move Bag ↔ Storage"))
        self.move_btn.clicked.connect(self._on_move_cur_item)
        del1 = QPushButton(TR("Xóa Đồ Đã Chọn", "Delete Selected"))
        del1.setObjectName("DangerBtn")
        del1.clicked.connect(self._on_delete_cur_item)
        btns.addWidget(rep1)
        btns.addWidget(self.move_btn)
        btns.addWidget(del1)
        rlay.addLayout(btns)
        rlay.addStretch(1)

        split.addWidget(right)
        split.setSizes([780, 440])
        lay.addWidget(split, 1)
        return w

    # ---------------- Tab 3: Server & Boss ----------------
    def _build_tab_server(self) -> QWidget:
        scr = QScrollArea()
        scr.setWidgetResizable(True)
        scr.setFrameShape(QFrame.NoFrame)
        w = QWidget()
        v = QVBoxLayout(w)
        v.setContentsMargins(14, 14, 14, 14)

        pbar = QHBoxLayout()
        for label, mult in ((TR("Preset Mặc Định (1x)", "Preset Default (1x)"), 1), (TR("Preset Cày Nhanh (5x)", "Preset 5x"), 5), (TR("Preset Siêu Tốc (20x)", "Preset 20x"), 20)):
            b = QPushButton(label)
            b.clicked.connect(lambda _chk=False, m=mult: self._apply_rate_preset(m))
            pbar.addWidget(b)
        pbar.addStretch(1)
        v.addLayout(pbar)

        gb = QGroupBox(TR("Thông Số Server & Boss (mod_rates.json)", "Server & Boss Rates"))
        fl = QFormLayout(gb)
        self.r_spins = {}
        self.r_checks = {}

        int_defs = [
            ("monster_exp_pct", TR("EXP Đánh Quái (%):", "Monster EXP (%):"), 10, 100000, 50),
            ("skill_exp_pct", TR("EXP Võ Công (%):", "Skill EXP (%):"), 10, 100000, 50),
            ("drop_rate_pct", TR("Tỉ lệ Rơi Đồ (%):", "Drop Rate (%):"), 10, 100000, 50),
            ("gold_drop_pct", TR("Tỉ lệ Rơi Bạc (%):", "Gold Drop (%):"), 10, 100000, 50),
            ("weapon_refine_rate_pct", TR("Tỉ lệ Luyện Vũ Khí/Áo (%):", "Refine Success (%):"), 100, 10000, 100),
            ("level_cap", TR("Giới hạn Cấp (Level Cap):", "Level Cap:"), 12, 300, 12),
            ("server_phase", "Server Phase:", 1, 99, 1),
            ("mob_respawn_pct", TR("Thời gian Hồi Sinh Quái (%, thấp=nhanh):", "Mob Respawn (%):"), 10, 500, 10),
            ("boss_respawn_sec", TR("Thời gian Ra Boss Map (giây, 0=mặc định):", "Boss Respawn (sec):"), 0, 3600, 15),
            ("boss_drop_pct", TR("Tỉ lệ Drop Boss (%):", "Boss Drop (%):"), 100, 10000, 100),
            ("boss_room_extra_sec", TR("Cộng thêm giây Phòng Boss:", "Extra Boss Room (sec):"), 0, 3600, 60),
        ]
        for key, lbl, lo, hi, stp in int_defs:
            sp = self._spin(lo, hi, stp)
            sp.valueChanged.connect(lambda val, k=key: self._set_rate(k, val))
            fl.addRow(lbl, sp)
            self.r_spins[key] = sp

        for key, lbl in (
            ("refine_no_break", TR("Chống Vỡ Khi Luyện Thất Bại", "Prevent Break on Refine Fail")),
            ("refine_no_downgrade", TR("Chống Tụt Cấp Khi Luyện Thất Bại", "Prevent Downgrade on Fail")),
            ("boss_room_no_timeout", TR("Phòng Boss Không Hết Giờ (Vô Hạn)", "Infinite Boss Room Timer")),
        ):
            cb = QCheckBox(lbl)
            cb.toggled.connect(lambda val, k=key: self._set_rate(k, bool(val)))
            fl.addRow("", cb)
            self.r_checks[key] = cb

        v.addWidget(gb)
        v.addStretch(1)
        scr.setWidget(w)
        return scr

    # ---------------- Tab 4: Admin & Mail ----------------
    def _build_tab_admin(self) -> QWidget:
        w = QWidget()
        lay = QVBoxLayout(w)
        lay.setContentsMargins(14, 14, 14, 14)

        gb = QGroupBox(TR("Quyền Admin & Bảng GM", "GM Powers"))
        gl = QGridLayout(gb)
        self.gm_checks = {}
        gm_toggles = [
            ("enable_gm_panel", TR("Mở Khóa Bảng GM Trong Game", "Unlock In-Game GM Panel")),
            ("gm_god_mode", TR("Bất Tử (God Mode)", "God Mode")),
            ("gm_lock_hp_mp", TR("Khóa Đầy HP & MP", "Lock Full HP/MP")),
            ("gm_max_damage", TR("Sát Thương Tối Đa 1 Hit", "One-Hit Max Damage")),
            ("gm_no_cooldown", TR("Không Hồi Chiêu Võ Công", "No Skill Cooldown")),
            ("title_no_cooldown", TR("Không Cooldown Đổi Danh Hiệu", "No Title Cooldown")),
            ("no_elixir_tox", TR("Không Tăng Độc Tố Đan Dược", "No Elixir Toxicity")),
            ("auto_pickup", TR("Tự Động Nhặt Đồ Rơi", "Auto Pickup Drops")),
            ("unlock_all_privilege", TR("Mở Khóa Phúc Lợi / Pass", "Unlock All Privileges")),
        ]
        for i, (k, lbl) in enumerate(gm_toggles):
            cb = QCheckBox(lbl)
            cb.toggled.connect(lambda val, key=k: self._set_rate(key, bool(val)))
            gl.addWidget(cb, i // 3, i % 3)
            self.gm_checks[k] = cb

        self.gm_speed = self._spin(50, 300, 10)
        self.gm_speed.setSuffix("%")
        self.gm_speed.valueChanged.connect(lambda v: self._set_rate("move_speed_pct", v))
        self.gm_clock = QDoubleSpinBox()
        self.gm_clock.setRange(0.25, 5.0)
        self.gm_clock.setSingleStep(0.25)
        self.gm_clock.setPrefix("x")
        self.gm_clock.valueChanged.connect(lambda v: self._set_rate("gm_clock_speed", round(float(v), 2)))

        row_extra = QHBoxLayout()
        row_extra.addWidget(QLabel(TR("Tốc độ chạy:", "Move Speed:")))
        row_extra.addWidget(self.gm_speed)
        row_extra.addWidget(QLabel(TR("Tốc độ đồng hồ:", "Clock Speed:")))
        row_extra.addWidget(self.gm_clock)
        row_extra.addStretch(1)
        gl.addLayout(row_extra, 3, 0, 1, 3)
        lay.addWidget(gb)

        mbar = QHBoxLayout()
        mbar.addWidget(QLabel(TR("Hòm Thư Hệ Thống (admin_mail.json):", "System Mailbox:")))
        mbar.addStretch(1)
        comp = QPushButton(TR("+ Soạn & Gửi Thư Quà...", "+ Compose Gift Mail..."))
        comp.setObjectName("PrimaryBtn")
        comp.clicked.connect(self._on_compose_mail)
        delm = QPushButton(TR("Xóa Thư Đang Chọn", "Delete Mail"))
        delm.setObjectName("DangerBtn")
        delm.clicked.connect(self._on_delete_mail)
        mbar.addWidget(comp)
        mbar.addWidget(delm)
        lay.addLayout(mbar)

        self.mail_tbl = QTableWidget(0, 6)
        self.mail_tbl.setHorizontalHeaderLabels(["ID", TR("Nhận", "To"), TR("Tiêu Đề", "Subject"), TR("Bạc", "Silver"), TR("Quà", "Attachment"), TR("Đã Nhận", "Claimed")])
        self.mail_tbl.horizontalHeader().setSectionResizeMode(2, QHeaderView.Stretch)
        self.mail_tbl.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.mail_tbl.setEditTriggers(QAbstractItemView.NoEditTriggers)
        lay.addWidget(self.mail_tbl, 1)
        return w

    # ---------------- Tab 5: Events ----------------
    def _build_tab_events(self) -> QWidget:
        w = QWidget()
        lay = QHBoxLayout(w)
        lay.setContentsMargins(14, 14, 14, 14)

        left = QVBoxLayout()
        eb = QHBoxLayout()
        adde = QPushButton(TR("+ Thêm Sự Kiện", "+ Add Event"))
        adde.setObjectName("PrimaryBtn")
        adde.clicked.connect(self._on_add_event)
        dele = QPushButton(TR("Xóa Sự Kiện", "Delete Event"))
        dele.setObjectName("DangerBtn")
        dele.clicked.connect(self._on_del_event)
        eb.addWidget(adde)
        eb.addWidget(dele)
        eb.addStretch(1)
        left.addLayout(eb)

        self.ev_tbl = QTableWidget(0, 5)
        self.ev_tbl.setHorizontalHeaderLabels(["ID", TR("Mở", "On"), TR("Loại", "Type"), TR("Tên Sự Kiện", "Event Name"), "Lv"])
        self.ev_tbl.horizontalHeader().setSectionResizeMode(3, QHeaderView.Stretch)
        self.ev_tbl.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.ev_tbl.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.ev_tbl.currentCellChanged.connect(lambda r, *_a: self._on_ev_selected(r))
        left.addWidget(self.ev_tbl, 1)

        right = QGroupBox(TR("Chỉnh Sửa Sự Kiện", "Edit Event"))
        ef = QFormLayout(right)
        self.ev_en = QCheckBox(TR("Đang mở (Enabled)", "Enabled"))
        self.ev_cl = QCheckBox(TR("Đã nhận (Claimed)", "Claimed"))
        self.ev_name = QLineEdit()
        self.ev_type = QComboBox()
        self.ev_type.addItems(["milestone", "boss", "festival", "refine", "coupon", "pk"])
        self.ev_lv = self._spin(1, 300)
        self.ev_gold = QDoubleSpinBox()
        self.ev_gold.setDecimals(0)
        self.ev_gold.setRange(0, 2_000_000_000)
        self.ev_cat = QLineEdit()
        self.ev_iid = self._spin(0, 999999)
        self.ev_qty = self._spin(1, 999)
        self.ev_code = QLineEdit()
        pick_ev = QPushButton(TR("Chọn Quà Sự Kiện...", "Pick Reward Item..."))
        pick_ev.clicked.connect(self._on_pick_event_item)

        self.ev_en.toggled.connect(lambda v: self._edit_cur_ev("enabled", bool(v)))
        self.ev_cl.toggled.connect(lambda v: self._edit_cur_ev("claimed", bool(v)))
        self.ev_name.textEdited.connect(lambda v: self._edit_cur_ev("name", v))
        self.ev_type.currentTextChanged.connect(lambda v: self._edit_cur_ev("type", v))
        self.ev_lv.valueChanged.connect(lambda v: self._edit_cur_ev("level", v))
        self.ev_gold.valueChanged.connect(lambda v: self._edit_cur_ev("gold", int(v)))
        self.ev_cat.textEdited.connect(lambda v: self._edit_cur_ev("itemCat", v))
        self.ev_iid.valueChanged.connect(lambda v: self._edit_cur_ev("itemId", v))
        self.ev_qty.valueChanged.connect(lambda v: self._edit_cur_ev("itemQty", v))
        self.ev_code.textEdited.connect(lambda v: self._edit_cur_ev("coupon", v))

        ef.addRow("", self.ev_en)
        ef.addRow("", self.ev_cl)
        ef.addRow(TR("Tên sự kiện:", "Name:"), self.ev_name)
        ef.addRow(TR("Loại:", "Type:"), self.ev_type)
        ef.addRow("Level:", self.ev_lv)
        ef.addRow(TR("Thưởng Bạc:", "Silver:"), self.ev_gold)
        ef.addRow("Item Category:", self.ev_cat)
        ef.addRow("Item ID:", self.ev_iid)
        ef.addRow("", pick_ev)
        ef.addRow(TR("Số lượng:", "Quantity:"), self.ev_qty)
        ef.addRow("Giftcode:", self.ev_code)

        lay.addLayout(left, 3)
        lay.addWidget(right, 2)
        return w

    # ---------------- Tab 6: System ----------------
    def _build_tab_system(self) -> QWidget:
        w = QWidget()
        lay = QGridLayout(w)
        lay.setContentsMargins(14, 14, 14, 14)

        gb1 = QGroupBox(TR("Sao Lưu & Khôi Phục Snapshot", "Backup & Restore Snapshots"))
        b1 = QVBoxLayout(gb1)
        hb1 = QHBoxLayout()
        mkb = QPushButton(TR("Tạo Bản Sao Lưu Ngay", "Create Backup Now"))
        mkb.setObjectName("PrimaryBtn")
        mkb.clicked.connect(self._on_create_backup)
        rst = QPushButton(TR("Khôi Phục Bản Đang Chọn", "Restore Selected"))
        rst.setObjectName("DangerBtn")
        rst.clicked.connect(self._on_restore_backup)
        hb1.addWidget(mkb)
        hb1.addWidget(rst)
        b1.addLayout(hb1)
        self.bk_list = QListWidget()
        b1.addWidget(self.bk_list)

        gb2 = QGroupBox("debug.cfg")
        b2 = QFormLayout(gb2)
        self.dbg_verbose = QCheckBox("Verbose Log")
        self.dbg_io = QCheckBox("Trace File I/O")
        self.dbg_nxlink = QCheckBox("nxlink Stdout")
        self.dbg_fps = QComboBox()
        self.dbg_fps.addItem("30 FPS", 30)
        self.dbg_fps.addItem("60 FPS", 60)
        self.dbg_verbose.toggled.connect(lambda v: self._set_dbg("verbose", bool(v)))
        self.dbg_io.toggled.connect(lambda v: self._set_dbg("trace_io", bool(v)))
        self.dbg_nxlink.toggled.connect(lambda v: self._set_dbg("nxlink", bool(v)))
        self.dbg_fps.currentIndexChanged.connect(lambda _i: self._set_dbg("fps", int(self.dbg_fps.currentData() or 60)))
        b2.addRow(self.dbg_verbose)
        b2.addRow(self.dbg_io)
        b2.addRow(self.dbg_nxlink)
        b2.addRow("Target FPS:", self.dbg_fps)

        gb3 = QGroupBox(TR("Nhật Ký / Raw JSON Nhân Vật", "Logs / Raw Character JSON"))
        b3 = QVBoxLayout(gb3)
        hb3 = QHBoxLayout()
        btn_log = QPushButton(TR("Xem logs/latest.log", "View latest.log"))
        btn_log.clicked.connect(self._on_show_log)
        btn_raw = QPushButton(TR("Xem JSON Nhân Vật", "View Raw Character JSON"))
        btn_raw.clicked.connect(self._on_show_raw_json)
        hb3.addWidget(btn_log)
        hb3.addWidget(btn_raw)
        hb3.addStretch(1)
        b3.addLayout(hb3)
        self.sys_view = QPlainTextEdit()
        self.sys_view.setReadOnly(True)
        b3.addWidget(self.sys_view)

        lay.addWidget(gb1, 0, 0)
        lay.addWidget(gb2, 0, 1)
        lay.addWidget(gb3, 1, 0, 1, 2)
        return w

    # ---------------- Language & Refresh ----------------
    def _apply_lang_texts(self) -> None:
        self.setWindowTitle(TR("9Dragons Save Editor PC — Quản Lý Save", "9Dragons Save Editor PC"))
        self.open_btn.setText(TR("Mở Thư Mục Save...", "Open Save Folder..."))
        self.new_char_btn.setText(TR("Tạo", "New"))
        self.clone_char_btn.setText(TR("Nhân Bản", "Clone"))
        self.del_char_btn.setText(TR("Xóa", "Delete"))
        self.reload_btn.setText(TR("Tải Lại", "Reload"))
        self.lang_btn.setText(TR("Ngôn ngữ: VI", "Lang: EN"))

        tab_titles = [
            TR("Nhân Vật", "Character"),
            TR("Danh Hiệu", "Titles"),
            TR("Hành Trang", "Inventory"),
            TR("Server & Boss", "Server & Boss"),
            TR("Admin & Thư", "Admin & Mail"),
            TR("Sự Kiện", "Events"),
            TR("Hệ Thống", "System"),
        ]
        for i, t in enumerate(tab_titles):
            self.tabs.setTabText(i, t)

        self.gb_identity.setTitle(TR("Thông Tin Nhân Vật", "Identity & Clan"))
        self.gb_stats.setTitle(TR("Thuộc Tính & Chiến Đấu", "Attributes & Combat"))
        self.gb_world.setTitle(TR("Vị Trí, Túi Đồ & Tài Khoản", "World, Injuries & Account"))
        self._update_save_btn()

    def _update_save_btn(self) -> None:
        dirty = self.store.any_dirty()
        self.save_btn.setObjectName("SaveDirtyBtn" if dirty else "")
        self.save_btn.style().unpolish(self.save_btn)
        self.save_btn.style().polish(self.save_btn)
        self.save_btn.setText(TR("* Lưu Tất Cả (Ctrl+S)", "* Save All (Ctrl+S)") if dirty else TR("Lưu (Ctrl+S)", "Save (Ctrl+S)"))

    def load_folder(self, p: Path) -> None:
        if self.store.any_dirty():
            res = QMessageBox.question(
                self, TR("Chưa lưu", "Unsaved Changes"),
                TR("Bạn có thay đổi chưa lưu. Lưu trước khi mở thư mục khác?", "Save pending changes before switching folders?"),
                QMessageBox.Yes | QMessageBox.No | QMessageBox.Cancel,
            )
            if res == QMessageBox.Cancel:
                return
            if res == QMessageBox.Yes:
                self.store.save_all()
        self.store.open_folder(p)
        LANG.last_dir = str(self.store.saves_dir or p)
        LANG.save()
        self._refresh_all()

    def _refresh_all(self) -> None:
        self._reloading = True
        try:
            self.path_lbl.setText(str(self.store.saves_dir) if self.store.is_loaded() else TR("(Kéo thả hoặc bấm Mở Thư Mục Save)", "(Drop folder or click Open Save Folder)"))
            self.char_cb.clear()
            for i, cs in enumerate(self.store.characters_doc.get("characters", [])):
                self.char_cb.addItem(f"ID #{cs.get('id')} — {cs.get('name')} (Lv.{cs.get('level', 1)})", i)
            if 0 <= self.store.active_char_idx < self.char_cb.count():
                self.char_cb.setCurrentIndex(self.store.active_char_idx)

            self._refresh_tab_char()
            self._refresh_tab_titles()
            self._refresh_tab_items()
            self._refresh_tab_server()
            self._refresh_tab_admin()
            self._refresh_tab_events()
            self._refresh_tab_system()
            self.statusBar().showMessage(
                self.store.char_load_note or TR("Sẵn sàng.", "Ready.")
            )
        finally:
            self._reloading = False
        self._update_save_btn()

    def _populate_class_combo(self, clan: int, cur_cid: int) -> None:
        self.c_class.blockSignals(True)
        self.c_class.clear()
        for cid, vi, en in CLASS_IDS_BY_CLAN.get(clan, DEFAULT_CLASS_IDS):
            self.c_class.addItem(TR(vi, en), cid)
        idx = self.c_class.findData(cur_cid)
        if idx < 0:
            self.c_class.addItem(f"#{cur_cid}", cur_cid)
            idx = self.c_class.count() - 1
        self.c_class.setCurrentIndex(idx)
        self.c_class.blockSignals(False)

    def _refresh_tab_char(self) -> None:
        c = self.store.char_doc
        has = c is not None
        for gb in (self.gb_identity, self.gb_stats, self.gb_world):
            gb.setEnabled(has)
        if not c:
            return
        self.c_name.setText(str(c.get("name", "")))
        self.c_gender.clear()
        self.c_gender.addItem(TR("Nam", "Male"), False)
        self.c_gender.addItem(TR("Nữ", "Female"), True)
        self.c_gender.setCurrentIndex(1 if c.get("female") else 0)

        self.c_clan.clear()
        for cid in range(0, 7):
            vi, en = CLAN_MAP[cid]
            self.c_clan.addItem(f"{TR(vi, en)} ({cid})", cid)
        cl = int(c.get("clan", 0) or 0)
        self.c_clan.setCurrentIndex(max(0, self.c_clan.findData(cl)))
        self._populate_class_combo(cl, int(c.get("classId", 0) or 0))

        self.c_grade.setValue(int(c.get("grade", 0) or 0))
        self.c_level.setValue(max(1, int(c.get("level", 1) or 1)))
        self.c_exp.setValue(float(c.get("exp", 0) or 0))
        self.c_gold.setValue(float(c.get("gold", 0) or 0))
        self.c_contrib.setValue(int(c.get("contribution", 0) or 0))
        self.c_blood.setValue(int(c.get("bloodPoint", 0) or 0))
        self.c_fabric.setValue(self.store.get_dress_fabric())

        self.c_str.setValue(int(c.get("allocStr", 8) or 0))
        self.c_dex.setValue(int(c.get("allocDex", 8) or 0))
        self.c_int.setValue(int(c.get("allocInt", 8) or 0))
        self.c_zen.setValue(int(c.get("allocZen", 8) or 0))
        self.c_con.setValue(int(c.get("allocCon", 8) or 0))
        self.c_free.setValue(int(c.get("freePoints", 0) or 0))
        self.c_mastery.setValue(int(c.get("masteryPoints", 0) or 0))
        self.c_hp.setValue(max(1, int(c.get("hp", 200) or 200)))
        self.c_mp.setValue(max(0, int(c.get("mp", 120) or 0)))
        self.c_fury_val.setValue(int(c.get("furyVal", 0) or 0))
        self.c_fury_mode.setValue(int(c.get("furyMode", 0) or 0))

        self.c_inj_lbl.setText(
            f"Ext:{c.get('externalInjury', 0)}  Int:{c.get('internalInjury', 0)}  Tox:{c.get('elixirTox', 0)}"
        )
        self.c_scene.setText(str(c.get("scene", "TruongTruc_Play")))
        self.c_x.setValue(float(c.get("x", 0.0) or 0.0))
        self.c_z.setValue(float(c.get("z", 0.0) or 0.0))
        self.c_bagcap.setValue(max(25, int(c.get("bagCapacity", 125) or 125)))

        self.a_kimlong.setValue(float(self.store.account_doc.get("kimLong", 0) or 0))
        self.a_sgold.setValue(float(self.store.account_doc.get("storageGold", 0) or 0))
        self.a_sslots.setValue(max(20, int(self.store.account_doc.get("storageSlots", 60) or 60)))

    def _refresh_tab_titles(self) -> None:
        fame = int(self.store.fame_doc.get("fame", 0) or 0)
        inf = int(self.store.fame_doc.get("infamy", 0) or 0)
        self.t_fame.setValue(fame)
        self.t_infamy.setValue(inf)
        self.t_fame_tier.setText(self.db.fame_tier_name(fame))
        self.t_infamy_tier.setText(self.db.infamy_tier_name(inf))
        self.t_wins.setValue(int(self.store.pk_doc.get("wins", 0) or 0))
        self.t_losses.setValue(int(self.store.pk_doc.get("losses", 0) or 0))

        self.title_tbl.setRowCount(0)
        slots = self.store.title_doc.get("slot", []) or []
        applied = int(self.store.title_doc.get("applied", -1))
        display = int(self.store.title_doc.get("display", -1))
        for sl, tid in enumerate(slots):
            if int(tid or 0) <= 0:
                continue
            r = self.title_tbl.rowCount()
            self.title_tbl.insertRow(r)
            dt = self.db.find_title(int(tid))
            st = ""
            if sl == applied:
                st += TR("★ Kích hoạt ", "★ Active ")
            if sl == display:
                st += TR("(Hiển thị)", "(Shown)")
            it0 = QTableWidgetItem(str(sl))
            it0.setData(Qt.UserRole, sl)
            self.title_tbl.setItem(r, 0, it0)
            self.title_tbl.setItem(r, 1, QTableWidgetItem(str(tid)))
            self.title_tbl.setItem(r, 2, QTableWidgetItem(dt.name if dt else f"#{tid}"))
            self.title_tbl.setItem(r, 3, QTableWidgetItem(dt.eff if dt else ""))
            self.title_tbl.setItem(r, 4, QTableWidgetItem(st))

    def _cur_item_list(self) -> List[Dict[str, Any]]:
        if self._item_subtab == "storage":
            return self.store.account_doc.setdefault("storage", [])
        if not self.store.char_doc:
            return []
        return self.store.char_doc.setdefault(self._item_subtab, [])

    def _set_item_subtab(self, key: str) -> None:
        self._item_subtab = key
        self._refresh_tab_items()

    def _refresh_tab_items(self) -> None:
        for k, b in self.inv_sub_btns.items():
            b.setChecked(k == self._item_subtab)
            arr = (self.store.account_doc.get("storage", []) if k == "storage"
                   else (self.store.char_doc.get(k, []) if self.store.char_doc else [])) or []
            cnt = sum(1 for x in arr if isinstance(x, dict) and x.get("category") and int(x.get("qty", 0)) > 0)
            lbl = TR("Hành Trang", "Bag") if k == "bag" else (TR("Đang Mặc", "Worn") if k == "worn" else TR("Kho TK", "Storage"))
            b.setText(f"{lbl} ({cnt})")

        arr = self._cur_item_list()
        q = fold_vi(self.inv_search.text().strip())
        self.inv_tbl.setRowCount(0)
        self._inv_row_indices = []
        for idx, it in enumerate(arr):
            if not isinstance(it, dict) or not it.get("category") or int(it.get("qty", 0)) <= 0:
                continue
            cat = str(it.get("category", ""))
            iid = int(it.get("id", 0) or 0)
            rec = int(it.get("rec", 0) or 0)
            slot = int(it.get("slot", idx) or 0)
            dbi, name, nick, col_hex, sid = self.db.resolve_item_display(cat, iid, rec)
            full_name = f"[{nick}] {name}" if nick else name
            if sid > 0:
                full_name += f"  [Set #{sid}]"
            if q and q not in fold_vi(f"{full_name} {cat} {iid} {rarity_name(col_hex)}"):
                continue

            r = self.inv_tbl.rowCount()
            self.inv_tbl.insertRow(r)
            self._inv_row_indices.append(idx)

            slot_txt = f"#{slot} ({worn_slot_name(slot)})" if self._item_subtab == "worn" else f"#{slot}"
            i_slot = QTableWidgetItem(slot_txt)
            i_name = QTableWidgetItem(QIcon(self.db.icon_for(dbi)), full_name)
            i_name.setForeground(QBrush(QColor(rarity_css(col_hex))))
            typ_txt = dbi.sub_vi if dbi and dbi.sub_vi else cat
            if self._item_subtab == "worn":
                typ_txt = f"{typ_txt}"
            self.inv_tbl.setItem(r, 0, i_slot)
            self.inv_tbl.setItem(r, 1, i_name)
            self.inv_tbl.setItem(r, 2, QTableWidgetItem(typ_txt))
            self.inv_tbl.setItem(r, 3, QTableWidgetItem(str(it.get("qty", 1))))
            self.inv_tbl.setItem(r, 4, QTableWidgetItem(f"+{it.get('refine', 0)}"))
            self.inv_tbl.setItem(r, 5, QTableWidgetItem(str(it.get("holes", 0))))
            self.inv_tbl.setItem(r, 6, QTableWidgetItem(format_dur_ui(it)))

        if self.inv_tbl.rowCount() > 0:
            self.inv_tbl.selectRow(0)
        else:
            self._on_inv_selected(-1)

    def _selected_inv_item(self) -> Optional[Tuple[int, Dict[str, Any]]]:
        r = self.inv_tbl.currentRow()
        if r < 0 or r >= len(self._inv_row_indices):
            return None
        idx = self._inv_row_indices[r]
        arr = self._cur_item_list()
        if 0 <= idx < len(arr):
            return idx, arr[idx]
        return None

    def _on_inv_selected(self, row: int) -> None:
        self._reloading = True
        try:
            pair = self._selected_inv_item() if row >= 0 else None
            if not pair:
                self.ed_ico.clear()
                self.ed_prev.clear()
                self.ed_prev.setVisible(False)
                self.ed_title.setText(TR("Chọn một vật phẩm", "Select an item"))
                self.ed_sub.setText("")
                self.ed_desc.setPlainText("")
                return
            _, it = pair
            cat = str(it.get("category", ""))
            iid = int(it.get("id", 0) or 0)
            rec = int(it.get("rec", 0) or 0)
            dbi, name, nick, col_hex, sid = self.db.resolve_item_display(cat, iid, rec)
            css = rarity_css(col_hex)

            self.ed_ico.setPixmap(self.db.icon_for(dbi).scaled(56, 56, Qt.KeepAspectRatio, Qt.SmoothTransformation))
            self.ed_ico.setStyleSheet(f"border: 2px solid {css}; border-radius: 6px; background: #141922;")
            pm = self.db.preview_for(cat, iid)
            if pm is not None:
                self.ed_prev.setPixmap(pm.scaled(124, 166, Qt.KeepAspectRatio, Qt.SmoothTransformation))
                self.ed_prev.setStyleSheet(f"border: 2px solid {css}; border-radius: 6px; background: #141922;")
                self.ed_prev.setVisible(True)
            else:
                self.ed_prev.clear()
                self.ed_prev.setVisible(False)
            self.ed_title.setText(f"[{nick}] {name}" if nick else name)
            self.ed_title.setStyleSheet(f"color: {css}; font-size: 15px; font-weight: 700;")
            self.ed_sub.setText(f"{cat} #{iid}  •  {rarity_name(col_hex)}  •  {TR('Bền', 'Dur')}: {format_dur_ui(it)}")

            lines = []
            if dbi:
                if dbi.phys_min or dbi.phys_max:
                    lines.append(f"{TR('Ngoại công', 'Phys Atk')}: {dbi.phys_min}~{dbi.phys_max}")
                if dbi.chi_min or dbi.chi_max:
                    lines.append(f"{TR('Khí công', 'Chi Atk')}: {dbi.chi_min}~{dbi.chi_max}")
                if dbi.def_p or dbi.def_c:
                    lines.append(f"{TR('Thủ', 'DEF')}: {dbi.def_p} / {dbi.def_c}")
                if dbi.opts:
                    lines.append(TR("Chỉ số:", "Stats:") + "\n  • " + dbi.opts.replace("; ", "\n  • "))
                st = self.db.find_set(sid) if sid > 0 else None
                if st:
                    lines.append(f"Set #{st.id} ({st.name}):\n  " + st.bonuses.replace(" | ", "\n  "))
                elif dbi.set_bonus:
                    lines.append(f"Set #{dbi.set_id}: {dbi.set_bonus}")
                if dbi.desc:
                    lines.append(dbi.desc)
            self.ed_desc.setPlainText("\n".join(lines))

            self.ed_qty.setValue(max(1, int(it.get("qty", 1) or 1)))
            self.ed_ref.setValue(max(0, min(25, int(it.get("refine", 0) or 0))))
            self.ed_ext.setValue(max(0, min(5, int(it.get("extreme", 0) or 0))))
            self.ed_holes.setValue(max(0, min(4, int(it.get("holes", 0) or 0))))
            self.ed_rec.setValue(max(0, rec))
            self.ed_cuuthan.setChecked(bool(it.get("cuuThan", 0)))
            self.ed_bound.setChecked(bool(it.get("bound", 0)))
        finally:
            self._reloading = False

    def _refresh_tab_server(self) -> None:
        for k, sp in self.r_spins.items():
            sp.setValue(int(self.store.rates.get(k, DEFAULT_RATES[k])))
        for k, cb in self.r_checks.items():
            cb.setChecked(bool(self.store.rates.get(k, DEFAULT_RATES[k])))

    def _refresh_tab_admin(self) -> None:
        for k, cb in self.gm_checks.items():
            cb.setChecked(bool(self.store.rates.get(k, DEFAULT_RATES[k])))
        self.gm_speed.setValue(int(self.store.rates.get("move_speed_pct", 100)))
        self.gm_clock.setValue(float(self.store.rates.get("gm_clock_speed", 1.0)))

        self.mail_tbl.setRowCount(0)
        for m in self.store.mails:
            r = self.mail_tbl.rowCount()
            self.mail_tbl.insertRow(r)
            self.mail_tbl.setItem(r, 0, QTableWidgetItem(str(m.get("id", ""))))
            self.mail_tbl.setItem(r, 1, QTableWidgetItem(TR("Tất cả", "All") if m.get("toChar", 0) == 0 else str(m.get("toChar"))))
            self.mail_tbl.setItem(r, 2, QTableWidgetItem(str(m.get("subject", ""))))
            self.mail_tbl.setItem(r, 3, QTableWidgetItem(f"{int(m.get('gold', 0)):,}"))
            att = f"{m.get('itemCat')} #{m.get('itemId')} x{m.get('itemQty')}" if m.get("itemId", 0) > 0 else "-"
            self.mail_tbl.setItem(r, 4, QTableWidgetItem(att))
            self.mail_tbl.setItem(r, 5, QTableWidgetItem(TR("Rồi", "Yes") if m.get("claimed") else TR("Chưa", "No")))

    def _refresh_tab_events(self) -> None:
        self.ev_tbl.setRowCount(0)
        for ev in self.store.events:
            r = self.ev_tbl.rowCount()
            self.ev_tbl.insertRow(r)
            self.ev_tbl.setItem(r, 0, QTableWidgetItem(str(ev.get("id", ""))))
            self.ev_tbl.setItem(r, 1, QTableWidgetItem("✓" if ev.get("enabled") else "✗"))
            self.ev_tbl.setItem(r, 2, QTableWidgetItem(str(ev.get("type", ""))))
            self.ev_tbl.setItem(r, 3, QTableWidgetItem(str(ev.get("name", ""))))
            self.ev_tbl.setItem(r, 4, QTableWidgetItem(str(ev.get("level", 1))))
        if self.ev_tbl.rowCount() > 0:
            self.ev_tbl.selectRow(0)

    def _on_ev_selected(self, row: int) -> None:
        if row < 0 or row >= len(self.store.events):
            return
        self._reloading = True
        try:
            ev = self.store.events[row]
            self.ev_en.setChecked(bool(ev.get("enabled", True)))
            self.ev_cl.setChecked(bool(ev.get("claimed", False)))
            self.ev_name.setText(str(ev.get("name", "")))
            self.ev_type.setCurrentText(str(ev.get("type", "milestone")))
            self.ev_lv.setValue(max(1, int(ev.get("level", 1) or 1)))
            self.ev_gold.setValue(float(ev.get("gold", 0) or 0))
            self.ev_cat.setText(str(ev.get("itemCat", "")))
            self.ev_iid.setValue(int(ev.get("itemId", 0) or 0))
            self.ev_qty.setValue(max(1, int(ev.get("itemQty", 1) or 1)))
            self.ev_code.setText(str(ev.get("coupon", "")))
        finally:
            self._reloading = False

    def _refresh_tab_system(self) -> None:
        self.bk_list.clear()
        for bk in self.store.backups:
            self.bk_list.addItem(bk)
        self.dbg_verbose.setChecked(bool(self.store.debug_cfg.get("verbose", False)))
        self.dbg_io.setChecked(bool(self.store.debug_cfg.get("trace_io", False)))
        self.dbg_nxlink.setChecked(bool(self.store.debug_cfg.get("nxlink", False)))
        fps_idx = self.dbg_fps.findData(int(self.store.debug_cfg.get("fps", 60)))
        self.dbg_fps.setCurrentIndex(max(0, fps_idx))

    # ---------------- Handlers ----------------
    def _set_char(self, key: str, val: Any) -> None:
        if self._reloading or self.store.char_doc is None:
            return
        self.store.char_doc[key] = val
        self.store.dirty_char = True
        self._update_save_btn()

    def _set_dress_fabric(self, val: int) -> None:
        if self._reloading or self.store.char_doc is None:
            return
        self.store.set_dress_fabric(val)
        self._update_save_btn()

    def _on_clan_changed(self, _idx: int) -> None:
        if self._reloading or self.store.char_doc is None:
            return
        cl = int(self.c_clan.currentData() or 0)
        self.store.char_doc["clan"] = cl
        self.store.char_doc["clanName"] = clan_name(cl)
        self._populate_class_combo(cl, int(self.store.char_doc.get("classId", 0) or 0))
        self.store.dirty_char = True
        self._update_save_btn()

    def _set_acc(self, key: str, val: Any) -> None:
        if self._reloading:
            return
        self.store.account_doc[key] = val
        self.store.dirty_account = True
        self._update_save_btn()

    def _set_rate(self, key: str, val: Any) -> None:
        if self._reloading:
            return
        self.store.rates[key] = val
        self.store.dirty_rates = True
        self._update_save_btn()

    def _set_dbg(self, key: str, val: Any) -> None:
        if self._reloading:
            return
        self.store.debug_cfg[key] = val
        self.store.dirty_debug = True
        self._update_save_btn()

    def _on_fame_changed(self, val: float) -> None:
        iv = int(val)
        self.t_fame_tier.setText(self.db.fame_tier_name(iv))
        if not self._reloading:
            self.store.fame_doc["fame"] = iv
            self.store.dirty_char = True
            self._update_save_btn()

    def _on_infamy_changed(self, val: float) -> None:
        iv = int(val)
        self.t_infamy_tier.setText(self.db.infamy_tier_name(iv))
        if not self._reloading:
            self.store.fame_doc["infamy"] = iv
            self.store.dirty_char = True
            self._update_save_btn()

    def _set_pk(self, key: str, val: int) -> None:
        if self._reloading:
            return
        self.store.pk_doc[key] = val
        self.store.dirty_char = True
        self._update_save_btn()

    def _on_heal_all(self) -> None:
        if not self.store.char_doc:
            return
        self.store.char_doc["externalInjury"] = 0
        self.store.char_doc["internalInjury"] = 0
        self.store.char_doc["elixirTox"] = 0
        self.store.dirty_char = True
        self._refresh_tab_char()
        self._update_save_btn()
        self.statusBar().showMessage(TR("Đã chữa thương tích & tẩy độc!", "Healed injuries & cleared toxicity!"))

    def _on_pick_map(self) -> None:
        if not self.store.char_doc:
            return
        dlg = MapPickerDialog(self.db, self)
        if dlg.exec() == QDialog.Accepted and dlg.picked_map:
            m = dlg.picked_map
            self.store.char_doc["scene"] = m.scene
            self.store.char_doc["x"] = float(m.x)
            self.store.char_doc["z"] = float(m.z)
            self.store.char_doc["respawnScene"] = m.scene
            self.store.char_doc["respawnName"] = m.name
            self.store.dirty_char = True
            self._reloading = True
            self.c_scene.setText(m.scene)
            self.c_x.setValue(float(m.x))
            self.c_z.setValue(float(m.z))
            self._reloading = False
            self._update_save_btn()

    def _on_clear_title_cd(self) -> None:
        self.store.title_doc["cooldown"] = 0
        self.store.title_doc["displayCooldown"] = 0
        self.store.rates["title_no_cooldown"] = True
        self.store.dirty_char = True
        self.store.dirty_rates = True
        self._refresh_tab_admin()
        self._update_save_btn()

    def _on_grant_title(self) -> None:
        if not self.store.char_doc:
            return
        dlg = TitleCatalogDialog(self.db, self.store, self)
        if dlg.exec() == QDialog.Accepted:
            self._refresh_tab_titles()
            self._update_save_btn()

    def _on_equip_title(self) -> None:
        r = self.title_tbl.currentRow()
        if r < 0:
            return
        sl = int(self.title_tbl.item(r, 0).data(Qt.UserRole))
        self.store.title_doc["applied"] = sl
        self.store.title_doc["display"] = sl
        self.store.dirty_char = True
        self._refresh_tab_titles()
        self._update_save_btn()

    def _on_remove_title(self) -> None:
        r = self.title_tbl.currentRow()
        if r < 0:
            return
        sl = int(self.title_tbl.item(r, 0).data(Qt.UserRole))
        slots = self.store.title_doc.get("slot", [])
        if 0 <= sl < len(slots):
            slots[sl] = 0
        if self.store.title_doc.get("applied") == sl:
            self.store.title_doc["applied"] = -1
        if self.store.title_doc.get("display") == sl:
            self.store.title_doc["display"] = -1
        self.store.dirty_char = True
        self._refresh_tab_titles()
        self._update_save_btn()

    def _open_catalog(self, cat_idx: int) -> None:
        if not self.store.is_loaded():
            QMessageBox.warning(self, TR("Chưa mở save", "No Save"), TR("Hãy mở thư mục save trước.", "Please open a save folder first."))
            return
        tgt = "storage" if self._item_subtab == "storage" else "bag"
        dlg = ItemCatalogDialog(self.db, self.store, initial_target=tgt, initial_cat=cat_idx, parent=self)
        dlg.exec()
        self._refresh_tab_items()
        self._update_save_btn()

    def _on_repair_all(self) -> None:
        n = self.store.repair_all_items(self._item_subtab)
        self._refresh_tab_items()
        self._update_save_btn()
        self.statusBar().showMessage(TR(f"Đã sửa bền {n} trang bị.", f"Repaired {n} items."))

    def _edit_cur_item(self, key: str, val: Any) -> None:
        if self._reloading:
            return
        pair = self._selected_inv_item()
        if not pair:
            return
        _, it = pair
        it[key] = val
        if self._item_subtab == "storage":
            self.store.dirty_account = True
        else:
            self.store.dirty_char = True
        self._update_save_btn()

    def _on_repair_cur_item(self) -> None:
        pair = self._selected_inv_item()
        if not pair:
            return
        _, it = pair
        dm = int(it.get("durMax", 0) or 0)
        if dm <= 100:
            it["durCur"] = 0
            it["durMax"] = 0
        else:
            it["durCur"] = dm
        if self._item_subtab == "storage":
            self.store.dirty_account = True
        else:
            self.store.dirty_char = True
        self._refresh_tab_items()
        self._update_save_btn()

    def _selected_inv_indices(self) -> List[int]:
        rows = sorted({i.row() for i in self.inv_tbl.selectionModel().selectedRows()})
        return [self._inv_row_indices[r] for r in rows if 0 <= r < len(self._inv_row_indices)]

    def _on_move_cur_item(self) -> None:
        sel = self._selected_inv_indices()
        if not sel:
            return
        arr = self._cur_item_list()
        dst = "bag" if self._item_subtab == "storage" else "storage"
        moved = []
        full = False
        for idx in sel:
            it = arr[idx]
            rc = self.store.add_item_ex(
                dst, str(it.get("category", "")), int(it.get("id", 0)),
                int(it.get("qty", 1)), int(it.get("refine", 0)),
                int(it.get("rec", 0)), int(it.get("durMax", 0)),
            )
            if rc == 0:
                moved.append(idx)
            elif rc == -2:
                full = True
                break
        for idx in sorted(moved, reverse=True):
            arr.pop(idx)
        if full:
            QMessageBox.warning(self, TR("Đầy", "Full"), TR("Bên nhận không còn chỗ trống!", "Destination is full!"))
        if moved:
            self.store.dirty_char = True
            self.store.dirty_account = True
            self._refresh_tab_items()
            self._update_save_btn()
            self.statusBar().showMessage(TR(f"Đã chuyển {len(moved)} món.", f"Moved {len(moved)} items."))

    def _on_delete_cur_item(self) -> None:
        sel = self._selected_inv_indices()
        if not sel:
            return
        if len(sel) > 1 and QMessageBox.question(
            self, TR("Xóa nhiều món?", "Delete multiple?"),
            TR(f"Xóa {len(sel)} món đã chọn?", f"Delete {len(sel)} selected items?"),
        ) != QMessageBox.Yes:
            return
        arr = self._cur_item_list()
        for idx in sorted(sel, reverse=True):
            arr.pop(idx)
        if self._item_subtab == "storage":
            self.store.dirty_account = True
        else:
            self.store.dirty_char = True
        self._refresh_tab_items()
        self._update_save_btn()

    def _apply_rate_preset(self, mult: int) -> None:
        v = mult * 100
        self.store.rates["monster_exp_pct"] = v
        self.store.rates["skill_exp_pct"] = v
        self.store.rates["drop_rate_pct"] = v
        self.store.rates["gold_drop_pct"] = v
        self.store.rates["weapon_refine_rate_pct"] = 100 if mult == 1 else min(10000, mult * 500)
        self.store.dirty_rates = True
        self._reloading = True
        self._refresh_tab_server()
        self._reloading = False
        self._update_save_btn()

    def _on_compose_mail(self) -> None:
        dlg = MailComposeDialog(self.db, self.store, self)
        if dlg.exec() == QDialog.Accepted:
            self._refresh_tab_admin()
            self._update_save_btn()

    def _on_delete_mail(self) -> None:
        r = self.mail_tbl.currentRow()
        if 0 <= r < len(self.store.mails):
            self.store.mails.pop(r)
            self.store.dirty_mail = True
            self._refresh_tab_admin()
            self._update_save_btn()

    def _on_add_event(self) -> None:
        max_id = max([int(e.get("id", 1000)) for e in self.store.events], default=1000)
        nid = max_id + 1
        self.store.events.append({
            "id": nid, "enabled": True, "type": "milestone",
            "name": f"Sự Kiện #{nid - 1000}", "level": 1, "gold": 1000000,
            "itemCat": "Elixir", "itemId": 1, "itemQty": 5,
            "coupon": "", "phaseKey": f"ev_custom_{nid}", "claimed": False,
        })
        self.store.dirty_events = True
        self._refresh_tab_events()
        self._update_save_btn()

    def _on_del_event(self) -> None:
        r = self.ev_tbl.currentRow()
        if 0 <= r < len(self.store.events):
            self.store.events.pop(r)
            self.store.dirty_events = True
            self._refresh_tab_events()
            self._update_save_btn()

    def _edit_cur_ev(self, key: str, val: Any) -> None:
        if self._reloading:
            return
        r = self.ev_tbl.currentRow()
        if 0 <= r < len(self.store.events):
            self.store.events[r][key] = val
            self.store.dirty_events = True
            self._update_save_btn()

    def _on_pick_event_item(self) -> None:
        r = self.ev_tbl.currentRow()
        if r < 0 or r >= len(self.store.events):
            return
        dlg = ItemCatalogDialog(self.db, self.store, picker_only=True, parent=self)
        if dlg.exec() == QDialog.Accepted and dlg.picked_result:
            cat, iid, qty = dlg.picked_result
            ev = self.store.events[r]
            ev["itemCat"] = cat
            ev["itemId"] = iid
            ev["itemQty"] = qty
            self.store.dirty_events = True
            self._on_ev_selected(r)
            self._update_save_btn()

    def _on_create_backup(self) -> None:
        bk = self.store.create_backup()
        if bk:
            self._refresh_tab_system()
            self.statusBar().showMessage(TR(f"Đã tạo backup: {bk}", f"Backup created: {bk}"))

    def _on_restore_backup(self) -> None:
        it = self.bk_list.currentItem()
        if not it:
            return
        name = it.text()
        if QMessageBox.question(
            self, TR("Khôi phục?", "Restore?"),
            TR(f"Khôi phục toàn bộ save từ {name}?", f"Restore all saves from {name}?"),
        ) == QMessageBox.Yes:
            self.store.restore_backup(name)
            self._refresh_all()

    def _on_show_log(self) -> None:
        lines = self.store.read_log_tail(200)
        self.sys_view.setPlainText("\n".join(lines) if lines else TR("Không tìm thấy logs/latest.log", "logs/latest.log not found."))

    def _on_show_raw_json(self) -> None:
        if not self.store.char_doc:
            self.sys_view.setPlainText("{}")
            return
        self.sys_view.setPlainText(json.dumps(self.store.char_doc, ensure_ascii=False, indent=2))

    def _on_open_folder(self) -> None:
        start = str(self.store.saves_dir or Path.home())
        d = QFileDialog.getExistingDirectory(self, TR("Chọn Thư Mục Save (saves/ hoặc 9dragons_nx/)", "Select Save Folder"), start)
        if d:
            self.load_folder(Path(d))

    def _on_char_combo_changed(self, idx: int) -> None:
        if self._reloading or idx < 0:
            return
        if self.store.dirty_char:
            res = QMessageBox.question(
                self, TR("Lưu nhân vật hiện tại?", "Save Current Character?"),
                TR("Nhân vật hiện tại có thay đổi chưa lưu. Lưu trước khi chuyển?", "Save pending character edits before switching?"),
                QMessageBox.Yes | QMessageBox.No | QMessageBox.Cancel,
            )
            if res == QMessageBox.Cancel:
                self._reloading = True
                self.char_cb.setCurrentIndex(self.store.active_char_idx)
                self._reloading = False
                return
            if res == QMessageBox.Yes:
                self.store.save_all()
        self.store.select_character(idx)
        self._refresh_all()

    def _on_new_char(self) -> None:
        if not self.store.is_loaded():
            return
        nm, ok = QInputDialog.getText(self, TR("Tạo Nhân Vật Mới", "Create Character"), TR("Tên nhân vật:", "Character Name:"), text="HiepKhach")
        if ok and nm.strip():
            self.store.create_character(nm.strip(), False, 0)
            self._refresh_all()

    def _on_clone_char(self) -> None:
        if not self.store.char_doc:
            return
        nm, ok = QInputDialog.getText(self, TR("Nhân Bản Nhân Vật", "Clone Character"), TR("Tên bản sao:", "Cloned Name:"), text=str(self.store.char_doc.get("name", "")) + "_2")
        if ok and nm.strip():
            self.store.clone_active_character(nm.strip())
            self._refresh_all()

    def _on_del_char(self) -> None:
        if not self.store.char_doc:
            return
        if QMessageBox.question(
            self, TR("Xóa nhân vật?", "Delete Character?"),
            TR(f"Xóa vĩnh viễn {self.store.char_doc.get('name')}?", f"Delete {self.store.char_doc.get('name')}?"),
        ) == QMessageBox.Yes:
            self.store.delete_active_character()
            self._refresh_all()

    def _on_reload(self) -> None:
        self.store.reload_all()
        self._refresh_all()

    def _on_save(self) -> None:
        msg = self.store.save_all()
        self._update_save_btn()
        self._refresh_tab_system()
        self.statusBar().showMessage(msg)

    def _on_toggle_lang(self) -> None:
        LANG.toggle()
        self._apply_lang_texts()
        self._refresh_all()
