import sys
from pathlib import Path

from PySide6.QtGui import QIcon
from PySide6.QtWidgets import QApplication

from gamedb import GameDB
from save_model import SaveStore
from ui_main import MainWindow, QSS_DARK


def main() -> int:
    selftest = "--self-test" in sys.argv
    log_path = Path(sys.executable).resolve().parent / "selftest.log" if getattr(sys, "frozen", False) \
        else Path(__file__).resolve().parent / "selftest.log"
    if selftest:
        try:
            app = QApplication(sys.argv)
            db = GameDB()
            assert len(db.items) > 7000, f"Expected >7000 items, got {len(db.items)} (data_dir={db.data_dir})"
            assert len(db.sets) >= 170, f"Expected >=170 sets, got {len(db.sets)}"
            assert db.icons is not None and len(db.icons._tbl) > 3000, "icons.bin not loaded"
            log_path.write_text(
                f"SELF_TEST_OK items={len(db.items)} sets={len(db.sets)} titles={len(db.titles)} data={db.data_dir}\n",
                encoding="utf-8")
            return 0
        except Exception:
            import traceback
            log_path.write_text(traceback.format_exc(), encoding="utf-8")
            return 1

    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    app.setStyleSheet(QSS_DARK)

    db = GameDB()
    ico_png = db.data_dir / "admin_tool.png"
    if ico_png.is_file():
        app.setWindowIcon(QIcon(str(ico_png)))

    store = SaveStore()

    for arg in sys.argv[1:]:
        p = Path(arg)
        if p.is_dir():
            store.open_folder(p)
            break

    win = MainWindow(db, store)
    win.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
