# The look of the page

Set on 29 November 2026 from the two reference pictures the project's owner supplied (a pixel synthesiser page in a
browser window: dark panels, flat blocks of orange, cyan, yellow and green, one chunky pixel face). It replaces the
navy-and-neon look and the thin-line look that the design canvas had before. The layout is unchanged: Ableton
Live's, at Live's density, with sixteen steps under the device rack.

The mockups are the design canvas "Feverdream Design Spec 3". Its first two boards are drawn in this look by hand
(the look itself, and the main screen); the six below them are the earlier boards recoloured, with their type at
half its real size.

## The rules

1. **Flat blocks of colour on dark panels.** No gradients, no glows, no thin outlines standing in for a thing.
2. **Every panel has an edge, a round corner and its name top left**, in ink. Top right, where there is room, a
   strip of six segments lights with the sound passing through: orange, yellow, cyan.
3. **A picture or a readout sits in a well**: a darker box, edged in the colour of what it shows.
4. **Off is a dark block. On is a block of the track's colour.** A step, a pad, a clip and a button all follow it.
   Every fourth off step is a shade lighter.
5. **White says now**: the playhead, the chosen thing, what the pointer is over, a lock (a white diamond).
6. **A colour a track**, eight of them, always the same eight. Green is go and level, yellow is mind, red is stop,
   record and clip.
7. **Two faces, each with its place** (the owner's choice, 1 December 2026; `text()` in `web/js/main.js`). On a
   device, every word is Silkscreen: capitals, five dots tall (`web/js/silk.js`). Everywhere else it is the 5 by 7
   face with no serifs, each letter as wide as it is, the figures all one width. The screen the page starts on keeps
   the 5 by 7 as the Move has it, six dots a letter, as a home computer's screen would. Words are measured with
   `tw()` and cut to a width with `fitw()`: nothing counts letters and multiplies by six.
   The page writes in capitals, but for a name somebody typed (a track's, a clip's, a scene's, a preset's, a
   kit's): that is written as they typed it, with `ntext()`. Silkscreen has no small letters, so a name on a device
   is in capitals whatever it holds.

## The colours (`web/js/main.js`, the constants at the top)

| Name | Hex | Used for |
|---|---|---|
| PAPER | `#0f1219` | the ground |
| PANEL | `#1a1e2a` | every panel |
| WELL | `#0b0d13` | pictures, slots, a meter's ground |
| OFF, LINE | `#2c3242` | a step, pad, clip or button that is off; quiet lines |
| GREY | `#3a4256` | panel edges; every fourth off step |
| DIM | `#9aa1b5` | labels |
| INK | `#eae6d4` | names, values, now |
| REC | `#ef4b3f` | record, clip, lost |
| Tracks 1 to 8 | `#ff6e14 #ffaa00 #ffe61e #96eb28 #1edcbe #3caaff #8282ff #b45aff` | orange, amber, yellow, chartreuse, turquoise, sky, periwinkle, purple: the Move's |

## The shapes (`web/js/main.js`)

- `panel(x, y, w, h, edge)`: a filled slab with corners two dots round, and its rim. `device()` draws every device
  in one; the chosen device's rim is its colour, twice.
- `well(x, y, w, h, edge)`: the darker box for a picture or a readout.
- `chip(x, y, v)`: the strip of six segments.
- `button()`: a dark block when off with its label in its colour, a block of its colour when on, a white edge
  under the pointer.
- `knob()`: a dark cap with a notch, and its value as an arc standing off the cap, filled with colour as far as it
  is turned. Three sizes: 13 dots, 19 (large) and 27 (big). No ring (docs/M0-AUDIT.md 78).
- `knobCell()`: a knob's label above it in the labels' ink, then the knob, then its value.
- A place in a sample (a start, an end, a loop's end) is a marker on the picture and a number under it in the
  marker's colour. It is never a knob.
- `meter()`: segments in a dark slot, green, then yellow, then red.
- A fader: a light cap in a dark slot.

## Not done

- The pictures inside the devices (the sub synth's sections, the envelopes, the effects' curves) are as they
  were, in the new colours. They are not yet each in a well of their own.
- A kit's pads are all their track's colour. In the reference each pad has a colour of its own.
- The Move's own screen and lights are not touched: this is the page only.
- The boot screen keeps its old layout, in the new colours.
