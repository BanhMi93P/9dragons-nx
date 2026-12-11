import json
from pathlib import Path


class LangManager:
    """Manages bilingual Vietnamese (0) / English (1) UI state and persistence."""

    def __init__(self) -> None:
        self.cfg_path = Path.home() / ".9d_save_editor_pc.json"
        self.lang = 0
        self.last_dir = ""
        self._load()

    def _load(self) -> None:
        try:
            if self.cfg_path.is_file():
                data = json.loads(self.cfg_path.read_text(encoding="utf-8"))
                self.lang = 1 if int(data.get("lang", 0)) else 0
                self.last_dir = str(data.get("last_dir", "") or "")
        except Exception:
            pass

    def save(self) -> None:
        try:
            self.cfg_path.write_text(
                json.dumps({"lang": self.lang, "last_dir": self.last_dir}, ensure_ascii=False, indent=2),
                encoding="utf-8",
            )
        except Exception:
            pass

    def toggle(self) -> int:
        self.lang = 0 if self.lang else 1
        self.save()
        return self.lang

    def tr(self, vi: str, en: str) -> str:
        return en if self.lang else vi


LANG = LangManager()


def TR(vi: str, en: str) -> str:
    return LANG.tr(vi, en)
