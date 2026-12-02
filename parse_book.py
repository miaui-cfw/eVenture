#!/usr/bin/env python3
import argparse
import difflib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile
from collections import defaultdict, deque
from pathlib import Path
from typing import Callable

import cv2
import numpy as np
import ollama
import pypdfium2 as pdfium
from PIL import Image, ImageOps
from pydantic import BaseModel

import cyoa_format
import tool_i18n

GENERATOR = "parse_book 1.0"  # "generator" of the books this tool writes

_ES: dict[str, str] = {  # interface messages: English -> Spanish (tool_i18n; the books' own language is LANG)
    'Page {page}: a choices-only page, its cropped plate removed.':
        'Pág. {page}: página de solo opciones, se quita la lámina recortada.',
    "The start of the story can't be found: give \"Story start {N}\".":
        'No se encuentra el inicio de la historia: indica «Inicio de la historia {N}».',
    "The page numbers couldn't be read: give \"Book page on that block\".":
        'No se pudieron leer los números de página: indica «Pág. del libro en ese bloque».',
    'Structure: introduction {{{intro}}}, story from {{{first}}} = page {page} (pages {source}).':
        'Estructura: introducción {{{intro}}}, historia desde {{{first}}} = página {page} (páginas {source}).',
    'given by hand':
        'a mano',
    'read off the scan':
        'leídas del escaneo',
    'Plates without a page number: {names}.':
        'Láminas sin número de página: {names}.',
    'WARNING: the scan lacks pages {pages}.':
        'AVISO: al escaneo le faltan las páginas {pages}.',
    'WARNING: pages repeated in the scan: {pages} (the first one is used).':
        'AVISO: páginas repetidas en el escaneo: {pages} (se usa la primera).',
    'Rescuing {n} italic blocks under a horizontal rule with Marker OCR...':
        'Rescatando {n} bloques en cursiva bajo raya horizontal con Marker OCR...',
    'Page {page}: the model returned badly escaped text; the clean OCR is used.':
        'Pág. {page}: el modelo devolvió el texto mal escapado; se usa el OCR limpio.',
    'Page {page}: the model dropped dialogue quotes; the clean OCR is used.':
        'Pág. {page}: el modelo quitó comillas del diálogo; se usa el OCR limpio.',
    'Page {page}: the model changed the text too much ({drift:.0%}); the clean OCR is used.':
        'Pág. {page}: el modelo cambió demasiado el texto ({drift:.0%}); se usa el OCR limpio.',
    "Picture caption, page {page}: '{caption}'":
        "Pie de ilustración pág. {page}: '{caption}'",
    'Plate page {page} placed at the start of page {host}.':
        'Lámina pág. {page} colocada al principio de la pág. {host}.',
    'Page {page}: the plate copied from another page is removed ({page} will show it with <img:N>).':
        'Pág. {page}: se quita la lámina copiada de otra página ({page} la mostrará con <img:N>).',
    'Page {page}: a caption without a picture is removed.':
        'Pág. {page}: se quita un pie de ilustración sin ilustración.',
    '\n--- Branches no jump leads to: diagnosis ---':
        '\n--- Diagnóstico de ramas sin salto de entrada ---',
    '\n  * Branch page {page} (PDF {{{block}}}): "{text}..."':
        '\n  * Rama Pág. {page} (PDF {{{block}}}): "{text}..."',
    '    -> Candidate page {page} (PDF {{{block}}}, matches {hits}) | Current jumps: {jumps}':
        '    -> Candidata Pág. {page} (PDF {{{block}}}, coincide {hits}) | Saltos actuales: {jumps}',
    '{path} not found':
        'No se encontró {path}',
    'Page {page}: dropped jumps not printed on the page {targets}':
        'Pág. {page}: descartados saltos no impresos en la página {targets}',
    'Page {page}: linear jump replaced by {targets}':
        'Pág. {page}: salto lineal reemplazado por {targets}',
    'Page {page}: missing jumps added {targets}':
        'Pág. {page}: añadidos saltos faltantes {targets}',
    'Page {page} (PDF {{{block}}}): decision rule found at y={y} (current choices: {n}); checking the text under the rule...':
        'Pág. {page} (PDF {{{block}}}): detectada raya de decisión en y={y} (opciones actuales: {n}); comprobando texto bajo raya...',
    'Page {page}: jumps rescued under a horizontal rule -> {targets}':
        'Pág. {page}: rescatados saltos bajo raya horizontal -> {targets}',
    'Page {page}: jumps added under a horizontal rule -> {targets}':
        'Pág. {page}: añadidos saltos bajo raya horizontal -> {targets}',
    '\n=== REPAIR DONE ({n} pages fixed) ===':
        '\n=== REPARACIÓN COMPLETADA ({n} páginas corregidas) ===',
    'Backup of the previous book: {name}.bak':
        'Copia de seguridad del libro anterior: {name}.bak',
    'Broken links found:':
        'Enlaces rotos detectados:',
    "  - Page {src} -> '{label}' points to {dst}":
        "  - Página {src} -> '{label}' apunta a {dst}",
    'Graph 100% sound: every jump leads to a valid page.':
        'Grafo 100% íntegro: todos los saltos apuntan a páginas válidas.',
    '\n=== DECISION TREE AND ENDINGS ===\nReachable: {reached}/{total} | Total routes: {routes} | Endings: {endings}':
        '\n=== ÁRBOL DE DECISIONES Y FINALES ===\nAlcanzables: {reached}/{total} | Rutas totales: {routes} | Finales: {endings}',
    'Orphan pages: {pages}':
        'Páginas huérfanas: {pages}',
    'VICTORY':
        'VICTORIA',
    'DEFEAT ':
        'DERROTA ',
    '  #{rank:02d} [{tag}] Page {page:>3} | {score} pts | {routes} routes | ~{decisions} decisions':
        '  #{rank:02d} [{tag}] Pág. {page:>3} | {score} pts | {routes} rutas | ~{decisions} decisiones',
    '{path} already exists: pick another name or confirm you want to replace it.':
        '{path} ya existe: elige otro nombre o confirma que quieres sustituirlo.',
    'Previous pictures kept in {name}':
        'Ilustraciones anteriores guardadas en {name}',
    'PDF loaded for structure and pictures: {name}':
        'PDF cargado para estructura e ilustraciones: {name}',
    'Cleaning the introduction (PDF {{{block}}})...':
        'Limpiando introducción (PDF {{{block}}})...',
    'Cancelled by the user.':
        'Proceso cancelado por el usuario.',
    "Closing section that isn't played found at PDF {{{block}}}; the story stops.":
        'Detectada sección final no jugable en PDF {{{block}}}; deteniendo historia.',
    'Processing PDF {{{block}}} -> Page {page}...':
        'Procesando PDF {{{block}}} -> Página {page}...',
    'Picture extracted on page {page}: {name}':
        'Ilustración extraída en página {page}: {name}',
    'Note PDF {{{block}}} (page {page}): horizontal decision rule found in the PDF.':
        'Aviso PDF {{{block}}} (Pág. {page}): raya horizontal de decisión detectada en PDF.',
    '\n=== QUICK GRAPH TEST (NO AI) ===\nStart page: {start} | Total pages: {total}':
        '\n=== TEST RÁPIDO DE GRAFO (SIN IA) ===\nPágina inicio: {start} | Total páginas: {total}',
    '\nBook written: {path} ({pages} pages, {pictures} pictures in {folder}/)':
        '\nLibro escrito: {path} ({pages} páginas, {pictures} ilustraciones en {folder}/)',
    'Next step: open it in the creator and turn the pictures (in yellow) into vectors with Art Studio.':
        'Siguiente paso: ábrelo en el creador y pasa las ilustraciones (en amarillo) a vectorial con Art Studio.',
    'Turns an OCR gamebook (Marker Markdown + PDF) into a .cyoa book for NekoReader.':
        'Convierte un librojuego OCR (Marker Markdown + PDF) en un libro .cyoa para NekoReader.',
    'Markdown file made by Marker':
        'Archivo .md generado por marker',
    'Output .cyoa file':
        'Archivo .cyoa de salida',
    'Book config JSON file':
        'Archivo JSON de configuración del libro',
    'Single-page PDF to extract the pictures from':
        'PDF de páginas sueltas para extraer ilustraciones',
    'Pictures folder (input or output)':
        'Carpeta de imágenes (entrada o salida)',
    "Overrides the book's title":
        'Sobrescribe el título del libro',
    "Overrides the book's author":
        'Sobrescribe el autor del libro',
    'Ollama model for the text (e.g. qwen2.5:14b)':
        'Modelo de Ollama para el texto (ej. qwen2.5:14b)',
    'Checks the graph in 0.1 s without Ollama':
        'Verifica el grafo en 0.1s sin usar Ollama',
    'Replaces an existing .cyoa (kept as .bak, its pictures as _img.bak)':
        'Sustituye un .cyoa existente (queda como .bak y sus ilustraciones como _img.bak)',
    'Repairs the jumps of an existing .cyoa/.json without AI':
        'Repara saltos en un .cyoa/.json ya generado sin IA',
    "Saves a config.json template and exits ('-' = standard output)":
        "Guarda una plantilla config.json y sale ('-' = salida)",
    'Shows the decision tree and endings of a .cyoa and exits':
        'Muestra el árbol de decisiones y los finales de un .cyoa y sale',
    "Writes '@@PROGRESS done total' lines (for gui.py)":
        "Escribe líneas '@@PROGRESS hechas total' (para gui.py)",
    "Makes the per-page .md from the PDF's text layer (no Marker) and exits":
        'Crea el .md por páginas desde la capa de texto del PDF (sin Marker) y sale',
    'Book language (es, en)':
        'Idioma del libro (es, en)',
    'Template saved in {path}':
        'Plantilla guardada en {path}',
    "The PDF's text layer is no good (quality {quality:.2f}): use Marker.":
        'La capa de texto del PDF no sirve (calidad {quality:.2f}): usa Marker.',
    'Text layer quality {quality:.2f}: {path} ({pages} pages)':
        'Calidad de la capa de texto {quality:.2f}: {path} ({pages} páginas)',
    '=== DECISION TREE: {title} ===':
        '=== ÁRBOL DE DECISIONES: {title} ===',
    'Possible routes: {routes} | Loops: {loops}':
        'Rutas posibles: {routes} | Bucles: {loops}',
    '     Page {page}: "{preview}"':
        '     Pág. {page}: "{preview}"',
    '-i/--input-md and -o/--output are needed':
        'hacen falta -i/--input-md y -o/--output',
}
tr = tool_i18n.translator(_ES)


class Choice(BaseModel):
    """@brief One printed jump: a short action label and the target page."""

    label: str
    target: str


class EndingCheck(BaseModel):
    """@brief The model's answer about an ending page: is the hero alive, and how it ends."""

    hero_alive: bool
    outcome: str  # "death" / "victory"


class PageParsed(BaseModel):
    """@brief The model's answer for one story page."""

    text: str
    choices: list[Choice]
    ending: str | None = None  # "death", "victory", or None


SYSTEM_PROMPT = """Eres el editor de un librojuego en español (colección «Aventura sin Fin»). Recibes el texto OCR de UNA página y devuelves un JSON con "text", "choices" y "ending".

TEXTO ("text"):
- Copia la narración ÍNTEGRA y en el mismo orden. No resumas, no añadas, no cambies palabras ni el estilo: solo corrige errores de OCR.
- Errores típicos del OCR: palabras partidas ("Aun- que", "en. trada" -> "Aunque", "entrada"); "i" o "I" en lugar de "¡" ("iAjá!" -> "¡Ajá!"); "é", "è", "c", "i" o "«" en lugar de "¿" ("épodrías" -> "¿podrías", "èverdad?" -> "¿verdad?", "«Dónde aprendiste?" -> "¿Dónde aprendiste?"); letras confundidas ("halling" -> "halfling", "imvestigar" -> "investigar"); restos de LaTeX ($, \\mathrm); la letra capital perdida al empezar un capítulo ("NCABEZAS un grupo" -> "Encabezas un grupo").
- Diálogos: raya "–" al empezar cada intervención (el OCR a veces pone "-").
- Separa los párrafos con una línea en blanco. Quita números de página sueltos, encabezados y títulos de la colección.
- Quita del texto TODAS las instrucciones de salto. Las listas "1. Si ..., pasa a la página N" desaparecen enteras. En una frase narrativa seguida de un salto ("Cuando has entrado en calor te diriges hacia la cueva. Pasa a la página 55.") conserva la frase y quita solo el salto.
- Quita "FIN" y la coletilla "De esta aventura, vuelve al principio y elige de nuevo".

OPCIONES ("choices"): una por cada salto impreso, en el orden de la página.
- "target": solo los dígitos de la página de destino.
- "label": la acción, breve y en infinitivo (2 a 7 palabras, máximo 50 caracteres), sin "Si", sin "pasa a la página" y sin punto final. Ejemplos: "Si prefieres entrar y combatir con la criatura, pasa a la página 114" -> "Entrar y combatir con la criatura"; "Si resuelves volver a buscar a tus amigos" -> "Volver a buscar a tus amigos"; "Si decides enfrentarte al ogro" -> "Enfrentarte al ogro". Para un salto suelto (sin "Si"), nombra la acción que el héroe hace o se propone al final de la página: "...cruzas el puente hacia la torre. Pasa a la página 87" -> "Cruzar el puente hacia la torre". La etiqueta nombra la acción del héroe, nunca lleva números de página y va bien escrita aunque el OCR no lo esté.
- Si la página no imprime ningún salto, "choices" es [] (la historia sigue en la página siguiente).

FINAL ("ending"), solo si la página termina con "FIN":
- "death": el héroe (tú) muere, cae prisionero sin escapatoria, pierde algo imprescindible para su misión o la aventura acaba en fracaso. Si tú mueres es "death" aunque la página acabe con un compañero a salvo (que vuelve a casa a contar tu historia).
- "victory": el héroe sale con vida y la historia acaba bien o a salvo (vuelve a casa, cumple la misión, puede informar de lo que sabe).
- Sin "FIN": null.

Responde solo con el JSON, siempre en español."""


# Worked examples, invented (no book's names or scenes): a numbered choice list with typical OCR
# errors, a single narrative jump, a death and a victory. Sent before each page.
FEW_SHOT = [
    ("PÁGINA 40:\n\nEl pasillo se divide en dos. Por la izquierda llega un olor a humo; por la derecha, un "
     "rumor de agua. iQué haces?\n\n1. Si decides seguir el olor a humo,  pasa a la página 52.  \n"
     "2. Si prefieres ir hacia el agua, pasa  a la pdgina 61.",
     {"text": "El pasillo se divide en dos. Por la izquierda llega un olor a humo; por la derecha, un rumor de "
              "agua. ¿Qué haces?",
      "choices": [{"label": "Seguir el olor a humo", "target": "52"}, {"label": "Ir hacia el agua", "target": "61"}],
      "ending": None}),
    ("PÁGINA 75:\n\n-No te fíes de él –susurra tu compañero-. Ese guardia miente.\n\nAsientes en silencio y, "
     "sin perder de vista al guardia, cruzas el puente hacia la to- rre.\n\npasa a la página 87.",
     {"text": "–No te fíes de él –susurra tu compañero–. Ese guardia miente.\n\nAsientes en silencio y, sin perder "
              "de vista al guardia, cruzas el puente hacia la torre.",
      "choices": [{"label": "Cruzar el puente hacia la torre", "target": "87"}], "ending": None}),
    ("PÁGINA 93:\n\nLa losa se cierra sobre ti antes de que puedas reaccionar. Golpeas la piedra hasta que te "
     "sangran los puños, pero nadie te oye. Nadie volverá a saber de ti.\n\n## FIN\n\nDe esta aventura, vuelve "
     "al principio y elige de nuevo.",
     {"text": "La losa se cierra sobre ti antes de que puedas reaccionar. Golpeas la piedra hasta que te sangran los "
              "puños, pero nadie te oye. Nadie volverá a saber de ti.", "choices": [], "ending": "death"}),
    ("PÁGINA 120:\n\nAl amanecer divisas por fin los tejados de tu aldea. Llevas el cofre bajo el brazo y una "
     "sonrisa que no te cabe en la cara. iLo has conseguido!\n\nFIN",
     {"text": "Al amanecer divisas por fin los tejados de tu aldea. Llevas el cofre bajo el brazo y una sonrisa que "
              "no te cabe en la cara. ¡Lo has conseguido!", "choices": [], "ending": "victory"}),
]

CAPTION_MAX = 55  # one italic line under a picture on the console (the creator warns past this)

SYSTEM_PROMPT_EN = """You are the editor of an English gamebook (Endless Quest series, "you" are the hero). You receive the OCR text of ONE page and return a JSON with "text", "choices" and "ending".

TEXT ("text"):
- Copy the narration in FULL and in the same order. Do not summarise, add or reword anything: only fix OCR errors.
- Typical OCR errors: words split across lines ("ani- mals" -> "animals"); "h" read for "li" ("strugghng" -> "struggling", "disbeheving" -> "disbelieving"); words run together ("ofyour" -> "of your"); broken quotes ('\'\'Hurry,' -> '"Hurry,', "Tm" -> "I'm", "youVe" -> "you've"); stray symbols.
- Dialogue in straight double quotes "...". Separate paragraphs with one blank line. Remove loose page numbers, running heads and series titles.
- Remove EVERY jump instruction from the text. Numbered lists "1. If you ..., turn to page N" go entirely. In a narrative sentence followed by a jump ("You head for the cave. Turn to page 55.") keep the sentence and remove only the jump.
- Remove "THE END".

CHOICES ("choices"): one per printed jump, in page order.
- "target": the target page digits only.
- "label": the action, short, as an imperative (2 to 7 words, at most 50 characters), no "If you", no "turn to page", no final full stop. Examples: "If you choose to go left, turn to page 94" -> "Go left"; "If you decide to fight the ogre" -> "Fight the ogre"; a single jump after "...you cross the bridge to the tower. Turn to page 87" -> "Cross the bridge to the tower"; "...The corridor bends to the right. Please turn to page 23" -> "Follow the corridor". A label names the hero's action: never "Please", never page numbers, and spelled correctly even if the OCR is not ("Shp unseen" -> "Slip unseen").
- If the page prints no jump, "choices" is [] (the story goes on overleaf).

ENDING ("ending"), only if the page ends with "THE END":
- "death": the hero ("you") dies, is captured with no escape, loses something essential to the quest, or the adventure ends in failure. If you die, it is "death" even when the page ends with a companion getting away safely (going home to tell your story).
- "victory": you get away alive and the story ends well or in safety (return home, complete the quest, can report what you learned).
- No "THE END": null.

Answer only with the JSON, in English."""

# Worked examples, invented (no book's names or scenes), as FEW_SHOT.
FEW_SHOT_EN = [
    ("PAGE 40:\n\nThe passage splits in two. From the left comes a smell of smoke; from the right, the mur- mur of water. "
     "What will you do?\n\n1. If you choose to follow the smoke, turn to page 52.\n2. If you would rather head for "
     "the water, turn to page 61.",
     {"text": "The passage splits in two. From the left comes a smell of smoke; from the right, the murmur of water. "
              "What will you do?",
      "choices": [{"label": "Follow the smoke", "target": "52"}, {"label": "Head for the water", "target": "61"}],
      "ending": None}),
    ("PAGE 75:\n\n''Don't trust him,\" whispers your companion. \"That guard is lying.\"\nYou nod and, keeping your eyes "
     "on the guard, cross the bridge to the tower.\nTurn to page 87.",
     {"text": "\"Don't trust him,\" whispers your companion. \"That guard is lying.\"\n\nYou nod and, keeping your eyes "
              "on the guard, cross the bridge to the tower.",
      "choices": [{"label": "Cross the bridge to the tower", "target": "87"}], "ending": None}),
    ("PAGE 93:\n\nThe slab slams shut before you can react. You pound on the stone until your fists bleed, but no one "
     "hears you. No one will ever know what became of you.\nTHE END",
     {"text": "The slab slams shut before you can react. You pound on the stone until your fists bleed, but no one "
              "hears you. No one will ever know what became of you.", "choices": [], "ending": "death"}),
    ("PAGE 120:\n\nAt dawn you see the roofs of your village at last. The chest is under your arm and you cannot stop "
     "smiling. You did it!\nTHE END",
     {"text": "At dawn you see the roofs of your village at last. The chest is under your arm and you cannot stop "
              "smiling. You did it!", "choices": [], "ending": "victory"}),
]

# Everything that depends on the book's language. use_language() picks the active one.
PROFILES = {
    "es": {
        "system": SYSTEM_PROMPT, "few_shot": FEW_SHOT, "page": "PÁGINA", "continue": "Continuar...",
        "fin": re.compile(r"(?:^|\n)#*\s*FIN\.?\s*(?:\n|$)"),
        "fin_line": r"(?m)^\s*#*\s*FIN\.?\s*$",
        "option_line": re.compile(r"(?im)^\s*(?:\d+\s*[.)-]\s*)?Si\b[^\n]*p[áa]gina\s*\d+[^\n]*$"),
        "jump_clause": re.compile(r"(?i)[,;:]?[ \t]*\(?[ \t]*(?:y\s+)?(?:pasa|ve|dir[íi]gete|vuelve|contin[úu]a)\s+"
                                  r"(?:a\s+)?(?:la\s+)?p[áa]gina\s*\d+[ \t]*\)?"),
        "restart_line": re.compile(r"(?im)^\s*De esta aventura,?\s*vuelve al principio[^\n]*$"),
        "label_if": re.compile(r"(?i)^si\s+(?:(?:decides|prefieres|resuelves|optas por|eliges|quieres|intentas|deseas)"
                               r"\s+)?"),
        "label_tail": re.compile(r"(?i)(?:\s+(?:ni|y|o|e|u|de|del|la|las|el|los|en|con|a|al|por|para|que|sin|tu|tus|"
                                 r"su|sus))+$"),
        "page_word": r"\d|p[áa]gina",
        "intro": r"ATENCI[OÓ]N",
        "index": ("ÍNDICE DE SERES", "INDICE DE SERES"),
        "stop": ["ÍNDICE DE SERES Y MONSTRUOS", "INDICE DE SERES Y MONSTRUOS", "TÚ ERES EL HÉROE DE LA AVENTURA",
                 "TU ERES EL HEROE DE LA AVENTURA"],
        "spanish_marks": True,
        "clean": ("Eres el corrector de un librojuego en español. Corrige SOLO los errores de OCR del texto: palabras "
                  "partidas (\"AVEN- TURA\" -> \"AVENTURA\"), signos ¡ ¿ mal leídos (\"IATENCION!\" -> \"¡ATENCIÓN!\", "
                  "\"iAjá!\" -> \"¡Ajá!\"), tildes perdidas y restos de LaTeX. No resumas ni reescribas: copia todo el "
                  "texto. Conserva los títulos con \"## \" y separa los párrafos con una línea en blanco. Quita los "
                  "números de página sueltos. Responde únicamente con el texto corregido."),
        "caption": ("Eres el editor de un librojuego de fantasía en español. Entre estas páginas hay una ilustración. "
                    "Escribe su pie: la escena más visual de esas páginas en UNA frase de 4 a 8 palabras (máximo 50 "
                    "caracteres), en presente, sin punto final ni comillas, con los nombres del texto. Responde solo "
                    "con la frase, en español."),
        "shorten": ("Acorta este pie de ilustración a como máximo {n} caracteres sin cambiar su sentido ni los nombres. "
                    "Sin punto final ni comillas. Responde solo con el pie, en español."),
    },
    "en": {
        "system": SYSTEM_PROMPT_EN, "few_shot": FEW_SHOT_EN, "page": "PAGE", "continue": "Continue...",
        "fin": re.compile(r"(?:^|\n)#*\s*THE\s+END\b\.?"),  # often followed by the restart line on the same line
        "fin_line": r"(?m)^\s*#*\s*THE\s+END\b\.?",
        "option_line": re.compile(r"(?im)^\s*(?:\d+\s*[.)-]\s*)?If\b[^\n]*\bpage\s*\d+[^\n]*$"),
        "jump_clause": re.compile(r"(?i)[,;:]?[ \t]*\(?[ \t]*(?:please\s+)?(?:and\s+)?(?:turn|go)\s+(?:to\s+(?:page\s*)?|page\s*)\d+[ \t]*\)?"),
        "restart_line": re.compile(r"(?i)(?:For another adventure,?\s*)?go back to the beginning[^\n]*"),
        "label_if": re.compile(r"(?i)^(?:please\b\s*|if\s+you\s+)(?:(?:choose|decide|wish|want|prefer|would\s+rather|would\s+like|"
                               r"would\s+prefer|elect)\s+(?:to\s+)?)?"),
        "label_tail": re.compile(r"(?i)(?:\s+(?:and|or|nor|of|the|a|an|to|in|on|at|with|for|by|from|your|his|her|"
                                 r"their|that))+$"),
        "page_word": r"\d|\bpage\b",
        "intro": r"\bwelcome to\b|\bATTENTION\b",
        "index": ("GLOSSARY", "INDEX OF MONSTERS"),
        "stop": ["GLOSSARY", "THE ADVENTURE CONTINUES", "BASIC SET"],
        "spanish_marks": False,
        "clean": ("You proofread an English gamebook. Fix ONLY the OCR errors in the text: words split across lines, "
                  "\"h\" read for \"li\", words run together (\"ofyour\" -> \"of your\"), broken quotes and stray "
                  "symbols. Do not summarise or reword: copy all of the text. Keep \"## \" headings and separate "
                  "paragraphs with one blank line. Remove loose page numbers. Answer only with the corrected text."),
        "caption": ("You are the editor of an English fantasy gamebook. There is an illustration between these pages. "
                    "Write its caption: the most visual scene of those pages in ONE sentence of 4 to 8 words (at most "
                    "50 characters), present tense, no final full stop or quotes, using the names in the text. Answer "
                    "only with the sentence, in English."),
        "shorten": ("Shorten this illustration caption to at most {n} characters without changing its meaning or the "
                    "names. No final full stop or quotes. Answer only with the caption, in English."),
    },
}
PROFILES["es"]["ending"] = (
    "Lee esta última página de una aventura de librojuego, escrita en segunda persona (el héroe eres «tú»). "
    "Responde en JSON: \"hero_alive\": ¿sigue vivo el héroe al final de la página? (false si muere, si se dice "
    "que murió o se habla de su pérdida, aunque otro personaje sobreviva y cuente su historia); \"outcome\": "
    "\"death\" si muere, cae prisionero sin escapatoria o la misión fracasa para siempre; \"victory\" si sale con "
    "vida y la historia acaba bien o a salvo.")
PROFILES["en"]["ending"] = (
    "Read this last page of a gamebook adventure, written in the second person (the hero is \"you\"). Answer in "
    "JSON: \"hero_alive\": is the hero still alive at the end of the page? (false if you die, are said to have died, "
    "or a companion speaks of your loss, even if that companion survives and tells your story); \"outcome\": "
    "\"death\" if you die, are captured with no escape or the quest fails for good; \"victory\" if you get away "
    "alive and the story ends well or in safety.")
LANG = PROFILES["es"]


def use_language(cfg_or_lang: dict | str) -> dict:
    """
    @brief Make a book's language the active one (prompts, examples, jump / ending patterns,
           label style, the "Continue..." label, front / back matter markers).
    @param cfg_or_lang A book config (its "language") or a language code; unknown -> Spanish.
    @return The active profile.
    """
    global LANG
    lang = cfg_or_lang.get("language", "es") if isinstance(cfg_or_lang, dict) else cfg_or_lang
    LANG = PROFILES.get(lang, PROFILES["es"])
    return LANG


def is_continue(choice: dict) -> bool:
    """@brief A plain "go on to the next page" choice, in any of the languages."""
    return any(choice.get("label", "").startswith(p["continue"][:-3]) for p in PROFILES.values())


DEFAULT_CONFIG = {
    "title": "Librojuego",
    "author": "Autor Desconocido",
    "language": "es",
    "intro_pdf_page": None,         # None = detected ("¡ATENCIÓN!" page)
    "first_story_pdf_page": None,   # None = detected (first chapter opening after the introduction)
    "first_story_book_page": None,  # None = every page's printed number read from the scan
    "last_story_pdf_page": None,
    "stop_markers": None,           # None = the language's (end of the story: monster index, adverts)
    "ollama": {
        "model": "qwen2.5:14b",          # OCR clean-up, choices, endings, first captions
        "host": "http://localhost:11434",
        "num_ctx": 8192,                 # the rules + 3 worked examples + one page fit comfortably
        "max_drift": 0.25,               # a cleaned page further than this from its OCR is the model rewriting
    },
    "illustrations": {
        "enabled": True,
        "extract_from_pdf": True,
        "pad_px": 26,              # frame trimmed off each scan
        "generate_captions": True,
        "place_plates": True,      # unreachable picture pages: <img:N> in the page they illustrate
    },
}


def deep_merge(base: dict, override: dict) -> dict:
    result = dict(base)
    for k, v in override.items():
        if isinstance(v, dict) and isinstance(result.get(k), dict):
            result[k] = deep_merge(result[k], v)
        else:
            result[k] = v
    return result


def chat_with_retry(client: ollama.Client, **kwargs):
    for attempt in range(4):
        try:
            return client.chat(**kwargs)
        except Exception:
            if attempt == 3:
                raise
            time.sleep(2.0 * (attempt + 1))


def normalize_ocr_digits(raw_num: str) -> str:
    compact = re.sub(r"\s+", "", raw_num)
    if not re.search(r"\d", compact):
        return ""
    cleaned = (
        compact.replace("I", "1")
        .replace("l", "1")
        .replace("J", "1")
        .replace("|", "1")
        .replace("O", "0")
        .replace("o", "0")
        .replace("S", "5")
        .replace("Z", "2")
        .replace("A", "4")
        .replace("B", "8")
    )
    return re.sub(r"\D", "", cleaned)


def clean_latex_artifacts(text: str) -> str:
    """@brief Remove Marker's LaTeX maths blocks, join words hyphenated across lines and repair spaced-out page jumps."""
    text = re.sub(r"\\mathrm\{([^}]*)\}", r"\1", text)
    text = re.sub(r"\\&", "&", text)
    text = text.replace("$", "").replace("\\", " ")
    text = re.sub(r"([A-Za-zÁÉÍÓÚÜÑáéíóúüñ])-\s*\n\s*([A-Za-zÁÉÍÓÚÜÑáéíóúüñ])", r"\1\2", text)

    def fix_spaced_jump(m: re.Match) -> str:
        num = normalize_ocr_digits(m.group(1))
        return f"pasa a la página {num}" if num else m.group(0)

    text = re.sub(
        r"p?\s*a\s*[s5]\s*a\s+(?:a\s+)?(?:[lI1|]\s*a\s+)?p\s*[aáde]?\s*[gq]\s*(?:[il1!|]\s*[nmu]|m|r)\s*[aádo]\s+([0-9IlJOZSAB\s]{1,15})(?![A-Za-zÁÉÍÓÚÜÑáéíóúüñ])",
        fix_spaced_jump,
        text,
        flags=re.IGNORECASE,
    )
    return text.strip()


COMMON_WORDS = {
    "the", "and", "you", "to", "of", "a", "is", "in", "your", "it", "that", "he", "his", "with", "as", "for", "on",
    "de", "la", "que", "el", "en", "y", "a", "los", "se", "del", "las", "un", "por", "con", "una", "su", "te", "tu",
}


def text_layer_quality(pdf_doc: pdfium.PdfDocument) -> float:
    """
    @brief How usable a PDF's own text layer is: the share of its words that are the commonest
           English / Spanish words (real prose ~0.25-0.35; a garbage OCR layer ~0.02).
    @param pdf_doc The PDF.
    @return 0..1 (0 when there is no text).
    """
    words = [w.lower() for i in range(len(pdf_doc))
             for w in re.findall(r"[A-Za-zÁÉÍÓÚáéíóúÑñ]+", pdf_doc[i].get_textpage().get_text_range())]
    return sum(w in COMMON_WORDS for w in words) / len(words) if len(words) > 500 else 0.0


def pdf_text_markdown(pdf_doc: pdfium.PdfDocument) -> str:
    """
    @brief Marker-style paginated Markdown ({N}---- blocks) from the PDF's own text layer, for
           scans that already carry good OCR (no Marker run needed): lines joined back into
           paragraphs (a short line ending a sentence closes one; numbered choices and a
           page's printed number start their own), words hyphenated across lines rejoined.
    @param pdf_doc Single-page PDF with a good text layer (text_layer_quality()).
    @return The Markdown.
    """
    out = []
    for i in range(len(pdf_doc)):
        lines = [ln.strip() for ln in pdf_doc[i].get_textpage().get_text_range().replace("\r", "").split("\n")]
        lines = [ln for ln in lines if ln]
        lengths = sorted(len(ln) for ln in lines) or [0]
        full = lengths[len(lengths) // 2]
        paras, cur = [], ""
        for j, ln in enumerate(lines):
            if (j == 0 and re.fullmatch(r"\d{1,3}", ln)) or re.match(r"\d+\s*[.)]\s", ln):
                if cur:
                    paras.append(cur)
                cur = ""
            if cur.endswith(("\ufffe", "-")) and ln[:1].islower():
                cur = cur.rstrip("\ufffe-") + ln
            else:
                cur = (cur + " " + ln).strip() if cur else ln
            if (j == 0 and re.fullmatch(r"\d{1,3}", ln)) or (len(ln) < 0.75 * full and re.search(r"[.!?\"'”]$", ln)):
                paras.append(cur)
                cur = ""
        if cur:
            paras.append(cur)
        out.append(f"{{{i}}}" + "-" * 48 + "\n\n" + "\n\n".join(p.replace("\ufffe", "") for p in paras) + "\n")
    return "\n".join(out)


def split_marker_pages(md_text: str) -> dict[int, str]:
    pattern = re.compile(r"^\{(\d+)\}-+\s*$", re.MULTILINE)
    matches = list(pattern.finditer(md_text))
    pages = {}
    for i, m in enumerate(matches):
        pdf_page = int(m.group(1))
        start = m.end()
        end = matches[i + 1].start() if i + 1 < len(matches) else len(md_text)
        pages[pdf_page] = clean_latex_artifacts(md_text[start:end])
    return pages


def extract_choices_regex(text: str, self_page: str | None = None) -> list[dict]:
    """@brief The page jumps printed on a page, found by regex (tolerant of OCR errors in "página")."""
    normalized = clean_latex_artifacts(text)
    choices = []
    seen_targets = set()

    pag_word = r"(?:p\s*[aáàädeoq]\s*[gq]\s*(?:[iíìïl1!|]\s*[nmu]|m|r)\s*[aáàädo.]?|p[aáde]g\.?|p\.)"
    num_tok = r"([0-9IlJOZSAB](?:\s?[0-9IlJOZSAB]){0,3})(?![A-Za-zÁÉÍÓÚÜÑáéíóúüñ])"

    patterns = [
        re.compile(
            rf"(?:pasa|pa5a|ve|dir[íi]gete|vuelve|retrocede|avanza|contin[úu]a|salta|acude|ir)\s+"
            rf"(?:a\s+)?(?:[lI1]a\s+)?{pag_word}\s*{num_tok}",
            flags=re.IGNORECASE,
        ),
        re.compile(
            rf"(?:p\s*[aáàäde]\s*[gq]\s*(?:[iíìïl1!|]\s*[nmu]|m|r)\s*[aáàädo]|p[aáde]g\.)\s*{num_tok}",
            flags=re.IGNORECASE,
        ),
        re.compile(rf"(?:turn|go)\s+(?:to\s+(?:page\s*)?|page\s*){num_tok}", flags=re.IGNORECASE),  # English (and "turn page N" misprints)
    ]

    for pat in patterns:
        for m in pat.finditer(normalized):
            target = normalize_ocr_digits(m.group(1))
            if not target or target in seen_targets or (self_page and target == self_page):
                continue
            seen_targets.add(target)

            before = normalized[: m.start()].replace("\n", " ").strip().rstrip(",;:- ")
            parts = re.split(r"(?<=[.!?])\s+", before)
            snippet = parts[-1] if parts else before
            if re.search(r"[.!?»]$", before):
                snippet = ""  # standalone "Pasa a la página N": don't borrow the previous sentence
            snippet = re.sub(r"^[\-\*\d.)\s]+", "", snippet).strip()
            # A bare "Pasa a la página N" line leaves only a jump fragment ("a la", "isa a la")
            if not re.search(r"[A-Za-zÁÉÍÓÚÜÑáéíóúüñ]{4,}", snippet):
                snippet = LANG["continue"]
            choices.append({"label": snippet[:75], "target": target})

    return choices


def grounded_choices(choices: list[dict], raw_text: str) -> list[dict]:
    """
    @brief Keep only the choices whose target number really appears in the page's OCR text.

    The LLM sometimes turns a narrative question into an invented jump to the next page;
    a jump is only trusted if its number is printed on the page.

    @param choices Choices as {"label", "target"} dicts.
    @param raw_text The page's OCR Markdown.
    @return The grounded subset, in the original order.
    """
    printed = {c["target"] for c in extract_choices_regex(raw_text)}
    printed |= {n.lstrip("0") for n in re.findall(r"\d+", clean_latex_artifacts(raw_text))}
    return [c for c in choices if str(c.get("target", "")).lstrip("0") in printed]


def drop_choice_page_plates(nodes: dict[str, dict], log_fn: Callable[[str], None] = print):
    """
    @brief Remove the "illustration" from pages whose only content is choices.

    When Marker drops a page's italic choice block, the page is first taken for an
    illustration: its choice text is cropped as a plate and captioned. Once real choices are
    recovered, that plate is just a picture of the choices, so the node loses image + caption.

    @param nodes Book nodes, modified in place.
    @param log_fn Logger.
    """
    for nid, node in nodes.items():
        real = [c for c in node.get("choices", []) if not is_continue(c)]
        if node.get("image") == f"images/{nid}.jpg" and not node.get("text", "").strip() and real:
            node.pop("image", None)
            node.pop("caption", None)
            log_fn(tr("Page {page}: a choices-only page, its cropped plate removed.", page=nid))


# ---------------------------------------------------------------------------
# book structure: which PDF block is which printed page
# ---------------------------------------------------------------------------

def _number_glyphs(pdf_doc: pdfium.PdfDocument, idx: int) -> list[np.ndarray]:
    """
    @brief The printed page number's digits at the top of a page, left to right, each
           normalised to 16 x 24 (empty when the page top holds no short isolated group:
           chapter openings and full-page pictures often print none).
    @param pdf_doc Single-page PDF.
    @param idx     Zero-based page.
    @return Glyph images (0..1 floats).
    """
    im = np.array(pdf_doc[idx].render(scale=2.5).to_pil().convert("L"))
    h, w = im.shape
    band = im[: int(h * 0.13), int(w * 0.04): int(w * 0.96)]
    _, bw = cv2.threshold(band, 0, 255, cv2.THRESH_BINARY_INV + cv2.THRESH_OTSU)
    n, _, st, _ = cv2.connectedComponentsWithStats(bw, 8)
    comps = sorted((st[k] for k in range(1, n) if 12 <= st[k][3] <= 60 and 3 <= st[k][2] <= 50 and st[k][4] > 25),
                   key=lambda c: c[1])
    if not comps:
        return []
    line = sorted((c for c in comps if abs(c[1] - comps[0][1]) < 12 and abs(c[3] - comps[0][3]) < 10),
                  key=lambda c: c[0])
    if len(line) > 3 or any(b[0] - (a[0] + a[2]) >= 25 for a, b in zip(line, line[1:])):
        return []  # a line of text, not a page number
    return [cv2.resize(bw[y:y + hh, x:x + ww], (16, 24), interpolation=cv2.INTER_AREA).astype(np.float32) / 255
            for x, y, ww, hh, _ in line]


def _read_number(glyphs: list[np.ndarray], templates: dict[str, list[np.ndarray]]) -> int | None:
    """@brief A page number from its glyphs by the nearest digit template (None when unsure)."""
    if not glyphs or not templates:
        return None
    digits = ""
    for g in glyphs:
        dist, ch = min((min(float(np.abs(g - t).mean()) for t in ts), ch) for ch, ts in templates.items())
        if dist > 0.25:
            return None
        digits += ch
    return int(digits)


def _offsets(readings: dict[int, int | None]) -> tuple[dict[int, int], set[int]]:
    """
    @brief Page - block for every block, from the page numbers read: a reading counts only
           when a neighbour within 3 blocks agrees on its offset (a misread stands alone);
           blocks between agreeing readings take theirs, others the nearest one's.
    @param readings Block -> page read (or None).
    @return (block -> offset, the blocks sure of theirs: between two agreeing readings).
    """
    seen = sorted((b, r - b) for b, r in readings.items() if r is not None)
    good = [(b, o) for i, (b, o) in enumerate(seen)
            if any(abs(b2 - b) <= 3 and o2 == o for b2, o2 in seen[max(0, i - 3): i + 4] if b2 != b)]
    if not good:
        return {}, set()
    out, sure = {}, set()
    for b in readings:
        left = [x for x in good if x[0] <= b]
        right = [x for x in good if x[0] >= b]
        if left and right and left[-1][1] == right[0][1]:
            out[b] = left[-1][1]
            sure.add(b)
        else:
            out[b] = min(good, key=lambda x: abs(x[0] - b))[1]
    return out, sure


def page_numbers(pdf_doc: pdfium.PdfDocument | None, blocks: dict[int, str]) -> dict[int, int]:
    """
    @brief The printed page number of every Marker block, read from the scan: the digits at
           each page's top are matched against templates the book itself provides (picture
           pages, where Marker keeps the number as a lone line), then the templates grow
           from every page whose number the sequence confirms, and the page tops are read
           again. Missing or doubled scan pages show up as a change of offset.
    @param pdf_doc Single-page PDF (None: only Marker's lone numbers are used).
    @param blocks  Marker blocks.
    @return Block -> book page (empty when nothing could be read).
    """
    lone = {b: int(m.group(1)) for b, t in blocks.items()
            if (m := re.fullmatch(r"\s*(\d{1,3})\.?\s*", t) or re.match(r"\s*(\d{1,3})\s*\n\s*\n", t))}
    if pdf_doc is None:
        offs, _ = _offsets({b: lone.get(b) for b in blocks})
        return {b: b + o for b, o in offs.items()}
    glyphs = {i: _number_glyphs(pdf_doc, i) for i in range(len(pdf_doc))}
    templates: dict[str, list[np.ndarray]] = {}

    def learn(b: int, number: int) -> None:
        """@brief Each glyph of a page whose number is known becomes a template of its digit."""
        if len(glyphs.get(b, [])) == len(str(number)):
            for ch, g in zip(str(number), glyphs[b]):
                templates.setdefault(ch, []).append(g)

    for b, n in lone.items():
        learn(b, n)
    offs: dict[int, int] = {}
    for _ in range(3):  # read, confirm by sequence, learn every page the sequence is sure of, read again
        readings = {i: _read_number(glyphs[i], templates) for i in glyphs}
        for b, n in lone.items():
            readings[b] = n
        offs, sure = _offsets(readings)
        templates = {}
        for b in sure:
            learn(b, b + offs[b])
    return {b: b + o for b, o in offs.items()}


DROP_CAP = re.compile(r"^\s*[A-ZÁÉÍÓÚÑ]{2,}[a-zA-Z]?\s+[a-záéíóúñ]")


def detect_structure(blocks: dict[int, str], pages: dict[int, int]) -> dict:
    """
    @brief Where the introduction and the story start, for books of this collection: the
           introduction is the "¡ATENCIÓN!" page; the story starts at the first chapter
           opening after it (the OCR loses the decorated initial: "NCABEZAS un grupo...",
           "ANSADo después..."), else at the first block after the introduction pages.
    @param blocks Marker blocks.
    @param pages  Block -> book page (page_numbers()).
    @return {"intro_pdf_page", "first_story_pdf_page", "first_story_book_page"} (None where unknown).
    """
    order = sorted(blocks)
    intro = next((b for b in order if re.search(LANG["intro"], blocks[b][:200], flags=re.IGNORECASE)), None)
    after = [b for b in order if intro is None or b > intro]
    first = next((b for b in after if DROP_CAP.match(blocks[b])), None)
    if first is None:
        first = next((b for b in after if re.search(r"[a-záéíóúñ]{4,}", blocks[b])), None)
    return {"intro_pdf_page": intro, "first_story_pdf_page": first,
            "first_story_book_page": pages.get(first) if first is not None else None}


def book_layout(cfg: dict, blocks: dict[int, str], pdf_doc: pdfium.PdfDocument | None,
                log_fn: Callable[[str], None] = print
                ) -> tuple[int | None, int, dict[int, int], dict[int, tuple[str, str]]]:
    """
    @brief The book's layout: introduction block, first story block and the book page of every
           block. Values set in the config win (a first story page given by hand means one
           fixed offset, as before); the rest is detected (detect_structure, page_numbers).
           Pages the scan lacks or repeats are logged. A picture page that shares its page number
           with another block is an unnumbered plate (some editions print the full-page pictures
           on extra pages without a number): it becomes node "<page before>a".
    @param cfg     Book config (merged).
    @param blocks  Marker blocks.
    @param pdf_doc Single-page PDF, or None.
    @param log_fn  Logger.
    @return (intro block or None, first story block, block -> book page, unnumbered plates:
            block -> (node name, page after it)).
    @throws ValueError when the story start cannot be found or given.
    """
    pages = page_numbers(pdf_doc, blocks)
    auto = detect_structure(blocks, pages)
    intro = cfg.get("intro_pdf_page") if cfg.get("intro_pdf_page") is not None else auto["intro_pdf_page"]
    first = cfg.get("first_story_pdf_page") if cfg.get("first_story_pdf_page") is not None \
        else auto["first_story_pdf_page"]
    if first is None:
        raise ValueError(tr("The start of the story can't be found: give \"Story start {N}\"."))
    first = int(first)
    if cfg.get("first_story_book_page") is not None:
        fixed = int(cfg["first_story_book_page"]) - first
        page_of = {b: b + fixed for b in blocks}
        source = "a mano"
    elif first in pages:
        page_of = pages
        source = "leídas del escaneo"
    else:
        raise ValueError(tr("The page numbers couldn't be read: give \"Book page on that block\"."))
    log_fn(tr("Structure: introduction {{{intro}}}, story from {{{first}}} = page {page} (pages {source}).",
              intro=intro, first=first, page=page_of[first],
              source=tr("given by hand") if source == "a mano" else tr("read off the scan")))
    plates: dict[int, tuple[str, str]] = {}
    if source != "a mano":
        picture = lambda b: not re.search(r"[A-Za-zÁÉÍÓÚÜÑáéíóúüñ]{4,}", blocks.get(b, ""))  # noqa: E731
        for b in sorted(blocks):
            if b < first or b not in page_of or not picture(b):
                continue
            twins = [o for o in (b - 1, b + 1) if page_of.get(o) == page_of[b] and not picture(o)]
            if twins:  # same number as a text page next to it: an extra, unnumbered picture page
                before = page_of[b] - 1 if twins[0] > b else page_of[b]
                plates[b] = (f"{before}a", str(before + 1))
        page_of = {b: p for b, p in page_of.items() if b not in plates}
        if plates:
            log_fn(tr("Plates without a page number: {names}.", names=", ".join(n for n, _ in plates.values())))
    story = [page_of[b] for b in sorted(blocks) if b >= first and b in page_of]
    if story:
        missing = sorted(set(range(story[0], max(story) + 1)) - set(story))
        doubled = sorted({p for p in story if story.count(p) > 1})
        if missing:
            log_fn(tr("WARNING: the scan lacks pages {pages}.", pages=", ".join(map(str, missing))))
        if doubled:
            log_fn(tr("WARNING: pages repeated in the scan: {pages} (the first one is used).",
                      pages=", ".join(map(str, doubled))))
    return (int(intro) if intro is not None else None), first, page_of, plates


def _longest_bit_run(bits: int) -> int:
    """
    @brief Length of the longest run of consecutive set bits.
    @param bits Row (or band) bitmask, one bit per pixel column.
    @return Number of bits in the longest contiguous run of 1s.
    """
    run = 0
    while bits:
        bits &= bits >> 1
        run += 1
    return run


def find_decision_rule_box(pdf_doc: pdfium.PdfDocument, pdf_page_idx: int) -> dict | None:
    """
    @brief Find the horizontal rule that precedes the italic choice block and box the block below it.

    A rule is one long continuous dark run (a 9-row band absorbs scanner skew); a line of text
    also covers most columns but is broken by word gaps, so its longest run stays under ~8% of
    the span while scanned rules measure >= 23%. The block
    under the rule must end in blank paper, which rejects the top bar of illustration frames.

    @param pdf_doc Single-page PDF document.
    @param pdf_page_idx Zero-based page index.
    @return {"rule_y": float, "crop_box": (x0, y0, x1, y1)} normalized to 0..1, or None.
    """
    if pdf_page_idx < 0 or pdf_page_idx >= len(pdf_doc):
        return None

    page = pdf_doc[pdf_page_idx]
    pil_gray = page.render(scale=1.5).to_pil().convert("L")
    w, h = pil_gray.size

    x0 = int(w * 0.14)
    x1 = int(w * 0.88)
    span_w = max(1, x1 - x0)
    y_min = int(h * 0.08)  # the page number sits above this; rules can be as high as ~0.12
    y_max = int(h * 0.985)

    raw = pil_gray.tobytes()
    row_bits: list[int] = [0] * h
    row_ratios: list[float] = [0.0] * h
    for y in range(y_min, y_max - 8):
        row_start = y * w + x0
        bits = 0
        dark = 0
        for idx, px in enumerate(raw[row_start : row_start + span_w]):
            if px < 185:  # scanned rules are faint grey
                bits |= 1 << idx
                dark += 1
        row_bits[y] = bits
        row_ratios[y] = dark / span_w

    best_rule = None
    for y in range(y_min + 10, y_max - 14):
        band_union = 0
        for by in range(y - 4, y + 5):
            band_union |= row_bits[by]
        if band_union.bit_count() / span_w < 0.4:
            continue

        above_avg = sum(row_ratios[y - 10 : y - 5]) / 5.0
        below_avg = sum(row_ratios[y + 6 : y + 11]) / 5.0
        if above_avg < 0.05 and below_avg < 0.05 and _longest_bit_run(band_union) >= span_w * 0.2:
            best_rule = y  # Sin break: nos quedamos con la raya inferior (la de decisiones)

    if best_rule is None:
        return None

    y_after = best_rule + 6
    scan_limit = min(h - 2, y_after + int(h * 0.34))
    text_start = None
    text_end = None
    blank_run = 0
    closed = False  # the block ended in blank paper (an illustration frame never does)
    for sy in range(y_after, scan_limit):
        if 0.012 <= row_ratios[sy] <= 0.46:
            if text_start is None:
                text_start = sy
            text_end = sy
            blank_run = 0
        elif text_start is not None:
            blank_run += 1
            if blank_run > int(h * 0.045):
                closed = True
                break
    if text_end is not None and text_end >= y_max - 14:
        closed = True  # block ran to the bottom margin

    if text_start is None or text_end is None or (text_end - text_start) < 6 or not closed:
        return None

    return {
        "rule_y": round(best_rule / h, 3),
        "crop_box": (
            max(0.05, (x0 / w) - 0.02),
            max(0.05, (text_start / h) - 0.015),
            min(0.96, (x1 / w) + 0.02),
            min(0.99, (text_end / h) + 0.02),
        ),
    }


def rescue_choices_from_pdf_rules(
    pdf_doc: pdfium.PdfDocument,
    targets: list[tuple[int, str, tuple[float, float, float, float]]],
    log_fn: Callable[[str], None] = print,
) -> dict[str, str]:
    """
    @brief Crop, at high resolution, the strips under the horizontal rule where Marker dropped the
           italic choice text, and read them with Tesseract (or Marker's OCR) on each clean crop.
    """
    if not targets:
        return {}

    rescued_texts: dict[str, str] = {}
    crops: dict[str, Image.Image] = {}

    for pdf_p, book_p, (nx0, ny0, nx1, ny1) in targets:
        page = pdf_doc[pdf_p]
        hi_img = page.render(scale=3.5).to_pil().convert("L")
        w, h = hi_img.size
        cropped = hi_img.crop((int(w * nx0), int(h * ny0), int(w * nx1), int(h * ny1)))
        cropped = ImageOps.autocontrast(cropped, cutoff=1)
        padded = ImageOps.expand(cropped, border=36, fill=255).convert("RGB")
        crops[book_p] = padded

    # 1) A quick try with Tesseract, when it is installed and finds valid jumps
    tesseract_bin = shutil.which("tesseract")
    if tesseract_bin:
        with tempfile.TemporaryDirectory(prefix="cyoa_tess_") as tmpdir:
            for book_p, img in crops.items():
                img_path = Path(tmpdir) / f"p_{book_p}.png"
                img.save(img_path)
                res = subprocess.run(
                    [tesseract_bin, str(img_path), "stdout", "--psm", "6", "-l", "spa"],
                    capture_output=True,
                    text=True,
                )
                txt = clean_latex_artifacts(res.stdout)
                if txt and extract_choices_regex(txt, self_page=book_p):
                    rescued_texts[book_p] = txt

    # 2) Fall back to marker_single (local GPU) for the strips where Tesseract found no jumps
    marker_bin = Path(sys.executable).parent / "marker_single"
    if not marker_bin.exists():
        found_marker = shutil.which("marker_single")
        marker_bin = Path(found_marker) if found_marker else Path("")

    missing_items = [(bp, img) for bp, img in crops.items() if bp not in rescued_texts]
    if missing_items and marker_bin and marker_bin.exists():
        log_fn(tr("Rescuing {n} italic blocks under a horizontal rule with Marker OCR...", n=len(missing_items)))
        with tempfile.TemporaryDirectory(prefix="cyoa_rule_ocr_") as tmpdir:
            tmp_path = Path(tmpdir)
            mini_pdf = tmp_path / "rule_strips.pdf"
            out_dir = tmp_path / "out"

            ordered_bps = [bp for bp, _ in missing_items]
            ordered_imgs = [img for _, img in missing_items]
            ordered_imgs[0].save(mini_pdf, save_all=True, append_images=ordered_imgs[1:], resolution=250.0)

            env = os.environ.copy()
            env["TORCH_DEVICE"] = "cuda"
            env["PATH"] = ":".join(
                p for p in env.get("PATH", "").split(":")
                if not (Path(p) / "docker").exists()
            )
            subprocess.run(
                [
                    str(marker_bin),
                    str(mini_pdf),
                    "--output_dir",
                    str(out_dir),
                    "--output_format",
                    "markdown",
                    "--paginate_output",
                    "--disable_image_extraction",
                ],
                capture_output=True,
                text=True,
                env=env,
            )
            md_rescue = out_dir / "rule_strips" / "rule_strips.md"
            if md_rescue.exists():
                rescue_pages = split_marker_pages(md_rescue.read_text(encoding="utf-8"))
                for idx, bp in enumerate(ordered_bps):
                    txt = rescue_pages.get(idx, "").strip()
                    if txt:
                        rescued_texts[bp] = txt

    return rescued_texts


def extract_single_illustration(
    pdf_doc: pdfium.PdfDocument,
    pdf_page_idx: int,
    out_file: Path,
    ill_cfg: dict,
) -> bool:
    """
    @brief Save a page's illustration as a clean grey scan: the printed frame trimmed off,
           contrast stretched, about 1000 px wide. It is the source Art Studio draws the
           node's vector picture from (the book itself carries only the vector "art").
    @param pdf_doc       Single-page PDF.
    @param pdf_page_idx  Zero-based page.
    @param out_file      JPEG to write.
    @param ill_cfg       "illustrations" config ("pad_px": frame trimmed inside the ink box).
    @return True when written.
    """
    if pdf_page_idx < 0 or pdf_page_idx >= len(pdf_doc):
        return False

    page = pdf_doc[pdf_page_idx]
    pil_img = page.render(scale=2.5).to_pil().convert("L")
    w, h = pil_img.size

    crop_outer = pil_img.crop((int(w * 0.08), int(h * 0.08), int(w * 0.92), int(h * 0.94)))
    inv = ImageOps.invert(crop_outer)
    mask = inv.point(lambda p: 255 if p > 55 else 0)
    bbox = mask.getbbox()
    pad = int(ill_cfg.get("pad_px", 26))

    if bbox:
        x0, y0, x1, y1 = bbox
        if (x1 - x0) > pad * 4 and (y1 - y0) > pad * 4:
            crop_outer = crop_outer.crop((x0 + pad, y0 + pad, x1 - pad, y1 - pad))

    clean_gray = ImageOps.autocontrast(crop_outer, cutoff=2)
    if clean_gray.width > 1000:
        clean_gray = clean_gray.resize((1000, round(clean_gray.height * 1000 / clean_gray.width)),
                                       Image.Resampling.LANCZOS)
    out_file.parent.mkdir(parents=True, exist_ok=True)
    clean_gray.save(out_file, format="JPEG", quality=90, optimize=True)
    return True


def normalise_quotes(text: str) -> str:
    """
    @brief One kind of straight quote, as the printed page shows: the text layer reads an
           opening curly quote as two apostrophes ('' -> "), and backslashes left over from
           JSON escaping (\\" \\') are dropped. The books never print a backslash.
    @param text OCR or model text.
    @return The text with its quotes normalised.
    """
    text = re.sub(r"\\+(?=[\"'])", "", text)
    return re.sub(r"''|‘‘|’’", '"', text)


def match_quotes(text: str, ocr: str) -> str:
    """
    @brief The model's text quoted the way the page is: when the OCR quotes dialogue with ",
           the model's curly quotes and single dialogue quotes ('Yes,' he says) become " again
           (the model swaps them to dodge escaping " inside its JSON answer). Apostrophes
           (don't, Laurus', 'tis) stay, and an opening quote it dropped at the start of
           the page is put back. Pages without " (Spanish « » and dashes) are left alone.
    @param text Model text.
    @param ocr  The page's OCR text, quotes normalised.
    @return The text with the page's quote marks.
    """
    if '"' not in ocr:
        return text
    text = re.sub(r"[“”„]", '"', text)
    text = re.sub(r"[‘’]", "'", text)
    text = re.sub(r"(?im)(?:^|(?<=[\s(—–-]))'(?!(?:tis|twas|em|til)\b)(?=\w)", '"', text)  # opening: 'Yes, not 'tis
    text = re.sub(r"(?m)(?<=[,.!?;:—–-])'(?=[\s)]|$)", '"', text)     # closing: it,' / me!'
    if re.match(r'[^\w"]*"', strip_img_tags(ocr)) and not strip_img_tags(text).startswith('"'):
        body = re.match(r"(?s)((?:\s*<img:[^>]*>\s*)*)(.*)", text)  # it drops a page's opening quote
        text = f'{body.group(1)}"{body.group(2)}'
    return text


def tidy_text(text: str) -> str:
    """
    @brief Deterministic clean-up of a page's text: jump instructions, "FIN" and its
           restart line removed, "i" read for "¡" restored, dialogue dashes, Markdown
           heading marks and blank lines normalised. Applied to the model's text too, as
           a safety net, and used alone in a dry run or when the model drifts.
    @param text Page text (OCR or cleaned).
    @return The tidied text, paragraphs separated by one blank line.
    """
    text = normalise_quotes(text)
    text = LANG["option_line"].sub("", text)
    text = LANG["jump_clause"].sub("", text)
    text = LANG["restart_line"].sub("", text)
    text = re.sub(LANG["fin_line"], "", text)
    text = re.sub(r"(?m)^[ \t]*[.,;:]+[ \t]*$\n?", "", text)  # what a jump on its own line leaves behind
    text = re.sub(r"(?<!\.)([.!?])[ \t]*\.(?!\.)", r"\1", text)    # ...and after a sentence: "right.." -> "right."
    text = re.sub(r"(?m)^\s*#+\s*", "", text)
    if LANG["spanish_marks"]:
        text = re.sub(r"(?<![\w¡])i(?=[A-ZÁÉÍÓÚÑ])", "¡", text)    # OCR reads "¡" as "i": "iSí!" -> "¡Sí!"
        text = re.sub(r"(?m)^[-—](?=\S)", "–", text)                # dialogue dash, as the printed books use
    paras = [re.sub(r"[ \t]+", " ", p).strip() for p in re.split(r"\n\s*\n", text)]
    paras = [p for p in paras if p and not re.fullmatch(r"[\d\s.,;:]*", p)]  # loose page numbers, stray dots
    return "\n\n".join(paras)


def drift(a: str, b: str) -> float:
    """
    @brief How different two versions of a page are (0 = same words, 1 = nothing in common).
    @param a One text.
    @param b The other.
    @return 1 - similarity ratio over whitespace-normalised text.
    """
    norm = lambda t: re.sub(r"\s+", " ", t).strip()  # noqa: E731
    return 1.0 - difflib.SequenceMatcher(None, norm(a), norm(b), autojunk=False).ratio()


def short_label(label: str) -> str:
    """
    @brief A choice label in the books' style: the action alone, no "Si ...", no page jump,
           no final full stop; a runaway sentence (over 80 letters) is cut at a comma, else at a
           word, never ending on "ni", "de"... A label that still names a page is "Continuar..."
           ("Continue..." in English: everything follows the active language).
    @param label Label from the model or the printed line.
    @return The label.
    """
    if is_continue({"label": label}):
        return LANG["continue"]
    label = normalise_quotes(label)
    label = LANG["jump_clause"].sub("", label)
    label = re.sub(r"^\s*(?:\d+\s*[.)-]\s*)?", "", label)
    label = LANG["label_if"].sub("", label)
    label = label.strip(" .,;:")
    if re.search(LANG["page_word"], label, flags=re.IGNORECASE) or not re.search(r"[A-Za-zÁÉÍÓÚáéíóúñÑ]{3,}", label):
        return LANG["continue"]
    if len(label) > 80:  # the console wraps choices; only a runaway sentence is cut
        comma = label.find(",", 20)
        label = label[:comma] if 0 < comma <= 80 else label[:76].rsplit(" ", 1)[0]
        label = LANG["label_tail"].sub("", label.rstrip(" ,;:"))
    return label[:1].upper() + label[1:]


def target_position(raw: str, target: str) -> int:
    """@brief Where a jump's page number is printed on the page (choices keep the printed order)."""
    m = re.search(rf"p\s*[áa]\s*g\s*i\s*n\s*a\s*{target}(?!\d)", raw, flags=re.IGNORECASE) or \
        re.search(rf"(?<!\d){target}(?!\d)", raw)
    return m.start() if m else len(raw)


def client_for(cfg: dict) -> ollama.Client:
    """@brief The Ollama client for a config (its "ollama" "host")."""
    return ollama.Client(host=deep_merge(DEFAULT_CONFIG, cfg)["ollama"].get("host", "http://localhost:11434"))


def classify_ending(client: ollama.Client, cfg: dict, text: str, first_guess: str | None) -> str:
    """
    @brief Death or victory for an ending page, asked on its own (inside the page clean-up the
           model misses a hero who died earlier on the page while a companion walks home).
    @param client      Ollama client.
    @param cfg         Book config.
    @param text        The page's text.
    @param first_guess The clean-up call's answer (kept if this one fails).
    @return "death" or "victory".
    """
    try:
        resp = chat_with_retry(client, model=deep_merge(DEFAULT_CONFIG, cfg)["ollama"]["model"],
                               messages=[{"role": "system", "content": LANG["ending"]},
                                         {"role": "user", "content": text}],
                               format=EndingCheck.model_json_schema(), options={"temperature": 0.0, "num_ctx": 4096},
                               keep_alive="30m")
        got = EndingCheck.model_validate_json(resp.message.content)
    except Exception:  # noqa: BLE001  (the first answer stays)
        return first_guess if first_guess in ("death", "victory") else "death"
    return "death" if not got.hero_alive else got.outcome if got.outcome in ("death", "victory") else "victory"


def parse_story_page(
    client: ollama.Client | None,
    cfg: dict,
    book_p: str,
    raw: str,
    log_fn: Callable[[str], None] = print,
) -> dict:
    """
    @brief One story page as a node: the model cleans the OCR and names the choices (rules
           + three worked examples), then the code keeps it honest: only jumps printed on
           the page, in their printed order, labels in the books' style, the text tidied,
           and the OCR itself when the model rewrote too much or returned escape
           leftovers (\\" \\n: a garbled answer). Quotes are normalised before the model
           sees the page. An ending ("FIN") gets its
           death / victory "event" and no choices; a page without jumps gets none either
           (the caller links it to the next page).
    @param client  Ollama client, or None for a dry run (no model: regex and tidy only).
    @param cfg     Book config.
    @param book_p  Book page number.
    @param raw     The page's OCR Markdown (LaTeX already cleaned).
    @param log_fn  Logger.
    @return {"text", "choices"[, "event"]}.
    """
    cfg = deep_merge(DEFAULT_CONFIG, cfg)
    use_language(cfg)
    raw = normalise_quotes(raw)  # mixed '' and " quotes make the model drop quotes and words
    fin = LANG["fin"].search(raw)
    if fin:
        raw = raw[: fin.end()].strip()
    plain = tidy_text(raw)
    printed = extract_choices_regex(raw, self_page=book_p)
    labels: dict[str, str] = {}
    text, ending = plain, None
    if client is not None:
        ocfg = cfg["ollama"]
        messages = [{"role": "system", "content": LANG["system"]}]
        for user, answer in LANG["few_shot"]:
            messages += [{"role": "user", "content": user},
                         {"role": "assistant", "content": json.dumps(answer, ensure_ascii=False)}]
        messages.append({"role": "user", "content": f"{LANG['page']} {book_p}:\n\n{raw}"})
        resp = chat_with_retry(client, model=ocfg["model"], messages=messages, format=PageParsed.model_json_schema(),
                               options={"temperature": 0.0, "num_ctx": int(ocfg.get("num_ctx", 8192))},
                               keep_alive="30m")
        parsed = PageParsed.model_validate_json(resp.message.content)
        cleaned = match_quotes(tidy_text(parsed.text), plain)
        d = drift(plain, cleaned)
        if "\\" in parsed.text:  # escapes inside its JSON string (\" \n): the model garbled the quotes, lost words
            log_fn(tr("Page {page}: the model returned badly escaped text; the clean OCR is used.", page=book_p))
        elif cleaned.count('"') <= plain.count('"') - 2:  # dialogue turned into narration, words lost
            log_fn(tr("Page {page}: the model dropped dialogue quotes; the clean OCR is used.", page=book_p))
        elif d > float(ocfg.get("max_drift", 0.25)):
            log_fn(tr("Page {page}: the model changed the text too much ({drift:.0%}); the clean OCR is used.",
                      page=book_p, drift=d))
        else:
            text = cleaned
        grounded = grounded_choices([c.model_dump() for c in parsed.choices], raw)
        labels = {str(c["target"]).lstrip("0"): c["label"] for c in grounded}
        for c in grounded:  # a printed jump the regex missed (OCR-mangled "página")
            if str(c["target"]).lstrip("0") not in {p["target"] for p in printed} and c["target"] != book_p:
                printed.append({"label": c["label"], "target": str(c["target"]).lstrip("0")})
        ending = parsed.ending
    node: dict = {"text": text, "choices": []}
    if fin:
        node["event"] = ending if ending in ("death", "victory") else "death"
        if client is not None:
            node["event"] = classify_ending(client, cfg, text, ending)
        return node
    printed.sort(key=lambda c: target_position(raw, c["target"]))
    def label_for(c: dict) -> str:
        """@brief The model's label, unless it names a page (then the printed line's own words)."""
        lab = labels.get(c["target"], "")
        if not lab or re.search(LANG["page_word"], lab, flags=re.IGNORECASE):
            lab = c["label"]
        return short_label(lab)

    node["choices"] = [{"label": label_for(c), "target": c["target"]} for c in printed]
    return node


def clean_single_text(client: ollama.Client, cfg: dict, raw_text: str) -> str:
    """
    @brief Front or back matter (introduction, glossary) cleaned like a story page: OCR
           errors fixed, nothing summarised; Markdown headings kept (special_text() uses them).
    @param client   Ollama client.
    @param cfg      Book config.
    @param raw_text OCR text.
    @return The cleaned text (the OCR itself if the model rewrote too much).
    """
    ocfg = deep_merge(DEFAULT_CONFIG, cfg)["ollama"]
    raw_text = normalise_quotes(raw_text)
    resp = chat_with_retry(
        client,
        model=ocfg["model"],
        messages=[
            {"role": "system", "content": LANG["clean"]},
            {"role": "user", "content": raw_text},
        ],
        options={"temperature": 0.0, "num_ctx": int(ocfg.get("num_ctx", 8192))},
        keep_alive="30m",
    )
    cleaned = match_quotes(normalise_quotes(resp.message.content.strip()), raw_text)
    return cleaned if drift(raw_text, cleaned) <= float(ocfg.get("max_drift", 0.25)) else raw_text.strip()


def strip_img_tags(text: str) -> str:
    """@brief A page's text without its <img:N> plate tags."""
    return re.sub(r"\s*<img:[^>]*>\s*", "\n\n", text).strip()


def fit_caption(caption: str) -> str:
    """@brief One line under the picture: first line only, no quotes or final stop, <= CAPTION_MAX letters."""
    caption = caption.strip().splitlines()[0] if caption.strip() else ""
    caption = re.sub(r"[一-鿿].*", "", caption).strip().strip('"«»“”').rstrip(".").strip()
    words = caption.split()
    for n in range(len(words) // 2, 2, -1):  # "Mazahs flota y ríe mientras Mazahs flota y ríe": once is enough
        if words[:n] == words[-n:]:
            caption = " ".join(words[:n])
            break
    if len(caption) > CAPTION_MAX:
        caption = caption[: CAPTION_MAX + 1].rsplit(" ", 1)[0]
    return LANG["label_tail"].sub("", caption.rstrip(" ,;:"))


def shorten_caption(client: ollama.Client, cfg: dict, caption: str) -> str:
    """@brief A caption over CAPTION_MAX letters, shortened by the text model (same meaning), then fitted."""
    ocfg = deep_merge(DEFAULT_CONFIG, cfg)["ollama"]
    resp = chat_with_retry(client, model=ocfg["model"], messages=[
        {"role": "system", "content": LANG["shorten"].format(n=CAPTION_MAX - 5)},
        {"role": "user", "content": caption}], options={"temperature": 0.0, "num_ctx": 2048}, keep_alive="30m")
    return fit_caption(resp.message.content)


def caption_for(client: ollama.Client, cfg: dict, pages: list[tuple[str, str]]) -> str:
    """
    @brief A first caption for an illustration, deduced by the text model from the pages
           around it (it cannot see the picture: the creator's "Pie de imagen" is where it
           is corrected). One line of at most CAPTION_MAX letters, shortened if needed.
    @param client Ollama client.
    @param cfg    Book config.
    @param pages  (page id, text) of the pages around the picture, in order.
    @return The caption ("" when there is no text around it).
    """
    context = "\n\n".join(f"{LANG['page']} {pid}:\n{strip_img_tags(text)[:700]}" for pid, text in pages if text.strip())
    if not context:
        return ""
    ocfg = deep_merge(DEFAULT_CONFIG, cfg)["ollama"]
    resp = chat_with_retry(client, model=ocfg["model"], messages=[
        {"role": "system", "content": LANG["caption"]},
        {"role": "user", "content": context}], options={"temperature": 0.2, "num_ctx": 4096}, keep_alive="30m")
    text = resp.message.content.strip()
    caption = text.splitlines()[0].strip().strip('"«»“”').rstrip(".") if text else ""
    return shorten_caption(client, cfg, caption) if len(caption) > CAPTION_MAX else fit_caption(caption)


def plate_ids(nodes: dict[str, dict], start: str) -> list[str]:
    """
    @brief Picture pages no choice leads to (the book prints them facing the page they
           illustrate): they are shown through an <img:N> tag in that page instead.
    @param nodes Book nodes.
    @param start First story node.
    @return Their ids.
    """
    targeted = {str(ch["target"]) for v in nodes.values() for ch in v.get("choices", [])}
    return [k for k, v in nodes.items()
            if k != start and k not in targeted and not is_special(v) and (v.get("image") or v.get("art"))
            and not v.get("text", "").strip()]


def place_plate(nodes: dict[str, dict], plate: str, host: str, paragraph: int) -> bool:
    """
    @brief Put "<img:plate>" in the host page's text, on its own paragraph after the given
           one (0 = at the top). A plate already placed somewhere is left alone.
    @return True when placed.
    """
    tag = f"<img:{plate}>"
    if any(re.search(rf"<img:\s*{re.escape(plate)}[\s>]", v.get("text", "")) for v in nodes.values()):
        return False
    paras = [p for p in re.split(r"\n\s*\n", nodes[host].get("text", "")) if p.strip()]
    paras.insert(min(max(paragraph, 0), len(paras)), tag)
    nodes[host]["text"] = "\n\n".join(paras)
    return True


def neighbour(nodes: dict[str, dict], nid: str, step: int) -> str | None:
    """@brief The story page step pages away when it has text of its own (a page a plate can sit in)."""
    m = re.fullmatch(r"(\d+)(a?)", nid)
    if not m:
        return None
    base = int(m.group(1))
    k = str(base + step if not m.group(2) else base + (1 if step > 0 else 0))  # "121a" sits between 121 and 122
    node = nodes.get(k)
    return k if node and not is_special(node) and node.get("text", "").strip() else None


def plate_host(nodes: dict[str, dict], nid: str) -> str | None:
    """
    @brief The page a plate is shown in: the book prints it facing the next page, so that one,
           unless it is an ending (then the page before); any text neighbour as a last resort.
    @return Host page id, or None.
    """
    nxt, prev = neighbour(nodes, nid, 1), neighbour(nodes, nid, -1)
    for cand in (nxt, prev):
        if cand and not nodes[cand].get("event"):
            return cand
    return nxt or prev


def illustrate(
    client: ollama.Client | None,
    cfg: dict,
    nodes: dict[str, dict],
    start: str,
    images_dir: Path,
    log_fn: Callable[[str], None] = print,
    stop_flag: Callable[[], bool] | None = None,
) -> None:
    """
    @brief The picture step: a first caption for every picture page (from the text around it),
           and each plate (a picture page no choice reaches) placed with <img:N> at the top of
           the page it faces (move it in the creator if it belongs further down).
           With no client (dry run or repair) only the plates are placed.
    @param client     Ollama client, or None.
    @param cfg        Book config.
    @param nodes      Book nodes, modified in place.
    @param start      First story node.
    @param images_dir Where the scans are ("images/N.jpg" -> images_dir/N.jpg).
    @param log_fn     Logger.
    @param stop_flag  Returns True to cancel.
    """
    ill = deep_merge(DEFAULT_CONFIG, cfg)["illustrations"]
    plates = set(plate_ids(nodes, start))
    pictured = (k for k, v in nodes.items() if (v.get("image") or v.get("art")) and not is_special(v))
    for nid in sorted(pictured, key=lambda x: int(x) if x.isdigit() else 9999):
        if stop_flag and stop_flag():
            return
        node = nodes[nid]
        host = plate_host(nodes, nid) if nid in plates and ill.get("place_plates", True) else None
        pages = [(k, nodes[k]["text"]) for k in (neighbour(nodes, nid, -1), neighbour(nodes, nid, 1)) if k]
        if client is not None and ill.get("generate_captions") and node.get("image") and not node.get("caption"):
            caption = caption_for(client, cfg, pages)
            if caption:
                node["caption"] = caption
                log_fn(tr("Picture caption, page {page}: '{caption}'", page=nid, caption=caption))
        if host and place_plate(nodes, nid, host, 0):
            log_fn(tr("Plate page {page} placed at the start of page {host}.", page=nid, host=host))


def drop_legacy_attachments(nodes: dict[str, dict], log_fn: Callable[[str], None] = print) -> None:
    """
    @brief Undo the old way of showing plates (their scan and caption copied onto a
           neighbour page): a page keeps only its own picture, and a caption only when it
           has a picture (vector "art" or its scan). Plates are placed with <img:N> instead.
    @param nodes Book nodes, modified in place.
    @param log_fn Logger.
    """
    for nid, node in nodes.items():
        if is_special(node):
            continue
        if node.get("image") and node["image"] != f"images/{nid}.jpg":
            node.pop("image")
            log_fn(tr("Page {page}: the plate copied from another page is removed ({page} will show it with <img:N>).",
                      page=nid))
        if node.get("caption") and not node.get("image") and not node.get("art"):
            node.pop("caption")
            log_fn(tr("Page {page}: a caption without a picture is removed.", page=nid))


SPECIAL_LABELS = {
    "es": {"intro": "Introducción", "glossary": "Glosario", "begin": "Comenzar la aventura"},
    "en": {"intro": "Introduction", "glossary": "Glossary", "begin": "Begin the adventure"},
}


def is_special(node: dict) -> bool:
    """
    @brief A special page (introduction, glossary, map...): read from NekoReader's contents at
           any time, outside the story graph.
    @param node A book node.
    @return True for "type": "special".
    """
    return node.get("type") == "special"


def story_start(book: dict) -> str:
    """
    @brief The first story node: start_node, or where a special start page (the introduction)
           leads with its first choice.
    @param book The book.
    @return Node name.
    """
    nodes = book["nodes"]
    start = str(book.get("start_node", "1"))
    node = nodes.get(start, {})
    if is_special(node) and node.get("choices"):
        return str(node["choices"][0]["target"])
    return start


def special_text(text: str) -> tuple[str, str]:
    """
    @brief Split a front/back-matter text into its "## " heading and its body; loose page
           numbers ("4.") left by the OCR are dropped.
    @param text Markdown-ish text from the converter.
    @return (heading or "", body).
    """
    heading, body = "", []
    for para in re.split(r"\n\s*\n", text.strip()):
        para = para.strip()
        m = re.fullmatch(r"#+\s*(.+)", para)
        if m and not heading and not body:
            heading = m.group(1).strip()
        elif para and not re.fullmatch(r"\d+\.?", para):
            body.append(para)
    return heading, "\n\n".join(body)


def adopt_current_format(book: dict) -> None:
    """
    @brief Bring a book to the current format: the top-level "intro" and "glossary" texts
           become special pages (the introduction first, as the start node, with a choice
           into the story; the glossary last), and endings' "ending" becomes "event" (the
           death / victory screen NekoReader shows after the page). A current book is left as it is.
    @param book The book, modified in place.
    """
    for node in book["nodes"].values():
        ending = node.pop("ending", None)
        if ending and not node.get("event"):
            node["event"] = ending
    labels = SPECIAL_LABELS.get(book.get("language", "es"), SPECIAL_LABELS["es"])
    intro, glossary = book.pop("intro", ""), book.pop("glossary", "")
    nodes = {}
    if intro and intro.strip():
        _, body = special_text(intro)
        nodes["intro"] = {"type": "special", "title": labels["intro"], "text": body,
                          "choices": [{"label": labels["begin"], "target": story_start(book)}]}
        book["start_node"] = "intro"
    nodes.update((k, v) for k, v in book["nodes"].items() if k not in nodes)
    if glossary and glossary.strip():
        heading, body = special_text(glossary)
        title = heading.capitalize() if heading.isupper() else heading
        nodes["glosario"] = {"type": "special", "title": title or labels["glossary"], "text": body}
    book["nodes"] = nodes


def analyze_cyoa(book: dict) -> dict:
    """@brief Reachability, total routes and a score for each ending of the graph (story nodes only)."""
    nodes = {k: v for k, v in book["nodes"].items() if not is_special(v) and v.get("type") != "event"}
    start = story_start(book)

    min_depth: dict[str, int] = {start: 0} if start in nodes else {}
    queue = deque([start]) if start in nodes else deque()

    while queue:
        curr = queue.popleft()
        for ch in nodes.get(curr, {}).get("choices", []):
            nxt = str(ch["target"])
            if nxt in nodes and nxt not in min_depth:
                min_depth[nxt] = min_depth[curr] + 1
                queue.append(nxt)

    unreachable = sorted(
        [
            nid
            for nid in nodes
            if nid not in min_depth and not ((nodes[nid].get("image") or nodes[nid].get("art"))
                                             and not nodes[nid].get("text"))
        ],
        key=lambda x: int(x) if x.isdigit() else 9999,
    )

    paths_to_ending: dict[str, list[list[str]]] = defaultdict(list)
    cycles_detected = 0

    def dfs(curr: str, path: list[str], visited: set[str]):
        nonlocal cycles_detected
        data = nodes.get(curr)
        if not data:
            return
        choices = data.get("choices", [])
        if not choices or data.get("event") in ("death", "victory"):  # an author's own event isn't an ending
            paths_to_ending[curr].append(list(path))
            return
        for ch in choices:
            nxt = str(ch["target"])
            if nxt in visited:
                cycles_detected += 1
                continue
            visited.add(nxt)
            path.append(nxt)
            dfs(nxt, path, visited)
            path.pop()
            visited.remove(nxt)

    if start in nodes:
        dfs(start, [start], {start})

    endings_report = []
    total_routes = sum(len(p) for p in paths_to_ending.values())

    for eid, routes in sorted(paths_to_ending.items(), key=lambda item: int(item[0]) if item[0].isdigit() else 9999):
        node = nodes[eid]
        etype = node.get("event") or "end"
        lengths = [len(r) for r in routes]
        decision_counts = [
            sum(1 for step in r if len(nodes.get(step, {}).get("choices", [])) > 1)
            for r in routes
        ]
        avg_decisions = sum(decision_counts) / len(decision_counts)
        rarity_ratio = len(routes) / max(1, total_routes)

        base_score = 500 if etype == "victory" else 100
        depth_bonus = int(min(lengths) * 12)
        rarity_bonus = int((1.0 - rarity_ratio) * 250)
        score = base_score + depth_bonus + rarity_bonus

        preview = node.get("text", "").replace("\n", " ").strip()[:100]
        endings_report.append({
            "page": eid,
            "type": etype,
            "routes_count": len(routes),
            "min_pages": min(lengths),
            "max_pages": max(lengths),
            "avg_decisions": round(avg_decisions, 1),
            "score": score,
            "preview": preview + ("..." if len(node.get("text", "")) > 100 else ""),
        })

    endings_report.sort(key=lambda x: x["score"], reverse=True)
    return {
        "total_nodes": len(nodes),
        "reachable_nodes": len(min_depth),
        "unreachable_nodes": unreachable,
        "total_routes": total_routes,
        "cycles_avoided": cycles_detected,
        "endings": endings_report,
    }


def log_orphan_hints(
    pdf_pages: dict[int, str],
    nodes: dict[str, dict],
    unreachable: list[str],
    page_of: dict[int, int],
    first_story_pdf: int,
    log_fn: Callable[[str], None],
):
    """@brief Log where unreachable branches might start, when some are still left without a jump."""
    if not unreachable:
        return
    unreachable_set = set(unreachable)
    targeted = {str(ch["target"]) for v in nodes.values() for ch in v.get("choices", [])}
    entry_orphans = [u for u in unreachable if u not in targeted]
    if not entry_orphans:
        return

    stopwords = {
        "Mientras", "Cuando", "Pero", "Aunque", "Después", "Entonces", "Ahora", "Aquí", "Allí",
        "Desde", "Hacia", "Sobre", "Entre", "Todo", "Toda", "Todos", "Todas", "Este", "Esta",
        "Estos", "Estas", "Solo", "Sólo", "Además", "Como", "Para", "Porque", "Tienes", "Puedes",
        "Haces", "Dices", "Vas", "Entras", "Sales", "Miras", "Sigues", "Decides", "Prefieres",
        "mientras", "cuando", "aunque", "después", "entonces", "ahora", "desde", "hacia", "sobre",
        "entre", "todos", "todas", "estos", "estas", "además", "porque", "tienes", "puedes",
        "haces", "dices", "entras", "sales", "miras", "sigues", "decides", "prefieres", "contra",
        "donde", "quien", "algo", "nada", "poco", "mucho", "antes", "luego", "pronto", "parece",
    }

    log_fn(tr("\n--- Branches no jump leads to: diagnosis ---"))
    for target_p in entry_orphans[:15]:
        entry_text = nodes.get(target_p, {}).get("text", "").replace("\n", " ").strip()
        block = next((b for b, p in page_of.items() if str(p) == target_p), "?")
        log_fn(tr("\n  * Branch page {page} (PDF {{{block}}}): \"{text}...\"", page=target_p, block=block,
                  text=entry_text[:100]))

        sample = entry_text[:320]
        proper_nouns = [
            w for w in re.findall(r"\b[A-ZÁÉÍÓÚÑ][a-záéíóúüñ]{3,}\b", sample)
            if w not in stopwords
        ]
        long_words = [
            w.lower() for w in re.findall(r"\b[a-záéíóúüñ]{6,}\b", sample.lower())
            if w.lower() not in stopwords
        ]
        keywords = list(dict.fromkeys(proper_nouns + long_words))[:6]

        candidates = []
        for pdf_p, raw in sorted(pdf_pages.items()):
            if pdf_p < first_story_pdf:
                continue
            if pdf_p not in page_of:
                continue
            src_book_p = str(page_of[pdf_p])
            if src_book_p == target_p or src_book_p in unreachable_set or src_book_p not in nodes:
                continue
            node_src = nodes[src_book_p]
            if node_src.get("event") is not None:
                continue
            haystack = (node_src.get("text", "") + " " + raw).lower()
            hits = [kw for kw in keywords if kw.lower() in haystack]
            if hits:
                score = sum(3 if kw[0].isupper() else 1 for kw in hits)
                candidates.append((score, src_book_p, pdf_p, hits, node_src.get("choices", [])))

        candidates.sort(key=lambda item: item[0], reverse=True)
        for _sc, src_p, src_pdf, hits, ch_list in candidates[:2]:
            log_fn(tr("    -> Candidate page {page} (PDF {{{block}}}, matches {hits}) | Current jumps: {jumps}",
                      page=src_p, block=src_pdf, hits=hits, jumps=ch_list))


def repair_cyoa_links(
    md_path: Path,
    out_cyoa: Path,
    config: dict,
    pdf_path: Path | None = None,
    log_fn: Callable[[str], None] = print,
) -> dict:
    """Repara saltos en un .cyoa/.json ya generado usando el .md y la detección de raya horizontal en el PDF."""
    cfg = deep_merge(DEFAULT_CONFIG, config)
    last_story_pdf = cfg.get("last_story_pdf_page")
    use_language(cfg)
    stop_markers = [m.upper() for m in (cfg.get("stop_markers") or LANG["stop"])]

    if not out_cyoa.exists():
        raise FileNotFoundError(tr("{path} not found", path=out_cyoa))
    book = read_book(out_cyoa)
    images_dir = out_cyoa.parent / f"{out_cyoa.stem}_img"
    if zipfile.is_zipfile(out_cyoa) and not images_dir.exists():  # an older package: its scans move beside it
        with zipfile.ZipFile(out_cyoa) as zf:
            for name in zf.namelist():
                if name.startswith("images/") and not name.endswith("/"):
                    images_dir.mkdir(exist_ok=True)
                    (images_dir / Path(name).name).write_bytes(zf.read(name))

    md_text = md_path.read_text(encoding="utf-8")
    pdf_pages = split_marker_pages(md_text)
    nodes = book["nodes"]

    pdf_doc = pdfium.PdfDocument(str(pdf_path)) if (pdf_path and pdf_path.exists()) else None
    _intro, first_story_pdf, page_of, _plates = book_layout(cfg, pdf_pages, pdf_doc, log_fn)

    sorted_pdf_pages = sorted(
        p for p in pdf_pages.keys()
        if p >= first_story_pdf and (last_story_pdf is None or p <= int(last_story_pdf))
    )
    max_pdf_p = max(sorted_pdf_pages) if sorted_pdf_pages else 0

    repaired_pages = 0
    missing_rule_strips: list[tuple[int, str, tuple[float, float, float, float]]] = []

    for pdf_p in sorted_pdf_pages:
        raw_content = pdf_pages[pdf_p]
        upper_content = raw_content.upper()
        if any(m in upper_content for m in LANG["index"]):
            break
        if (pdf_p >= max_pdf_p - 12) and any(marker in upper_content for marker in stop_markers):
            break

        if pdf_p not in page_of or str(page_of[pdf_p]) not in nodes:
            continue
        book_p = str(page_of[pdf_p])

        node = nodes[book_p]
        if node.get("event") is not None:
            continue

        # Drop jumps the page doesn't print (LLM inventions, misplaced .md edits) and junk
        # labels ("a la"); the plain continuation to the next page is structural, and real
        # jumps come back below from the regex or the rule-strip rescue.
        next_p = str(int(book_p) + 1)
        structural = [
            c for c in node.get("choices", [])
            if is_continue(c) and str(c.get("target")) == next_p
        ]
        printed = [
            c for c in grounded_choices(node.get("choices", []), raw_content)
            if c not in structural and re.search(r"[A-Za-zÁÉÍÓÚÜÑáéíóúüñ]{4,}", c.get("label", ""))
        ]
        if len(printed) + len(structural) != len(node.get("choices", [])):
            dropped = [c["target"] for c in node["choices"] if c not in printed and c not in structural]
            log_fn(tr("Page {page}: dropped jumps not printed on the page {targets}", page=book_p, targets=dropped))
            node["choices"] = printed or structural
            if not node["choices"] and next_p in nodes:
                node["choices"] = [{"label": LANG["continue"], "target": next_p}]

        regex_choices = [c for c in extract_choices_regex(raw_content, self_page=book_p) if c["target"] in nodes]
        existing = node.get("choices", [])
        existing_targets = {str(c["target"]) for c in existing}
        regex_targets = {str(c["target"]) for c in regex_choices}

        if regex_choices:
            is_dummy_continue = (
                len(existing) == 1
                and is_continue(existing[0])
                and existing[0].get("target") not in regex_targets
            )
            if is_dummy_continue:
                node["choices"] = regex_choices
                repaired_pages += 1
                log_fn(tr("Page {page}: linear jump replaced by {targets}", page=book_p,
                          targets=[c['target'] for c in regex_choices]))
            else:
                added = [c for c in regex_choices if str(c["target"]) not in existing_targets]
                if added:
                    node["choices"].extend(added)
                    repaired_pages += 1
                    log_fn(tr("Page {page}: missing jumps added {targets}", page=book_p,
                              targets=[c['target'] for c in added]))

        # Solo busca raya en PDF si el nodo tiene 0 opciones reales (solo "Continuar...")
        real_choices = [c for c in node.get("choices", []) if not is_continue(c)]
        if pdf_doc is not None and len(real_choices) == 0:
            rule_info = find_decision_rule_box(pdf_doc, pdf_p)
            if rule_info:
                missing_rule_strips.append((pdf_p, book_p, rule_info["crop_box"]))
                log_fn(tr("Page {page} (PDF {{{block}}}): decision rule found at y={y} (current choices: {n}); "
                          "checking the text under the rule...", page=book_p, block=pdf_p, y=rule_info['rule_y'],
                          n=len(real_choices)))

    if pdf_doc is not None and missing_rule_strips:
        rescued_map = rescue_choices_from_pdf_rules(pdf_doc, missing_rule_strips, log_fn=log_fn)
        for book_p, rescued_txt in rescued_map.items():
            rescued_choices = [
                c for c in extract_choices_regex(rescued_txt, self_page=book_p) if c["target"] in nodes
            ]
            if not rescued_choices:
                continue
            existing = nodes[book_p].get("choices", [])
            is_dummy = len(existing) == 1 and is_continue(existing[0])
            if is_dummy:
                nodes[book_p]["choices"] = rescued_choices
                repaired_pages += 1
                log_fn(tr("Page {page}: jumps rescued under a horizontal rule -> {targets}", page=book_p,
                          targets=[c['target'] for c in rescued_choices]))
            else:
                existing_targets = {str(c["target"]) for c in existing}
                added = [c for c in rescued_choices if str(c["target"]) not in existing_targets]
                if added:
                    nodes[book_p]["choices"].extend(added)
                    repaired_pages += 1
                    log_fn(tr("Page {page}: jumps added under a horizontal rule -> {targets}", page=book_p,
                              targets=[c['target'] for c in added]))

    drop_choice_page_plates(nodes, log_fn=log_fn)
    drop_legacy_attachments(nodes, log_fn=log_fn)
    adopt_current_format(book)  # older books: intro / glossary become special pages, "ending" becomes "event"
    illustrate(None, cfg, nodes, story_start(book), images_dir, log_fn=log_fn)  # plates not placed yet: <img:N>

    book["stats"] = tree_stats = analyze_cyoa(book)
    write_book(book, out_cyoa, log_fn)
    log_fn(tr("\n=== REPAIR DONE ({n} pages fixed) ===", n=repaired_pages))
    broken = [(nid, ch["label"], ch["target"]) for nid, d in nodes.items() for ch in d.get("choices", [])
              if ch["target"] not in nodes]
    report(tree_stats, broken, log_fn)
    if tree_stats["unreachable_nodes"]:
        log_orphan_hints(pdf_pages, nodes, tree_stats["unreachable_nodes"], page_of, first_story_pdf, log_fn)
    return {"book": book, "stats": tree_stats}


def read_book(path: Path) -> dict:
    """
    @brief A book as written by this tool or the creator: plain JSON (.cyoa or .json), or
           an older ZIP .cyoa (book.json inside), or its .json sidecar.
    @param path The .cyoa.
    @return The book.
    """
    if path.exists() and zipfile.is_zipfile(path):
        sidecar = path.with_suffix(".json")
        if sidecar.exists():
            return json.loads(sidecar.read_text(encoding="utf-8"))
        with zipfile.ZipFile(path) as zf:
            return json.loads(zf.read("book.json").decode("utf-8"))
    return json.loads(path.read_text(encoding="utf-8"))


def write_book(book: dict, out_cyoa: Path, log_fn: Callable[[str], None] = print) -> None:
    """
    @brief Write the book as the creator keeps it: plain JSON in the .cyoa (pictures become
           vector "art" in Art Studio; their scans stay in <name>_img/ as its sources).
           A book already there is kept as .cyoa.bak first. Its format metadata
           (format_version, generator, requires) is written first in the file.
    @param book     The book.
    @param out_cyoa Target file.
    @param log_fn   Logger.
    """
    out_cyoa.parent.mkdir(parents=True, exist_ok=True)
    if out_cyoa.exists():
        shutil.copy2(out_cyoa, out_cyoa.with_name(out_cyoa.name + ".bak"))
        log_fn(tr("Backup of the previous book: {name}.bak", name=out_cyoa.name))
    out_cyoa.write_text(json.dumps(cyoa_format.stamp(book, GENERATOR), ensure_ascii=False, indent=2),
                        encoding="utf-8")


def report(stats: dict, broken: list[tuple[str, str, str]], log_fn: Callable[[str], None]) -> None:
    """@brief Log the graph summary: broken links, reachability, endings ranked."""
    if broken:
        log_fn(tr("Broken links found:"))
        for src, lbl, dst in broken:
            log_fn(tr("  - Page {src} -> '{label}' points to {dst}", src=src, label=lbl, dst=dst))
    else:
        log_fn(tr("Graph 100% sound: every jump leads to a valid page."))
    log_fn(tr("\n=== DECISION TREE AND ENDINGS ===\nReachable: {reached}/{total} | Total routes: {routes} | "
              "Endings: {endings}", reached=stats['reachable_nodes'], total=stats['total_nodes'],
              routes=stats['total_routes'], endings=len(stats['endings'])))
    if stats["unreachable_nodes"]:
        log_fn(tr("Orphan pages: {pages}", pages=", ".join(stats['unreachable_nodes'])))
    for rank, e in enumerate(stats["endings"], 1):
        tag = tr("VICTORY") if e["type"] == "victory" else tr("DEFEAT ")
        log_fn(tr("  #{rank:02d} [{tag}] Page {page:>3} | {score} pts | {routes} routes | ~{decisions} decisions",
                  rank=rank, tag=tag, page=e['page'], score=e['score'], routes=e['routes_count'],
                  decisions=e['avg_decisions']))


def run_pipeline(
    md_path: Path,
    out_cyoa: Path,
    config: dict,
    pdf_path: Path | None = None,
    images_dir: Path | None = None,
    log_fn: Callable[[str], None] = print,
    stop_flag: Callable[[], bool] | None = None,
    dry_run: bool = False,
    overwrite: bool = False,
    progress_fn: Callable[[int, int], None] | None = None,
) -> dict:
    """
    @brief Marker Markdown (+ the single-page PDF) -> a .cyoa book like the hand-repaired
           "Retorno a Brookmere": an "intro" special page that starts the story, one node per
           book page (text cleaned by the model, choices with short labels, endings as death /
           victory events), picture pages with their scan and caption, plates placed with
           <img:N> in the page they illustrate, and the glossary as a special page.
    @param md_path     Marker output (pages as {N}---- blocks).
    @param out_cyoa    Book to write (plain JSON).
    @param config      Book config (see DEFAULT_CONFIG).
    @param pdf_path    Single-page PDF: illustrations and the choice-rule rescue.
    @param images_dir  Scans folder (default <out name>_img next to the book).
    @param log_fn      Logger.
    @param stop_flag   Returns True to cancel.
    @param dry_run     No model and nothing written: check the graph in a second.
    @param overwrite   Replace an existing book (it is kept as .bak, its scans as <name>_img.bak).
    @param progress_fn Called with (done, total) story pages.
    @return {"book", "broken_links", "stats"}, or {} when cancelled.
    """
    cfg = deep_merge(DEFAULT_CONFIG, config)
    ill_cfg = cfg["illustrations"]
    if not dry_run and out_cyoa.exists() and not overwrite:
        raise FileExistsError(tr("{path} already exists: pick another name or confirm you want to replace it.",
                                 path=out_cyoa))
    client = None if dry_run else client_for(cfg)

    pdf_pages = split_marker_pages(md_path.read_text(encoding="utf-8"))
    last_story_pdf = cfg.get("last_story_pdf_page")
    use_language(cfg)
    stop_markers = [m.upper() for m in (cfg.get("stop_markers") or LANG["stop"])]
    if images_dir is None:
        images_dir = out_cyoa.parent / f"{out_cyoa.stem}_img"
    extract = not dry_run and ill_cfg.get("enabled") and ill_cfg.get("extract_from_pdf")
    if extract and images_dir.exists() and any(images_dir.iterdir()):  # never mix with (or lose) older scans
        backup = images_dir.with_name(images_dir.name + ".bak")
        shutil.rmtree(backup, ignore_errors=True)
        images_dir.rename(backup)
        log_fn(tr("Previous pictures kept in {name}", name=backup.name))

    pdf_doc = pdfium.PdfDocument(str(pdf_path)) if pdf_path and pdf_path.exists() else None
    if pdf_doc is not None and not dry_run:
        log_fn(tr("PDF loaded for structure and pictures: {name}", name=pdf_path.name))
    intro_pdf, first_story_pdf, page_of, plates = book_layout(cfg, pdf_pages, pdf_doc, log_fn)
    first_story_book = page_of[first_story_pdf]

    intro_chunks: list[str] = []
    if intro_pdf is not None:
        for p_idx in range(intro_pdf, max(intro_pdf + 1, first_story_pdf)):
            raw_intro = pdf_pages.get(p_idx, "").strip()
            if not raw_intro or raw_intro.isdigit():
                continue
            if client is None:
                intro_chunks.append(raw_intro)
            else:
                log_fn(tr("Cleaning the introduction (PDF {{{block}}})...", block=p_idx))
                intro_chunks.append(clean_single_text(client, cfg, raw_intro))

    sorted_pdf_pages = sorted(p for p in pdf_pages if p >= first_story_pdf
                              and (last_story_pdf is None or p <= int(last_story_pdf)))
    max_pdf_p = max(sorted_pdf_pages) if sorted_pdf_pages else 0
    all_nodes: dict[str, dict] = {}
    glossary_chunks: list[str] = []
    missing_rule_strips: list[tuple[int, str, tuple[float, float, float, float]]] = []

    for done, pdf_p in enumerate(sorted_pdf_pages):
        if stop_flag and stop_flag():
            log_fn(tr("Cancelled by the user."))
            return {}
        if progress_fn:
            progress_fn(done, len(sorted_pdf_pages))
        raw_content = pdf_pages[pdf_p]
        upper_content = raw_content.upper()
        is_index_section = any(m in upper_content for m in LANG["index"])
        if is_index_section or (pdf_p >= max_pdf_p - 12 and any(m in upper_content for m in stop_markers)):
            log_fn(tr("Closing section that isn't played found at PDF {{{block}}}; the story stops.", block=pdf_p))
            if is_index_section:  # the glossary: the index page (the pages after it are the publisher's adverts)
                glossary_chunks.append(raw_content if client is None else clean_single_text(client, cfg, raw_content))
            break

        if pdf_p in plates:
            book_p, next_book_p = plates[pdf_p]
        elif pdf_p in page_of:
            book_p, next_book_p = str(page_of[pdf_p]), str(page_of[pdf_p] + 1)
        else:
            continue
        if book_p in all_nodes:  # a page the scan repeats: the first copy stays
            continue
        has_fin = bool(LANG["fin"].search(raw_content))
        rule_info = find_decision_rule_box(pdf_doc, pdf_p) if pdf_doc is not None and not has_fin else None

        # Empty OCR + a rule may be a choice-only page (Marker dropped the italics) or an
        # illustration frame: it stays an illustration unless the strip rescue finds jumps,
        # and drop_choice_page_plates() then removes the plate.
        # no real word (only a page number or scanner noise such as "8 X"): a picture page
        is_illustration = not re.search(r"[A-Za-zÁÉÍÓÚÜÑáéíóúüñ]{4,}", raw_content)
        if is_illustration and rule_info is not None:
            missing_rule_strips.append((pdf_p, book_p, rule_info["crop_box"]))
        node: dict = {}
        if not is_illustration:
            if client is not None:
                log_fn(tr("Processing PDF {{{block}}} -> Page {page}...", block=pdf_p, page=book_p))
            node = parse_story_page(client, cfg, book_p, raw_content, log_fn=log_fn)
            if not node["text"] and not node["choices"] and not node.get("event") and rule_info is None:
                is_illustration = True
            elif not node.get("event") and len(node["choices"]) <= 1 and rule_info is not None:
                missing_rule_strips.append((pdf_p, book_p, rule_info["crop_box"]))
        if is_illustration:
            node = {"text": "", "choices": []}
            img_file = images_dir / f"{book_p}.jpg"
            if dry_run:  # nothing extracted, but the graph knows it is a picture page (plates, orphans)
                node["image"] = f"images/{book_p}.jpg"
            elif extract and pdf_doc is not None and extract_single_illustration(pdf_doc, pdf_p, img_file, ill_cfg):
                node["image"] = f"images/{book_p}.jpg"
                log_fn(tr("Picture extracted on page {page}: {name}", page=book_p, name=img_file.name))
        if not node["choices"] and not node.get("event"):  # no printed jump: the story goes on overleaf
            node["choices"] = [{"label": LANG["continue"], "target": next_book_p}]
        all_nodes[book_p] = node

    if pdf_doc is not None and missing_rule_strips:
        if dry_run:
            for pdf_p, book_p, _box in missing_rule_strips:
                log_fn(tr("Note PDF {{{block}}} (page {page}): horizontal decision rule found in the PDF.",
                          block=pdf_p, page=book_p))
        else:
            rescued_map = rescue_choices_from_pdf_rules(pdf_doc, missing_rule_strips, log_fn=log_fn)
            for book_p, rescued_txt in rescued_map.items():
                rescued = [c for c in extract_choices_regex(rescued_txt, self_page=book_p) if c["target"] in all_nodes]
                if not rescued:
                    continue
                for c in rescued:
                    c["label"] = short_label(c["label"])
                existing = all_nodes[book_p].get("choices", [])
                if len(existing) == 1 and is_continue(existing[0]):
                    all_nodes[book_p]["choices"] = rescued
                    log_fn(tr("Page {page}: jumps rescued under a horizontal rule -> {targets}", page=book_p,
                              targets=[c['target'] for c in rescued]))
                else:
                    have = {str(c["target"]) for c in existing}
                    added = [c for c in rescued if str(c["target"]) not in have]
                    if added:
                        existing.extend(added)
                        log_fn(tr("Page {page}: jumps added under a horizontal rule -> {targets}", page=book_p,
                                  targets=[c['target'] for c in added]))

    drop_choice_page_plates(all_nodes, log_fn=log_fn)
    illustrate(client, cfg, all_nodes, str(first_story_book), images_dir, log_fn=log_fn, stop_flag=stop_flag)
    if stop_flag and stop_flag():
        log_fn(tr("Cancelled by the user."))
        return {}

    broken_links = [(nid, ch["label"], ch["target"]) for nid, data in all_nodes.items()
                    for ch in data["choices"] if ch["target"] not in all_nodes]
    book = {
        "title": cfg["title"],
        "author": cfg["author"],
        "language": cfg["language"],
        "intro": "\n\n".join(intro_chunks),
        "start_node": str(first_story_book),
        "nodes": all_nodes,
    }
    if glossary_chunks:
        book["glossary"] = "\n\n".join(glossary_chunks)
    adopt_current_format(book)
    book["stats"] = tree_stats = analyze_cyoa(book)
    if progress_fn:
        progress_fn(len(sorted_pdf_pages), len(sorted_pdf_pages))

    if dry_run:
        log_fn(tr("\n=== QUICK GRAPH TEST (NO AI) ===\nStart page: {start} | Total pages: {total}",
                  start=story_start(book), total=tree_stats['total_nodes']))
        report(tree_stats, broken_links, log_fn)
        if tree_stats["unreachable_nodes"]:
            log_orphan_hints(pdf_pages, all_nodes, tree_stats["unreachable_nodes"], page_of, first_story_pdf, log_fn)
        return {"book": book, "broken_links": broken_links, "stats": tree_stats}

    write_book(book, out_cyoa, log_fn)
    pictures = sum(1 for n in all_nodes.values() if n.get("image"))
    log_fn(tr("\nBook written: {path} ({pages} pages, {pictures} pictures in {folder}/)", path=out_cyoa,
              pages=len(all_nodes), pictures=pictures, folder=images_dir.name))
    log_fn(tr("Next step: open it in the creator and turn the pictures (in yellow) into vectors with Art Studio."))
    report(tree_stats, broken_links, log_fn)
    if tree_stats["unreachable_nodes"]:
        log_orphan_hints(pdf_pages, all_nodes, tree_stats["unreachable_nodes"], page_of, first_story_pdf, log_fn)
    return {"book": book, "broken_links": broken_links, "stats": tree_stats}


def main() -> None:
    """@brief Command line (also what gui.py runs, in cyoa_env, for every step)."""
    parser = argparse.ArgumentParser(
        description=tr("Turns an OCR gamebook (Marker Markdown + PDF) into a .cyoa book for NekoReader.")
    )
    parser.add_argument("-i", "--input-md", type=Path, help=tr("Markdown file made by Marker"))
    parser.add_argument("-o", "--output", type=Path, help=tr("Output .cyoa file"))
    parser.add_argument("-c", "--config", type=Path, help=tr("Book config JSON file"))
    parser.add_argument("-p", "--pdf", type=Path, help=tr("Single-page PDF to extract the pictures from"))
    parser.add_argument("--images-dir", type=Path, help=tr("Pictures folder (input or output)"))
    parser.add_argument("--title", help=tr("Overrides the book's title"))
    parser.add_argument("--author", help=tr("Overrides the book's author"))
    parser.add_argument("--model", help=tr("Ollama model for the text (e.g. qwen2.5:14b)"))
    parser.add_argument("--dry-run", action="store_true", help=tr("Checks the graph in 0.1 s without Ollama"))
    parser.add_argument("--overwrite", action="store_true",
                        help=tr("Replaces an existing .cyoa (kept as .bak, its pictures as _img.bak)"))
    parser.add_argument("--repair", action="store_true",
                        help=tr("Repairs the jumps of an existing .cyoa/.json without AI"))
    parser.add_argument("--dump-default-config", type=Path,
                        help=tr("Saves a config.json template and exits ('-' = standard output)"))
    parser.add_argument("--stats", type=Path, help=tr("Shows the decision tree and endings of a .cyoa and exits"))
    parser.add_argument("--progress", action="store_true", help=tr("Writes '@@PROGRESS done total' lines (for gui.py)"))
    parser.add_argument("--pdf-to-md", nargs=2, type=Path, metavar=("PDF", "MD"),
                        help=tr("Makes the per-page .md from the PDF's text layer (no Marker) and exits"))
    parser.add_argument("--language", choices=sorted(PROFILES), help=tr("Book language (es, en)"))

    args = parser.parse_args()

    if args.dump_default_config:
        text = json.dumps(DEFAULT_CONFIG, ensure_ascii=False, indent=2)
        if str(args.dump_default_config) == "-":
            print(text)
        else:
            args.dump_default_config.write_text(text, encoding="utf-8")
            print(tr("Template saved in {path}", path=args.dump_default_config))
        sys.exit(0)
    if args.pdf_to_md:
        doc = pdfium.PdfDocument(str(args.pdf_to_md[0]))
        quality = text_layer_quality(doc)
        if quality < 0.12:
            print(tr("The PDF's text layer is no good (quality {quality:.2f}): use Marker.", quality=quality))
            sys.exit(2)
        args.pdf_to_md[1].parent.mkdir(parents=True, exist_ok=True)
        args.pdf_to_md[1].write_text(pdf_text_markdown(doc), encoding="utf-8")
        print(tr("Text layer quality {quality:.2f}: {path} ({pages} pages)", quality=quality, path=args.pdf_to_md[1],
                 pages=len(doc)))
        sys.exit(0)
    if args.stats:
        book = read_book(args.stats)
        stats = analyze_cyoa(book)
        print(tr("=== DECISION TREE: {title} ===", title=book.get('title', args.stats.name)))
        print(tr("Possible routes: {routes} | Loops: {loops}", routes=stats['total_routes'],
                 loops=stats['cycles_avoided']))
        report(stats, [(n, c["label"], c["target"]) for n, d in book["nodes"].items() for c in d.get("choices", [])
                       if c["target"] not in book["nodes"]], print)
        for e in stats["endings"]:
            print(tr("     Page {page}: \"{preview}\"", page=e['page'], preview=e['preview']))
        sys.exit(0)
    if not args.input_md or not args.output:
        parser.error(tr("-i/--input-md and -o/--output are needed"))
    progress = (lambda done, total: print(f"@@PROGRESS {done} {total}", flush=True)) if args.progress else None

    config = {}
    if args.config:
        config = json.loads(args.config.read_text(encoding="utf-8"))
    if args.title:
        config["title"] = args.title
    if args.author:
        config["author"] = args.author
    if args.model:
        config.setdefault("ollama", {})["model"] = args.model
    if args.language:
        config["language"] = args.language

    if args.repair:
        repair_cyoa_links(md_path=args.input_md, out_cyoa=args.output, config=config, pdf_path=args.pdf,
                          log_fn=lambda m: print(m, flush=True))
        sys.exit(0)

    run_pipeline(
        md_path=args.input_md,
        out_cyoa=args.output,
        config=config,
        pdf_path=args.pdf,
        images_dir=args.images_dir,
        dry_run=args.dry_run,
        overwrite=args.overwrite,
        progress_fn=progress,
        log_fn=lambda m: print(m, flush=True),
    )


if __name__ == "__main__":
    main()
