"""Astro fan with a round Waveshare ESP32-S3 display as the face, one build per display.

Reads the Meshy 3MF (Bambu paint), cleans the paint, scales it, and cuts:
  - the visor dome flat, with a lip and a round window over the screen
  - a vertical slot behind the lip; the display drops in from the top
    (lcd128: USB at the top, image rotated 180 degrees in firmware;
     lcd146: USB at the bottom with a straight plug in a pocket below the display)
  - a lift-off helmet cap (z > CAP_Z, behind the brow) held by magnets
  - a cable channel from the plug, down the neck, out the back USB-C port

Positions on the figure are in Meshy's model units (u, scaled by SCALE); hardware sizes
(display, plug, cable, magnets) are absolute mm.
Writes build/<display>/astro_fan_display.3mf (figure + cap) and prints wall checks.
Run: .venv/bin/python build.py [lcd128|lcd146 ...]   (no argument: all displays)
"""
import json, re, sys, zipfile, time, pathlib
import numpy as np
import manifold3d as m3d
from scipy.spatial import cKDTree

HERE = pathlib.Path(__file__).parent
SRC = HERE / "Meshy_AI_Cheerful Astro Fan.3mf"
CACHE = HERE / "build"  # shared paint cache
PAINT_SCALE = 1.7       # smooth_paint.py is tuned in mm at this scale; result is rescaled
# Full Bambu project settings (X2D 0.4, 0.20mm Standard, 4x Bambu PLA Basic in the paint colours,
# tree supports on), as Bambu Studio 2.09 itself wrote them. Meshy's 3MF carries only ~25 keys;
# Bambu Studio's command line crashes on a project that thin.
BAMBU_SETTINGS = HERE / "bambu_x2d_settings.json"

# One entry per display (from Waveshare's STEP files, see references/display_notes.md). All sizes in mm.
#   slot_d:  widest round part (board or cover glass); tab_r/tab_w: USB bump, from centre
#   glass_d: what rests against the lip; window_d: opening in the lip
#   depth:   glass front -> deepest part on the back
#   usb:     "top" (90-degree plug, cable back into the neck channel) or "bottom"
#            (straight plug pointing down, in a pocket under the display)
#   usb_y:   USB-C receptacle centre, mm behind the glass front (bottom only)
#   ring:    width of the yellow ring around the window, like the ones on the ears; the rest of
#            the visor is green. Black there doubled the black of the switched-on face
#   face_y:  front of the lip in model units, if not -40.29 (further back: thicker neck in front)
#   shoulder: board outline below the circle, (+-x, z) from centre (bottom only)
DISPLAYS = {
    # 1.28" IPS 240x240, GC9A01, no touch. 1.55x: the visor (27.4 u tall) still frames the
    # 35.6 mm screen and the USB plug fits under the helmet top; 1.4x breaks the helmet.
    "lcd128": dict(name="Waveshare ESP32-S3-LCD-1.28", scale=1.55, ring=1.5, slot_d=36.5,
                   tab_r=21.1, tab_w=18.4, glass_d=35.6, active_d=32.4, window_d=33.4, depth=7.9,
                   usb="top"),
    # 1.46B: 1.46" IPS 412x412, touch, no cover glass. From the B STEP and drawing: LCD
    # module Ø39.36 (black border), VA Ø37.36, PCB Ø39.18; LCD flex tab x -9.8..9.8 down to
    # 23.12 from centre; USB-C centred, mouth 23.0 from centre, 4.7-8.8 behind the front;
    # header pins 11.06 deep. The window is the viewing area, Ø37.36; the lip rests ~1 mm on
    # the black border. Below the circle the LCD and PCB are not round: they run in sloped
    # shoulders down to the tab. A round slot catches those and holds the display ~3 mm too high.
    # (17.05, -12.95) is the side button at (16.5, -12.6) plus ~0.6 mm, so the slot never presses it.
    # The slope the display rests on runs from (13.82, -15.89) to (9.79, -20.35); the last
    # point is the corner below it, 0.25 mm low so it stays clear.
    "lcd146": dict(name="Waveshare ESP32-S3-Touch-LCD-1.46B (no cover glass)", scale=1.45, ring=0.9, face_y=-39.39, slot_d=39.36,
                   tab_r=23.12, tab_w=19.6, glass_d=39.36, active_d=37.36, window_d=37.36, depth=11.1,
                   usb="bottom", usb_y=6.75,
                   shoulder=[(19.68, -0.64), (19.42, -3.82), (18.91, -6.31), (18.13, -8.74),
                             (17.05, -12.95), (13.82, -15.89), (11.85, -18.16), (9.79, -20.35),
                             (8.1, -22.1)]),
}

FIT = 0.3               # radial clearance board -> slot
FLEX_W, FLEX_ROOM = 15.2, 0.8   # usb="bottom": room under the LCD flex (14.04 wide), so that the
                        # shoulders carry the display and not the flex. Only this wide: the
                        # neck is thin in front, and the full tab width left 0.65 mm of wall
DEPTH_FIT = 0.6         # front/back play in slot (0.5 mm foam takes it up)
LIP = 1.6               # lip thickness in front of the glass
PLUG_H = 9.0            # 90-degree USB-C plug body above the receptacle mouth (usb="top")
# Straight USB-C plug (usb="bottom"): a common overmold, 12.4 x 6.5 x 25 mm incl. the stiff
# part of the strain relief, plus 20 % room, centred on the receptacle.
# Corners rounded r=2 (still holds a sharp-cornered 12.4 x 6.5); the extra depth goes behind
# the plug (0.4 mm in front), since the neck in front of the pocket is thin.
STRAIGHT_PLUG = dict(w=12.4 * 1.2, t=6.5 * 1.2, l=25.0 * 1.2, r=2.0, back=(6.5 * 0.2 - 0.8) / 2)
USB_MOUTH_R = 23.0      # receptacle mouth, from display centre (1.46B)
# usb="bottom": the cable leaves through the underside of the base instead of the waist port
# (which is only ~10 mm below the plug's end, so that route is nearly flat). Path: down the
# pocket, one DUCT_R arc to 45 degrees, then straight at 45 degrees (back and down) out through
# the underside, where a groove takes the cable to the back edge. The duct is the space the
# plug envelope sweeps along that path, held rigid (chords), so the plug can be pushed through
# from either end. The 45-degree line crosses the narrow bottom of the body (z ~16, y -53..-25)
# in the middle, at DUCT_THROUGH. Running the duct horizontally through the 15 mm base instead
# breaks out either in front of or behind the body.
DUCT_R = 30.0           # arc radius of the path centreline
DUCT_THROUGH = (-22.94, 10.0)   # (y, z) in model units on the 45-degree line
GROOVE_W, GROOVE_H = 6.0, 5.0   # cable groove in the underside (cables up to ~5 mm)
CHANNEL_R = 7.5         # passes a straight USB-C overmold (12.4 x 6.5)
BASE_DISC = (29.12, -26.97, 26.7, 9.13)   # x, y, radius, top of the base, model units
# usb="bottom": the model's own USB port on the back is unused, so it's filled. Patch around it
# (x0, x1, z0, z1 from the port centre, mm at 1.7x), filled from y = PORT_Y0 out to the surface.
PORT_PATCH = (-10.2, 10.2, -5.2, 7.4)
PORT_Y0 = -24.0
MAGNET_D, MAGNET_H = 6.2, 3.2                  # 6 x 3 mm neodymium discs
PIN_D, PIN_H, PIN_FIT = 4.0, 3.0, 0.4


def use_display(key):
    """Set the module-level geometry for one display."""
    global DISPLAY, OUT, SCALE, TAB_R, TAB_W, GLASS_D, ACTIVE_D, DISPLAY_DEPTH, WINDOW_D
    global CX, CZ, WINDOW_Z, FACE_Y, VISOR_A, VISOR_B, CAP_Z, SLOT_FRONT, SLOT_BACK, SLOT_R, CAP_FRONT_Y
    global REST, CHANNEL_Y, PLUG, CHANNEL_PTS, PORT, PORT_Y, MAGNETS, PINS, USB_BOTTOM, PLUG_Y
    d = DISPLAY = DISPLAYS[key]
    OUT = HERE / "build" / key
    SCALE = d["scale"]
    u = lambda v: v * SCALE  # model units -> mm
    TAB_R, TAB_W, GLASS_D, ACTIVE_D = d["tab_r"], d["tab_w"], d["glass_d"], d["active_d"]
    DISPLAY_DEPTH, WINDOW_D = d["depth"], d["window_d"]

    CX, CZ = u(29.06), u(50.06)             # visor centre (front = -Y)
    FACE_Y = u(d.get("face_y", -40.29))     # flat face plane, front of the lip
    VISOR_A, VISOR_B = u(15.88), u(13.53)   # half-axes of the visor cut (x, z)
    CAP_Z = u(62.35)                        # cap seam height (head is wide enough here)
    SLOT_FRONT = FACE_Y + LIP
    SLOT_BACK = SLOT_FRONT + DISPLAY_DEPTH + DEPTH_FIT
    SLOT_R = d["slot_d"] / 2 + FIT
    CAP_FRONT_Y = SLOT_FRONT                # cap seam front plane: lip and brow stay on the figure

    USB_BOTTOM = d["usb"] == "bottom"
    # How far below the slot centre the display comes to rest: FIT in a round slot, more on the
    # sloped shoulders, which are FIT away measured square to the slope.
    REST = FIT
    if USB_BOTTOM:
        (x0, z0), (x1, z1) = d["shoulder"][5], d["shoulder"][7]
        REST = FIT * np.hypot(x0 - x1, z0 - z1) / (x0 - x1)
    WINDOW_Z = CZ                           # the window is centred in the visor; the display rests
    CZ += REST                              # REST below the slot centre, so the slot sits higher
    if USB_BOTTOM:
        # straight plug pointing down from the USB mouth; the channel starts at its end and
        # runs back to the back port
        PLUG_Y = SLOT_FRONT + d["usb_y"]
        sp = STRAIGHT_PLUG
        PLUG = dict(z0=CZ - USB_MOUTH_R - sp["l"], z1=CZ - TAB_R + 1.0)
        CHANNEL_Y = PLUG_Y
        CHANNEL_PTS = None

    else:
        # 90-degree USB-C plug on the USB bump at the top, cable leaving towards the back
        CHANNEL_Y = u(-23.53)
        PLUG = dict(x=8.0, y0=SLOT_FRONT + 1.0, y1=CHANNEL_Y, z0=CZ + TAB_R - 4.0,
                    top=CZ + TAB_R + PLUG_H + 1.0)
        CHANNEL_PTS = [(CX, CHANNEL_Y, CAP_Z + 0.5), (CX, CHANNEL_Y, u(28.24)), (CX, u(-18.24), u(18.24))]
    PORT = dict(x=u(29.09), z=u(16.21), w=13.5, h=7.5)   # back port, through-hole
    PORT_Y = (u(-18.82), u(-2.94))
    MAGNETS = [(u(18.24), u(-24.71)), (u(40.0), u(-24.71)), (CX, u(-14.12))]
    PINS = [(u(21.76), u(-16.47)), (u(36.47), u(-16.47))]


# Bambu paint codes per filament slot (1 green, 2 yellow, 3 black, 4 white)
GREEN, YELLOW, BLACK, WHITE = "4", "8", "0C", "1C"
STATE = {GREEN: 0, YELLOW: 1, BLACK: 2, WHITE: 3}
CODE = [GREEN, YELLOW, BLACK, WHITE]
CODE_NAME = {GREEN: "green", YELLOW: "yellow", BLACK: "black", WHITE: "white"}

m3d.set_circular_segments(96)


def load_3mf(path):
    with zipfile.ZipFile(path) as z:
        txt = z.read("3D/Objects/object_1.model").decode()
        settings = z.read("Metadata/project_settings.config")
    vi, ve = txt.index("<vertices>"), txt.index("</vertices>")
    V = np.array(re.findall(r'x="([^"]+)" y="([^"]+)" z="([^"]+)"', txt[vi:ve]), dtype=np.float64)
    tris = re.findall(r'v1="(\d+)" v2="(\d+)" v3="(\d+)"(?: paint_color="([^"]*)")?', txt[txt.index("<triangles>"):])
    T = np.array([t[:3] for t in tris], dtype=np.int64)
    P = np.array([t[3] for t in tris])
    return V, T, P, settings


def majority(code):
    """Collapse a subdivided Bambu paint string to the dominant filament."""
    if code in STATE:
        return code
    n = {GREEN: code.count("4"), YELLOW: code.count("8"),
         BLACK: code.count("0C"), WHITE: code.count("1C")}
    return max(n, key=n.get)


# --- solid helpers ------------------------------------------------------------
def box(x0, x1, y0, y1, z0, z1):
    return m3d.Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl_y(x, z, r, y0, y1):
    """Cylinder along +Y."""
    return (m3d.Manifold.cylinder(y1 - y0, r, r).rotate([-90, 0, 0]).translate([x, y0, z]))


def cyl_z(x, y, r, z0, z1):
    return m3d.Manifold.cylinder(z1 - z0, r, r).translate([x, y, z0])


def ellipse_y(x, z, a, b, y0, y1):
    return cyl_y(0, 0, 1, y0, y1).scale([a, 1, b]).translate([x, 0, z])


def capsule(p, q, r):
    s = m3d.Manifold.sphere(r, 48)
    return m3d.Manifold.batch_hull([s.translate(p), s.translate(q)])


def stadium_y(x, z, w, h, y0, y1):
    r = h / 2
    return m3d.Manifold.batch_hull([cyl_y(x - w / 2 + r, z, r, y0, y1), cyl_y(x + w / 2 - r, z, r, y0, y1)])


def duct_path(step=0.5):
    """Centreline (y, z) of the usb="bottom" cable route at x = CX, top to bottom, arclength-
    sampled: down the pocket, a DUCT_R arc to 45 degrees, straight out through the underside."""
    y0, R = PLUG_Y + STRAIGHT_PLUG["back"], DUCT_R
    ty, tz = DUCT_THROUGH[0] * SCALE, DUCT_THROUGH[1] * SCALE
    c45 = np.sqrt(0.5)
    za = tz + ty - y0 - (1 - c45) * R + c45 * R        # arc start, so the 45-degree line hits (ty, tz)
    pts = [(y0, z) for z in np.arange(CZ, za, -step)]
    pts += [(y0 + R - R * np.cos(a), za - R * np.sin(a))
            for a in np.linspace(0, np.pi / 4, int(np.pi / 4 * R / step))]
    ey, ez = pts[-1]
    t = np.arange(step, (ez + STRAIGHT_PLUG["l"] + 10) / c45, step)   # until well below z = 0
    pts += [(ey + c45 * k, ez - c45 * k) for k in t]
    return np.array(pts)


def underside_groove():
    """Cable groove in the base underside, from the duct mouth to past the back edge."""
    y0 = DUCT_THROUGH[0] * SCALE + DUCT_THROUGH[1] * SCALE      # 45-degree line at z = 0
    r = GROOVE_W / 2
    return m3d.Manifold.batch_hull([box(CX - r, CX + r, y0, 20, -1, GROOVE_H - r),
                                    cyl_y(CX, GROOVE_H - r, r, y0, 20)])


def plug_box(length):
    """STRAIGHT_PLUG envelope, centred, length along y, width along x, thickness along z."""
    sp = STRAIGHT_PLUG
    dx, dz = sp["w"] / 2 - sp["r"], sp["t"] / 2 - sp["r"]
    return m3d.Manifold.batch_hull([cyl_y(x, z, sp["r"], -length / 2, length / 2)
                                    for x in (-dx, dx) for z in (-dz, dz)])


def plug_duct(stride=1):
    """Space a rigid plug envelope (STRAIGHT_PLUG) sweeps when it slides along duct_path with
    both ends on the path: a box per chord, consecutive boxes hulled. stride > 1 hulls boxes
    that far apart instead: a coarse, slightly larger copy (for the support blocker)."""
    P = duct_path()
    L = STRAIGHT_PLUG["l"]
    boxes = []
    for i in range(0, len(P), 2):
        d = np.linalg.norm(P - P[i], axis=1)
        far = np.nonzero((d >= L) & (np.arange(len(P)) > i))[0]
        if not len(far):
            break
        a, b = P[i], P[far[0]]
        ang = np.degrees(np.arctan2(b[1] - a[1], b[0] - a[0]))   # chord angle in the y-z plane
        bx = plug_box(L).rotate([ang, 0, 0]).translate([CX, *(a + b) / 2])
        boxes.append(bx)
    ks = list(range(0, len(boxes) - 1, stride)) + [len(boxes) - 1]
    hulls = [m3d.Manifold.batch_hull([boxes[a], boxes[b]]) for a, b in zip(ks, ks[1:])]
    return m3d.Manifold.batch_boolean(hulls, m3d.OpType.Add)


def base_top():
    """A flat disc that levels the top of the base. Meshy made it a shallow dome (15.5 mm high
    in the middle, 14.7 at the rim, at 1.7x), which prints as wide, rough layer steps. Its top
    is on a whole 0.2 mm layer."""
    x, y, r, z = (v * SCALE for v in BASE_DISC)
    z = np.ceil(z / 0.2 - 1e-6) * 0.2
    c = 0.6    # bevel
    return (cyl_z(x, y, r, z - 2.5, z - c)
            + m3d.Manifold.cylinder(c, r, r - c).translate([x, y, z - c])), z


def near_box(V, T, px, pz, b):
    """Faces on the back of the figure with their centre in the box b around (px, pz)."""
    C = V[T].mean(1)
    return ((C[:, 0] > px + b[0]) & (C[:, 0] < px + b[1]) & (C[:, 2] > pz + b[2]) & (C[:, 2] < pz + b[3])
            & (C[:, 1] > PORT_Y0))


def port_fill(V, T, P, px, pz):
    """Replace the model's USB port (raised rim + shallow recess on the back) with plain body, for
    usb="bottom". Returns (cutter, {colour: solid}): subtract the cutter, then add the solids.
    The new surface is a smooth sheet through the body around the port, stiffer across than up, so
    the ridges of the waist band run on. The band's stripes continue as parabolas."""
    from scipy.interpolate import RBFInterpolator
    (x0, x1, z0, z1), r = PORT_PATCH, 2.5
    tri = V[T]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    C = tri.mean(1) - [px, 0, pz]
    near = ((n[:, 1] > 0.3 * np.linalg.norm(n, axis=1)) & (C[:, 1] > PORT_Y0)
            & (C[:, 0] > x0 - 5) & (C[:, 0] < x1 + 5) & (C[:, 2] > z0 - 2) & (C[:, 2] < z1 + 2))
    C = C[near]
    ring = (C[:, 0] < x0) | (C[:, 0] > x1) | (C[:, 2] < z0) | (C[:, 2] > z1)
    S = C[ring]
    _, keep = np.unique((S[:, [0, 2]] / 0.5).round().astype(int), axis=0, return_index=True)
    S, squash = S[keep], np.array([0.5, 1.0])
    sheet = RBFInterpolator(S[:, [0, 2]] * squash, S[:, 1], smoothing=0.01)   # all points: a local fit creases

    # closed height field over the patch, back to PORT_Y0
    gx, gz = np.arange(x0 - 0.5, x1 + 0.51, 0.3), np.arange(z0 - 0.5, z1 + 0.51, 0.3)
    nx, nz = len(gx), len(gz)
    X, Z = (g.ravel() for g in np.meshgrid(gx, gz))
    top = np.c_[X, sheet(np.c_[X, Z] * squash), Z]
    bot = np.c_[X, np.full(len(X), PORT_Y0 - 0.02), Z]
    i = (np.arange(nz - 1)[:, None] * nx + np.arange(nx - 1)).ravel()
    up = np.r_[np.c_[i, i + nx, i + 1], np.c_[i + 1, i + nx, i + nx + 1]]
    rim = np.r_[np.arange(nx), np.arange(1, nz) * nx + nx - 1, np.arange(nx - 2, -1, -1) + (nz - 1) * nx,
                np.arange(nz - 2, 0, -1) * nx]
    nxt, N = np.roll(rim, -1), len(X)
    F = np.r_[up, up[:, ::-1] + N, np.c_[rim, nxt, nxt + N], np.c_[rim, nxt + N, rim + N]]
    field = m3d.Manifold(m3d.Mesh(vert_properties=np.r_[top, bot].astype(np.float32), tri_verts=F.astype(np.uint32)))
    assert field.status() == m3d.Error.NoError and field.volume() > 0, "port patch is not a solid"

    def outline(grow, y0, y1):
        q = r + grow
        return m3d.Manifold.batch_hull([cyl_y(x, z, q, y0, y1) for x in (x0 + r, x1 - r) for z in (z0 + r, z1 - r)])

    lab = np.array([STATE[c] for c in P], dtype=np.int64)
    at_v = np.zeros((len(V), 4), bool)
    box_f = near_box(V, T, px, pz, (x0 - 5, x1 + 5, z0 - 2, z1 + 2))
    at_v[T[box_f].ravel(), np.repeat(lab[box_f], 3)] = True

    def below(upper, lower, zr):
        """Everything under the border between two stripes (in the height range zr), as a prism
        along y. The curve leaves both sides of the patch with the height and slope the border
        has there, so the stripes meet without a step."""
        from scipy.interpolate import CubicHermiteSpline
        v = V[at_v[:, STATE[upper]] & at_v[:, STATE[lower]]] - [px, 0, pz]
        v = v[(v[:, 2] > zr[0]) & (v[:, 2] < zr[1]) & (v[:, 1] > PORT_Y0)]
        xs, zs, ms = [], [], []
        for x, q in ((x0, v[(v[:, 0] < x0 + 0.2) & (v[:, 0] > x0 - 4)]), (x1, v[(v[:, 0] > x1 - 0.2) & (v[:, 0] < x1 + 4)])):
            m, c = np.polyfit(q[:, 0] - x, q[:, 2], 1)
            xs.append(x), zs.append(c), ms.append(m)
        x = np.linspace(x0, x1, 61)
        z = CubicHermiteSpline(xs, zs, ms)(x)
        print(f"port fill: {CODE_NAME[upper]}/{CODE_NAME[lower]} border {zs[0]:.2f} .. {z[30]:.2f} .. {zs[1]:.2f} mm from the port centre")
        pts = np.r_[[[x0 - 1, zs[0] - ms[0]]], np.c_[x, z], [[x1 + 1, zs[1] + ms[1]], [x1 + 1, z0 - 5], [x0 - 1, z0 - 5]]]
        return m3d.CrossSection([pts[::-1]]).extrude(60).rotate([90, 0, 0]).translate([0, 30, 0])

    at = [px, 0, pz]
    body = field ^ outline(0.02, PORT_Y0 - 1, 20)
    yellow_down = below(GREEN, YELLOW, (4.0, 9.0))
    white_down, green_down = below(YELLOW, WHITE, (0.5, 4.0)), below(WHITE, GREEN, (-4.0, 0.0))
    parts = {YELLOW: (body ^ yellow_down) - white_down, WHITE: (body ^ white_down) - green_down,
             GREEN: (body - yellow_down) + (body ^ green_down)}
    return outline(0, PORT_Y0, 20).translate(at), {c: q.translate(at) for c, q in parts.items()}


def cleaned_paint(V, T, P):
    """Meshy's paint with clean borders (see smooth_paint.py). Takes ~8 min, so it's cached
    in build/ and redone only when the source 3MF or smooth_paint.py changes."""
    import hashlib
    import smooth_paint
    key = hashlib.sha1(SRC.read_bytes() + (HERE / "smooth_paint.py").read_bytes()
                       + str(PAINT_SCALE).encode()).hexdigest()[:16]
    cache = CACHE / f"paint_{key}.npz"
    if cache.exists():
        d = np.load(cache)
        print("paint: cached", cache.name)
        return d["V"] * (SCALE / PAINT_SCALE), d["T"], np.array(CODE)[d["L"]]
    labels = np.array([STATE[majority(c)] for c in P])
    V2, T2, L2 = smooth_paint.clean_paint(V, T, labels, black=STATE[BLACK], white=STATE[WHITE])
    CACHE.mkdir(exist_ok=True)
    for old in CACHE.glob("paint_*.npz"):
        old.unlink()
    np.savez_compressed(cache, V=V2, T=T2, L=L2)
    return V2 * (SCALE / PAINT_SCALE), T2, np.array(CODE)[L2]


def main():
    keys = sys.argv[1:] or list(DISPLAYS)
    for key in keys:
        use_display(key)
        print(f"=== {key}: {DISPLAY['name']} at {SCALE}x -> {OUT}")
        build_one()


def visor_rest(V, T, P):
    """What is left of Meshy's black visor dome around the flat face."""
    C = V[T].mean(1)
    return (np.isin(P, (BLACK, WHITE)) & (C[:, 1] < -30 * SCALE)
            & (((C[:, 0] - CX) / VISOR_A) ** 2 + ((C[:, 2] - WINDOW_Z) / VISOR_B) ** 2 < 1.15 ** 2))


def build_one():
    t0 = time.time()
    V, T, P, _ = load_3mf(SRC)
    settings = BAMBU_SETTINGS.read_bytes()
    V, T, P = cleaned_paint(V * PAINT_SCALE, T, P)
    P[visor_rest(V, T, P)] = GREEN
    model = m3d.Manifold(m3d.Mesh(vert_properties=V.astype(np.float32), tri_verts=T.astype(np.uint32),
                                  face_id=np.arange(len(T), dtype=np.uint32)))
    model_id = model.original_id()
    print(f"loaded {len(T)} tris, status {model.status()}, {time.time()-t0:.1f}s")

    # Each cutter gets its own original id so the new faces can be painted.
    tools, paint_of = {}, {}

    def tool(name, solid, paint):
        solid = solid.as_original()
        tools[name] = solid
        paint_of[solid.original_id()] = (name, paint)
        return solid

    disc, top_z = base_top()
    model = model + tool("base_top", disc, BLACK)
    print(f"base top levelled at z = {top_z:.2f} mm")
    if USB_BOTTOM:
        k = SCALE / PAINT_SCALE             # port_fill is tuned in mm at 1.7x
        cutter, fills = port_fill(V / k, T, P, PORT["x"] / k, PORT["z"] / k)
        cutter, fills = cutter.scale([k] * 3), {c: q.scale([k] * 3) for c, q in fills.items()}
        model = model - cutter
        for c, q in fills.items():
            model = model + tool("port_fill_" + CODE_NAME[c], q, c)

    big = 400
    cap_region = box(-big, big, CAP_FRONT_Y, big, CAP_Z, big)
    tool("cap_seam", cap_region, None)

    visor = tool("visor", ellipse_y(CX, WINDOW_Z, VISOR_A, VISOR_B, -120, FACE_Y), GREEN)
    # The display settles to the bottom of the slot (FIT larger than it): centred sideways,
    # REST low. The window sits on that resting position, WINDOW_Z, not on the slot centre.
    window = tool("window", cyl_y(CX, WINDOW_Z, WINDOW_D / 2, FACE_Y - 2, SLOT_FRONT + 0.01), YELLOW)
    # the lip around the window, taken out and put back in its own colour
    ring = tool("face_ring", cyl_y(CX, WINDOW_Z, WINDOW_D / 2 + DISPLAY["ring"], FACE_Y, SLOT_FRONT)
                - cyl_y(CX, WINDOW_Z, WINDOW_D / 2, FACE_Y - 1, SLOT_FRONT + 1), YELLOW)
    slot = tool("slot", m3d.Manifold.batch_hull(
        [cyl_y(CX, CZ, SLOT_R, SLOT_FRONT, SLOT_BACK), cyl_y(CX, CAP_Z + 5, SLOT_R, SLOT_FRONT, SLOT_BACK)]
        + [cyl_y(CX + side * x, CZ + z, FIT, SLOT_FRONT, SLOT_BACK)
           for x, z in DISPLAY.get("shoulder", []) for side in (-1, 1)]), None)
    if USB_BOTTOM:
        # flex below the shoulders, then the plug pocket straight under it
        tab = box(CX - FLEX_W / 2, CX + FLEX_W / 2, SLOT_FRONT, SLOT_BACK, CZ - TAB_R - FLEX_ROOM, CZ)
        sp = STRAIGHT_PLUG
        pocket = plug_box(PLUG["z1"] - PLUG["z0"]).rotate([90, 0, 0])   # length along z
        pocket = pocket.translate([CX, PLUG_Y + sp["back"], (PLUG["z0"] + PLUG["z1"]) / 2])
        plug = tool("plug", pocket + tab, None)
    else:
        tab = box(CX - TAB_W / 2 - FIT, CX + TAB_W / 2 + FIT, SLOT_FRONT, SLOT_BACK, CZ, CZ + TAB_R + FIT)
        plug = tool("plug", box(CX - PLUG["x"], CX + PLUG["x"], PLUG["y0"], PLUG["y1"], PLUG["z0"], CAP_Z + 1), None)
    if USB_BOTTOM:
        chan = tool("channel", plug_duct() + underside_groove(), BLACK)
    else:
        chan = tool("channel", m3d.Manifold.batch_boolean(
            [capsule(CHANNEL_PTS[i], CHANNEL_PTS[i + 1], CHANNEL_R) for i in range(len(CHANNEL_PTS) - 1)]
            + [m3d.Manifold.batch_hull([m3d.Manifold.sphere(PORT["h"] / 2, 48).translate(CHANNEL_PTS[-1]),
                                        stadium_y(PORT["x"], PORT["z"], PORT["w"], PORT["h"], PORT_Y[0], PORT_Y[0] + 1)])],
            m3d.OpType.Add), None)
    port = None if USB_BOTTOM else tool("port", stadium_y(PORT["x"], PORT["z"], PORT["w"], PORT["h"], *PORT_Y), BLACK)
    mag_front = tool("magnet_front", m3d.Manifold.batch_boolean(
        [cyl_z(x, y, MAGNET_D / 2, CAP_Z - MAGNET_H, CAP_Z + 0.01) for x, y in MAGNETS], m3d.OpType.Add), None)
    mag_cap = tool("magnet_cap", m3d.Manifold.batch_boolean(
        [cyl_z(x, y, MAGNET_D / 2, CAP_Z - 0.01, CAP_Z + MAGNET_H) for x, y in MAGNETS], m3d.OpType.Add), None)
    pins = tool("pins", m3d.Manifold.batch_boolean(
        [cyl_z(x, y, PIN_D / 2, CAP_Z - 1, CAP_Z + PIN_H) for x, y in PINS], m3d.OpType.Add), None)
    pin_holes = tool("pin_holes", m3d.Manifold.batch_boolean(
        [cyl_z(x, y, (PIN_D + PIN_FIT) / 2, CAP_Z - 0.01, CAP_Z + PIN_H + 0.5) for x, y in PINS], m3d.OpType.Add), None)
    display_top = cyl_y(CX, CZ, SLOT_R, SLOT_FRONT, SLOT_BACK)
    display_top = tool("display_top", display_top if USB_BOTTOM else display_top + tab, None)
    cap_cuts = [display_top, mag_cap, pin_holes]
    if not USB_BOTTOM:
        cap_cuts.insert(1, tool("plug_room", box(CX - PLUG["x"] - 0.5, CX + PLUG["x"] + 0.5, PLUG["y0"],
                                                 CHANNEL_Y + 6, CAP_Z - 0.01, PLUG["top"]), None))

    # subtract one by one so every new face keeps its tool id
    front = model
    for t in (cap_region, visor, window, slot, plug, chan, port, mag_front):
        if t is not None:
            front = front - t
    front = (front - ring) + ring
    front = front + (pins ^ model)  # pins only where they sit on the seam
    cap = model ^ cap_region
    for t in cap_cuts:
        cap = cap - t
    print(f"booleans done {time.time()-t0:.1f}s")

    # Slivers: keep the largest piece of the cap, give the rest back to the figure.
    parts = sorted(cap.decompose(), key=lambda p: -p.volume())
    cap = parts[0]
    if len(parts) > 1:
        print("cap slivers returned to figure:", [round(p.volume(), 1) for p in parts[1:]])
        for p in parts[1:]:
            front = front + p
    fparts = sorted(front.decompose(), key=lambda p: -p.volume())
    if any(p.volume() < 1.0 for p in fparts):  # zero-volume slivers from cuts at the base
        front = m3d.Manifold.batch_boolean([p for p in fparts if p.volume() >= 1.0], m3d.OpType.Add)
        fparts = [p for p in fparts if p.volume() >= 1.0]
    print("figure components:", [round(p.volume(), 1) for p in fparts[:5]])
    print("cap components:", len(parts), "volumes", round(front.volume()), round(cap.volume()))

    OUT.mkdir(parents=True, exist_ok=True)
    # Fit test: just the face (lip + slot), to try the display before the 10 h print.
    coupon_z0 = CZ - TAB_R - 5 if USB_BOTTOM else CZ - SLOT_R - 5
    coupon = front ^ box(CX - SLOT_R - 8, CX + SLOT_R + 8, FACE_Y - 15, SLOT_BACK + 4, coupon_z0,
                         max(CAP_Z, WINDOW_Z + WINDOW_D / 2 + 3))     # with the whole window
    cm = coupon.to_mesh()
    import trimesh
    trimesh.Trimesh(np.asarray(cm.vert_properties)[:, :3], np.asarray(cm.tri_verts)).export(OUT / "face_fit_test.stl")
    print("wrote", OUT / "face_fit_test.stl", f"{coupon.volume()/1000:.1f} cm3")

    # Support blocker for the figure: the cavities the slicer must not fill with support,
    # because it can't be pulled out of them (slot, plug pocket, cable duct or channel, groove,
    # port). Clipped to the build plate and the cap seam only: the cavities end at the figure's
    # surface (duct and groove at the underside, port at the back), and clipping to the figure
    # itself would copy its dense surface into the blocker. The window is left out: the top of
    # the window arch does want support.
    cavities = [slot, plug] + ([plug_duct(stride=8), underside_groove()] if USB_BOTTOM else [chan, port])
    blocker = (m3d.Manifold.batch_boolean(cavities, m3d.OpType.Add)
               ^ box(-big, big, -big, big, 0.0, CAP_Z - 0.01))
    def plain(solid):
        m = solid.to_mesh()
        return dict(V=np.asarray(m.vert_properties)[:, :3].astype(np.float64),
                    T=np.asarray(m.tri_verts).astype(np.int64))

    blockers = {"figure": plain(blocker), "fit_test": plain(blocker ^ box(-big, big, -big, big, coupon_z0, big))}
    print(f"support blocker: {len(blockers['figure']['T'])} tris, {blocker.volume()/1000:.1f} cm3")

    meshes = {}
    for name, solid in (("figure", front), ("cap", cap)):
        meshes[name] = paint(solid, model_id, P, V, T, paint_of)
    checks(meshes, V)
    # the fit test goes on the first plate, in one colour
    write_3mf({"fit_test": plain(coupon), **meshes}, settings, blockers)
    np.savez_compressed(OUT / "preview_meshes.npz",
                        **{f"{k}_{n}": v for n, m in meshes.items() for k, v in m.items() if k != "src"},
                        **{f"src_{n}": m["src"].astype(str) for n, m in meshes.items()})
    print(f"done {time.time()-t0:.1f}s")


def paint(solid, model_id, P, V0, T0, paint_of):
    mesh = solid.to_mesh()
    verts = np.asarray(mesh.vert_properties)[:, :3].astype(np.float64)
    tris = np.asarray(mesh.tri_verts).astype(np.int64)
    fid = np.asarray(mesh.face_id)
    run_idx = np.asarray(mesh.run_index)
    run_oid = np.asarray(mesh.run_original_id)
    oid = np.repeat(run_oid, np.diff(run_idx) // 3)
    codes = np.full(len(tris), "", dtype=object)
    src = np.full(len(tris), "", dtype=object)

    # the model keeps its face ids (= source triangle) under an id no tool has
    from_model = ~np.isin(oid, list(paint_of))
    f = fid[from_model]
    # Subdivided paint strings depend on vertex order, which booleans may
    # rotate, so they collapse to their dominant filament; the mesh is dense.
    codes[from_model] = [majority(c) for c in P[f]]
    src[from_model] = "model"
    for o, (name, p) in paint_of.items():
        sel = oid == o
        codes[sel] = p or ""
        src[sel] = name
    unknown = (src == "")
    if unknown.any():
        print("  faces with unknown origin:", unknown.sum())
    return dict(V=verts, T=tris, P=codes, src=src)


def area(tri):
    return 0.5 * np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1)


def checks(meshes, V0):
    """Thinnest wall from each cut to the original outer surface."""
    tree = cKDTree(V0)
    print("wall check (cut face -> nearest original surface vertex):")
    for part, m in meshes.items():
        C = m["V"][m["T"]].mean(1)
        for name in sorted(set(m["src"]) - {"model", "cap_seam", "visor", "window", "face_ring", "port", "pins", ""}):
            if name.startswith("port_fill") or name == "base_top":   # outer surface, not a cut
                continue
            sel = m["src"] == name
            d, _ = tree.query(C[sel])
            at = C[sel][d.argmin()].round(1)
            print(f"  {part:6s} {name:13s} min {d.min():5.2f} mm  p1 {np.percentile(d, 1):5.2f}  at {at}")


def cap_layers(height):
    """Layer height profile for the cap, [z, h, z, h, ...] as Bambu Studio stores it: 0.2 mm on
    the steep lower part, down to 0.08 mm towards the top, where the dome is nearly flat and
    0.2 mm layers show as rings."""
    return [0, 0.2, 0.2, 0.2, 0.40 * height, 0.2, 0.75 * height, 0.08, height, 0.08]


def write_3mf(meshes, settings, blockers=None):
    """Bambu project: one object per part, each on its own plate. The prime tower needs all
    objects on a plate to have the same layer heights, and the cap has its own (cap_layers).
     A part with a blocker gets it as a second volume
    (subtype support_blocker) in the same object, sharing the object's placement."""
    blockers = blockers or {}

    def mesh_xml(oid, uuid, m):
        vx = "\n".join(f'<vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}"/>' for x, y, z in m["V"])
        P = m.get("P", [""] * len(m["T"]))
        tx = "\n".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"'
                       + (f' paint_color="{p}"' if p and p != GREEN else "") + "/>"
                       for (a, b, c), p in zip(m["T"], P))
        return (f'<object id="{oid}" p:UUID="{uuid}" type="model">\n'
                f'<mesh>\n<vertices>\n{vx}\n</vertices>\n<triangles>\n{tx}\n</triangles>\n</mesh>\n</object>\n')

    ns = ('xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
          'xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" '
          'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p"')
    out = OUT / "astro_fan_display.3mf"
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml",
                   '<?xml version="1.0" encoding="UTF-8"?>\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                   '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                   '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>'
                   '<Default Extension="config" ContentType="text/xml"/></Types>')
        z.writestr("_rels/.rels",
                   '<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Target="/3D/3dmodel.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
        rels, res, build, cfg, obj_ids = [], [], [], [], []
        next_id = 1
        for i, (name, m) in enumerate(meshes.items()):
            path = f"/3D/Objects/{name}.model"
            # volumes of this object: (id, name, subtype, mesh)
            vols = [(next_id, name, "normal_part", m)]
            if name in blockers:
                vols.append((next_id + 1, f"{name} support blocker", "support_blocker", blockers[name]))
            obj_id = next_id + len(vols)
            next_id = obj_id + 1
            obj_ids.append(obj_id)
            z.writestr(path.lstrip("/"),
                       f'<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" {ns}>\n'
                       f'<metadata name="BambuStudio:3mfVersion">2</metadata>\n<resources>\n'
                       + "".join(mesh_xml(vid, f"{vid:08x}-81cb-4c03-9d28-80fed5dfa1dc", vm) for vid, _, _, vm in vols)
                       + '</resources>\n<build/>\n</model>\n')
            rels.append(f'<Relationship Target="{path}" Id="rel-{i+1}" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>')
            res.append(f'<object id="{obj_id}" p:UUID="{obj_id:08x}-61cb-4c03-9d28-80fed5dfa1dc" type="model"><components>'
                       + "".join(f'<component p:path="{path}" objectid="{vid}" p:UUID="{vid:04x}0000-b206-40ff-9872-83e8017abed1" '
                                 'transform="1 0 0 0 1 0 0 0 1 0 0 0"/>' for vid, _, _, _ in vols)
                       + '</components></object>')
            # figure at its place; cap flipped seam-down next to it
            # both print upright: the figure on its base, the cap on its flat seam face
            lo, hi = meshes[name]["V"].min(0), meshes[name]["V"].max(0)
            # X2D: the second nozzle can't reach x < 20.5, and tree supports spread ~13 mm left of
            # the figure. Bambu Studio lays plates out in rows of ceil(sqrt(count)), 1.2 plate
            # widths apart, the next row below.
            cols = int(np.ceil(np.sqrt(len(meshes))))
            px = (120 if name == "figure" else 128) + 1.2 * 256 * (i % cols)
            py = 128 - 1.2 * 256 * (i // cols)
            tr = f"1 0 0 0 1 0 0 0 1 {px-(lo[0]+hi[0])/2:.3f} {py-(lo[1]+hi[1])/2:.3f} {-lo[2]:.3f}"
            build.append(f'<item objectid="{obj_id}" p:UUID="{obj_id:08x}-b1ec-4553-aec9-835e5b724bb4" transform="{tr}" printable="1"/>')
            cfg.append(f'<object id="{obj_id}"><metadata key="name" value="{name}"/><metadata key="extruder" value="1"/>'
                       + "".join(f'<part id="{vid}" subtype="{sub}"><metadata key="name" value="{vname}"/>'
                                 '<metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/></part>'
                                 for vid, vname, sub, _ in vols)
                       + '</object>')
        z.writestr("3D/_rels/3dmodel.model.rels",
                   '<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   + "".join(rels) + "</Relationships>")
        z.writestr("3D/3dmodel.model",
                   f'<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" {ns}>\n'
                   '<metadata name="Application">BambuStudio-02.03.01.00</metadata>\n'
                   '<metadata name="BambuStudio:3mfVersion">2</metadata>\n'
                   '<metadata name="BambuStudio:MmPaintingVersion">1</metadata>\n'
                   f'<resources>\n{"".join(res)}\n</resources>\n<build>{"".join(build)}</build>\n</model>\n')
        hi, lo = meshes["cap"]["V"].max(0)[2], meshes["cap"]["V"].min(0)[2]
        z.writestr("Metadata/layer_heights_profile.txt", f"object_id={list(meshes).index('cap') + 1}|"
                   + ";".join(f"{v:.4f}" for v in cap_layers(hi - lo)) + "\n")
        # A plate per object. Bambu Studio's own projects always have it; without
        # one, its command line crashes (plate count 0) right after loading the presets.
        plate = ("".join(f'<plate><metadata key="plater_id" value="{k + 1}"/>'
                         f'<metadata key="plater_name" value="{name}"/><metadata key="locked" value="false"/>'
                         f'<model_instance><metadata key="object_id" value="{oid}"/>'
                         f'<metadata key="instance_id" value="0"/><metadata key="identify_id" value="{100 + k}"/>'
                         '</model_instance></plate>' for k, (name, oid) in enumerate(zip(meshes, obj_ids)))
                 + '<assemble></assemble>')
        z.writestr("Metadata/model_settings.config",
                   '<?xml version="1.0" encoding="UTF-8"?>\n<config>' + "".join(cfg) + plate + "</config>\n")
        project = json.loads(settings)
        for k in ("wipe_tower_x", "wipe_tower_y"):      # one position per plate
            project[k] = project[k][:1] * len(meshes)
        # Bambu Studio's own spot puts the figure's prime tower 2 mm over the back edge of the plate
        project["wipe_tower_y"] = ["196"] * len(meshes)
        z.writestr("Metadata/project_settings.config", json.dumps(project, indent=4))
    print("wrote", out)


if __name__ == "__main__":
    main()
