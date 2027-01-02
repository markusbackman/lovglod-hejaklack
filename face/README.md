# The face

What the round display in the astro fan's visor shows: two eyes and a mouth in white
and gold on black, reacting to Björklöven's matches, to being touched and to being
picked up. This folder is the simulator; the firmware comes later and ports `js/face.js`.

```
cd face && python3 -m http.server 8765
open http://localhost:8765/            # simulator
open http://localhost:8765/gallery.html # every expression at a glance
```

No build step, no dependencies. Fonts (Antonio, Barlow) come from Google Fonts and fall
back to Impact/Arial offline.

## Files

| File | What |
|---|---|
| `js/face.js` | The engine. Takes a *world* (facts) and *events*, draws the face. No DOM. |
| `js/life.js` | The face's own life between games: the longing before puck drop, small moments, nights, holidays. Mixed into `Face`. |
| `js/sim.js` | The simulator around it: fake clock, buttons, gestures on the display, a scripted whole match. |
| `js/gallery.js`, `gallery.html` | One still per mood, reaction and card. |
| `index.html`, `css/sim.css` | The simulator page. |

## How the engine thinks

Two inputs, nothing else:

- **World** — `face.setWorld({...})`: last result, next match, league position, the live
  match (score, period, clock, state, power play), network state, whether the figure
  is held, tilt, time of day. From these a **mood** is derived every frame
  (`deriveMood()`): sleep, proud, matchday, warm-up, walk-on, live, leading, trailing, tense,
  pp, pk, intermission, overtime, shootout, victory, defeat, held, and the system
  states boot/portal/portalretry/connecting/nodata/updating.
- **Events** — `face.event(name, payload)`: something just happened. Each starts an
  **act**, a scripted animation that takes over the face for a few seconds and hands
  back to the mood: `goalUs` (7–22 s by importance, like the lamp), `goalThem`,
  `penaltyUs/Them`, `shotUs/Them`, `faceoff`, `periodEnd`, `finalWin/Loss`, `tap`,
  `longPress`, `lift`, `putDown`, `shake`, `motion`, `yawn`.

Hejaklack loves Björklöven, and `life.js` is where that shows when no game is on:

- **Moments.** Every 20–50 s one of 13 small things happens (a puck slides by, it catches
  a snowflake, puts the scarf on, dreams of the next game, retells the last win …). They
  come from a shuffle bag, weighted by season, hour and mood, so the same one doesn't
  return until most others have been seen.
- **The longing.** From six hours before puck drop a full line grows around the rim,
  breathing slowly, like the one on the update screen. It cheers at 3 h, 1 h, 30, 15 and
  5 minutes, breathes faster during warm-up, shouts "HÄR KOMMER LÖVEN!" when the team
  comes out, and counts down the last ten seconds.
- **Extra time.** Overtime and the shootout have their own openings, rim lights and nerves
  (`cantLook`, `nails`, `hope`), and every penalty is played out by a skater and a goalie.
- **Nights and days off.** Northern lights and dreams while asleep, "GOD MORGON!", a Lucia
  crown, a Christmas hat, and a countdown with fireworks at New Year.

Acts have priorities: a goal interrupts a glance, a glance can't interrupt a goal.
Blinks and eye wander run on their own when nothing bigger is happening.

The face itself is a flat parameter set (`NEUTRAL` in `face.js`): eye openness,
happy-arc amount, lid tilt, squint, gaze, mouth width/openness/curve, plus star, heart
and spiral eyes, sweat, tears, zzz, blush. Moods and acts return partial sets that are
blended on top. The drawing is rounded rects, arcs, quadratic curves and polygons only,
so it can be redone in LVGL or raw framebuffer code on the ESP32-S3.

Everything is drawn in a 412×412 logical space (the 1.46" display) and scaled; the
1.28" 240×240 display gets the same face.

## Colours

The drawing code never names a colour; it reads roles (`ROLES` in `face.js`: eyes, mouth,
inside of the mouth, tongue, blush, star/heart eyes, accent, card labels, text, three
confetti colours, background). `setTheme(name | {roles})` swaps them at runtime, and the
simulator's **Färger** section has a picker per role, saves your mix in the browser and
copies it as JSON for the firmware.

Five themes, all from the club's green, gold, white and black:

| Theme | |
|---|---|
| **Klassisk** | white eyes, gold mouth, green blush/tongue/confetti |
| **SM-guld 1987** | everything gold, white only inside the mouth and in the stars |
| **Grönt** | bright green eyes, gold mouth, pale green accents |
| **Vitt** | cream face like the Meshy render, green inside the mouth |
| **Grönt visir** | forest-green background, white eyes, gold mouth |

Red is the one colour outside the themes: it means LIVE, nothing else.

## Touch

- **Tap**: a giggle, then an info card. Tap again to flip: live score (during a match)
  → last result → next match → league position → back to the face. Cards go away on
  their own after 7 s.
- **Hold**: heart eyes.
- **Lift** (accelerometer): surprise, then it looks around while carried; relief when
  put down. **Shake**: dizzy spiral eyes. **Tilt**: the eyes slide with gravity.
- **Motion in the room**: looks toward it; wakes up if asleep (sleeps 23–07 unless
  there's a match).

During a match the score and clock sit in a small strip at the bottom (toggle in the
simulator).

## Data

The same sources as the lamp in [LövGlöd](https://github.com/markusbackman/lovglod) (`src/shl.cpp`): SHL's public
API for the schedule and results, the live SSE stream for score, period, clock, state,
shots and penalties. League position isn't fetched by the lamp yet; the firmware will
need one more endpoint for the table card.
