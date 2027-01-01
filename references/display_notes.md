# Face display: Waveshare ESP32-S3-Touch-AMOLED-1.43

Product link: https://www.amazon.se/dp/B0DV3KM88S
Waveshare page: https://www.waveshare.com/esp32-s3-touch-amoled-1.43.htm
Drawings: waveshare_ESP32-S3-Touch-AMOLED-1.43-details-size.jpg (bare), waveshare_...-B-details-size.jpg (metal case)

## Display, bare version (mm)
- Glass/cover diameter: 46.00 (black bezel)
- Active area diameter: 36.75 (466x466 AMOLED, capacitive touch)
- Glass 0.70 + 1.10 lip; glass+panel stack 6.20; PCB+components +4.00 → ~10.3 total depth
- M2 mounting holes (H4 standoffs): 31.50 / 32.50 wide, 11.60 above / 11.50 below centre
- USB-C at the bottom edge on the back; BAT, I2C, UART and RTC JST connectors on the back

## Case version (-B)
- Diameter 48.00, depth 12.30

## Model as exported by Meshy (1:1, mm)
- Overall: 63.0 x 53.9 x 75.0 (X x Y x Z), front = -Y
- Visor (black dome): x 12.8–45.2 (32.4 wide), z 36.4–63.7 (27.4 tall), bulges about 8.4 mm forward
- Head above visor bottom: x 3.8–63.0 (59 wide), y -46.6 to -4.3 (42 deep), z 36.4–75
- Back of body has a USB-C shaped recess at waist height

---

# New display (2026-10-06): Waveshare ESP32-S3-LCD-1.28 (non-touch, GC9A01)

Product link: https://www.amazon.se/dp/B0CSSSYFYY
Waveshare wiki: https://www.waveshare.com/wiki/ESP32-S3-LCD-1.28
Files: waveshare_ESP32-S3-LCD-1.28-details-size.jpg, esp32-s3-lcd-1.28-3d/ (STEP, DWG, PDF drawing)

Measured from the STEP (glass front at z = 0) and the PDF drawing, in mm:
- PCB: Ø36.5 round, with a tab for the USB-C extending to 21.1 from centre (39.5 total height), tab ~18.4 wide
- LCD module (glass): Ø35.6, plus a flex tail on the tab side reaching 21.0 from centre
- Polarizer Ø34.74, active area Ø32.4 (240×240 IPS)
- Depth: LCD 1.7, PCB 1.8–3.4, back components to 7.9 (2× 1.27 mm female headers, 4.5 tall, at x ±12–15)
- USB-C: on the back of the tab, depth 2.4–6.6, mouth facing outward at the tab edge
- MX1.25 battery connector on the back; no mounting holes

---

# Second display (2026-10-07): Waveshare ESP32-S3-Touch-LCD-1.46 (with cover glass)

Product link: https://www.amazon.se/dp/B0DSLJM8RQ (title doesn't say B or C, so assumed the
standard version with cover glass)
Waveshare: https://www.waveshare.com/esp32-s3-touch-lcd-1.46b.htm (variants: 1.46 = cover glass,
1.46B = no cover glass, 1.46C = widened cover glass)
Files: esp32-s3-touch-lcd-1.46/with_cover (STEP + PDF, used), B_without_cover (STEP + PDF), drawing.pdf (schematic)

Measured from the STEP (glass front at z = 0), in mm:
- Cover glass (lens): Ø44.77, a small tab to 23.1 from centre on the USB side; viewing area Ø37.56
- Glass + LCD: 0 to 4.7 deep; PCB Ø39.18 at 6.2–7.4
- USB-C: on the back, x ±4.5, mouth at the board edge 23.0 from centre, depth 6.6–10.7
- Deepest part: the 2×10 1.27 mm header pins, 13.0 deep (drawing says 10.9 without pins)
- 3× M2 standoffs (H3.5), speaker and microphone on board, microSD, PH1.25 battery connector

---

# The board actually bought (2026-12-13): ESP32-S3-Touch-LCD-1.46B (no cover glass)

Confirmed by the owner against the spec. Files: esp32-s3-touch-lcd-1.46/B_without_cover (STEP + PDF).
Measured from the STEP (LCD front at 0), in mm:
- LCD module (black border): Ø39.36; viewing area Ø37.36, active area Ø36.96
- LCD flex tab below the circle: x -9.8 to 9.8, down to 23.12 from centre
- PCB Ø39.18 at 4.3-5.5 deep, with a tab to 21.85 from centre
- USB-C: centred, x ±4.47, mouth 23.0 from centre, 4.69-8.81 deep
- Deepest part: header pins, 11.06 deep (drawing says 9.0 without pins)
- The build mounts it with the USB-C at the bottom, the panel's own orientation
- Not round below the centre: LCD and PCB slope from about (±13.8, -15.9) to (±9.8, -20.35), up to
  2.9 mm outside the Ø39.36 circle. A side button sticks out to (16.5, -12.6)
