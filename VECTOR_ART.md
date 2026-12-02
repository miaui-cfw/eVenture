# Drawing by hand: the vector art commands

eVenture's pictures are **vector drawings**: a short string of commands that draws lines,
shapes and fills on a small canvas, in four colours, the way 80s adventure games drew their
pictures. Art Studio makes them from photos and scans, but you can also write them yourself.
This guide teaches every command, with a picture of what each one draws. At the end you
put them together into a lantern for an item screen.

The pictures here are drawn by NekoReader's own drawing code, in the *Sepia* theme, with a grid
every 10 pixels and the coordinates along the edges. The small examples use a 100 × 60 canvas
so you can see each pixel.

## Where the commands go

In eVenture Studio, open a node and type the commands in the **Vector drawing** field, under
the choices. The console redraws the picture as you type, so you can try each example as you
read. In the book, the commands are the `cmd` of the node's `art`:

```json
"art": { "w": 240, "h": 160, "cmd": "C1 R20,12,200,10 ..." }
```

- **The canvas** is `w` × `h` pixels: **272 × 204** for a page (4:3, the default when `w` and
  `h` are missing) and **240 × 160** for an event screen. The console shows it at twice that
  size.
- **Coordinates** count pixels from the **top left corner**: `x` grows to the right and `y`
  grows downwards. A canvas 240 wide goes from `x` 0 to 239. Anything outside the canvas is
  simply not drawn.
- **A command** is a capital letter followed by whole numbers, separated by commas or spaces:
  `L10,50` and `L 10 50` are the same. Spaces and line breaks between commands don't matter.
  Unknown letters are skipped.

## Colours: `C`

`C c` picks the colour for everything drawn after it. There are four, and they are numbers, not
colours: the reader paints them with the colours of the theme you read in.

| `C` | Colour |
|---|---|
| `C0` | **paper**: nothing; the page shows through. Use it to erase. |
| `C1` | **ink**: the colour of the text. The default. |
| `C2` | **accent**: the theme's accent colour. |
| `C3` | **half**: halfway between the page and the text. |

![C1, C2 and C3](docs/images/vecart/colours.png)

```
C1 P5,5,30,5,30,35,5,35   C2 P37,5,62,5,62,35,37,35   C3 P69,5,94,5,94,35,69,35
```

## Lines: `M` and `L`

`M x,y` moves the pen without drawing. `L x,y` draws a line from the pen to `x,y`, and the pen
stays there, so the next `L` goes on from that point. One `L` can take several points:
`L10,25 L50,5` is the same as `L10,25,50,5`.

![A house outline](docs/images/vecart/lines.png)

```
C1 M10,50 L10,25 L50,5 L90,25 L90,50 L10,50
```

Use `M` again to start a new line somewhere else. Here a line across the roof and a door in
the accent colour are added:

![The house with a door](docs/images/vecart/lines2.png)

```
C1 M10,50 L10,25 L50,5 L90,25 L90,50 L10,50 M10,25 L90,25
C2 M40,50 L40,32 L60,32 L60,50
```

Lines are always one pixel wide, even when the picture is shown larger or smaller.

## Dots: `D`

`D x,y` paints one pixel. One `D` can take several points: `D20,40 50,45 80,50`. Dots are
good for stars, sparks, rain or dust.

![Stars](docs/images/vecart/dots.png)

```
C1 D10,10 D30,20 D52,8 D75,15 D90,30   C2 D20,40 50,45 80,50
```

## Rectangles: `R`

`R x,y,w,h` draws the **outline** of a rectangle: its top left corner at `x,y`, `w` pixels wide
and `h` pixels tall. `R10,10,40,30` covers `x` 10 to 49 and `y` 10 to 39.

![Two rectangles](docs/images/vecart/rect.png)

```
C1 R10,10,40,30   C2 R60,20,30,30
```

`R` only draws the outline. To fill it, see [`F`](#flood-fill-f) below, or draw it with
[`P`](#filled-polygons-p).

## Ellipses and circles: `E`

`E x,y,rx,ry` draws the **outline** of an ellipse centred on `x,y`, `rx` pixels wide on each side
and `ry` pixels tall on each side. With `rx` = `ry` it is a circle.

![A circle and an ellipse](docs/images/vecart/ellipse.png)

```
C1 E30,30,20,20   C2 E72,30,20,12
```

Like `R`, `E` is an outline; fill it with `F`.

## Filled polygons: `P`

`P x,y x,y x,y ...` fills the shape whose corners are the points, in order: a triangle needs
three, a rectangle four, and any shape as many as you like. The shape closes by itself (the last
point joins the first). `P` fills; it draws no outline. Add one with `M` and `L` when you want it.

![A filled triangle](docs/images/vecart/polygon.png)

```
C1 P10,50,50,10,90,50
```

**Holes:** a `/` inside a `P` starts another ring of points. Where rings overlap, the overlap
stays empty: a frame, a window, a doughnut.

![A frame: a ring with a hole](docs/images/vecart/rings.png)

```
C1 P10,10,90,10,90,50,10,50 / 30,20,70,20,70,40,30,40
```

## Patterns: `T`

`T p` picks how fills (`P` and `F`) are painted. Lines and dots are always solid.

| `T` | Fill |
|---|---|
| `T0` | solid (the default) |
| `T1` | a 50 % checker: every other pixel |
| `T2` | 25 % dots: one pixel in four |

![T0, T1 and T2](docs/images/vecart/patterns.png)

```
C1 T0 P5,5,35,5,35,35,5,35   T1 P45,5,75,5,75,35,45,35   T2 P85,5,115,5,115,35,85,35
```

The pixels a pattern skips are paper. `T p,b` paints them in colour `b` instead: `T1,2` is a
checker of ink and accent, `T1,3` of ink and half, and `T2,2` dots of ink on accent. That way
you can make more tones from the four colours.

![T1,2, T1,3 and T2,2](docs/images/vecart/gaps.png)

```
C1 T1,2 P5,5,35,5,35,35,5,35   T1,3 P45,5,75,5,75,35,45,35   T2,2 P85,5,115,5,115,35,85,35
```

The pattern stays until the next `T`: write `T0` to go back to solid fills.

## Flood fill: `F`

`F x,y` works like a paint bucket. It fills the area around `x,y` that has the same colour as
that pixel, up to the lines around it, with the current colour and pattern. Put the point
**inside** the shape you want to fill.

This is how you fill an `R` or an `E`. On its own, an `R` is only an outline:

![An empty rectangle](docs/images/vecart/fill_wrong.png)

```
C1 R30,10,40,40
```

Then `F` inside it fills it (here with a checker of accent):

![The rectangle, filled](docs/images/vecart/fill.png)

```
C1 R30,10,40,40   C2 T1 F50,30
```

The same works for an ellipse, in the half colour:

![A filled ellipse](docs/images/vecart/fill_ellipse.png)

```
C1 E50,30,25,20   C3 F50,30
```

**Close the shape.** If the outline has a gap, the fill escapes through it and floods
everything around it. Here the left side of the square stops 4 pixels short of the top:

![A fill leaking through a gap](docs/images/vecart/fill_leak.png)

```
C1 M30,10 L70,10 L70,50 L30,50 L30,14   C2 T1 F50,30
```

Lines that only touch at a corner, such as diagonals, still hold the fill: it only moves up,
down, left and right.

**`F` fills by colour, not by shape.** It only spreads over pixels of the colour it started
on. Here the circle's outline goes over a half-coloured rectangle. The fill starts inside the
rectangle, so it covers only the part of the circle that is over the rectangle:

![A fill that stops where the colour changes](docs/images/vecart/fill_colour.png)

```
C3 P15,10,60,10,60,45,15,45   C1 E60,30,22,18 F55,30
```

To fill the whole circle, draw it before the rectangle, or fill it with `P`.

## Drawing order and erasing

Each command paints over what is already there, so draw from back to front: the background
first, the details last. `C0` paints paper, so it erases: a hole cut into a shape lets the page
show through.

![Layers, and a hole erased with C0](docs/images/vecart/order.png)

```
C3 P15,10,60,10,60,45,15,45   C1 P40,50,65,15,90,50   C0 P25,20,35,20,35,30,25,30
```

## Putting it together: a lantern

A screen for an item (an event node with **For:** *give item*, see the
[tutorial](TUTORIAL.md)) has a **240 × 160** canvas. In this one, the lantern stands in the
middle, at `x` 120.

**1. The handle, the cap and the base.** `E` draws a circle for the handle, and a paper `P`
over it erases its lower half, leaving an arch. Then two `P` trapezoids make the metal cap and
base.

![Step 1](docs/images/vecart/lantern1.png)

```
C1 E120,24,14,11 C0 P100,24,140,24,140,40,100,40
C1 P100,32,140,32,132,44,108,44 P100,108,140,108,136,120,104,120
```

**2. The glass.** An `R` outline between the cap and the base.

![Step 2](docs/images/vecart/lantern2.png)

```
R104,44,32,64
```

**3. The light.** `F` inside the glass fills it with a checker of accent: a soft glow.

![Step 3](docs/images/vecart/lantern3.png)

```
C2 T1 F120,76
```

**4. The flame.** A solid ink diamond inside the glass. The `T0` matters: without it, the
checker from step 3 would still apply.

![Step 4](docs/images/vecart/lantern4.png)

```
C1 T0 P120,56,127,72,120,86,113,72
```

**5. The rays.** Short accent lines around the glass, each one starting with `M`.

![Step 5](docs/images/vecart/lantern5.png)

```
C2 M86,76 L72,76 M154,76 L168,76 M92,54 L82,46 M148,54 L158,46 M92,98 L82,106 M148,98 L158,106
```

The whole lantern, ready to paste into the **Vector drawing** field:

```
C1 E120,24,14,11 C0 P100,24,140,24,140,40,100,40 C1 P100,32,140,32,132,44,108,44 P100,108,140,108,136,120,104,120 R104,44,32,64 C2 T1 F120,76 C1 T0 P120,56,127,72,120,86,113,72 C2 M86,76 L72,76 M154,76 L168,76 M92,54 L82,46 M148,54 L158,46 M92,98 L82,106 M148,98 L158,106
```

## The same drawing in every theme

The colours belong to the theme, so a drawing fits any theme without changes. Here is the
lantern in *Sepia* and in the dark *Charcoal*:

![The lantern in Sepia and in Charcoal](docs/images/vecart/lantern_themes.png)

Drawings that Art Studio traces from photos have `"invert": true`: their ink is the dark parts
of the photo. On dark themes the reader shows them as positives, on a soft light paper, so they
don't look like negatives. Drawings you make by hand, like this lantern, don't need it.

## Tips

- **Plan on squared paper,** or on a screenshot of the canvas: write down the corners first,
  then the commands.
- **Build up a little at a time.** The console redraws as you type, so add a command, look,
  and go on.
- **`R` and `E` are outlines,** `P` is a fill without an outline, and `F` fills what is already
  drawn. If a shape doesn't fill, check that the `F` point is inside it and that its outline is
  closed.
- **Mind the canvas size.** On a 240 × 160 event canvas, `R90,22,40,200` goes off the bottom
  edge at `y` 160: its bottom side is never drawn.
- **Keep it short.** A drawing is text in the book. This whole lantern is under 300 bytes;
  the pictures Art Studio traces from scans are usually 4 to 14 KB.
- **Write it by hand, edit it with Art Studio, or both:** Art Studio traces a picture into these
  same commands, which you can then touch up here.
- The full reference of the commands is in [FORMAT.md](FORMAT.md#vector-drawings).
