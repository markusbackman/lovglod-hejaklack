#!/usr/bin/env python3
"""Merge the 13 per-track manifests into sprites/animation.json, in firmware order.

The firmware indexes tracks by position: the 8 look directions, then the 5
expressions. A wrong order doesn't fail; the character just looks the wrong way.
Also checks that every track starts on the same neutral cell and that surprise
ends on it.
"""
import hashlib
import json
from pathlib import Path

import agent_buddy  # noqa: F401  (puts Agent Buddy's tools on sys.path)
from render_sheet import PROVIDER
from validate_frames import DIRECTIONS, EXPRESSIONS, IDLE

SPRITES = Path(__file__).resolve().parents[1] / "sprites"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    tracks = {name: json.loads((SPRITES / f"{name}-turn.json").read_text()) for name in DIRECTIONS}
    centres = {name: digest(SPRITES / track["frames"][0]["file"]) for name, track in tracks.items()}
    centre = centres[DIRECTIONS[0]]
    mismatched = [name for name, value in centres.items() if value != centre]
    if mismatched:
        raise SystemExit("Every track's frame 0 must be identical; these differ: " + ", ".join(mismatched))
    if digest(SPRITES / tracks["surprise"]["frames"][-1]["file"]) != centre:
        raise SystemExit("surprise must settle back to the shared centre on its last frame.")
    first = tracks[DIRECTIONS[0]]
    animation = {
        "width": first["width"], "height": first["height"], "count": first["count"],
        "order": list(DIRECTIONS),
        "directions": {name: tracks[name] for name in IDLE},
        "expressions": {name: tracks[name] for name in EXPRESSIONS},
        "blinkLevels": first["blinkLevels"],
        "centerSha256": centre,
        "provider": PROVIDER,
        "status": "Thirteen rendered tracks; registered by construction.",
        "blinkProcessing": first["blinkProcessing"],
    }
    (SPRITES / "animation.json").write_text(json.dumps(animation, indent=2) + "\n", newline="\n")
    print(f"Merged {len(DIRECTIONS)} tracks -> {SPRITES / 'animation.json'}")


if __name__ == "__main__":
    main()
