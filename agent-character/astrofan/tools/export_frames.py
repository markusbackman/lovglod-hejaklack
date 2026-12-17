#!/usr/bin/env python3
"""Export the rendered cells as a base-patch pack payload: frames.bin and frames.json.

The same format as Agent Buddy's Copilot and Claude characters: one shared crop
per open pose, plus one rectangle per pose holding only what the four blink
levels change. Only the eyes change between blink levels, so the rectangles stay
small. Run it after render_sheet.py and build_animation.py, then build_pack.py.
"""
from __future__ import annotations

import json

import numpy as np

import agent_buddy  # noqa: F401  (puts Agent Buddy's tools on sys.path)
from character_pack import MODEL_TRACK_STEPS, read_assets_partition, track_offsets
from sprite_export import (BlockStore, DISPLAY_HEIGHT, DISPLAY_WIDTH, HEIGHT, WIDTH,
                           contained_path, display_pixels, read_png, rgb565, sha256,
                           write_if_changed)
from validate_frames import (BLINK_LEVELS, CHARACTER, DIRECTIONS, FRAMES, MANIFEST, METADATA,
                             STEPS, manifest_path)

FRAME_RECORD_BYTES = 48


def load_tracks(manifest):
    if manifest.get("order") != list(DIRECTIONS) or manifest.get("blinkLevels") != BLINK_LEVELS:
        raise ValueError("animation.json must list the 13 tracks in firmware order with 5 blink levels.")
    tracks = {**manifest["directions"], **manifest["expressions"]}
    for direction in DIRECTIONS:
        track = tracks[direction]
        if (track["width"], track["height"], track["count"]) != (WIDTH, HEIGHT, STEPS):
            raise ValueError(f"{direction} must be {STEPS} cells of {WIDTH}x{HEIGHT}.")
    return [(direction, tracks[direction]["frames"]) for direction in DIRECTIONS]


def patch_bounds(base, blinks):
    changed = np.logical_or.reduce([blink != base for blink in blinks])
    rows, columns = np.nonzero(changed)
    if not len(columns):
        return 0, 0, 0, 0
    x, y = int(columns.min()), int(rows.min())
    return x, y, int(columns.max()) + 1 - x, int(rows.max()) + 1 - y


def build_assets():
    partition = read_assets_partition(agent_buddy.ROOT)
    manifest_bytes = MANIFEST.read_bytes()
    png_hashes, decoded = {}, []
    for (direction, frames), count in zip(load_tracks(json.loads(manifest_bytes)), MODEL_TRACK_STEPS):
        poses = []
        for frame in frames:
            levels = []
            for filename in [frame["file"], *frame["blinks"]]:
                pixels, digest = read_png(contained_path(MANIFEST.parent, filename), (WIDTH, HEIGHT))
                png_hashes[filename] = digest
                levels.append(display_pixels(rgb565(pixels)))
            poses.append(levels)
        decoded.append((direction, poses, count))

    # The motion engine passes through the shared neutral pose on every transition.
    center = [level.tobytes() for level in decoded[0][1][0]]
    for direction, poses, _ in decoded:
        if [level.tobytes() for level in poses[0]] != center:
            raise ValueError(f"{direction} frame 0 differs from the shared neutral pose.")
    surprise = dict((direction, poses) for direction, poses, _ in decoded)["surprise"]
    if [level.tobytes() for level in surprise[-1]] != center:
        raise ValueError("surprise must end on the shared neutral pose in all five blink levels.")

    occupied = np.zeros((DISPLAY_HEIGHT, DISPLAY_WIDTH), dtype=bool)
    for _, poses, count in decoded:
        for levels in poses[:count]:
            for level in levels:
                occupied |= level != 0
    rows, columns = np.nonzero(occupied)
    base_x, base_y = int(columns.min()), int(rows.min())
    base_width, base_height = int(columns.max()) + 1 - base_x, int(rows.max()) + 1 - base_y

    store = BlockStore(CHARACTER / "build/sprite-compression")
    frames, max_patch_pixels = [], 0
    for direction, poses, count in decoded:
        for step, (base, *blinks) in enumerate(poses[:count]):
            x, y, width, height = patch_bounds(base, blinks)
            max_patch_pixels = max(max_patch_pixels, width * height)
            frames.append({
                "direction": direction, "step": step,
                "base": store.add(base[base_y:base_y + base_height,
                                       base_x:base_x + base_width].tobytes(), base_width),
                "patchX": x, "patchY": y, "patchWidth": width, "patchHeight": height,
                "blinks": [store.add(blink[y:y + height, x:x + width].tobytes(), width)
                           for blink in blinks],
            })
    if len(store.data) > partition["size"]:
        raise ValueError(f"The frames exceed the character partition: "
                         f"{len(store.data):,} > {partition['size']:,} bytes.")
    metadata = {
        "layout": "base-patch", "encoding": "zlib-rgb565-word-up-be",
        "width": DISPLAY_WIDTH, "height": DISPLAY_HEIGHT,
        "baseBounds": [base_x, base_y, base_width, base_height],
        "steps": STEPS, "directions": list(DIRECTIONS),
        "trackSteps": MODEL_TRACK_STEPS, "trackOffsets": track_offsets(MODEL_TRACK_STEPS),
        "frameCount": len(frames), "blinkLevels": BLINK_LEVELS,
        "maxPatchPixels": max_patch_pixels, "maxPatchBytes": max_patch_pixels * 2,
        "dataBytes": len(store.data), "dataSha256": sha256(store.data),
        "metadataBytes": len(frames) * FRAME_RECORD_BYTES + len(DIRECTIONS) * 3 + 4 + 32,
        "partitionBytes": partition["size"],
        "uniqueBlocks": len(store.blocks), "blockReferences": store.references,
        "sourceManifest": {"path": manifest_path(), "sha256": sha256(manifest_bytes),
                           "pngSha256": png_hashes},
        "frames": frames,
    }
    return bytes(store.data), metadata


def main():
    data, metadata = build_assets()
    write_if_changed(FRAMES, data)
    write_if_changed(METADATA, json.dumps(metadata, indent=2) + "\n")
    print(f"Astro Fan frames: {len(data):,} bytes of {metadata['partitionBytes']:,}; "
          f"{metadata['uniqueBlocks']} unique blocks; max patch {metadata['maxPatchPixels']:,} pixels")


if __name__ == "__main__":
    main()
