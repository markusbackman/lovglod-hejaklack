# The product video

A 46-second video of Hejaklack, in the same style as LövGlöd's: black studio, glossy floor, and
the goal on the drop in the music. The figure comes from the print file and the face is
Hejaklack's own face engine, so nothing is filmed.

```
.venv/bin/python build.py lcd146                  # once, in the repository root: the figure
cd tools/produktfilm
node bygg.mjs --w 1920 --prov 16                  # widescreen, 1080p
node bygg.mjs --w 1080 --prov 16 --staende        # vertical 9:16, for social media
node bygg.mjs                                     # quick draft, 720p
node bygg.mjs --stillbild 2,7,42.5                # single moments (seconds)
node bygg.mjs --ny-figur                          # read the figure again after build.py
```

Everything ends up in `ut/`. A full video takes about 3 minutes on an M2 Max. It needs macOS with
Node, Google Chrome and Xcode's command line tools.

| File | What |
|---|---|
| `manus.js` | Everything that decides the video: what happens on the face, cameras, studio lights, titles, music, vertical framing, confetti |
| `film.js`, `film.html` | The scene and the rendering (three.js). Each frame is several samples, for soft shadows, depth of field and motion blur |
| `bygg.mjs` | Reads the figure, runs Chrome and collects the frames |
| `koda.swift` | Frames and music to MP4 |
| `figur.mjs` | The painted 3MF to a binary mesh, one group per filament colour |
| `ark.swift` | Contact sheet: `swiftc -O ark.swift -o ut/ark && ut/ark ut/stillbilder ut/ark.jpg 4` |
| `tillgangar/ansikte/` | The face in the video, a copy of `face/js/face.js` and `life.js` from commit 9b050db (pull request 5). To use a newer face, copy the files here and render again |

The cameras and lights are set for a figure at 1.7x, so `film.js` enlarges the 1.45x figure to that
size. If the scale, `face_y` or the window changes in `build.py`, change the numbers under
"Figuren" in `film.js` and run with `--ny-figur`.

`manus.js` talks to the face through `setWorld()` and `event()`, like the firmware does, plus a few
internals (`acts`, `particles`, `goalFlash`, `nextMoment`, `_startAct`). Check those if the face
engine changes. Random numbers are fixed, so the same script gives the same video.
