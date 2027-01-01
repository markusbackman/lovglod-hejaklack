# Hejaklack firmware

The face in the astro fan's visor, running on the Waveshare ESP32-S3 round displays. It
follows IF Björklöven live from SHL, reacts to touch and to being picked up, and is set up
with a phone. Same architecture as LövGlöd (`../../björklöven-esp32`): captive portal,
admin page, signed self-update from GitHub Releases, CI.

| Board | Env | Display | Touch | Notes |
|---|---|---|---|---|
| ESP32-S3-Touch-LCD-1.46 | `lcd146` (default) | 412×412 SPD2010, QSPI | SPD2010 | TCA9554 IO expander, QMI8658 |
| ESP32-S3-LCD-1.28 | `lcd128` | 240×240 GC9A01, SPI | — | QMI8658 |

```
pio run                         # build 1.46"
pio run -e lcd128               # build 1.28"
pio run -t upload               # flash over USB-C
pio device monitor              # serial log
pio run -e lcd146_diag -t upload   # logs every SSE frame, never self-updates
```

Arduino core 3.x via a pinned pioarduino platform: the SPD2010 needs esp_lcd's QSPI mode,
which only exists in ESP-IDF 5.

## First start

1. Flash over USB (or write `hejaklack-<board>-full.bin` from a release at offset 0).
2. The face shows **SETUP**. Join the WiFi `Hejaklack-Setup-XXXX` with your phone; the
   setup page opens by itself. Pick your network and enter the password.
3. When it's online, open **http://hejaklack.local** (or the IP from the serial log).

## What it does

| Situation | Face |
|---|---|
| Won last game | happy ∩ eyes, blushing, until the next puck drop (max 14 days) |
| Lost last game | droopy for 12 hours |
| Between games | a small moment every 20–50 s: fika, a puck, a falling leaf, the scarf, the 1987 cup … |
| Match day | excited; the arena on the rim fills up from 6 h before, cheers at 3 h, 1 h, 30, 15 and 5 min |
| Warm-up / walk-on | clock to puck drop and the wave; "HÄR KOMMER LÖVEN!" 2.5 min before; 10 … 1 |
| Live, level / leading / trailing | eyes follow the puck; smug; worried |
| Late in the 3rd, one goal in it | sweating, wavy mouth, a heartbeat that speeds up |
| Power play / box play | determined / nervous |
| Intermission | resting, the light runs out like an hourglass |
| Overtime | "ÖVERTID!", three of ours skate out, "NÄSTA MÅL VINNER"; a tug of war on the rim to a faster and faster heartbeat; every 10–25 s it covers its eyes, bites its mittens or hopes |
| Shootout | "STRAFFAR!", dark arena with spotlights; each shot or goal the feed reports plays as skater against goalie, and the penalties so far are dots over the score |
| Won / lost in extra time | "VI VANN!" and lights racing round the rim / "SÅ NÄRA!" and the lights go out one by one |
| Goal Björklöven | "MÅÅÅL!", star eyes, confetti, 7–22 s depending on how much it mattered |
| Goal against | shock, then a sigh |
| Shot Björklöven | hopeful: up on its toes, eyes on their net, 2.6 s |
| Shot against | worried: shrinks back, brows up, sweat, eyes on our net, 2.6 s |
| Penalty, period end, puck drop | quick glances and grimaces |
| Penalty killed | "BRA KÄMPAT!" |
| Up / down in the table | "UPPE PÅ PLATS 3!" / a sigh, once the game is over and it's awake |
| Final whistle | victory dance for 30 min, or tears |
| Night (23–07 unless a match is near) | asleep under northern lights, dreaming of Löven, backlight dimmed; "GOD MORGON!" |
| 13 Dec, Christmas, New Year's Eve | Lucia crown; hat and snow; countdown and fireworks |
| Tap | giggle, then cards: live score → last result → next match → table |
| Hold | heart eyes |
| Lift / put down | surprised, looks around / relieved |
| Shake | dizzy spirals |
| Knock on the shelf | looks up |
| Tilt | eyes slide with gravity |
| No WiFi / saved WiFi not answering / no SHL / updating | setup text / "WIFI SVARAR INTE" / "INGEN DATA" / progress ring |

A TV delay (admin page, 35 s by default) holds goals, score and period changes back so the
face never spoils a goal before the broadcast shows it. Goals, shots and penalties count from
when they happened in the arena, so SHL's own lag comes off the delay.

## Admin page

The page itself, the WiFi setup and the common API come from lovglod-core and are the same in
LövGlöd. `web/product.js` and `src/admin.cpp` add what only a Hejaklack has: the face, its
colour themes, its settings and the reaction buttons.

`http://hejaklack.local` runs the simulator's engine (`../face/js/face.js` and `life.js`, embedded at
build time by `tools/embed_web.py`) with the device's state, so the preview matches the
display. The layout follows LövGlöd's page: status, five themes, brightness and night
brightness, sleep hours, TV delay, name, and a separate view that plays every reaction. All that is
technical is folded away under "Avancerat": 180° rotation, OTA source and beta channel, statistics, a
test mode that pushes a match state, debug log.

JSON API (lovglod-core's `portal.cpp`; `/api/event` is in `src/admin.cpp`): `GET /api/state`, `POST /api/settings`, `POST /api/event
{"name":"goalUs"}`, `POST /api/push {"live":{…}}` / `{"end":true}` (only with test mode
on), `POST /api/refresh`, `/api/ota/check`, `/api/netcheck`, `/api/stats/send`, `/api/restart`, `/api/forget`,
`GET /api/debug`.

Work on the page without a board: `python3 tools/admin_mock.py` → http://localhost:8766/. It
serves the lovglod-core that PlatformIO fetched; set `LOVGLOD_CORE` to use a checkout.

The same API answers over USB serial, for a board that isn't reachable on the network: one
command per line, `<path> [json]`, reply `@<status> <body>`. For example
`/api/event {"name":"goalUs"}` or `/api/state`. `/api/wifi {"ssid":"…","pass":"…"}` (serial
only) does the setup page's job. Opening the port resets the board on some hosts, so keep
one connection open rather than one per command.

## Statistics

Hejaklack sends the same health reports as LövGlöd to the same fleet page, marked
`"product":"hejaklack"`: version, uptime, restarts and updates once a day (basic), or also
name, signal, memory, settings and WiFi outages every six hours (extended, the default).
Never during a match, and nothing that points out the home: no network name, IP or MAC. The
choice is on the setup page and the admin page, and the debug log shows the exact report.

## How it's built

```
src/main.cpp        state machine: WiFi/portal, time, SHL polling, live window, TV delay, OTA
src/face.cpp        port of ../face/js/face.js — moods, reactions, cards, drawing
src/face_life.cpp   port of ../face/js/life.js — moments, countdown, nights, holidays
src/raster.cpp      anti-aliased band rasterizer (SDF shapes, scanline polygons, 4-bit text)
src/screen.cpp      30 fps: bands rasterized on both cores, pushed in order by a third task while the
                    DMA runs; skips unchanged bands, night dimming
src/display.cpp     esp_lcd panel setup and backlight; panel_spd2010.c / panel_gc9a01.c vendored (Apache-2.0)
src/input.cpp       SPD2010 touch → tap/long press; QMI8658 → lift, put down, shake, knock, tilt
src/admin.cpp       our part of the admin page's API: face state, theme, reactions, test mode
src/settings.cpp    our own settings in NVS, on top of the shared ones
lovglod-core        shared with LövGlöd (github.com/markusbackman/lovglod-core): SHL API + live stream,
                    signed self-update, network check, statistics, common settings, captive portal, admin
                    page. Pinned in platformio.ini
web/product.js      our part of the admin page (gzipped into include/web_assets.h at build)
include/fonts_*.h   Antonio + Barlow as 4-bit glyph tables (tools/make_fonts.py)
```

The face draws in face.js's 412×412 logical space; the rasterizer scales it, so the 240 px
board gets the same face. Rendering happens in 24-line bands in internal RAM while the
previous band is on the bus, so no framebuffer is needed.

**Change an expression** in `../face/js/face.js` first (simulator: `../face/`), then carry
the same numbers over to `src/face.cpp` (`life.js` → `src/face_life.cpp`); names and order match. Check it without hardware:

```
tools/host_render.sh               # renders every scene through the firmware's own code
tools/host_render.sh lcd128 guld   # → build/host/<board>-<theme>/sheet.png
```

CI renders the same sheet on every push.

## Releases and signing

Same scheme as LövGlöd. One-off: `tools/generate-ota-key.sh` writes
`include/ota_pubkey.h` (commit it) and `ota_signing_key.pem` (never commit it), then
`gh secret set OTA_SIGNING_KEY < ota_signing_key.pem`. Tag `v1.2.3` for stable,
`v1.2.3-rc1` for beta. The workflow builds both boards, signs each binary, checks the
signature against the key inside the binary, and publishes `firmware-<board>.bin/.json`
plus a full flash image per board. Devices pick their own asset, verify sha256 and the RSA
signature before switching partitions, only accept a version newer than their own (the version
is signed too, `manifest_sig`), and roll back if the new image doesn't get WiFi up
within 10 minutes. No updates are installed automatically during a match.

`OTA_DEFAULT_SOURCE` in `include/config.h` must name the GitHub repo the releases come from.

## Not verified on hardware yet

Everything builds for both boards, and the face renders correctly through the host
renderer. Not yet tried on a real board:

- the frame rate with the glowing rim and the new between-games scenes
- the SPD2010 at 40 MHz QSPI with full-width 24-line bands (Waveshare's demo does the same
  with LVGL; 80 MHz untested)
- touch coordinates and the touch reset sequence
- the IMU axes. Tilt assumes the sensor's X runs along the display; flip the sign in
  `serviceImu()` if the eyes slide the wrong way
- lift/shake/knock thresholds. Tune them from the "Sensorer" line on the admin page
