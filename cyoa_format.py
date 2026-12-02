"""
@file cyoa_format.py
@brief The .cyoa format's own metadata, shared by the Python tools that write a book
       (parse_book.py; eVenture Studio has the same in studio/book.c): standard library only.

A book carries, before its other keys:
  "format_version": 1            the format it is written in (NekoReader refuses a newer one)
  "generator": "parse_book 1.0"  the tool and version that last wrote it
  "requires": ["items", ...]     the features it uses, as NekoReader's book_loader.c names them
Books without them are read as version 1 with no requirements.
"""

import re

FORMAT_VERSION = 1

# Feature tags (NekoReader book_loader.c cyoa_features[] must know each one).
FEATURES: tuple[str, ...] = ("special_pages", "events", "images", "vector_art", "plates", "items")

_PLATE = re.compile(r"<img:[^>\s]+")


def features(book: dict) -> list[str]:
    """
    @brief The features a book uses, in FEATURES order.
    @param book The book (its "nodes").
    @return Feature tags:
            special_pages  a node of "type" "special" (contents pages: intro, glossary, maps; unlocked_by / replaces)
            events         a node with an "event", or an event node ("type": "event")
            images         a node with a scanned picture ("image")
            vector_art     a node with a vector drawing ("art")
            plates         <img:N> tags placing another node's picture in a text
            items          an "item" on a page (its event "give" / "take") or "needs" on a choice
    """
    used: set[str] = set()
    for node in (book.get("nodes") or {}).values():
        if not isinstance(node, dict):
            continue
        kind = node.get("type")
        if kind == "special":
            used.add("special_pages")
        if node.get("event") or kind == "event":
            used.add("events")
        if node.get("image"):
            used.add("images")
        if node.get("art"):
            used.add("vector_art")
        if _PLATE.search(str(node.get("text", ""))):
            used.add("plates")
        if node.get("item") or any(isinstance(c, dict) and c.get("needs") for c in node.get("choices") or []):
            used.add("items")
    return [f for f in FEATURES if f in used]


def stamp(book: dict, generator: str) -> dict:
    """
    @brief A book with its metadata brought up to date, first in the file (the rest unchanged, in order).
    @param book      The book.
    @param generator The writing tool and its version ("parse_book 1.0").
    @return A new dict: format_version, generator, requires, then the book's other keys.
    """
    rest = {k: v for k, v in book.items() if k not in ("format_version", "generator", "requires")}
    return {"format_version": FORMAT_VERSION, "generator": generator, "requires": features(book), **rest}
