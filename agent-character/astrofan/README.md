# Astro Fan character for Agent Buddy

The Meshy astro fan as an [Agent Buddy](../../../agent-buddy) character: it sits on
the desk display and reacts to what Claude Code, Copilot and Codex are doing. The
pack is built here and imported into Agent Buddy, which ships only its own three
characters.

All 13 tracks are rendered from the painted 3D figure, so every pose lines up by
construction. The figure is simplified on the way:

- the base disc is cut off and the bottom is closed with a flat floor;
- the painted face is removed, and the renderer draws eyes and a mouth on the visor
  instead, so the face can blink and change expression;
- normals are smoothed so the scarf knit, shoe treads and suit ribbing don't show
  as noise at 240 pixels. What's left is the four paint colours with soft light, a
  rim light on the black parts and one gloss highlight on the visor.

| Track | What the figure does |
| --- | --- |
| 8 look tracks | Turns its whole body: up to 69° left and right, 22° up and down |
| `working` | Narrowed, focused eyes, a flatter smile, head tipped down |
| `attention` / `attention_alternate` | One eye up, one down, small mouth, head tilted |
| `complete` | The figure's own happy ^ ^ eyes and a big smile |
| `surprise` | Wide eyes and an "o" mouth, then back to rest |

## Build and install

Needs the Björklöven project's `.venv` (numpy, scipy, Pillow, and
`zopfli==0.2.3.post1`), `build.py`'s paint cache (`build/paint_<hash>.npz`), and an
Agent Buddy checkout next to this project (or set `AGENT_BUDDY`).

```bash
cd agent-character/astrofan
../../.venv/bin/python tools/prepare_samples.py   # simplified point set, a few seconds
../../.venv/bin/python tools/render_sheet.py      # 1,560 cells in sprites/, about 10 minutes
../../.venv/bin/python tools/build_animation.py   # sprites/animation.json
../../.venv/bin/python tools/build_previews.py    # preview/ contact sheets
../../.venv/bin/python tools/export_frames.py     # frames.bin + frames.json
../../.venv/bin/python tools/build_pack.py        # build/astrofan.acpk
```

Then, in the Agent Buddy checkout:

```bash
npm run character ../björklöven-hejaklack/agent-character/astrofan/build/astrofan.acpk
```

Or open `npm run settings`, go to **Characters**, and use **Add character pack**.

## Change things

| What | Where |
| --- | --- |
| Colours, light, size in the cell | `BASE`, `LIGHT`, `SCALE`, `PIVOT` in `tools/render_astrofan.py` |
| Neutral face (eye and mouth size and position) | `EYE_*`, `MOUTH_*` in `tools/render_astrofan.py` |
| Expressions and look angles | `EXPRESSIONS`, `TRACKS` in `tools/render_sheet.py` |
| What's cut off, how smooth | `DISC_TOP`, `NORMAL_SMOOTHING`, `SPACING` in `tools/prepare_samples.py` |

Every track's frame 0 must be the same image, and `surprise` must end on it;
`build_animation.py` and `export_frames.py` check both.
