#!/usr/bin/env python3
"""Render every cell of the astro fan's 13 tracks into sprites/.

Each track is 24 poses of 240x224, and each pose has five blink levels. The 8
look tracks turn the whole figure; the 5 expression tracks change the face and
tilt the figure a little. Frame 0 of every track is the same neutral pose, and
surprise springs back to it, which export_frames.py checks.

The track shapes and angles follow Agent Buddy's Claude character
(characters/claude/tools/render_claude_sheet.py), so the motion engine treats
both the same.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from render_astrofan import CELL_H, CELL_W, neutral_face, project, shade

CHARACTER = Path(__file__).resolve().parents[1]
SPRITES = CHARACTER / "sprites"
COUNT = 24
BLINK_LEVELS = [1, 0.75, 0.5, 0.25, 0]
PROVIDER = "point-sampled render of the painted Meshy figure (agent-character/astrofan/tools/render_astrofan.py)"

# The firmware plays 12 poses of up and down; the rest hold the last used angle.
TRACKS = {
    "right": dict(yaw=lambda i: i * 3.0, pitch=lambda i: 0.0),
    "left": dict(yaw=lambda i: -i * 3.0, pitch=lambda i: 0.0),
    "up": dict(yaw=lambda i: 0.0, pitch=lambda i: -min(i, 11) * 2.0),
    "down": dict(yaw=lambda i: 0.0, pitch=lambda i: min(i, 11) * 2.0),
    "up_right": dict(yaw=lambda i: i * 2.0, pitch=lambda i: -i * 1.0),
    "up_left": dict(yaw=lambda i: -i * 2.0, pitch=lambda i: -i * 1.0),
    "down_right": dict(yaw=lambda i: i * 2.0, pitch=lambda i: i * 1.0),
    "down_left": dict(yaw=lambda i: -i * 2.0, pitch=lambda i: i * 1.0),
}


def _spring(t):
    """Out fast and back to rest by the last frame: surprise must end on the neutral pose."""
    return math.sin(math.pi * (t ** 0.7))


def face(eyes=((1, 1), (1, 1)), arc=0.0, mouth=(1, 1), cut=0.0):
    """The neutral face with each eye's (width, height) and the mouth's (width, height) scaled."""
    result = neutral_face()
    for spec, (width, height) in zip(result["eyes"], eyes):
        spec.update(w=spec["w"] * width, h=spec["h"] * height, arc=arc)
    result["mouth"].update(w=result["mouth"]["w"] * mouth[0], h=result["mouth"]["h"] * mouth[1], cut=cut)
    return result


# Strength s runs 0 -> 1 over the 24 frames; s = 0 is always the neutral face.
EXPRESSIONS = {
    # Wide eyes and an open "o" mouth, then back to rest.
    "surprise": dict(curve=_spring, yaw=lambda s: 0.0, pitch=lambda s: -3.0 * s, roll=lambda s: 0.0,
                     face=lambda s: face(eyes=[(1 + 0.2 * s, 1 + 0.35 * s)] * 2,
                                         mouth=(1 - 0.35 * s, 1 + 0.25 * s), cut=s)),
    # Focused: narrowed eyes, a flatter smile, head down toward the work.
    "working": dict(yaw=lambda s: 0.0, pitch=lambda s: 3.0 * s, roll=lambda s: 0.0,
                    face=lambda s: face(eyes=[(1 + 0.1 * s, 1 - 0.5 * s)] * 2, mouth=(1, 1 - 0.6 * s))),
    # Cheering: the figure's own happy ^ ^ eyes and a big smile.
    "complete": dict(yaw=lambda s: 0.0, pitch=lambda s: -3.0 * s, roll=lambda s: 0.0,
                     face=lambda s: face(eyes=[(1 + 0.15 * s, 1)] * 2, arc=s if s >= 0.35 else 0.0,
                                         mouth=(1 + 0.3 * s, 1 + 0.5 * s))),
    # Puzzled: one eye up, one down, a small mouth, head tilted.
    "attention": dict(yaw=lambda s: 2.0 * s, pitch=lambda s: 0.0, roll=lambda s: 6.0 * s,
                      face=lambda s: face(eyes=[(1, 1 + 0.3 * s), (1, 1 - 0.4 * s)],
                                          mouth=(1 - 0.4 * s, 1 - 0.2 * s), cut=0.8 * s)),
    "attention_alternate": dict(yaw=lambda s: -2.0 * s, pitch=lambda s: 0.0, roll=lambda s: -6.0 * s,
                                face=lambda s: face(eyes=[(1, 1 - 0.4 * s), (1, 1 + 0.3 * s)],
                                                    mouth=(1 - 0.4 * s, 1 - 0.2 * s), cut=0.8 * s)),
}


def pose_args(track, index):
    """(yaw, pitch, roll, face) for one frame of any of the 13 tracks."""
    if track in TRACKS:
        spec = TRACKS[track]
        return spec["yaw"](index), spec["pitch"](index), 0.0, neutral_face()
    spec = EXPRESSIONS[track]
    strength = spec.get("curve", lambda t: t)(index / (COUNT - 1))
    return spec["yaw"](strength), spec["pitch"](strength), spec["roll"](strength), spec["face"](strength)


def build_cells(track):
    SPRITES.mkdir(parents=True, exist_ok=True)
    frames = []
    for index in range(COUNT):
        yaw, pitch, roll, expression = pose_args(track, index)
        projection = project(yaw, pitch, roll)
        name = f"{track}-{index:02d}.png"
        blinks = []
        for level, openness in enumerate(BLINK_LEVELS):
            image = shade(*projection, expression, openness)
            filename = name if level == 0 else f"{track}-{index:02d}-blink-{level}.png"
            image.save(SPRITES / filename)
            if level:
                blinks.append(filename)
        frames.append({"file": name, "yaw": yaw, "pitch": pitch, "roll": roll,
                       "blinkMaskState": "rendered", "blinks": blinks})
    manifest = {
        "title": f"Astro Fan {track} track", "provider": PROVIDER,
        "width": CELL_W, "height": CELL_H, "count": len(frames),
        "registration": "exact by construction; fixed scale about a fixed pivot",
        "blinkLevels": BLINK_LEVELS,
        "blinkProcessing": "Eyes redrawn on the visor at each openness, lower lid fixed.",
        "frames": frames,
        "playback": "Discrete frames only. Reverse reuses the identical frames in reverse order.",
    }
    (SPRITES / f"{track}-turn.json").write_text(json.dumps(manifest, indent=2) + "\n", newline="\n")
    print(f"{track}: {len(frames)} poses", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("tracks", nargs="*", help="Tracks to render (default: all 13).")
    args = parser.parse_args()
    unknown = set(args.tracks) - {*TRACKS, *EXPRESSIONS}
    if unknown:
        parser.error(f"Unknown tracks: {', '.join(sorted(unknown))}")
    for track in args.tracks or [*TRACKS, *EXPRESSIONS]:
        build_cells(track)


if __name__ == "__main__":
    main()
