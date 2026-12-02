# The `.cyoa` gamebook format, version 1

This is the format of eVenture gamebooks. **eVenture defines it**: its tools write it (eVenture
Studio, the converter's `parse_book.py`), and readers such as NekoReader on the console and the
eVenture web reader read it. A change to the format starts here, with a new version or a new
feature tag, and the readers follow.

## The file

A book is one JSON object (UTF-8, at most 8 MB), stored either:

- **plain**: `My Book.cyoa` is the JSON itself. Its pictures are files relative to the book's
  folder, named in the nodes (`"image": "images/12.png"`). eVenture's tools keep them in a
  `My Book_img/` folder beside the book (`My Book_img/12.png` for `images/12.png`) and copy them
  where a reader looks when they need to;
- **packaged**: `My Book.cyoa` is a ZIP holding `book.json` and the pictures under the names the
  nodes give (`images/12.png`). One file to copy, pictures included.

The tools write the JSON the way Python's `json.dumps(book, ensure_ascii=False, indent=2)`
writes it, keys in the order they come, so that two tools saving the same book write the same
bytes and a save changes only what was edited.

## The book

```json
{
  "format_version": 1,
  "generator": "eventure-studio 1.0",
  "requires": ["special_pages", "events", "vector_art", "items"],
  "title": "The House on Hollow Lane",
  "author": "eVenture",
  "language": "en",
  "start_node": "intro",
  "nodes": { "intro": { ... }, "1": { ... } }
}
```

| Key | | Meaning |
|---|---|---|
| `format_version` | number | The format the book is written in: `1`. A reader refuses a book with a newer version, and says so. A book without it is read as version 1. |
| `generator` | string | The tool and version that last wrote it (`"eventure-studio 1.0"`, `"parse_book 1.0"`). For information only. |
| `requires` | list of strings | The [features](#features) the book uses. A reader refuses a book that needs a feature it doesn't know, and names it. |
| `title` | string | The book's title: shown in the library and over the first page. |
| `author` | string | Optional: shown under the title on the first page. |
| `language` | string | `"en"` or `"es"`: the language of the book's text. The tools use it for the labels they write into the book ("Continue..."). |
| `start_node` | string | The node the book opens at. Missing or unknown: the first node. |
| `nodes` | object | The pages: node name → node, in book order. |

The tools write `format_version`, `generator` and `requires` first, and bring them up to date
on every save (`requires` is worked out from what the book uses).

## Nodes

A node is a page. Its name is its key in `nodes`: a page number (`"127"`) or a word
(`"126b"`, `"intro"`, `"glossary"`), with no spaces or commas (the lists below and `<img:N>`
tags name nodes). The names are what a save file remembers, so they should not change once
readers have saves of the book.

| Key | | Meaning |
|---|---|---|
| `text` | string | The page's text. Each line is a paragraph. `<img:N>` places a [plate](#pictures). |
| `choices` | list | The choices at the end of the page, in order: `{"label": "Open the door", "target": "12"}`. |
| `event` | string | What happens when the reader leaves this page: an [event](#events) (`"death"`, `"victory"`, `"give"`, `"take"`, or the name of an event node). |
| `item` | string or list | With the event `"give"` or `"take"`: the [items](#items) leaving the page gives or takes. |
| `image` | string | The page's picture file (a scan or a photo): `"images/12.png"`. |
| `art` | object or list | The page's [vector drawing](#vector-drawings), drawn instead of the image. |
| `caption` | string | An italic line under the picture. |
| `type` | string | `"special"` for a [special page](#special-pages), `"event"` for an [event node](#events); none for a story page. |
| `title`, `unlocked_by`, `replaces` | | For special pages and event nodes (below). |

Other keys are kept by the tools and ignored by readers (Art Studio keeps a drawing's settings
in `art.studio`).

### Choices

- `label` (string) is the choice's text; `target` (string, a node name) is where it leads.
  A choice whose target doesn't exist is left out. Up to **8** choices are shown.
- `needs` (string or list) makes a choice depend on [items](#items).
- **A node with no choices is an ending**: the reader offers "Start again" (with an event, "Continue"
  first, then the event).
- A page with a picture, no text and a single choice is a **picture page**: the reader goes on to
  the next node by itself after its last page (it is never the start node or a special page).

### The start

The first page shows the book's title and author over its text. When the start node is a
special page (an introduction), the story itself begins at the node its first choice leads to:
a new run, after an ending or a restart, starts there, and the introduction stays in the
contents.

## Special pages

`"type": "special"` with a `"title"`: a page the reader opens from the contents at any time
(B or START on the console) without losing their place in the story: the introduction, a
glossary, a map, a diary. When it is read that way it gets a single choice back to the story.

- `unlocked_by` (a node name or a list): the page stays hidden until the story reaches one of
  those nodes.
- `replaces` (a name or a list): once this page is open, those are hidden (a second map that
  replaces the first).

## Items

- A page gives items with the event `"give"` and takes them away with `"take"`; its `item`
  says which (`"lantern"` or `["lantern", "rope"]`). It happens when the reader leaves the page,
  so the page's own choices can't need what it gives. An item is had once; names are
  case-sensitive. When nothing changes (the reader has the item already, or doesn't have the
  one taken) there is no screen.
- `needs` on a choice (`"lantern"`, or a list): the choice is shown dimmed and can't be taken
  until the adventure has every one. `"!lantern"` means *must not* have it.
- The items of a run are kept in its save, and a new run starts with none. Together, a run's
  item names take at most 255 bytes. The reader lists them in the contents ("Carrying: …").

## Events

A node's `event` names what happens when the reader leaves it, through any of its choices (an
ending: through its "Continue"): a screen with a picture, a title, a line of text, a sound, and
the run's progress (one dot per decision taken, the score, the endings found).

- `"death"` and `"victory"` are built in: their own pictures, titles ("You Have Died",
  "Victory!") and sounds.
- `"give"` and `"take"` are built in too: the [items](#items) of the page's `item`, the title
  "You got: lantern" / "You lost: lantern" and a short rising / falling chime, no picture.
- **An event node** (`"type": "event"`) under one of those names replaces the built-in one; under
  another name it is a new event.
- **An item's own screen:** an event node with `"for": "give"` (or `"take"`) and an `item` is
  shown, instead of `give` / `take`, when a page gives (or takes) that item; any name will do.
  The reader picks the most specific one: the item's own screen (for a page with several items,
  the first item that has one), else the book's `give` / `take` node, else the built-in screen.

Its keys:

| Key | | Meaning |
|---|---|---|
| `title` | string | The large title. Missing: the built-in one for its outcome, or the event's name. On a `give` / `take` node, the page's items follow it ("You found: lantern"); an item's own screen shows it as it is ("A lantern!"), and without one "You got: lantern". |
| `text` | string | A short line under the title (up to two lines). |
| `art` | object or list | Its picture: a vector drawing on a **240 × 160** canvas. A list: one is shown at random each time. Missing: a built-in picture for its outcome. |
| `outcome` | string | `"death"` or `"victory"`: the event counts as an ending of that kind. Missing: taken from the name (`death`, `victory`), else none. |
| `points` | number | Added to the run's score. Missing: 100 for a victory, 0 otherwise. |
| `for`, `item` | string; string or list | An item's own screen: `"give"` or `"take"`, and the item(s) it is for. |
| `sound` | list | Notes `[hz, end_hz, ms]`: a start pitch, an end pitch (0 = steady, else a glide to it) and a length; up to 16. A note needs a pitch and a length. Missing: the built-in sound of its outcome (`give` / `take`: their chime). |

**Scoring:** a run scores 10 points per decision (a choice taken on a page with more than one)
plus the event's points. The best score of each victory found is kept, and the endings found are
counted against the book's victory endings.

## Pictures

- `image` names a picture file: JPEG, PNG, GIF, BMP or WebP. The tools keep pictures at 1600 px
  on their longest side at most. A reader shows a page's `art` when it has one, else its
  `image`, page-sized, with the `caption` under it.
- **Plates:** `<img:N>` in a text puts node N's picture (its drawing, else its image) there, as a
  page of its own with its caption under it; `<img:N flow>` puts it inside the text, smaller
  (half a page at most). A tag naming a node that doesn't exist or has no picture is left out.
  A plate's node usually has no text and no choices of its own.

## Vector drawings

`art` is `{"w": 272, "h": 204, "invert": true, "cmd": "..."}`: a short command string drawn on a
small canvas in four colours, the way 80s adventures drew their pictures. Readers draw it in
the colours of the reading theme, sharp at any size.

- `w`, `h`: the canvas (default 272 × 204, 4:3, shown at 2x; event pictures are 240 × 160; at
  most 640 a side).
- `invert`: a tonal picture (dark ink on paper): on dark themes it is shown as a positive, its
  paper a soft light.
- Colours are indices: **0** paper (nothing drawn: the page shows through), **1** ink (the text
  colour), **2** accent, **3** half (between page and text colours).
- `cmd`: commands, each a letter then integers separated by commas or spaces. Integer
  arithmetic only, so every machine draws the same pixels.

| Command | Draws |
|---|---|
| `C c` | Colour `c` (0..3) for what follows |
| `T p[,b]` | Fill pattern: `0` solid, `1` 50 % checker, `2` 25 % dots; `b` is the colour of the pattern's gaps (default 0) |
| `M x,y` | Move the pen |
| `L x,y ...` | Lines from the pen (the pen follows) |
| `D x,y` | A dot |
| `R x,y,w,h` | A rectangle outline |
| `E x,y,rx,ry` | An ellipse outline |
| `P x,y ... [/ x,y ...]` | A filled polygon, even-odd over all its rings (`/` starts the next ring) |
| `F x,y` | A flood fill of the 4-connected area of the seed's colour |

Fills use the colour and the pattern; lines and dots are solid. Unknown commands are skipped.
Art Studio makes drawings from pictures (four tones traced into three polygons); they can also
be written by hand.

## Features

`requires` lists the features a book uses, so a reader that predates one refuses the book
instead of showing it wrong. Version 1 has:

| Tag | The book has |
|---|---|
| `special_pages` | a node of `"type": "special"` |
| `events` | a node with an `event`, or an event node |
| `images` | a node with an `image` |
| `vector_art` | a node with `art` |
| `plates` | `<img:N>` tags in a text |
| `items` | `item` on a page (its event `give` / `take`), or `needs` on a choice |

A new feature gets a new tag here, in the tools that write it (`studio/book.c` and
`cyoa_format.py`) and in the readers that support it (NekoReader's `CYOA_FEATURES`). A change that
old readers would get wrong in a way a tag can't catch means a new `format_version`.

## Saves

A reader keeps each book's adventure in a text file of `key=value` lines (NekoReader:
`Saves/CYOA/<book>.sav`; the web reader: the browser's storage), by node name:

| Key | Holds |
|---|---|
| `node`, `offset` | The page shown and the place in it (a byte offset of its text) |
| `unlocked` | The special pages unlocked, by `,` |
| `decisions`, `path` | This run's decisions and the choices taken (`node/choice`, by `,`) |
| `items` | This run's items, by `,` |
| `best`, `victories`, `endings` | The best score, the victories found (`node:score`) and the book's victory endings |
| `marks` | The reader's marks on choices (`node/choice/mark`) |
| `read`, `seen`, `found` | NekoBit's bookkeeping on the console: this run's decisions taken after reading their page, the special pages and the items ever reported to it (by `,`). The web reader and Studio carry them as they are. |
| `check` | Always last: FNV-1a 32 of a salt and every byte before the line (`book_save_check()` in NekoReader's `book_loader.c`). A save whose check is missing or wrong is ignored, as if the book had never been played. |
