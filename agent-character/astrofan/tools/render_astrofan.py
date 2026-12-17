#!/usr/bin/env python3
"""Render the astro fan at any yaw, pitch and roll, with a drawn face.

Draws the point set from prepare_samples.py into one 240x224 cell: an
orthographic camera looks at the figure's front, the points are z-buffered at
SUPERSAMPLE times the cell size, small gaps are filled from their neighbours, and
the result is box-filtered down. The figure turns about a fixed pivot at a fixed
scale, so every pose is registered by construction.

The look is deliberately simple: four flat paint colours, soft light from the
upper left, a rim light so the black visor and shoes stand off the black
background, and one gloss highlight on the visor. The face is not part of the
mesh. Eyes and mouth are drawn in angular coordinates on the visor sphere, so
they turn with the head and can blink and change shape.

Sign conventions (the same as Claude's renderer): positive yaw turns the figure
toward the viewer's right, negative pitch looks up, positive roll tilts the top
toward the viewer's right.
"""
from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

from prepare_samples import BLACK, GREEN, OUTPUT, VISOR, VISOR_CENTER, WHITE, YELLOW

CELL_W, CELL_H = 240, 224
SUPERSAMPLE = 3
SCALE = 1.5                                  # cell pixels per model unit
PIVOT = np.array([55.4, -46.0, 71.4])        # middle of the figure without its disc
PIVOT_CELL = (120.0, 114.0)                  # where the pivot lands in the cell

BASE = {
    GREEN: (30, 124, 84),
    YELLOW: (240, 194, 48),
    BLACK: (40, 42, 46),
    WHITE: (228, 230, 232),
    VISOR: (14, 18, 26),
}
EYE_COLOUR = np.array([255, 212, 58], np.float32)
MOUTH_COLOUR = np.array([242, 242, 238], np.float32)
LIGHT = np.array([-0.45, -0.75, 0.55]) / np.linalg.norm([-0.45, -0.75, 0.55])
TOWARD_CAMERA = np.array([0.0, -1.0, 0.0])

# Neutral face, in degrees on the visor sphere: u to the figure's left on screen is
# negative, v up is positive. The painted face sat at about u = +-20, v = -4 (eyes)
# and v = -19 (mouth).
EYE_U, EYE_V, EYE_W, EYE_H = 17.0, -1.0, 6.0, 8.5
MOUTH_V, MOUTH_W, MOUTH_H = -17.0, 7.5, 5.5
LID_LINE = 0.9                                # half-height of a closed eye, degrees


def neutral_face():
    eye = dict(w=EYE_W, h=EYE_H, arc=0.0)
    return dict(eyes=[dict(eye, u=-EYE_U), dict(eye, u=EYE_U)],
                mouth=dict(w=MOUTH_W, h=MOUTH_H, cut=0.0, v=MOUTH_V))


_samples = None


def samples():
    global _samples
    if _samples is None:
        data = np.load(OUTPUT)
        _samples = {key: data[key] for key in data.files}
    return _samples


def rotation(yaw, pitch, roll):
    a, b, r = np.radians([yaw, -pitch, roll])
    turn = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]])
    nod = np.array([[1, 0, 0], [0, np.cos(b), np.sin(b)], [0, -np.sin(b), np.cos(b)]])
    tilt = np.array([[np.cos(r), 0, -np.sin(r)], [0, 1, 0], [np.sin(r), 0, np.cos(r)]])
    return tilt @ nod @ turn


def project(yaw, pitch, roll):
    """Visible sample per supersampled pixel (-1 for background), plus camera normals."""
    data = samples()
    R = rotation(yaw, pitch, roll)
    normal = data["normal"] @ R.T
    facing = normal @ TOWARD_CAMERA > -0.6       # drop points that face clearly away
    index = np.nonzero(facing)[0]
    position = (data["position"][index] - PIVOT) @ R.T
    width, height = CELL_W * SUPERSAMPLE, CELL_H * SUPERSAMPLE
    k = SCALE * SUPERSAMPLE
    x = np.floor(PIVOT_CELL[0] * SUPERSAMPLE + position[:, 0] * k).astype(np.int64)
    y = np.floor(PIVOT_CELL[1] * SUPERSAMPLE - position[:, 2] * k).astype(np.int64)
    inside = (x >= 0) & (x < width) & (y >= 0) & (y < height)
    if not inside.all():
        raise ValueError(f"Pose yaw={yaw} pitch={pitch} roll={roll} leaves the cell.")
    pixel = y * width + x
    order = np.lexsort((position[:, 1], pixel))
    pixel = pixel[order]
    first = np.r_[True, pixel[1:] != pixel[:-1]]
    winners = np.full(width * height, -1, np.int64)
    winners[pixel[first]] = index[order[first]]
    winners = winners.reshape(height, width)
    # Fill the odd gap between points from the nearest drawn neighbour.
    drawn = winners >= 0
    holes = ndimage.binary_closing(drawn, iterations=2) & ~drawn
    if holes.any():
        _, (rows, cols) = ndimage.distance_transform_edt(~drawn, return_indices=True)
        winners[holes] = winners[rows[holes], cols[holes]]
    return winners, normal


def face_mask(u, v, face, openness):
    """(eye, mouth) coverage for points at visor angles (u, v)."""
    eye = np.zeros(u.shape, bool)
    for spec in face["eyes"]:
        x = (u - spec["u"]) / spec["w"]
        bottom = spec.get("v", EYE_V) - spec["h"]
        if spec["arc"] > 0:
            # A happy ^ eye: a band along an arch whose height follows the openness.
            rise = spec["h"] * 1.3 * spec["arc"] * max(openness, 0.15)
            curve = bottom + spec["h"] * 0.5 + rise * (1 - x * x)
            eye |= (np.abs(x) <= 1) & (np.abs(v - curve) < 1.7)
        else:
            # The lower lid stays put; the eye closes down onto it.
            half = max(spec["h"] * openness, LID_LINE)
            centre = bottom + half
            eye |= x * x + ((v - centre) / half) ** 2 <= 1
    mouth = face["mouth"]
    x = (u / mouth["w"]) ** 2
    top = mouth["v"] + mouth["cut"] * mouth["h"]
    mouth_mask = (x + ((v - mouth["v"]) / mouth["h"]) ** 2 <= 1) & (v <= top)
    return eye, mouth_mask


def shade(winners, normal, face, openness):
    data = samples()
    drawn = winners >= 0
    chosen = winners[drawn]
    n = normal[chosen]
    label = data["label"][chosen]
    base = np.array([BASE[k] for k in range(5)], np.float32)[label]
    diffuse = np.clip(n @ LIGHT, 0, 1)[:, None]
    colour = base * (0.48 + 0.66 * diffuse)
    facing = np.clip(n @ TOWARD_CAMERA, 0, 1)
    # Rim light on the dark paint only, so it stands off the black background.
    rim = np.where(label == VISOR, (1 - facing) ** 5 * 60, (1 - facing) ** 2.5 * 55)
    rim[~np.isin(label, (BLACK, VISOR))] = 0
    colour += rim[:, None]
    visor = label == VISOR
    half_vector = (LIGHT + TOWARD_CAMERA) / np.linalg.norm(LIGHT + TOWARD_CAMERA)
    gloss = np.clip(n[visor] @ half_vector, 0, 1) ** 40 * 210
    colour[visor] += gloss[:, None]
    # The face, drawn on the visor in the figure's own frame so it turns with the head.
    offset = data["position"][chosen[visor]] - VISOR_CENTER
    offset /= np.linalg.norm(offset, axis=1)[:, None]
    u = np.degrees(np.arctan2(offset[:, 0], -offset[:, 1]))
    v = np.degrees(np.arcsin(np.clip(offset[:, 2], -1, 1)))
    eye, mouth = face_mask(u, v, face, openness)
    visor_colour = colour[visor]
    visor_colour[eye] = EYE_COLOUR
    visor_colour[mouth & ~eye] = MOUTH_COLOUR
    colour[visor] = visor_colour
    image = np.zeros(winners.shape + (3,), np.float32)
    image[drawn] = np.clip(colour, 0, 255)
    image = image.reshape(CELL_H, SUPERSAMPLE, CELL_W, SUPERSAMPLE, 3).mean((1, 3))
    return Image.fromarray(np.round(image).astype(np.uint8), "RGB")


def render(yaw=0.0, pitch=0.0, roll=0.0, face=None, openness=1.0, projection=None):
    winners, normal = projection or project(yaw, pitch, roll)
    return shade(winners, normal, face or neutral_face(), openness)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--yaw", type=float, default=0.0)
    parser.add_argument("--pitch", type=float, default=0.0)
    parser.add_argument("--roll", type=float, default=0.0)
    parser.add_argument("--openness", type=float, default=1.0)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    render(args.yaw, args.pitch, args.roll, openness=args.openness).save(args.output)
    print(args.output)


if __name__ == "__main__":
    main()
