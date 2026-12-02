# Tutorial: your first gamebook with eVenture Studio

*English · [Castellano](TUTORIAL.es.md)*

This tutorial builds **The House on Hollow Lane**, a very short haunted-house adventure, from an
empty book to a file you can play on the console. It takes about half an hour and uses every
part of the creator, eVenture Studio: pages and choices, an introduction, items, endings, a
victory screen of its own with a sound, a special page that unlocks, and a picture.

The finished book is in [`examples/The House on Hollow Lane.cyoa`](examples/) (and in Spanish,
*La casa de Hollow Lane*, the one of the [Spanish tutorial](TUTORIAL.es.md)). Open it in Studio
whenever you want to compare.

![eVenture Studio with the finished book](docs/images/studio.png)

## The story

You bet your friends you would ring the old silver bell in the attic of the haunted house. The
attic is locked: the key is in the cellar, and the cellar is pitch dark, so you need the lantern
from the garden first. A well in the garden and the dark cellar stair are deadly, and a diary in
the bedroom tells the ghost's story.

| Node | Page | Leads to |
|---|---|---|
| `intro` | Introduction (special page) | 1 |
| 1 | The gate (with a picture) | 2 front door, 3 garden |
| 2 | The hall | 5 stairs, 4 cellar *(needs the lantern)*, 7 cellar in the dark *(without it)* |
| 3 | The garden: you find a lantern | 6 the well, 2 back door |
| 4 | The cellar: you find the attic key | 2 |
| 5 | The landing | 8 attic *(needs the key)*, 9 bedroom, 2 |
| 6 | The well | death |
| 7 | The dark stair | death |
| 8 | The attic: you ring the bell | victory |
| 9 | The bedroom: you find the diary | 5 |
| `diary` | Margaret's Diary (special page, unlocked in 9) | — |
| `victory` | The victory screen (an event): a bell, a sound | — |

## 1. Start eVenture Studio and make the book

Run **eVenture Studio** (`eventure-studio`, see the [README](README.md#getting-it)), or open its
web page (`studio/` on the project's site). It opens empty. Choose **File › New Book…** (Ctrl+N)
and fill in:

- **Title:** `The House on Hollow Lane`
- **Author:** your name
- **Book language:** English. This is the language of the book's own labels, such as
  "Continue...". The tools' language is a separate setting, under **Options › Interface Language**.
- **First node:** `intro`. Careful: the field comes with `1`; delete it and type `intro`. It
  can't be changed later, and the rest of the tutorial uses `1` for the story's first page.

Press OK and choose where to save it, for example `books_raw/The House on Hollow Lane.cyoa` (on
the web page the book is kept in the browser while you work, and every save downloads it). The
book opens on its only node, `intro`.

The window has the **console** on the left: the page exactly as NekoReader shows it. Under it
are the trail and the **decision map**. On the right is the **node editor**. Everything you type
in the editor shows on the console at once.

## 2. The introduction

The introduction is a *special page*: the reader sees it first, and can read it again at any
time from the contents (B or START on the console).

In the editor:

1. Choose **Special page** (above the text) and type `Introduction` in its **Title**.
2. Type the text:

   > Everyone in the village knows the house at the end of Hollow Lane. Nobody has lived there
   > for forty years, yet on some nights a small light moves behind the attic window.
   >
   > Tonight you made a bet with your friends: you will go in, find the old silver bell that
   > hangs in the attic and ring it from the window, so that the whole village hears it.
   >
   > Your friends are waiting at the bottom of the lane. It is almost midnight.

   Each line is a paragraph; leave an empty line between them, as here.

## 3. The first page and its first choice

Now make page 1 and link the introduction to it in one go. **Right click `intro` on the map ›
Create Linked Node from § intro…**:

- **Node:** the creator suggests `1`. Keep it.
- **Choice on § intro:** `Begin`
- **Text:** you can type the page's text here or later in the editor. Use this:

  > The gate screams on its rusty hinges as you push it open. The house leans over you, dark and
  > silent, its windows like empty eyes.
  >
  > The front door stands ajar. A narrow path also runs round the side of the house, into the
  > garden.
  >
  > What will you do?

Press OK. Node 1 appears on the map, linked from `intro`, and opens in the editor and on the
console. The introduction now has its **Begin** choice.

Every new node is created this way. The creator suggests the next free page number, and if you
leave the choice text empty it writes "Continue...".

## 4. Branching: the front door and the garden

Page 1 has two choices. Right click **1** on the map and create two linked nodes, one after the
other:

| Node | Choice on § 1 | Text |
|---|---|---|
| 2 | `Go in by the front door` | You step into a hall thick with dust. A great staircase climbs into the darkness, and from a portrait above the fireplace a pale girl watches you, a key hanging from her neck.<br><br>Beside the stairs, a small door leads down to the cellar. |
| 3 | `Walk round to the garden` | The garden is a tangle of brambles. In an old shed you find a lantern with a little oil left in it, and you light it with trembling fingers.<br><br>In the middle of the garden there is a stone well. From deep inside it, someone is whispering your name. |

After each one the new node opens in the editor. Right click **1** again for the second one.

## 5. The hall: two ways down and one way up

From **2**, create two more linked nodes:

| Node | Choice on § 2 | Text |
|---|---|---|
| 4 | `Go down to the cellar with your lantern` | In the light of your lantern the cellar is full of broken toys. A little girl in an old-fashioned dress sits on a box, the girl from the portrait. She does not look at you. She only points at a rag doll at your feet.<br><br>Inside the doll you find a small iron key. When you look up again, the girl has gone. |
| 5 | `Climb the stairs` | The stairs groan under every step. On the landing, a ladder leads up to a hatch in the ceiling, closed with a heavy padlock. A bedroom door stands open at the end of the corridor. |

Open **2** again: click it on the map. In its **Choices** table, click the number of the row
`Climb the stairs` to select it and press **▲** to make it the first choice. The console shows the
choices in the table's order.

## 6. The garden: the well, and a choice to an existing page

Open **3**. Its well is deadly. Right click **3** › **Create Linked Node from § 3…**:

| Node | Choice on § 3 | Text |
|---|---|---|
| 6 | `Look into the well` | You lean over the edge. The whispering stops. Two cold hands rise out of the dark water, take you gently by the wrists and pull.<br><br>The village never hears the bell. |

The garden also has a back door into the hall, which already exists. A linked node would make a
new page, so add this choice by hand instead. With **3** in the editor, press **+** under the
Choices table, then type in the new row's cells:

- **Choice text:** `Go in by the back door`
- **Target:** `2`

A target that doesn't exist turns red, with a warning under the editor.

## 7. Items: the lantern

In the garden you find the lantern. With **3** in the editor, pick **give item** in the **▼**
next to **Event** (the field says `give`), and type `lantern` in the **Item** field that appears.

From now on, every reader who leaves the garden carries a lantern: the console shows "You got:
lantern", with a short rising chime. As it happens on leaving, the garden's own choices can't
need the lantern; the ones after it can.

Then make the cellar need it. Open **2**:

1. Right click **2** › **Create Linked Node from § 2…** for the stair in the dark:

   | Node | Choice on § 2 | Text |
   |---|---|---|
   | 7 | `Go down to the cellar in the dark` | You feel your way down the steps in total darkness. One step is missing. You fall, and the cellar door slams shut above you.<br><br>Somewhere in the dark, a little girl starts to giggle. |

2. In node 2's Choices table, fill in the **Needs** column:
   - `Go down to the cellar with your lantern` needs `lantern`.
   - `Go down to the cellar in the dark` needs `!lantern`. The `!` means "must *not* have it".

Now the console shows only one of the two cellar choices; the other is dimmed and can't be
selected. Watch it happen in step 14.

## 8. The cellar and the key

Open **4**:

- **Event:** `give`, **Item:** `attic key`
- Its only choice goes back up, to a page that exists: press **+** and enter
  `Climb back up to the hall` with target `2`.

## 9. The landing: a locked hatch

Open **5** and create two linked nodes from it:

| Node | Choice on § 5 | Text |
|---|---|---|
| 8 | `Open the padlock with the iron key` | The padlock falls open and you climb into the attic. Moonlight shines on a silver bell hanging from a beam. You carry it to the window and ring it with all your strength.<br><br>Down in the lane your friends cheer. And behind you, very softly, a child's voice says: "Thank you. Now I can rest." |
| 9 | `Go into the bedroom` | The bedroom is exactly as it was forty years ago. On the pillow lies a diary with a faded ribbon. You put it in your pocket to read later. Now you can open it at any time from the contents (B). |

Back on **5**:

- add the choice `Go back down to the hall` with target `2`;
- set the **Needs** of `Open the padlock with the iron key` to `attic key`.

Open **9** and add its way back: `Back to the landing`, target `5`.

**Items in short.** That is all there is to them:

- **Event** `give` with an **Item**: leaving the page, the adventure has it (`lantern`, or
  several: `rope, lamp`). A run keeps them until it ends; a new run starts with none.
- **Event** `take` (**take item** in the list) with an **Item**: leaving the page, the adventure
  loses it, if it has it. A candle that burns out, a key that breaks in the lock: "You lost:
  candle", with a falling chime. Without the item, nothing shows.
- **Needs** on a choice: it is dimmed, and can't be taken, until the adventure has every item
  listed. `!lantern` needs *not* to have it, so two choices can split the story in two: one for
  the reader with the lantern, one for the reader without.
- A choice can need several items (`attic key, lantern`); names are matched exactly.
- If a choice needs an item no page gives, the editor warns you: that choice would never open.
- The console lists the items the reader carries in the contents (B or START): "Carrying:
  lantern, attic key".

## 10. The endings

A page with no choices is an ending; NekoReader offers "Start again" there. To get the death or
victory screen, set the page's **Event**:

- **6** and **7**: Event `death`
- **8**: Event `victory`

On the map, death endings turn red and victories green.

## 11. Your own victory screen

The victory and death screens are events too, built in: a picture, a title, a line of text and
the run's score. The book can have its own: a node of the kind **Event**, named after the screen
it replaces. Ours shows the silver bell.

Right click an **empty part of the map** › **New Node Here…**, name it `victory` and press OK.
In the editor:

1. Choose **Event** (above the text). The node moves to the map's *special / events* column.
2. **Text:** `The silver bell rings out over Hollow Lane.` This is the short line under the title.
3. **Title:** leave it empty to keep "Victory!", or type your own.
4. **Outcome:** leave it at *none*: a node named `victory` is a victory already. (A new event
   with another name needs it, see below.)
5. **Points:** `200`. A victory is worth 100 points unless you say otherwise; every decision of
   the run adds 10 more.
6. The picture. An event's drawing has a canvas of its own, **240 × 160**:
   - **From a picture of yours:** press **Picture: From File…** (or **Paste**, or drop the file
     on the window). Art Studio opens on the event canvas: drag the crop box over the bell, move
     the sliders, and press **Use in node victory**. With a drawing there already, it offers
     **Add to node victory** too: an event with several drawings shows one at random.
   - **The example's bell**, drawn by hand: copy the `cmd` of the `victory` node's `art` from
     the example file into the **Vector drawing** field.

Now every page whose Event is `victory` (page 8) ends on this screen.

- **Death works the same way:** a node named `death`, of the kind Event, replaces the death
  screen of pages 6 and 7. So do `give` and `take`: a node `give` with a picture of a bag and
  the title `You found:` changes the screen of every item found ("You found: lantern").
- **A screen for one item:** open **3** and press **Own Screen…**, next to the **Item** field.
  Studio makes the node `give_lantern` (of the kind Event, **For:** *give item*, **Item:**
  `lantern`) and opens it: give it the title `A lantern!`, a drawing and a sound, as for the
  victory. From then on the lantern has its own screen, and the other items the `give` one or
  the usual one. If the item has its screen already, the button takes you there.
- **A new screen of your own:** give the event another name, for example `drowned`, set its
  **Outcome** to *death* (so it counts as a death ending), and type `drowned` as the **Event**
  of page 6. Each ending can have its own screen this way.
- Art Studio's **Save victory / Save death (.h + .json)** is for NekoReader's own built-in
  screens (they live in its source code); a book doesn't need it.

## 12. A sound for it

The console plays a sound with each screen. Without one of its own, an event plays the
built-in sound of its outcome. In the `victory` node, press **+ Note** three times and type:

| Start Hz | End Hz | ms |
|---|---|---|
| `1047` | `0` | `180` |
| `784` | `0` | `180` |
| `1047` | `523` | `900` |

Each note is a pitch, held for its milliseconds; an end pitch other than `0` glides to it. Here:
two short notes, then a long one that falls like a bell fading away. A sound can have up to 16
notes. **Play** lets you hear it; **x** removes a note. (**Options › Sound** turns the creator's
sounds on and off; the console has the same option.)

## 13. A special page that unlocks: the diary

Right click an **empty part of the map** › **New Node Here…**:

- **Node:** `diary`
- **Text:**

  > 12th October. Papa says the attic bell is only for the ships, and that I must never ring it.
  > But Tom took my iron key and hid it in my doll, and the doll is in the cellar, and the cellar
  > is so dark.
  >
  > If somebody ever finds my key, please ring the bell for me. Then everyone will know I am
  > still here.

In the editor:

- choose **Special page**, with the title `Margaret's Diary`;
- type `9` in **Unlocked by**.

The diary doesn't show in the contents until the reader has reached the bedroom. A special page
needs no choices: NekoReader adds "Back to the story" by itself.

## 14. Play it

Click the console and use the keyboard:

| Key | Console button |
|---|---|
| Arrows | D-pad |
| X | A (choose) |
| Z | B (contents) |
| Enter | START |

Play every route:

- **Into the hall without the lantern.** "Go down to the cellar with your lantern" is dimmed, and
  the D-pad skips it.
- **Through the garden first.** Leaving it, the console shows "You got: lantern". The line
  under the console now says *items: lantern*, the contents (B) say *Carrying: lantern*, and
  the other cellar choice is dimmed instead.
- **Up the stairs without the key.** The padlock choice is dimmed.
- **Into the bedroom.** Press B: *Margaret's Diary* is now in the contents.
- **Into the well, and down the dark stair.** Each ends on the death screen; the victory screen
  needs the key.
- **Up to the attic.** Page 8 ends on your victory screen: the bell, its line and its sound.

Two tools help while testing:

- The **trail** under the console lists the pages you passed. Click one to go back there, with
  the items you had at that point. **Restart** starts a new run at page 1; the introduction
  stays in the contents.
- The **map** shows the pages no choice reaches, dashed, at the end. In this book every story
  page is reachable; the special pages sit in a column of their own.

## 15. A picture for the gate

The console draws pictures as small **vector drawings**. Art Studio makes one from any picture.

1. Open **1** and press **Picture: From File…** in the editor. You can also drop an image file on
   the window, or copy a picture and press **Paste**.
2. Studio asks *Where does the picture go?* Choose **On this page (§ 1), with its caption**.
3. Art Studio opens with the picture on the left and the drawing on the right, in the theme you
   pick. Drag the crop box over the part you want (a corner resizes it; Shift + a side squashes
   or stretches it; a double click gives it back the canvas' shape), move *Gamma* (darker greys),
   *Blur* (softer shading) and *Bytes* (the drawing's size) until it looks right, and press
   **Use in node 1**.
4. Type the **Caption:** `The house at the end of Hollow Lane`.

The drawing keeps the settings it was made with: **Edit Drawing in Art Studio…** opens it again
just as you left it.

![The gate on the console, Sepia theme](docs/images/console.png)

The example book uses a hand-drawn house. To use it without a picture, copy the `art` command
string of node 1 from the example file into the **Vector drawing** field.

A picture can also be a *plate*: a picture page of its own, shown inside another page's text.
Choose **As a plate in § 1** in the *Where does the picture go?* dialog: Studio makes a node for
it (`1a`) and adds `<img:1a>` at the end of page 1's text; move that tag to the line where the
picture should appear. *Inside the text (smaller)* writes `<img:1a flow>` instead. **Insert
Plate…** above the text places a picture that is already in the book.

## 16. Save and copy it to the console

Press **Ctrl+S**. Studio writes the book, with its format metadata, and keeps a `.bak` of the
previous version once per session. Pictures you added are written now, into
`The House on Hollow Lane_img/` next to the book. On the web page, saving downloads the book.

To read it on the console, copy the `.cyoa` file to `Media/Books/` on the SD card and open it
from the **eVenture** tab of NekoReader.

## Where next

- **Options** changes the console's theme, font, text size and line spacing. Try a dark theme
  for the pictures.
- **File › Open…** opens any `.cyoa`, including books converted from scans with
  `cyoa_converter.py` (see the [README](README.md)).
- The editor's warnings, shown in red, tell you about missing targets, choices without text,
  items no page gives, and captions too long for one line.
