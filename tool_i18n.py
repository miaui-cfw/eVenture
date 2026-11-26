"""
@file tool_i18n.py
@brief Interface language of the eVenture tools (cyoa_converter, parse_book, split_pdf;
       eVenture Studio reads and writes the same setting):
       English by default, Spanish as an option. Standard library only (parse_book runs in
       cyoa_env without Qt).

The language is shared by every tool: ~/.config/MiaUI/eventure-tools.json {"ui_lang": "en"},
overridden by the EVENTURE_UI_LANG environment variable (gui.py passes it to parse_book).
It is the language of the tools themselves, not of the books (that is the book's "language").

Each module writes its strings in English and keeps its own Spanish table:
    _ES = {"Open…": "Abrir…", "§ {name} created": "§ {name} creado"}
    tr = tool_i18n.translator(_ES)
    tr("Open…");  tr("§ {name} created", name=n)
"""

import json
import os
from pathlib import Path
from typing import Callable

LANGUAGES: tuple[tuple[str, str], ...] = (("en", "English"), ("es", "Español"))
_CONFIG = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config")) / "MiaUI" / "eventure-tools.json"


def language() -> str:
    """@brief The interface language: EVENTURE_UI_LANG, else the saved one, else "en"."""
    env = os.environ.get("EVENTURE_UI_LANG", "")
    if env in dict(LANGUAGES):
        return env
    try:
        saved = json.loads(_CONFIG.read_text(encoding="utf-8")).get("ui_lang", "en")
    except (OSError, ValueError, AttributeError):
        saved = "en"
    return saved if saved in dict(LANGUAGES) else "en"


def set_language(lang: str) -> None:
    """
    @brief Save the interface language for every tool (applies when a tool starts).
    @param lang "en" or "es".
    """
    try:
        data = json.loads(_CONFIG.read_text(encoding="utf-8"))
        data = data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        data = {}
    data["ui_lang"] = lang
    _CONFIG.parent.mkdir(parents=True, exist_ok=True)
    _CONFIG.write_text(json.dumps(data), encoding="utf-8")


def translator(es: dict[str, str]) -> Callable[..., str]:
    """
    @brief A tr() for one module: the English text, or its Spanish entry when the interface is
           Spanish (missing entries stay English); keyword arguments fill {fields}.
    @param es English -> Spanish table of the module.
    @return tr(text, **fields) -> str.
    """
    table = es if language() == "es" else {}

    def tr(text: str, **fields: object) -> str:
        """@brief text in the interface language, with its {fields} filled."""
        out = table.get(text, text)
        return out.format(**fields) if fields else out

    return tr
