# Björklöven Hejaklack

A 3D-printed IF Björklöven fan for your desk. Its face is a round ESP32-S3 display that follows
the games live from SHL: it cheers, worries, celebrates goals, and sleeps at night.

<img src="references/reference_2.png" alt="Concept image of the figure: a green and gold hockey fan waving, with a smiling face in the visor" width="420">

*Concept image. The printed figure is built from the model in this repository.*

A fan project, not affiliated with or endorsed by IF Björklöven.

## Make your own

1. Get the parts under [Parts](#parts).
2. Build the print files with `build.py` (below) and print them: [Assembly](#assembly).
3. Put the firmware on the display over USB: [firmware/README.md](firmware/README.md).
4. Join the WiFi `Hejaklack-Setup-XXXX` with your phone and pick your network.

## The figure

The Meshy figure (`Meshy_AI_Cheerful Astro Fan.3mf`, with Bambu paint) with a round Waveshare
ESP32-S3 display as the face. `build.py` builds one version per display:

| Version | Display | Scale | Figure size |
|---|---|---|---|
| `build/lcd128/` | ESP32-S3-LCD-1.28: 1.28" IPS 240×240, GC9A01, no touch, Ø35.6 screen | 1.55× | 98 × 84 × 110 mm |
| `build/lcd146/` | ESP32-S3-Touch-LCD-1.46B: 1.46" IPS 412×412, touch, no cover glass, Ø39.4 LCD | 1.45× | 91 × 78 × 104 mm |

```
.venv/bin/python build.py            # all versions
.venv/bin/python build.py lcd146     # one version
```

(Python packages: numpy, scipy, trimesh, manifold3d, pyamg.)

The 3MF gets its print settings from `bambu_x2d_settings.json`: the full Bambu Studio 2.09 project
settings for the X2D 0.4 nozzle, 0.20mm Standard, 4× Bambu PLA Basic in the paint colours (green,
yellow, black, white) and tree supports on. Bambu Studio wrote it itself (from a sliced test
project), so change settings in the app and copy them back, not by hand.

Each version folder has:

| File | What |
|---|---|
| `astro_fan_display.3mf` | Bambu project with three plates: fit test (one colour), figure, helmet cap. 4 filaments painted (green, yellow, black, white). The figure carries a support blocker over its inner cavities |
| `single_colour_figure.stl`, `single_colour_cap.stl` | Same parts without paint, for a one-colour test print (written by hand from `preview_meshes.npz`, not by `build.py`) |
| `face_fit_test.stl` | Only the face: lip + display slot. Print it first and drop the display in |
| `renders/` | Front/back/side/exploded views and a labelled cutaway |

`references/` holds the colour reference images and `display_notes.md`, with all display dimensions
and links to Waveshare's own drawings and STEP files.

## Software

| Folder | What |
|---|---|
| `face/` | Browser simulator for the face: every mood, match event and sensor reaction, five colour themes (`face/index.html`, `face/gallery.html`) |
| `firmware/` | ESP32-S3 firmware for both displays: SHL live data, the face, touch and motion, captive portal, admin page, signed OTA. See `firmware/README.md` |
| `tools/produktfilm/` | The product video, rendered from the figure and the face, in widescreen and vertical. See its README |
| `.github/workflows/` | CI builds both boards and renders the faces; tagging `v*` publishes a signed release |
| `agent-character/astrofan/` | The figure as an Agent Buddy character pack (`build/astrofan.acpk`), rendered from the painted model. See its README |

## How it works

- The visor dome is cut flat. A 1.6 mm lip with a round window holds the display glass
  from the front: Ø33.4 window over the 1.28's Ø32.4 lit area, Ø37.36 window over the 1.46B's
  Ø37.36 viewing area (the lip rests about 1 mm on the LCD's black border, Ø39.36).
  The lip is green with a yellow ring around the window (`ring`), like the ear rings. The 1.46B's
  figure is scaled so that window and ring take the full height of the oval visor opening.
  The display settles to the bottom of its slot (0.3 mm larger than it): that centres it
  sideways and leaves it slightly low (1.28: 0.3 mm, 1.46B: 0.45 mm on its sloped shoulders), so
  the slot centre is that much above the window, which is centred in the visor.
- The display drops into a vertical slot from the top, sized to the widest part (1.28: the
  Ø36.5 PCB, 8.5 deep; 1.46B: the Ø39.36 LCD, 11.7 deep for the pin header on the back).
  The 1.46B isn't round at the bottom: its LCD and PCB slope down to the USB-C edge, and the slot
  follows that outline (`shoulder` in `DISPLAYS`). The display rests on those slopes, clear of the
  LCD flex and the side button.
- **1.28: USB-C edge at the top**, so the firmware rotates the image 180°.
  **1.46B: USB-C edge at the bottom**, the panel's own orientation, no rotation.
- The helmet top (above 62.4 model units, behind the brow) is a lift-off cap. Three 6×3 mm magnet pairs
  hold it, and two printed pins locate it.
- 1.28: a 90° USB-C plug sits on the USB-C edge in a pocket above the display (room for 9 mm
  of plug body). The cable goes into a Ø15 channel down the neck.
  The channel ends at the back USB-C port, which is now a 13.5×7.5 through-hole.
- 1.46B: a **straight** USB-C plug points down from the USB-C edge into a pocket under the
  display, 14.9 × 7.8 × 30 mm with r2 corners (a common 12.4 × 6.5 × 25 mm overmold plus 20 %;
  the extra depth is behind the plug, since the neck wall in front is only 1.9 mm).
  Below it the duct bends gently (R30) to **45°** and runs straight out through the
  **underside of the base**. A 6 × 5 mm groove in the underside takes the cable to the back edge.
  The duct is the space the plug sweeps when it's pushed along that path, so the plug passes
  from either end. Walls are 3.1 mm or more, and the 45° ceiling prints without supports. The waist
  port isn't used (from there the route could only be nearly flat), so the build removes it:
  `port_fill()` continues the body and the waist band's stripes across it.

## Paint cleanup (`smooth_paint.py`)

Meshy's paint has noisy borders (it's baked from a texture). The build cleans it up before cutting:

- The base disc is all black.
- **Shoes** are repainted from their geometry: a black sole (treads included), a white rim
  8.5 mm deep behind it, and a black upper. The geometry is smoothed first so the ribbing
  on the sole edge doesn't affect the border. Black and white are split along the zero line of a
  distance computed per vertex, not per triangle, so the rim's edges are smooth.
- All other borders are blurred about 1.5 mm along the surface, and each triangle takes the
  strongest colour. Features under 3 mm wide (the ear rings) come from a 0.8 mm blur instead,
  so they survive. Specks under 4 mm² are absorbed.
- **Sleeve stripes and ear rings** are redrawn from smooth curves fitted to the parts of the paint
  that are right (`redraw_sleeves_and_ears`): Meshy's yellow runs past the raised stripe on the
  waving arm, and the rings vary in width. The rings are 1.2 mm wide, the width of the raised bead.
  A leftover yellow patch under each ear pad is painted green (`EAR_SPOTS`; empty it to get them back).
- The yellow/green borders on the scarf, helmet stripe and waist are straightened
  (`straighten_borders`), except at corners and ends.
- Triangles on a colour border are **split along a smooth border line**, so borders are
  curves instead of triangle staircases. The mesh stays watertight (about 75k extra triangles).

The result is cached as `build/paint_<hash>.npz` and redone only when the source 3MF or
`smooth_paint.py` changes (a few minutes). Close-ups: `build/lcd128/renders/paint_closeups.png`.

## Parts

- One display: Waveshare ESP32-S3-LCD-1.28 (bare, not -B), or ESP32-S3-Touch-LCD-1.46B
  (no cover glass; the 1.46 with cover glass and the 1.46C are bigger and don't fit)
- 1.28: USB-C cable with **one end 90° angled**. The straight end has to pass through the
  13.5×7.5 back port, so its overmold can be at most about 12.5×6.5 mm.
- 1.46B: a USB-C cable with a **straight** plug, overmold at most about 14.5 × 7.5 × 30 mm, and
  a cable up to about 5 mm thick for the underside groove. The other end can be anything.
- 6× neodymium disc magnets, 6×3 mm (3 in the figure, 3 in the cap; check polarity before gluing)
- Optional: 0.5 mm foam tape behind the display (the slot allows 0.6 mm front/back play)

## Assembly

1. Print `face_fit_test.stl` (also plate 1 of the 3MF) and check that the display drops in and sits against the lip.
2. Print the 3MF. The figure prints upright on its base, with supports for the arm, chin and
   the top of the window. The cap prints upright on its flat seam face.
   The figure has a **support blocker** (a second volume, "figure support blocker") filling the
   display slot, plug pocket and cable duct or channel, groove and port, up to the cap seam.
   Support built there couldn't be pulled out. The window is not blocked, so the top of the
   window arch still gets support from the lip below it. Keep the support angle at 45° or
   less; the 45° duct ceiling needs none.
3. Glue in the magnets.
4. **1.28:** feed the cable's straight end from the top of the head down the channel and out
   the back port. Drop the display into the slot, glass forward and USB-C at the top. Plug in
   the 90° end with the cable pointing backward, and tuck the slack into the channel.
5. **1.46B:** push the display end of the cable up through the hole in the underside of the
   base, up the 45° duct and pocket, and out of the top of the slot. Plug it into the display,
   then lower the display into the slot (glass forward, USB-C at the bottom) while you pull the
   slack out underneath. The plug slides down into its pocket. Press the cable into the
   underside groove so it leaves at the back edge.
6. Put the cap on.

## Change things

Each display is one entry in `DISPLAYS` at the top of `build.py` (scale, slot size, USB
bump, glass, window, depth). Shared values (fit clearances, lip, plug, channel, magnets,
pins) are next to it, and positions on the figure are in `use_display()`. Add a display by
adding an entry. Positions on the figure are in
Meshy model units and follow `SCALE`; hardware sizes are absolute mm. The paint cleanup always
runs at 1.7× (its numbers are tuned there) and is rescaled afterwards. The build prints a wall check
showing the thinnest wall from each cut to the outside. Keep every value above about 1 mm.

## Licence

Code is [MIT](LICENSE). The 3D models and images are [CC BY-SA 4.0](LICENSES/CC-BY-SA-4.0.txt), and
the base figure was created with [Meshy](https://www.meshy.ai/) (CC BY 4.0). Fonts and display
drivers have their own licences: see [LICENSES](LICENSES/README.md).

IF Björklöven's name, crest and other trademarks are not covered by any of these licences. They
belong to IF Björklöven.

## History

- 2026-10-04: first version for the Touch-AMOLED-1.43 (Ø46 glass) at 1.7×.
- 2026-10-06: switched to the ESP32-S3-LCD-1.28 (Ø35.6) and 1.55×.
- 2026-10-07: added a second version for the ESP32-S3-Touch-LCD-1.46 at 1.7×.
- 2026-12-13: lcd146 changed to the 1.46B (no cover glass, the board actually bought): Ø37.36
  window, Ø39.36 slot, USB-C at the bottom with a straight plug, no image rotation. The cable
  runs in a 45° duct out through the underside of the base.
- 2026-12-13: the 3MF now has a support blocker over the figure's inner cavities (both versions).
- 2026-12-13: the 3MF is now a complete Bambu project: full settings (`bambu_x2d_settings.json`)
  and a plate listing both objects. With Meshy's ~25 settings and no plate, Bambu Studio's
  command line crashed on it (segfault right after loading the presets).
- 2027-01-01: the 1.46B slot follows the board's sloped shoulders. In the first printed fit test
  the slot was round there and held the display about 3.3 mm too high.
- 2027-01-01: lcd146 no longer has the unused USB port on the back.
- 2027-01-01: after a first print: smooth shoe borders, a level base top (`base_top()`; Meshy's was
  a ridged dome, 0.8 mm higher in the middle), and the cap on its own plate with layers going from
  0.2 to 0.08 mm towards the top (`cap_layers()`), against rings on the helmet.
- 2027-01-01: sleeve stripes and ear rings redrawn from fitted curves, scarf and helmet stripe
  borders straightened, yellow patches under the ears painted green.
- 2027-01-01: the visor around the window is green with a yellow ring instead of black.
- 2027-01-01: lcd146 went from 1.7× to 1.45×, so the round screen fills the height of the visor. The
  flat face is 1.3 mm further back (`face_y`), which keeps about 1.2 mm of wall at the front of the
  neck.
- 2027-01-01: the fit test is plate 1 of the 3MF, and the prime tower moved inside the plate.

## Don't

- Don't paint the visor around the window black again: the face has a black background too, so the
  two together look like one large black area with a small face in it.
- Don't put the cap back on the figure's plate while it has its own layer heights: the prime tower
  needs the same layer heights for everything on a plate.
- Don't smooth the faint dimples on the helmet top by blurring the vertices: it was tried, and
  left creases that look worse. Don't raise `wide` in `clean_paint` to 2.5 or more either: the
  waist stripes shrink, and at 4 they break up.
- Don't make the 1.46B slot round at the bottom, and check a new display against its whole STEP
  outline, not only its diameter and tab.

- Don't write the 3MF with Meshy's thin settings or without a `<plate>`: Bambu Studio's command
  line segfaults on it. Don't hand-edit `bambu_x2d_settings.json` either: with 4 filaments the
  X2D keeps many filament settings per filament *and* per extruder variant (4 × 6 = 24 values),
  and a wrong length crashes it too. Don't pass raw system presets to `--load-settings` /
  `--load-filaments`: that crashes as well.

- Don't clip the support blocker to the figure, and don't build it from the fine duct: both copy
  hundreds of thousands of triangles into it. It's the cavities clipped to a box, with a coarse
  duct (`plug_duct(stride=8)`), about 6k triangles.

- Don't use CG for the heat solves. The cotangent matrix needs positive weights and a
  multigrid solver (pyamg); otherwise the solve stalls at about 0.3% error and tiny input
  differences repaint the shoes differently.
- Don't use plane fits to straighten bands: the resting arm's sleeve touches the waist band,
  and the planes put spikes into it. `redraw_sleeves_and_ears` avoids that by only painting
  surface that faces away from the arm's axis; keep that test, or the stripes land on the ear pad.
- Don't run a 3D voxel majority filter on the shoes: it eats the narrow heel rim.
- Don't scale the 1.28 version below about 1.55×: at 1.4× the screen fills the visor, but the
  USB plug above the tab breaks through the top of the helmet.
- Don't put the cap seam higher than 62.4 model units (z ≈ 97 at 1.55×): the slot breaks
  through the helmet's side vents.
- Don't take the display out through the back of the head: its lower edge is
  below the back of the head, so the cut would have to go through the scarf.
- Don't put the 1.28's USB-C at the bottom: at 1.55× the neck is too thin for the plug pocket.
  (The 1.46B at 1.45× does have it at the bottom, with about 1.2 mm of wall at the front.)
- Don't scale the 1.46B version below 1.45×: at 1.38× the slot and the plug pocket break through the
  front of the neck and body, and there is no room left for the yellow ring.
- Don't route the 1.46B cable out of the waist port or horizontally through the base: the
  port is only ~10 mm below the plug's end, and a horizontal run through the 15 mm base breaks out
  just in front of or just behind the narrow bottom of the body.
