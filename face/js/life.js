// ─────────────────────────────────────────────────────────────────────────────
//  The face's own life: everything that happens because Hejaklack loves
//  Björklöven, not because someone scored.
//
//    rim        light around the edge: a slow glow between games, green comets
//               after a win, an arena that fills up on match day, heartbeats
//               late in a tight third, a tug of war in overtime, spotlights in a shootout
//    countdown  the hours and minutes to puck drop, the team skating in
//    moments    small scenes between games, picked so that the one you see is
//               rarely the one you saw last time
//    calendar   Lucia, Christmas, New Year
//
//  face.js calls in here; the firmware's copy is ../../firmware/src/face_life.cpp.
//  Same rule as for face.js: same names, numbers and order in both, so keep
//  them in step. Drawing goes through Pen, which mirrors the firmware's.
//
//  face.js and this file import each other, so nothing here may touch a face.js
//  binding while the module loads, only inside functions.
// ─────────────────────────────────────────────────────────────────────────────
import { SIZE, COLORS, clamp, lerp, easeIO, easeO, easeI, bump, wob, FONT_DISPLAY, FONT_TEXT } from './face.js';

const C = 206;                                   // centre of the display
const TAU = 6.2831853;
const ICE = '#9EC5FF', SNOW = '#FFFFFF', RED_HAT = '#C8202C', PUCK = '#3A3F42', PUCK_TOP = '#5C6468', PUCK_LIT = '#A9B4BA';

export const ARENA_S = 6 * 3600;                 // the arena starts filling (as LövGlöd's countdown)
export const WARMUP_S = 15 * 60;
export const WALKON_S = 150;                     // the team comes out
export const WALKON_LINE_S = 30;
export const WALKON_AFTER_S = 10 * 60;           // still waiting for the puck
const PAUSE_S = 17 * 60, PAUSE_OT_S = 90;

const frac = v => v - Math.floor(v);
const hash = i => frac(Math.sin(i * 12.9898 + 4.1) * 43758.547);
const hold = (u, a, b) => (u < a ? easeO(u / a) : u > b ? 1 - easeIO((u - b) / (1 - b)) : 1);
const ramp = (s, a, b) => clamp((s - a) / (b - a), 0, 1);

// ── Pen: the firmware's Raster calls, on a canvas ───────────────────────────
export class Pen {
    constructor(g) { this.g = g; }
    _fill(c, a) { const g = this.g; g.globalAlpha = clamp(a, 0, 1); g.fillStyle = c; g.fill(); g.globalAlpha = 1; }
    circle(x, y, r, c, a = 1) { this.ellipse(x, y, r, r, c, a); }
    ellipse(x, y, rx, ry, c, a = 1) { if (a <= 0.004) return; const g = this.g; g.beginPath(); g.ellipse(x, y, rx, ry, 0, 0, TAU); this._fill(c, a); }
    rrect(x, y, w, h, r, c, a = 1) { if (a <= 0.004) return; const g = this.g; g.beginPath(); g.roundRect(x, y, w, h, Math.min(r, w / 2, h / 2)); this._fill(c, a); }
    poly(pts, c, a = 1) { if (a <= 0.004) return; const g = this.g; g.beginPath(); for (const [x, y] of pts) g.lineTo(x, y); g.closePath(); this._fill(c, a); }
    line(pts, w, c, a = 1) {
        if (a <= 0.004) return;
        const g = this.g;
        g.globalAlpha = clamp(a, 0, 1); g.strokeStyle = c; g.lineWidth = w; g.lineCap = g.lineJoin = 'round';
        g.beginPath(); for (const [x, y] of pts) g.lineTo(x, y); g.stroke(); g.globalAlpha = 1;
    }
    arc(x, y, r, a0, a1, w, c, a = 1) {
        if (a <= 0.004) return;
        const g = this.g;
        g.globalAlpha = clamp(a, 0, 1); g.strokeStyle = c; g.lineWidth = w; g.lineCap = 'round';
        g.beginPath(); g.arc(x, y, r, a0, a1); g.stroke(); g.globalAlpha = 1;
    }
    // Soft light: strongest at distance R from (x, y), gone at R ± W.
    glow(x, y, R, W, c, a) {
        if (a <= 0.004) return;
        const g = this.g, r0 = Math.max(0, R - W), r1 = R + W;
        const grad = g.createRadialGradient(x, y, r0, x, y, r1);
        for (let i = 0; i <= 12; i++) {
            const d = lerp(r0, r1, i / 12), k = Math.max(0, 1 - Math.abs(d - R) / W);
            grad.addColorStop(i / 12, c + Math.round(255 * k * k).toString(16).padStart(2, '0'));
        }
        g.globalAlpha = clamp(a, 0, 1); g.fillStyle = grad;
        g.beginPath(); g.arc(x, y, r1, 0, TAU); g.fill(); g.globalAlpha = 1;
    }
    _font(px, text) { return text ? `${px === 20 ? 600 : 500} ${px}px ${FONT_TEXT}` : `700 ${px}px ${FONT_DISPLAY}`; }
    // px is one of the firmware's font sizes: 30 34 40 56 64 96 120, or 18/20 (Barlow)
    text(px, str, x, y, c, a = 1) {
        if (a <= 0.004) return;
        const g = this.g;
        g.globalAlpha = clamp(a, 0, 1); g.fillStyle = c; g.textAlign = 'center'; g.textBaseline = 'middle';
        g.font = this._font(px, px <= 20); g.fillText(str, x, y); g.globalAlpha = 1;
    }
    width(px, str) { this.g.font = this._font(px, px <= 20); return this.g.measureText(str).width; }
}

// ── small drawings ──────────────────────────────────────────────────────────
function leaf(pen, x, y, r, rot, c, vein, a = 1) {      // a birch leaf: pointed, toothed
    const co = Math.cos(rot), si = Math.sin(rot), at = (px, py) => [x + px * co - py * si, y + px * si + py * co];
    const pts = [];
    const N = 7;
    pts.push(at(0, -r));
    for (let side = 1; side >= -1; side -= 2)
        for (let i = 1; i < N * 2; i++) {
            const k = side > 0 ? i / (N * 2) : 1 - i / (N * 2);
            const w = Math.sin(Math.PI * Math.pow(k, 0.72)) * 0.62 * (i % 2 ? 1 : 0.86);
            if (side > 0 && i === N * 2 - 1) { pts.push(at(w * r, lerp(-r, r * 0.8, k))); pts.push(at(0, r * 0.8)); continue; }
            pts.push(at(side * w * r, lerp(-r, r * 0.8, k)));
        }
    pen.poly(pts, c, a);
    pen.line([at(0, -r * 0.6), at(0, r * 1.25)], r * 0.09, vein, a);
    for (const k of [-0.25, 0.1, 0.42])
        for (const sd of [-1, 1]) pen.line([at(0, r * k), at(sd * r * 0.34, r * (k - 0.26))], r * 0.06, vein, a);
}
function heart(pen, x, y, r, c, a = 1) {
    const pts = [];
    for (let i = 0; i < 24; i++) {
        const t = i / 24 * TAU, s = Math.sin(t);
        pts.push([x + r * s * s * s, y - r * (0.8125 * Math.cos(t) - 0.3125 * Math.cos(2 * t) - 0.125 * Math.cos(3 * t) - 0.0625 * Math.cos(4 * t))]);
    }
    pen.poly(pts, c, a);
}
function flake(pen, x, y, r, rot, a = 1) {
    for (let i = 0; i < 3; i++) {
        const an = rot + i * Math.PI / 3, dx = Math.cos(an) * r, dy = Math.sin(an) * r;
        pen.line([[x - dx, y - dy], [x + dx, y + dy]], r * 0.22, SNOW, a);
    }
}
function note(pen, x, y, r, c, a) {
    pen.ellipse(x, y, r, r * 0.78, c, a);
    pen.line([[x + r * 0.8, y - 2], [x + r * 0.8, y - r * 3.2], [x + r * 1.9, y - r * 2.5]], r * 0.42, c, a);
}
function puck(pen, x, y, k = 1) {
    pen.ellipse(x, y + 9 * k, 31 * k, 10 * k, PUCK);
    pen.rrect(x - 31 * k, y - 7 * k, 62 * k, 16 * k, 2, PUCK);
    pen.ellipse(x, y - 7 * k, 31 * k, 10 * k, PUCK_TOP);
}
function trophy(pen, x, y, k, a = 1) {
    const g = COLORS.accent;
    pen.arc(x - 27 * k, y - 16 * k, 15 * k, Math.PI * 0.45, Math.PI * 1.6, 7 * k, g, a);
    pen.arc(x + 27 * k, y - 16 * k, 15 * k, Math.PI * 1.4, Math.PI * 2.55, 7 * k, g, a);
    const pts = [[x - 31 * k, y - 38 * k], [x + 31 * k, y - 38 * k]];
    for (let i = 0; i <= 8; i++) { const t = i / 8 * Math.PI / 2; pts.push([x + 31 * k * Math.cos(t), y - 20 * k + 32 * k * Math.sin(t)]); }
    for (let i = 8; i >= 0; i--) { const t = i / 8 * Math.PI / 2; pts.push([x - 31 * k * Math.cos(t), y - 20 * k + 32 * k * Math.sin(t)]); }
    pen.poly(pts, g, a);
    pen.rrect(x - 5 * k, y + 8 * k, 10 * k, 18 * k, 2, g, a);
    pen.rrect(x - 24 * k, y + 24 * k, 48 * k, 11 * k, 3, g, a);
    pen.line([[x - 18 * k, y - 29 * k], [x - 15 * k, y - 11 * k]], 5 * k, SNOW, a * 0.7);
}
// One player skating: helmet, green jersey with gold stripes, stick. dir −1 skates left.
function skater(pen, x, y, k, stride, dir = 1, jersey = COLORS.label, trim = COLORS.accent) {
    const d = k * dir;
    const b = Math.abs(Math.sin(stride)) * -4 * k, sw = Math.sin(stride) * 9 * k;
    pen.line([[x - 2 * d, y + 20 * k + b], [x - 8 * d - sw, y + 40 * k]], 8 * k, COLORS.text);
    pen.line([[x + 4 * d, y + 20 * k + b], [x + 8 * d + sw, y + 40 * k]], 8 * k, COLORS.text);
    pen.rrect(x - 15 * k, y - 8 * k + b, 31 * k, 33 * k, 10 * k, jersey);
    pen.rrect(x - 15 * k, y + 9 * k + b, 31 * k, 6 * k, 0, trim);
    pen.line([[x + 9 * d, y + 3 * k + b], [x + 24 * d, y + 14 * k + b]], 8 * k, jersey);
    pen.line([[x + 20 * d, y + 2 * k + b], [x + 38 * d, y + 40 * k], [x + 48 * d, y + 40 * k]], 3.4 * k, trim);
    pen.circle(x + 5 * d, y - 18 * k + b, 11 * k, COLORS.text);
    pen.rrect(x + 5 * k + (dir < 0 ? -22 * k : 0), y - 20 * k + b, 12 * k, 6 * k, 2, COLORS.mouthInside);
}
// A mitten, thumb on the inside: side −1 is the left one.
function mitten(pen, x, y, k, side) {
    pen.ellipse(x - side * 31 * k, y + 8 * k, 14 * k, 21 * k, COLORS.label);
    pen.rrect(x - 32 * k, y - 48 * k, 64 * k, 84 * k, 30 * k, COLORS.label);
    pen.rrect(x - 29 * k, y + 30 * k, 58 * k, 24 * k, 8 * k, COLORS.accent);
}
// One against one: the skater, the puck, the goalie and the net. The
// shot goes 1.7 s in. Our player shoots to the right, theirs to the left.
const kickX = s => lerp(-150, 2, easeIO(clamp(s / 1.6, 0, 1)));
const kickPuck = (s, goal) => (s < 1.7 ? { x: kickX(s) + 46 + wob(s, 2.2) * 5, y: 376 }
    : s < 2 ? { x: lerp(48, goal ? 124 : 92, (s - 1.7) / 0.3), y: lerp(376, goal ? 322 : 350, (s - 1.7) / 0.3) }
    : goal ? { x: 124, y: Math.min(374, 322 + 150 * (s - 2) * (s - 2)) }
    : { x: lerp(92, 20, easeO(clamp((s - 2) / 0.7, 0, 1))), y: lerp(350, 378, clamp((s - 2) / 0.4, 0, 1)) });
function kick(pen, s, us, goal, a) {
    const d = us ? 1 : -1, X = v => C + d * v, q = kickPuck(s, goal);
    const ours = COLORS.label, gold = COLORS.accent;
    pen.line([[60, 382], [352, 382]], 3, COLORS.dim, 0.5 * a);
    for (let i = 0; i < 4; i++) pen.line([[X(106 + i * 11), 308], [X(106 + i * 11), 380]], 1.6, COLORS.dim, 0.7 * a);
    for (let i = 0; i < 4; i++) pen.line([[X(104), 322 + i * 16], [X(144), 322 + i * 16]], 1.6, COLORS.dim, 0.7 * a);
    if (goal && s > 2) pen.glow(X(124), 340, 0, 80, us ? gold : ICE, 0.7 * a * Math.abs(wob(s, 1.5)));
    pen.line([[X(100), 380], [X(100), 306], [X(146), 306], [X(146), 380]], 5, COLORS.text, a);
    // the goalie reaches: the right way on a save, down and too late on a goal
    const r = clamp((s - 1.75) / 0.25, 0, 1), gx = X(88 + (goal ? -10 : 0) * r), gy = 346 + (goal ? 14 : -3) * r;
    const gj = us ? ICE : ours, gt = us ? COLORS.text : gold;
    pen.line([[gx, gy], [gx - d * 20, gy + (goal ? 14 : -14) * r]], 9, gj, a);
    pen.rrect(gx - 14, gy - 12, 28, 30, 9, gj, a);
    pen.rrect(gx - 16, gy + 14, 14, 376 - gy - 6, 4, gt, a); pen.rrect(gx + 2, gy + 14, 14, 376 - gy - 6, 4, gt, a);
    pen.circle(gx, gy - 21, 11, COLORS.text, a);
    skater(pen, X(kickX(s)), 340, 0.95, s < 1.6 ? s * 9 : 1, d, us ? ours : ICE, us ? gold : COLORS.text);
    pen.ellipse(X(q.x), q.y, 9, 5, s > 1.7 && s < 2.1 ? COLORS.text : PUCK_LIT, a);
}

// ── acts ────────────────────────────────────────────────────────────────────
//  Same shape as ACTS in face.js. Priority 1 is a moment: anything real that
//  happens takes over from it.
const puckX = s => (s < 1.5 ? lerp(-40, 322, easeO(s / 1.5)) : s < 3.1 ? lerp(322, 92, easeIO((s - 1.5) / 1.6))
    : s < 4.3 ? lerp(92, C, easeO((s - 3.1) / 1.2)) : s < 5.0 ? C : lerp(C, 560, easeI(clamp((s - 5.0) / 0.45, 0, 1))));
const leafAt = s => {
    const p = clamp(s / 3.8, 0, 1);
    if (s < 3.8) return { x: C + Math.sin(p * 9) * 78 * (1 - p), y: lerp(-40, 158, p), rot: Math.sin(p * 9 + 1) * 0.8 * (1 - p) + 0.15 };
    if (s < 5.3) return { x: C, y: 158, rot: 0.15 + wob(s, 0.8) * 0.04 };
    const q = (s - 5.3) / 1.2;
    return { x: C + 120 * q * q, y: 158 - 230 * q, rot: 0.15 + q * 7 };
};
const bigFlake = s => { const p = clamp((s - 0.6) / 3.2, 0, 1); return { x: C + Math.sin(p * 8) * 60 * (1 - p), y: lerp(-20, 300, p) }; };
const mugY = s => (s < 1.2 ? lerp(470, 348, easeO(s / 1.2)) : s < 2.8 ? 348 : s < 3.5 ? lerp(348, 290, easeIO((s - 2.8) / 0.7))
    : s < 5.0 ? 290 : s < 5.7 ? lerp(290, 348, easeIO((s - 5.0) / 0.7)) : s < 7.3 ? 348 : lerp(348, 480, easeI(clamp((s - 7.3) / 1.1, 0, 1))));

// How far the mittens part, 0 … 1
const lookPeek = s => Math.max(bump((s - 1.9) / 1.1), ramp(s, 3.9, 4.2) * (1 - ramp(s, 5.0, 5.3)));
// Watching a penalty: the eyes stay on the puck.
function kickPose(s, us, goal) {
    const d = us ? 1 : -1, q = kickPuck(s, goal), after = ramp(s, 2.05, 2.35);
    const p = { lookX: clamp(d * q.x / 130, -1, 1), lookY: 0.55, eyeOpen: 1.15, eyeH: 1.1, mouthW: 0.6, mouthCurve: 0, mouthOpen: 0.15 + 0.35 * bump((s - 1.6) / 0.6), sweat: 1 - after, faceScale: 0.74, faceY: -22 };
    if (us && goal) return { ...p, star: after, mouthOpen: lerp(p.mouthOpen, 1, after), mouthCurve: 0.95 * after, mouthW: lerp(0.6, 1.2, after), tongue: after, blush: after, faceY: -2 - 12 * Math.abs(wob(s, 1.7)) * after };
    if (!us && !goal) return { ...p, eyeHappy: after, mouthCurve: 0.9 * after, mouthW: lerp(0.6, 1.1, after), blush: after };     // phew
    const chin = us || !goal ? 0 : ramp(s, 3.9, 4.5);             // it isn't over: chin up
    return { ...p, lookX: p.lookX * (1 - after), eyeOpen: lerp(1.15, lerp(0.65, 1, chin), after), browL: lerp(0, lerp(-0.3, 0.25, chin), after), browR: lerp(0, lerp(-0.3, 0.25, chin), after), mouthCurve: lerp(0, lerp(-0.5, 0.35, chin), after), mouthW: lerp(0.6, 0.85, after) };
}
export const NERVES = ['cantLook', 'nails', 'hope'];
// Acts that play out a scene at the bottom, where the score usually is
const STAGE = ['overtimeStart', 'shootoutStart', 'soShotUs', 'soShotThem', 'soGoalUs', 'soGoalThem'];

export const LIFE_ACTS = {
    // ── moments between games ──
    smile: {                                        // looks up, sees you
        dur: 3.6, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.2, 0.8);
            return { lookX: 0, lookY: 0, eyeHappy: k, mouthCurve: lerp(0.45, 1, k), mouthOpen: 0.28 * k, mouthW: 1 + 0.15 * k, blush: k, faceScale: 1 + 0.04 * k, faceY: wob(s, 0.5) * 2 * k };
        },
    },
    wink: { dur: 1.7, priority: 1, pose: u => { const k = hold(u, 0.18, 0.75); return { lookX: 0, lookY: 0, wink: k, mouthCurve: 0.95, mouthOpen: 0.15 * k, mouthX: 7 * k, faceX: 5 * k, blush: 0.6 * k }; } },
    puck: {
        dur: 6.8, priority: 1, pose: (u, s) => {
            const x = puckX(s), away = ramp(s, 5.0, 5.3), nod = bump((s - 4.7) / 0.5);
            return {
                lookX: clamp((x - C) / 130, -1, 1) * (1 - 0.3 * away), lookY: lerp(0.75, 0.1, away), faceY: -10 + 16 * nod, eyeOpen: 1.05, eyeH: 1.05,
                eyeHappy: ramp(s, 5.5, 5.8), mouthCurve: lerp(0.35, 1, away), mouthOpen: 0.12 + 0.5 * away, blush: away,
            };
        },
    },
    leaf: {                                         // a birch leaf lands on its nose
        dur: 7.6, priority: 1, pose: (u, s) => {
            const q = leafAt(s), on = ramp(s, 3.6, 3.9) * (1 - ramp(s, 5.2, 5.4)), puff = bump((s - 5.0) / 0.7), after = ramp(s, 6.0, 6.3);
            return {
                lookX: clamp((q.x - C) / 110, -1, 1) * (1 - after), lookY: clamp((q.y - 190) / 130, -1, 0.15) * (1 - after), eyeSpread: 1 + 0.06 * on, squint: 0.15 * on,
                browL: -0.12 * on, browR: -0.12 * on, mouthW: lerp(1, 0.45, Math.max(on, puff)), mouthOpen: 0.1 + 0.3 * puff, mouthCurve: lerp(0.5, 1, after) * (1 - 0.7 * on), eyeHappy: after, blush: Math.max(after, on * 0.5),
            };
        },
    },
    snow: {                                         // catches a snowflake on the tongue
        dur: 7, priority: 1, pose: (u, s) => {
            const q = bigFlake(s), open = ramp(s, 2.2, 2.8) * (1 - ramp(s, 3.75, 3.95)), yum = ramp(s, 4.1, 4.4);
            return {
                lookX: clamp((q.x - C) / 110, -1, 1) * (1 - yum), lookY: clamp((q.y - 190) / 130, -1, 0.7) * (1 - yum), mouthOpen: 0.95 * open + 0.1 * yum, tongue: open,
                mouthCurve: lerp(0.5, 0.95, yum), mouthW: 1 - 0.1 * yum, mouthX: wob(s, 1.6) * 4 * yum, eyeHappy: yum, blush: yum,
            };
        },
    },
    hum: {
        dur: 6.4, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.1, 0.88);
            return { eyeHappy: 0.95 * k, mouthW: lerp(1, 0.5, k), mouthOpen: (0.2 + 0.16 * Math.abs(wob(s, 1.1))) * k, mouthCurve: 0.5, faceX: wob(s, 0.55) * 12 * k, faceY: -Math.abs(wob(s, 1.1)) * 5 * k, blush: 0.5 * k, lookX: 0, lookY: 0 };
        },
    },
    fika: {
        dur: 8.6, priority: 1, pose: (u, s) => {
            const sip = ramp(s, 3.0, 3.5) * (1 - ramp(s, 5.0, 5.5)), ah = ramp(s, 5.5, 5.9) * (1 - ramp(s, 8.0, 8.5)), want = ramp(s, 0.5, 1.2) * (1 - ramp(s, 2.8, 3.2));
            return { lookX: 0, lookY: 0.55 * want, eyeHappy: Math.max(sip, ah), mouthCurve: lerp(0.6, 1, ah), mouthOpen: 0.1 + 0.4 * ah, mouthW: 1 - 0.3 * sip, blush: Math.max(ah, want * 0.4), faceY: -18 + 8 * sip, faceScale: 0.94 };
        },
    },
    dream: {                                        // thinking about the next game
        dur: 7.2, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.1, 0.9), y = ramp(s, 1.2, 1.6) * k;
            return { lookX: 0.25 * k, lookY: -0.9 * k, squint: 0, faceScale: 1 - 0.2 * k, faceY: 42 * k, mouthCurve: 0.9, mouthOpen: 0.25 * y, blush: 0.8 * y, eyeH: 1.05 };
        },
    },
    peek: {
        dur: 4.8, priority: 1, pose: (u, s) => {
            const y = s < 0.7 ? 330 * easeI(s / 0.7) : s < 1.5 ? 330 : s < 2.1 ? lerp(330, 176, easeO((s - 1.5) / 0.6)) : s < 3.4 ? 176 : lerp(176, 0, easeO(clamp((s - 3.4) / 0.35, 0, 1)));
            const out = ramp(s, 3.4, 3.7);
            return { faceY: y - 14 * bump((s - 3.6) / 0.5), lookX: s > 2.1 && s < 3.4 ? wob(s - 2.1, 0.77) * 0.9 : 0, lookY: 0, eyeOpen: 1.1, eyeHappy: out, mouthOpen: 0.7 * out, mouthCurve: 0.95, tongue: 0.7 * out, blush: out };
        },
    },
    scarf: {                                        // HEJA LÖVEN
        dur: 7, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.12, 0.88);
            return { lookX: 0, lookY: 0, faceY: (-30 - Math.abs(wob(s, 1.0)) * 7) * k, faceScale: 1 - 0.06 * k, eyeHappy: 0.95 * k, mouthOpen: (0.35 + 0.5 * Math.abs(wob(s, 1.0))) * k, mouthCurve: 0.8, mouthW: 1.1, blush: k, tongue: 0.4 * k };
        },
    },
    cup: {                                          // rare: SM gold 1987
        dur: 8, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.12, 0.9), st = ramp(s, 1.6, 2.0) * k;
            return { lookX: 0, lookY: 0.5 * (1 - st), faceScale: 1 - 0.24 * k, faceY: -20 * k - Math.abs(wob(s, 0.8)) * 4 * k, star: st, mouthOpen: 0.25 + 0.5 * st, mouthCurve: 0.95, blush: k };
        },
    },
    retell: {                                       // tells you about the last win again
        dur: 6.4, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.1, 0.88);
            return { lookX: wob(s, 0.3) * 0.3, lookY: 0, faceScale: 1 - 0.22 * k, faceY: (-24 - Math.abs(wob(s, 1.3)) * 6) * k, eyeHappy: ramp(s, 2.6, 2.9) * k, eyeOpen: 1.1, mouthOpen: (0.2 + 0.45 * Math.abs(wob(s, 1.9))) * k, mouthCurve: 0.95, blush: k };
        },
    },
    love: {
        dur: 6, priority: 1, pose: (u, s) => {
            const k = hold(u, 0.12, 0.88);
            return { lookX: 0, lookY: 0, heart: k, faceScale: 1 - 0.14 * k + 0.03 * Math.abs(wob(s, 0.6)) * k, faceY: -18 * k, mouthCurve: 1, mouthOpen: 0.3 * k, blush: k };
        },
    },
    // ── the day ──
    morning: {
        dur: 7, priority: 3, pose: (u, s) => {
            const open = easeIO(clamp(s / 1.6, 0, 1)), stretch = bump((s - 1.4) / 1.8), glad = ramp(s, 3.3, 3.7);
            return { zzz: 0, eyeOpen: open * (1 - 0.9 * stretch), eyeY: 8 * (1 - open), mouthOpen: 0.85 * stretch + 0.25 * glad, mouthCurve: lerp(0.2, 0.95, glad), mouthW: 1 - 0.2 * stretch, faceY: 4 - 8 * stretch, faceScale: 0.94, eyeHappy: glad, blush: glad };
        },
    },
    hello: {                                        // someone is back after a long while
        dur: 3.4, priority: 3, pose: (u, s) => {
            const glad = ramp(s, 0.5, 0.75);
            return { lookX: 0, lookY: 0, zzz: 0, eyeOpen: 1.25, eyeH: 1.15, eyeHappy: glad, mouthOpen: 0.3 + 0.45 * glad, mouthCurve: lerp(0.2, 1, glad), mouthW: lerp(0.7, 1.2, glad), tongue: 0.6 * glad, blush: glad, faceY: 12 - Math.abs(wob(s, 1.5)) * 12 * glad };
        },
    },
    // ── towards puck drop ──
    hop: {                                          // a mark on the way: 3 H KVAR!
        dur: 3.6, priority: 3, pose: (u, s) => {
            const k = hold(u, 0.1, 0.85);
            return { lookX: 0, lookY: 0, eyeHappy: k, mouthOpen: 0.7 * k, mouthCurve: 0.95, mouthW: 1.15, tongue: 0.5 * k, blush: k, faceScale: 1 - 0.08 * k, faceY: 20 * k - Math.abs(wob(s, 1.4)) * 14 * k };
        },
    },
    walkonIn: {                                     // HÄR KOMMER LÖVEN!
        dur: 6, priority: 4, pose: (u, s) => {
            if (s < 0.5) return { eyeOpen: 1.3, eyeH: 1.25, mouthOpen: 0.4, mouthCurve: 0.1, mouthW: 0.6 };
            return { star: 1, mouthOpen: 1, mouthCurve: 0.9, mouthW: 1.25, tongue: 1, blush: 1, faceY: 6 - Math.abs(wob(s, 1.8)) * 14, faceX: wob(s, 0.9) * 6 };
        },
    },
    // ── news ──
    rankUp: {
        dur: 5, priority: 4, pose: (u, s) => {
            const k = hold(u, 0.1, 0.88);
            return { lookX: 0, lookY: -0.5 * (1 - ramp(s, 0.6, 0.9)), star: ramp(s, 0.6, 0.9) * k, mouthOpen: 0.75 * k, mouthCurve: 0.95, mouthW: 1.2, blush: k, tongue: 0.6 * k, faceScale: 1 - 0.08 * k, faceY: 20 * k - Math.abs(wob(s, 1.3)) * 14 * k };
        },
    },
    rankDown: { dur: 4, priority: 4, pose: u => { const k = hold(u, 0.15, 0.85); return { lookX: 0, lookY: -0.4 * k, mouthOpen: 0.1, browL: -0.3 * k, browR: -0.3 * k, mouthCurve: lerp(0.45, -0.45, k), mouthW: 0.8, mouthWavy: 0.4 * k, faceScale: 1 - 0.08 * k, faceY: 20 * k }; } },
    penaltyKilled: {
        dur: 3.4, priority: 5, pose: (u, s) => {
            const puff = bump(s / 1.1), glad = ramp(s, 1.1, 1.4);
            return { eyeOpen: 1 - 0.7 * puff, eyeHappy: glad, mouthOpen: Math.max(0.4 * puff, 0.45 * glad), mouthCurve: lerp(0.2, 0.95, glad), mouthW: lerp(0.6, 1.15, glad), sweat: 1 - glad, blush: glad, faceScale: 0.92, faceY: 18 + 5 * puff - Math.abs(wob(s, 1.5)) * 8 * glad };
        },
    },
    // ── overtime and shootout ──
    overtimeStart: {                                // ÖVERTID! three of ours skate out, next goal wins
        dur: 6, priority: 5, pose: (u, s) => {
            const k = ramp(s, 0.7, 1.1);
            return { eyeOpen: lerp(1.3, 0.95, k), eyeH: lerp(1.25, 1, k), squint: 0.3 * k, browL: 0.28 * k, browR: 0.28 * k, lookX: wob(s, 0.35) * 0.6 * k, lookY: 0.3 * k, mouthOpen: 0.35 * (1 - k), mouthCurve: lerp(0, 0.55, k), mouthW: lerp(0.55, 1, k), faceScale: 0.76, faceY: 2 - Math.abs(wob(s, 1.1)) * 6 * k };
        },
    },
    shootoutStart: {                                // STRAFFAR! the lights go down
        dur: 6, priority: 5, pose: (u, s) => {
            const gulp = bump((s - 1.6) / 0.7);
            return { eyeOpen: 1.15 - 0.2 * gulp, eyeH: 1.15, eyeW: 0.95, lookX: s < 2.6 ? 0 : wob(s - 2.6, 0.4) * 0.7, lookY: s < 2.6 ? 0 : 0.5, mouthOpen: 0.25 * gulp, mouthCurve: 0, mouthW: 0.55, mouthWavy: 0.5, faceScale: 0.76, faceY: 2 + 7 * gulp, sweat: 1 };
        },
    },
    soShotUs: { dur: 3.8, priority: 5, pose: (u, s) => kickPose(s, true, false) },
    soShotThem: { dur: 3.8, priority: 5, pose: (u, s) => kickPose(s, false, false) },
    soGoalUs: { dur: 4.8, priority: 8, pose: (u, s) => kickPose(s + 1.7, true, true) },
    soGoalThem: { dur: 3.8, priority: 8, pose: (u, s) => kickPose(s + 1.7, false, true) },
    cantLook: {                                     // mittens over the eyes, and a peek
        dur: 6.2, priority: 1, pose: (u, s) => {
            const pk = lookPeek(s), k = hold(u, 0.1, 0.9);
            return { eyeOpen: 1.1, eyeH: 1, lookX: 0.5 * pk * (s > 3.4 ? 1 : -1), lookY: 0.2, mouthOpen: 0.12 * k, mouthCurve: -0.1, mouthW: 0.7, mouthWavy: 0.9 * k, faceX: wob(s, 4) * 1.5 * k, sweat: 1 };
        },
    },
    nails: {                                        // biting its mittens
        dur: 5, priority: 1, pose: (u, s) => { const k = hold(u, 0.12, 0.88); return { eyeOpen: 1.15, lookX: wob(s, 0.7) * 0.9 * k, browL: -0.2 * k, browR: -0.2 * k, mouthOpen: 0.3 * k, mouthCurve: 0, mouthW: 0.8, mouthWavy: 0.5 * k, mouthX: wob(s, 5) * 2 * k }; },
    },
    hope: {                                         // eyes shut, mittens together: please
        dur: 5.4, priority: 1, pose: (u, s) => { const k = hold(u, 0.12, 0.88); return { eyeOpen: 1 - k, mouthOpen: 0.14 * Math.abs(wob(s, 2)) * k, mouthCurve: 0.25, mouthW: 0.5, lookX: 0, faceY: -20 * k, sweat: 0, blush: 0.6 * k }; },
    },
    welcome: {                                      // first time out of the box
        dur: 14, priority: 6, pose: (u, s) => {
            const k = hold(u, 0.05, 0.9);
            return { eyeHappy: k, mouthOpen: 0.9 * k, mouthCurve: 0.9, mouthW: 1.25, tongue: k, blush: k, question: 0, lookX: 0, lookY: 0, faceScale: 1 - 0.14 * k, faceX: wob(s, 0.8) * 8 * k, faceY: (-14 - Math.abs(wob(s, 1.6)) * 8) * k };
        },
    },
};
export const MOMENTS = ['smile', 'wink', 'puck', 'leaf', 'snow', 'hum', 'fika', 'dream', 'peek', 'scarf', 'cup', 'retell', 'love'];

// What the props of each running act look like. a = its fade.
const PROPS = {
    puck(f, pen, s) {
        const x = puckX(s);
        pen.line([[70, 372], [342, 372]], 3, COLORS.dim, 0.5 * hold(s / 6.8, 0.1, 0.85));
        if (s > 5.0) pen.line([[Math.max(C, x - 170), 358], [x - 30, 358]], 6, COLORS.dim, 0.5);
        puck(pen, x, 358);
    },
    leaf(f, pen, s) {
        const q = leafAt(s), m = f.month();
        const gold = m >= 9 && m <= 11;
        if (s < 6.6) leaf(pen, q.x, q.y, 31, q.rot, gold ? COLORS.accent : COLORS.label, COLORS.mouthInside);
    },
    snow(f, pen, s, a) {
        snowfall(f, pen, 16, a * 0.75);
        if (s < 3.85) { const q = bigFlake(s); flake(pen, q.x, q.y, 15, s * 0.9, a); }
    },
    hum(f, pen, s, a) {
        for (let i = 0; i < 4; i++) {
            const k = frac(s * 0.3 + i / 4), side = i % 2 ? 1 : -1;
            note(pen, C + side * (112 + 44 * k) + wob(s, 0.5, i) * 8, 290 - 190 * k, 10, i % 2 ? COLORS.accent : COLORS.label, a * bump(k));
        }
    },
    fika(f, pen, s, a) {
        const y = mugY(s);
        pen.arc(C + 52, y + 4, 21, -Math.PI * 0.45, Math.PI * 0.45, 11, COLORS.label);
        pen.rrect(C - 54, y - 38, 108, 88, 16, COLORS.label);
        pen.rrect(C - 54, y + 22, 108, 9, 0, COLORS.accent);
        heart(pen, C, y - 6, 15, COLORS.accent);
        if (y > 320)
            for (let i = -1; i <= 1; i++) {
                const pts = [], k = frac(s * 0.35 + i * 0.37);
                for (let j = 0; j <= 6; j++) pts.push([C + i * 27 + Math.sin(j * 0.9 + s * 3 + i) * 5, y - 50 - j * 6 - k * 10]);
                pen.line(pts, 5, COLORS.text, 0.35 * a * bump(k));
            }
    },
    dream(f, pen, s, a) {
        const k = easeO(ramp(s, 0.7, 1.2)) * a, [big, small] = f.dreamText();
        pen.circle(292, 176, 6, COLORS.mouthInside, ramp(s, 0.3, 0.5) * a);
        pen.circle(277, 153, 10, COLORS.mouthInside, ramp(s, 0.5, 0.7) * a);
        if (k <= 0) return;
        for (const [dx, dy, rx, ry] of [[0, 0, 104, 42], [-74, 8, 46, 32], [74, 8, 46, 32], [-38, -18, 48, 34], [40, -18, 48, 34]])
            pen.ellipse(C + dx * k, 86 + dy * k + wob(s, 0.3) * 2, rx * k, ry * k, COLORS.mouthInside);
        pen.text(34, big, C, 76 + wob(s, 0.3) * 2, COLORS.accent, ramp(s, 1.1, 1.5) * a);
        pen.text(18, small, C, 106 + wob(s, 0.3) * 2, COLORS.text, ramp(s, 1.3, 1.7) * a);
    },
    scarf(f, pen, s, a) {
        const rise = 130 * (1 - easeO(ramp(s, 0, 0.6))) + 130 * easeI(ramp(s, 6.3, 7));
        const y = x => 340 + rise + Math.sin(x * 0.022 + s * 5.2) * 9;
        for (let i = 0; i < 14; i++) {
            const x0 = 24 + i * 26, x1 = x0 + 26.5;
            const mid = i >= 4 && i < 10;
            pen.poly([[x0, y(x0) - 25], [x1, y(x1) - 25], [x1, y(x1) + 25], [x0, y(x0) + 25]], mid || i % 2 ? COLORS.label : COLORS.accent);
        }
        pen.text(30, 'HEJA LÖVEN', C, y(C), COLORS.text, a);
    },
    cup(f, pen, s, a) {
        const y = 352 + 130 * (1 - easeO(ramp(s, 0.2, 1.3))) + 150 * easeI(ramp(s, 7.2, 8));
        pen.glow(C, y - 10, 0, 105, COLORS.accent, 0.4 * a);
        trophy(pen, C, y, 1.15);
        for (let i = 0; i < 5; i++) {
            const k = frac(s * 0.5 + hash(i)), an = hash(i + 9) * TAU;
            flake(pen, C + Math.cos(an) * 74, y - 12 + Math.sin(an) * 44, 8 * bump(k), 0.5, a * bump(k));
        }
        pen.text(40, 'SM-GULD 1987', C, 66, COLORS.accent, ramp(s, 1.4, 1.9) * a);
    },
    retell(f, pen, s, a) {
        const g = f.world.last; if (!g) return;
        const k = ramp(s, 0.5, 0.9) * a;
        pen.text(64, `${g.us}–${g.them}!`, C, 334 + wob(s, 0.9) * 3, COLORS.accent, k);
        pen.text(20, `mot ${g.opp}`, C, 378, COLORS.text, k);
    },
    love(f, pen, s, a) {
        for (let i = 0; i < 7; i++) {
            const k = frac(s * 0.26 + hash(i + 3)), side = i % 2 ? 1 : -1;
            heart(pen, C + side * (122 + 46 * hash(i)) + wob(s, 0.4, i) * 7, 330 - 250 * k, 9 + 7 * hash(i + 20), i % 3 ? COLORS.label : COLORS.accent, a * bump(k));
        }
        const lost = f.world.last && !f.world.last.won;
        const t = lost ? 'ALLTID LÖVEN' : 'LÖVEN', w = pen.width(40, t) / 2 + 26, k = ramp(s, 0.5, 0.9) * a;
        pen.text(40, t, C, 348, COLORS.text, k);
        for (const side of [-1, 1]) heart(pen, C + side * w, 348, 12 + 2 * Math.abs(wob(s, 1.1)), COLORS.heart, k);
    },
};
Object.assign(PROPS, {
    overtimeStart(f, pen, s, a) {
        for (let i = 0; i < 3; i++) skater(pen, lerp(-170, 128, easeO(ramp(s, 0.5, 2))) + i * 78 + 420 * easeI(ramp(s, 2.6, 3.4)), 338, 0.95, s < 2 || s > 2.6 ? s * 9 + i * 1.3 : i);
        pen.text(34, 'NÄSTA MÅL VINNER', C, 344, COLORS.text, ramp(s, 3.2, 3.6) * a);
    },
    shootoutStart(f, pen, s, a) {
        const q = Math.min(s * 0.5, 0.55);
        if (s > 1.2) kick(pen, s < 4.6 ? q * ramp(s, 1.2, 2.4) : q, true, false, a * ramp(s, 1.2, 1.8));
    },
    soShotUs(f, pen, s, a) { kick(pen, s, true, false, a); },
    soShotThem(f, pen, s, a) { kick(pen, s, false, false, a); },
    soGoalUs(f, pen, s, a) { kick(pen, s + 1.7, true, true, a); },
    soGoalThem(f, pen, s, a) { kick(pen, s + 1.7, false, true, a); },
    cantLook(f, pen, s) {
        const y = 168 + 330 * (1 - easeO(ramp(s, 0, 0.6))) + 330 * easeI(ramp(s, 5.5, 6.2)), pk = lookPeek(s);
        const second = s > 3.4;                     // first one eye, then both
        mitten(pen, C - 84 - 12 * pk, y + 66 * pk, 1.45, -1);
        mitten(pen, C + 84 + 12 * pk * (second ? 1 : 0), y + 66 * pk * (second ? 1 : 0), 1.45, 1);
    },
    nails(f, pen, s) {
        const y = 296 + 190 * (1 - easeO(ramp(s, 0, 0.5))) + 190 * easeI(ramp(s, 4.4, 5));
        mitten(pen, C - 36, y + wob(s, 5) * 3, 0.72, -1); mitten(pen, C + 36, y + wob(s, 5, 1.6) * 3, 0.72, 1);
    },
    hope(f, pen, s, a) {
        const y = 294 + 190 * (1 - easeO(ramp(s, 0, 0.6))) + 190 * easeI(ramp(s, 4.7, 5.4));
        for (const sd of [-1, 1]) for (let i = 0; i < 2; i++) { const k = frac(s * 0.34 + i / 2 + (sd > 0 ? 0.25 : 0)); heart(pen, C + sd * (70 + 40 * k), 300 - 170 * k, 9, COLORS.accent, a * bump(k)); }
        mitten(pen, C - 15, y, 0.78, 1); mitten(pen, C + 15, y, 0.78, -1);
    },
});
// Behind the face
const BACK_PROPS = {
    morning(f, pen, s, a) {
        const y = 470 - 120 * easeO(ramp(s, 0.5, 4));
        pen.glow(C, y, 0, 290, COLORS.accent, 0.55 * a * ramp(s, 0.3, 2.5));
        pen.circle(C, y + 92, 105, COLORS.accent, a * ramp(s, 0.3, 1));
    },
};

function snowfall(f, pen, n, a) {
    for (let i = 0; i < n; i++) {
        const sp = 0.07 + 0.07 * hash(i), k = frac(f.t * sp + hash(i + 50));
        const x = 20 + 372 * hash(i + 100) + wob(f.t, 0.15, i) * 14, r = 2.2 + 3 * hash(i + 150);
        pen.circle(x, -10 + 440 * k, r, SNOW, a * (0.45 + 0.55 * hash(i + 7)));
    }
}

// ── methods mixed into Face ─────────────────────────────────────────────────
export const lifeMethods = {
    _initLife() {
        this.nextMoment = 6;
        this.seen = new Set();
        this.banner = null;              // { text, t0, dur }
        this.pressure = 0;               // shots, −1 them … 1 us
        this.beat = 0;                   // heartbeat phase
        this.pauseT0 = 0;
        this.lastTouch = 0;
        this.prevLeft = null;
        this.prevMood = null;
        this.fireworks = 0;
        this.extra = null;               // 'overtime' | 'shootout' once the game has got there
        this.nextNerve = 0;
        this.endT0 = 0;
        this.kicks = [];                 // penalties seen in the shootout: { us, goal, t }
    },
    _stage() { return this.acts.some(a => STAGE.includes(a.name)); },
    // A penalty in the shootout. The feed may send the shot, the goal or both,
    // in either order; twenty seconds is less than one side's next try.
    _kick(us, goal) {
        const l = this.kicks[this.kicks.length - 1];
        if (l && l.us === us && this.t - l.t < 20) {
            if (!goal && l.goal) return;
            l.goal = l.goal || goal;
        } else this.kicks.push({ us, goal, t: this.t });
        if (this.kicks.length > 24) this.kicks.shift();
        this._startAct(goal ? (us ? 'soGoalUs' : 'soGoalThem') : us ? 'soShotUs' : 'soShotThem');
        this.banner = null;
        if (goal && us) { this._say('JAAA!', 4.4); this._burst(60, 0.5); }
    },
    month() { return this.world.now.getMonth() + 1; },
    _secondsOfDay() { const n = this.world.now; return n.getHours() * 3600 + n.getMinutes() * 60 + n.getSeconds(); },
    // Seconds to puck drop, or null when there's no game to wait for.
    secondsLeft() { const w = this.world; return w.next && !w.live ? (w.next.start - w.now) / 1000 : null; },
    daysLeft() { const a = new Date(this.world.next.start), b = new Date(this.world.now); a.setHours(12, 0, 0, 0); b.setHours(12, 0, 0, 0); return Math.round((a - b) / 86400000); },
    dreamText() {
        if (!this.world.next) return ['HOCKEY!', 'snart är det höst'];
        const d = this.daysLeft(), n = this.world.next;
        return [d <= 0 ? 'IDAG!' : d === 1 ? 'IMORGON!' : `${d} DAGAR`, `till ${n.opp} ${n.home ? 'hemma' : 'borta'}`];
    },

    // ── calendar ──
    // null | 'lucia' | 'xmas' | 'newyear'. Between games only.
    holiday() {
        const w = this.world, mon = this.month(), day = w.now.getDate(), h = w.now.getHours();
        if (w.live || w.net !== 'ok' || w.held) return null;
        if (mon === 12 && day === 13) return 'lucia';
        if (mon === 12 && day >= 24 && day <= 26) return 'xmas';
        if ((mon === 12 && day === 31 && h >= 18) || (mon === 1 && day === 1 && h < 3)) return 'newyear';
        return null;
    },
    // Seconds from midnight on New Year's Eve, negative before.
    _newYearS() { const s = this._secondsOfDay(); return s > 43200 ? s - 86400 : s; },
    _staysUp() { return this.holiday() === 'newyear' && this._newYearS() < 20 * 60; },

    _say(text, dur) { this.banner = { text, t0: this.t, dur }; },

    // ── moments ──
    _momentWeight(k) {
        const w = this.world, m = this.month(), h = w.now.getHours(), mood = this.mood;
        const sad = mood === 'gloomy', tired = mood === 'drowsy', game = mood === 'matchday' || mood === 'warmup';
        const won = w.last && w.last.won && w.now - w.last.when < 14 * 86400000;
        switch (k) {
            case 'smile':  return sad ? 0.7 : 3;
            case 'wink':   return sad || tired ? 0 : 1.5;
            case 'puck':   return 2;
            case 'leaf':   return m >= 4 && m <= 11 ? 2 : 0.5;
            case 'snow':   return m >= 11 || m <= 3 ? 2 : 0;
            case 'hum':    return sad ? 0 : 1.5;
            case 'fika':   return h === 9 || h === 14 ? 4 : h >= 7 && h < 18 ? 0.7 : 0;
            case 'dream':  return game ? 0 : w.next ? (this.daysLeft() <= 1 ? 5 : 3) : 1;
            case 'peek':   return sad || tired ? 0 : 1;
            case 'scarf':  return sad || tired ? 0 : game ? 5 : 1.5;
            case 'cup':    return sad ? 0 : 0.3;
            case 'retell': return won && !game ? 2 : 0;
            case 'love':   return game || sad ? 3 : 1.5;
            default: return 0;
        }
    },
    // Weighted pick among the ones not seen lately; when what's left is thin,
    // all of them are fresh again except the one just shown.
    _pickMoment() {
        let sum = 0;
        for (const k of MOMENTS) if (!this.seen.has(k)) sum += this._momentWeight(k);
        if (sum < 1.2) { const last = [...this.seen].pop(); this.seen = new Set(last ? [last] : []); sum = 0; for (const k of MOMENTS) if (!this.seen.has(k)) sum += this._momentWeight(k); }
        let r = Math.random() * sum;
        for (const k of MOMENTS) {
            if (this.seen.has(k)) continue;
            r -= this._momentWeight(k);
            if (r < 0) { this.seen.add(k); return k; }
        }
        return null;
    },

    // Runs every frame, after the mood is known.
    _updateLife(dt) {
        const w = this.world, mood = this.mood, prev = this.prevMood;
        const busy = this.acts.some(a => a.def.priority > 0) || this.card;
        this.pressure *= Math.pow(0.5, dt / 60);
        if (mood !== prev) {
            if (prev === 'sleep' && !busy && ['idle', 'proud', 'gloomy', 'drowsy', 'matchday'].includes(mood) && w.now.getHours() < 12) {
                this._startAct('morning'); this._say('GOD MORGON!', 6.6);
            }
            if (mood === 'intermission') this.pauseT0 = this.t;
            if (mood === 'victory' || mood === 'defeat') this.endT0 = this.t;
            if ((mood === 'overtime' || mood === 'shootout') && this.extra !== mood) {
                this.extra = mood; this.kicks = []; this.pressure = 0;
                this.nextNerve = this.t + 14;
                if (mood === 'shootout') this.event('shootoutStart');
                else if (w.live.clock < 60) this.event('overtimeStart');
            }
            this.prevMood = mood;
        }

        if (!w.live) this.extra = null;
        // nerves: it can't sit still when the next goal decides
        if (mood === 'overtime' || mood === 'shootout') {
            if (busy) this.nextNerve = Math.max(this.nextNerve, this.t + 4);
            else if (this.t > this.nextNerve) {
                const r = NERVES.filter(k => k !== this.lastNerve);
                this._startAct(this.lastNerve = r[Math.floor(Math.random() * r.length)]);
                this.nextNerve = this.t + 11 + Math.random() * 12;
            }
        }

        // marks on the way to puck drop
        const left = this.secondsLeft();
        if (left !== null && this.prevLeft !== null && mood !== 'sleep' && w.net === 'ok') {
            const passed = m => this.prevLeft > m && left <= m && this.prevLeft - left < 120;
            for (const [m, text] of [[3 * 3600, '3 TIMMAR KVAR!'], [3600, '1 TIMME KVAR!'], [1800, '30 MIN KVAR!'], [900, '15 MIN KVAR!'], [300, '5 MIN KVAR!']])
                if (passed(m)) { this._startAct('hop'); this._say(text, 3.4); }
            if (passed(WALKON_S)) this.event('walkonIn');
        }
        this.prevLeft = left;

        // heartbeat: 55 a minute, 140 at the end of a tight third
        this.beat += dt * lerp(55, 140, this._tension()) / 60;

        if (this.holiday() === 'newyear') {
            const s = this._newYearS();
            if (s >= 0 && s < 600) {
                this.fireworks -= dt;
                if (this.fireworks <= 0) { this._firework(); this.fireworks = s < 60 ? 0.45 + Math.random() * 0.5 : 1.5 + Math.random() * 3; }
            }
        }

        const calm = ['idle', 'proud', 'gloomy', 'drowsy', 'matchday', 'warmup'].includes(mood);
        if (!calm || busy) this.nextMoment = Math.max(this.nextMoment, this.t + 8);
        else if (this.t > this.nextMoment) {
            const k = this._pickMoment();
            if (k) this._startAct(k);
            const [lo, hi] = mood === 'matchday' || mood === 'warmup' ? [14, 32] : mood === 'gloomy' || mood === 'drowsy' ? [35, 80] : [20, 50];
            this.nextMoment = this.t + lo + Math.random() * (hi - lo);
        }
        if (this.banner && this.t > this.banner.t0 + this.banner.dur) this.banner = null;
    },
    _tension() {
        const L = this.world.live;
        if (this.mood === 'overtime' && L) return 0.3 + 0.6 * clamp(L.clock / 300, 0, 1);
        if (this.mood === 'shootout') return 0.75;
        return this.mood === 'tense' && L ? Math.pow(clamp((L.clock - 720) / 480, 0, 1), 1.6) : 0;
    },
    _firework() {
        const cols = ['#FF5A5A', '#5AA9FF', '#C77DFF', '#9EE8FF', COLORS.accent, COLORS.label];
        const x = 90 + Math.random() * 232, y = 60 + Math.random() * 120, c = cols[Math.floor(Math.random() * 6)];
        for (let i = 0; i < 26 && this.particles.length < 220; i++) {
            const a = i / 26 * TAU, v = 95 + Math.random() * 45;
            this.particles.push({ x, y, vx: Math.cos(a) * v, vy: Math.sin(a) * v - 30, rot: a, vr: 0, w: 9, h: 4, life: 1.1 + Math.random() * 0.5, c, g: 70 });
        }
    },

    // ── the rim ──
    // 60 seats round the edge. fn(i, d) → [colour, alpha, radius]; d is the
    // distance from the top, 0 … 1 at the bottom.
    _seats(pen, fn) {
        for (let i = 0; i < 60; i++) {
            const an = -Math.PI / 2 + i / 60 * TAU, [c, a, r] = fn(i, 1 - Math.abs(1 - i / 30));
            pen.circle(C + Math.cos(an) * 198, C + Math.sin(an) * 198, r || 3.6, c, a);
        }
    },
    _comets(pen, a) {                               // LövGlöd's green comets: from the top, down both sides
        for (let i = 0; i < 3; i++) {
            const k = frac(this.t / 5 + i / 3);
            for (const side of [-1, 1])
                for (let j = 0; j < 3; j++) {
                    const an = -Math.PI / 2 + side * Math.max(0, k - j * 0.035) * Math.PI;
                    pen.glow(C + Math.cos(an) * 196, C + Math.sin(an) * 196, 0, 24 - j * 6, j ? COLORS.label : COLORS.text, (j ? 1 : 0.6) * a * Math.min(1, k * 4) * (1 - k) * (1 - j * 0.25));
                }
        }
    },
    _drawRim(pen) {
        const w = this.world, t = this.t, mood = this.mood, L = w.live;
        const breath = 0.5 + 0.5 * wob(t, 0.15);              // LövGlöd's slow breath, 6.7 s
        const ring = (c, a) => pen.glow(C, C, 212, 62, c, a);
        const act = this.acts.find(a => a.def.priority > 0), name = act && act.name;
        const warm = ['smile', 'wink', 'love', 'hug', 'hello', 'tickle', 'fika'].includes(name) ? hold((t - act.t0) / act.dur, 0.2, 0.75) * 0.28 : 0;
        const hol = this.holiday();

        if (this.goalFlash) { ring(wob(t, 0.9) > 0 ? COLORS.label : COLORS.accent, 0.25 + 0.5 * Math.abs(wob(t, 0.9))); if (this.extra) this._party(pen); return; }
        if (hol && mood !== 'sleep' && mood !== 'matchday' && mood !== 'warmup' && mood !== 'walkon') {
            this._drawHolidayRim(pen, hol, breath);
            return;
        }
        switch (mood) {
            case 'idle': case 'held': ring(COLORS.accent, 0.14 + 0.26 * breath + warm); break;
            case 'drowsy': ring(COLORS.accent, 0.08 + 0.14 * breath + warm); break;
            case 'gloomy': ring(COLORS.label, 0.08 + 0.14 * breath + warm); break;
            case 'proud': ring(COLORS.label, 0.18 + 0.27 * breath + warm); this._comets(pen, 0.9); break;
            case 'victory': ring(COLORS.label, 0.35 + 0.3 * breath); if (this.extra) this._party(pen); else this._comets(pen, 1); break;
            case 'defeat':                                    // so close: the lights go out, one by one
                if (this.extra) { const n = (t - this.endT0) * 7; this._seats(pen, i => [ICE, i * 37 % 60 < n ? 0.07 : 0.7]); }
                break;
            case 'sleep': this._drawNight(pen); break;
            case 'matchday': case 'warmup': {
                const left = this.secondsLeft();
                ring(COLORS.accent, 0.12 + 0.2 * breath + warm);
                if (left > ARENA_S) break;
                this._line(pen, 1 - left / ARENA_S, COLORS.accent, mood === 'warmup' ? 0.3 : 0.15);
                break;
            }
            case 'walkon': {
                const left = this.secondsLeft();
                ring(COLORS.label, 0.25 + 0.2 * Math.abs(wob(t, 0.5)));
                if (left > WALKON_LINE_S || left <= 0) this._line(pen, 1, COLORS.accent, 0.5);
                else {                                        // the green line growing from the top
                    const q = (t % 3) / 1.5, fade = 1 - clamp((q - 1.4) / 0.35, 0, 1), an = Math.PI * Math.min(1, q);
                    pen.arc(C, C, 198, 0, TAU, 10, COLORS.mouthInside);
                    pen.arc(C, C, 198, -Math.PI / 2 - an, -Math.PI / 2 + an, 11, COLORS.label, fade);
                }
                break;
            }
            case 'live': case 'leading': case 'trailing': ring(COLORS.accent, 0.1 + 0.12 * (0.5 + 0.5 * wob(t, 0.3))); break;
            case 'pp': ring(COLORS.label, 0.2 + 0.25 * Math.abs(wob(t, 0.45))); break;
            case 'tense': {
                const k = this._tension(), ph = frac(this.beat);
                const b = Math.max(bump(ph / 0.2), 0.6 * bump((ph - 0.24) / 0.2));
                ring(COLORS.accent, 0.1 + (0.3 + 0.35 * k) * b);
                if (L.us > L.them) {                          // gold rain
                    for (let i = 0; i < 6 + 16 * k; i++) {
                        const q = frac(t * (0.25 + 0.2 * hash(i)) + hash(i + 60)), x = 30 + 352 * hash(i + 30);
                        pen.circle(x, 400 * q, 2.4 + 2 * hash(i), COLORS.accent, 0.8 * bump(q));
                    }
                } else if (L.us < L.them) {                   // attack waves, rolling up both sides
                    this._seats(pen, (i, d) => [COLORS.label, 0.12 + 0.88 * Math.pow(Math.max(0, wob(t, 0.6 + 0.5 * k, d * 9)), 3)]);
                }
                break;
            }
            case 'intermission': {                            // an hourglass: the light runs out towards the top
                const k = clamp((t - this.pauseT0) / (L && L.period >= 3 ? PAUSE_OT_S : PAUSE_S), 0, 1);
                this._seats(pen, (i, d) => [COLORS.accent, d < 1 - k ? 0.75 + 0.2 * wob(t, 0.2, i) : 0.1]);
                break;
            }
            case 'shootout': {                                // a dark arena, and two spotlights looking for the next one
                const ph = frac(this.beat), b = Math.max(bump(ph / 0.2), 0.6 * bump((ph - 0.24) / 0.2));
                const s1 = wob(t, 0.09) * 2.6, s2 = wob(t, 0.07, 2) * 2.6;
                pen.glow(C, 400, 0, 170, COLORS.text, 0.2);           // the ice
                ring(COLORS.accent, 0.3 * b);
                this._seats(pen, i => {
                    const an = (i > 30 ? i - 60 : i) / 60 * TAU, k = Math.max(0, 1 - Math.min(Math.abs(an - s1), Math.abs(an - s2)) / 0.34);
                    return [k > 0 ? COLORS.text : COLORS.dim, 0.25 + 0.75 * k, 3.4 + 1.8 * k];
                });
                break;
            }
            case 'overtime': {                                // tug of war, home on the left as on TV, to a heartbeat
                const ph = frac(this.beat), h = Math.max(bump(ph / 0.2), 0.6 * bump((ph - 0.24) / 0.2));
                ring(COLORS.accent, 0.08 + (0.2 + 0.35 * this._tension()) * h);
                const b = clamp((L.home ? 1 : -1) * this.pressure * 0.45 + 0.13 * wob(t, 0.23) + 0.07 * wob(t, 0.61, 1), -0.8, 0.8);
                this._seats(pen, i => {
                    const x = Math.cos(-Math.PI / 2 + i / 60 * TAU), ours = (x < b) === !!L.home, edge = Math.abs(x - b) < 0.12;
                    return [ours ? COLORS.accent : ICE, edge ? 0.6 + 0.4 * wob(t, 2) : 0.9, edge ? 5.2 : 4];
                });
                break;
            }
            default: break;
        }
        // a shot lights the end it was aimed at
        if (name === 'shotUs') pen.glow(412, 200, 0, 130, COLORS.label, 0.7 * bump((t - act.t0) / 1.2));
        if (name === 'shotThem') pen.glow(0, 200, 0, 130, ICE, 0.6 * bump((t - act.t0) / 1.2));
    },
    // The countdown: the line from the update screen, filled to k. It swells and
    // dims a little at hz, like breathing, and its tip glows.
    _line(pen, k, c, hz) {
        const b = 0.5 + 0.5 * wob(this.t, hz), end = -Math.PI / 2 + TAU * clamp(k, 0, 1);
        pen.arc(C, C, 198, 0, TAU, 10, COLORS.mouthInside);
        if (k <= 0.001) return;
        pen.arc(C, C, 198, -Math.PI / 2, end, 8.5 + 3.5 * b, c, 0.78 + 0.22 * b);
        if (k < 1) pen.glow(C + Math.cos(end) * 198, C + Math.sin(end) * 198, 0, 20, COLORS.text, 0.25 + 0.5 * b);
    },
    _party(pen) {                                   // won it in extra time: gold and green race round the rim
        const t = this.t;
        this._seats(pen, i => { const k = frac(i / 20 - t * 0.7); return [(Math.floor(i / 20 - t * 0.7) & 1) ? COLORS.label : COLORS.accent, 0.25 + 0.75 * k, 3.2 + 2.4 * k]; });
    },
    _drawNight(pen) {
        // northern lights from September to March, otherwise a summer-night sky
        const t = this.t, m = this.month();
        if (m >= 9 || m <= 3) {
            for (let i = 0; i < 5; i++)
                pen.glow(60 + i * 73 + wob(t, 0.035, i * 1.3) * 42, 44 + wob(t, 0.05, i * 2.1) * 20, 0, 88, i % 2 ? COLORS.label : '#3FD6A0', 0.34 + 0.24 * wob(t, 0.07, i * 1.9));
        } else pen.glow(C, 470, 0, 250, COLORS.accent, 0.3 + 0.08 * wob(t, 0.06));
        // and now and then a dream
        const s = t % 50, n = Math.floor(t / 50);
        if (s < 9) {
            const a = hold(s / 9, 0.12, 0.88), y = 74 + wob(t, 0.2) * 3;
            pen.circle(150, 138, 5, COLORS.mouthInside, a); pen.circle(141, 124, 8, COLORS.mouthInside, a);
            pen.circle(118, y, 44, COLORS.mouthInside, a);
            if (n % 3 === 0) heart(pen, 118, y, 19 + 2 * Math.abs(wob(t, 0.6)), COLORS.heart === COLORS.mouthInside ? COLORS.accent : COLORS.heart, a);
            else if (n % 3 === 1) trophy(pen, 118, y + 2, 0.62, a);
            else if (a > 0.5) puck(pen, 118 + wob(t, 0.3) * 8, y, 0.72);
        }
    },
    _drawHolidayRim(pen, hol, breath) {
        const t = this.t, ring = (c, a) => pen.glow(C, C, 212, 62, c, a);
        if (hol === 'lucia') ring(COLORS.accent, 0.3 + 0.2 * breath);
        else if (hol === 'xmas') { ring(RED_HAT, 0.45 + 0.25 * breath); snowfall(this, pen, 22, 0.9); }
        else {
            const s = this._newYearS();
            ring(COLORS.accent, 0.2 + 0.2 * breath);
            if (s >= -60 && s < 0) this._seats(pen, i => [COLORS.accent, i <= 60 + s ? 1 : 0.15, 4.2]);
            for (let i = 0; i < 18; i++) {                    // champagne
                const k = frac(t * (0.1 + 0.1 * hash(i)) + hash(i + 40));
                pen.arc(26 + 360 * hash(i + 80) + wob(t, 0.3, i) * 6, 420 - 430 * k, 3 + 4 * hash(i), 0, TAU, 1.6, COLORS.accent, 0.75 * bump(k));
            }
        }
    },
    // On the head, inside the face's transform.
    _drawHeadwear(pen) {
        if (this.acts.some(a => ['dream', 'cup', 'morning', 'hop'].includes(a.name)) || this.banner) return;
        const hol = this.holiday(), t = this.t, ey = this.pose.eyeY;
        if (hol === 'xmas') {
            const tip = [322 + wob(t, 0.3) * 4, 92 + wob(t, 0.23) * 3];
            pen.poly([[112, 92 + ey], [140, 48 + ey], [196, 16 + ey], [258, 20 + ey], [304, 50 + ey], tip, [300, 92 + ey]], RED_HAT);
            pen.rrect(98, 82 + ey, 214, 27, 13, SNOW);
            pen.circle(tip[0] + 4, tip[1] + 6, 17, SNOW);
        } else if (hol === 'lucia') {
            pen.rrect(108, 88 + ey, 196, 17, 8, COLORS.label);
            for (let i = 0; i < 5; i++) {
                const x = 128 + i * 39, y = 90 + ey - (i === 2 ? 8 : i % 2 ? 5 : 0), fl = wob(t, 2.3, i * 2) * 1.5;
                pen.rrect(x - 6, y - 30, 12, 32, 3, SNOW);
                pen.glow(x, y - 42, 0, 30, COLORS.accent, 0.5 + 0.1 * wob(t, 1.7, i));
                pen.ellipse(x + fl, y - 41, 5, 10 + fl, COLORS.accent);
            }
        }
    },

    // ── text and props on top ──
    _bigCount(pen, n) { pen.text(96, `${n}`, C, 66, COLORS.accent); },
    _drawLifeTop(pen) {
        const w = this.world, t = this.t, mood = this.mood;
        for (const a of this.acts) {
            const s = t - a.t0, fade = Math.min(1, s / 0.3, (a.dur - s) / 0.4);
            if (PROPS[a.name]) PROPS[a.name](this, pen, s, clamp(fade, 0, 1));
        }
        const left = this.secondsLeft(), moment = this.acts.some(a => a.def.priority === 1);
        const mmss = v => `${Math.floor(v / 60)}:${String(Math.floor(v % 60)).padStart(2, '0')}`;

        if ((mood === 'matchday' || mood === 'warmup') && left <= ARENA_S && !moment) {
            const n = w.next, home = n.home ? w.team : n.opp, away = n.home ? n.opp : w.team;
            const big = left < 3600 ? mmss(left) : `${Math.floor(left / 3600)} H` + (left % 3600 >= 60 ? ` ${Math.floor(left % 3600 / 60)} MIN` : '');
            pen.text(left < 3600 ? 40 : 30, big, C, 340, COLORS.text);
            pen.text(18, `till ${home} – ${away}`, C, 371, COLORS.dim);
        }
        if (mood === 'walkon') {
            for (let i = 0; i < 6; i++) {                     // the team, skating by in a row
                const x = -60 + ((t * 74 + i * 92) % 552);
                skater(pen, x, 338, 0.92, t * 7 + i * 1.3);
            }
            if (!this.banner) {
                if (left > 10) pen.text(56, mmss(left), C, 62, COLORS.accent);
                else if (left > 0) this._bigCount(pen, Math.ceil(left));
                else pen.text(40, 'SNART SLÄPPS PUCKEN', C, 66, COLORS.accent, 0.6 + 0.4 * Math.abs(wob(t, 0.4)));
            }
        }
        if (this.holiday() === 'newyear') {
            const s = this._newYearS();
            if (s >= -10 && s < 0) this._bigCount(pen, Math.ceil(-s));
            else if (s >= -60 && s < -10) pen.text(56, mmss(-s), C, 62, COLORS.accent);
            else if (s >= 0 && s < 600) {
                pen.text(40, 'GOTT NYTT ÅR!', C, 64, COLORS.accent);
                pen.text(56, `${w.now.getFullYear()}`, C, 354, COLORS.text);
            }
        }
        if (mood === 'shootout' && this.kicks.length && !this._stage()) {       // how the penalties went, home on the left
            const n = [0, 0];
            for (const q of this.kicks) n[q.us ? 0 : 1]++;
            const seen = [0, 0];
            for (const q of this.kicks) {
                const j = q.us ? 0 : 1, sd = q.us === !!w.live.home ? -1 : 1, x = C + sd * (30 + 22 * (n[j] - 1 - seen[j]++));
                if (Math.abs(x - C) > 125) continue;
                if (q.goal) pen.circle(x, 322, 8, q.us ? COLORS.accent : ICE); else pen.arc(x, 322, 6.5, 0, TAU, 2.6, COLORS.dim);
            }
        }
        if (this.banner && !this.goalFlash) {
            const s = t - this.banner.t0, a = easeO(ramp(s, 0, 0.35)) * (1 - easeI(ramp(s, this.banner.dur - 0.5, this.banner.dur)));
            const px = [64, 56, 40, 34].find(p => pen.width(p, this.banner.text) < 262) || 30;
            pen.text(px, this.banner.text, C, 68 - 50 * (1 - easeO(ramp(s, 0, 0.35))) + wob(s, 0.9) * 2, COLORS.accent, a);
        }
    },
    _drawLifeBack(pen) {
        this._drawRim(pen);
        for (const a of this.acts) {
            const s = this.t - a.t0;
            if (BACK_PROPS[a.name]) BACK_PROPS[a.name](this, pen, s, clamp(Math.min(1, s / 0.3, (a.dur - s) / 0.6), 0, 1));
        }
    },
    // The face makes room for what stands above or below it.
    _lifePose(p) {
        const left = this.secondsLeft(), mood = this.mood;
        const shrink = (k, dy) => { p.faceScale *= k; p.faceY += dy; };
        const big = this.acts.some(a => a.def.priority > 0);
        if (mood === 'shootout' && !big) shrink(0.9, -14);
        else if ((mood === 'victory' || mood === 'defeat') && this.extra && this.banner && !this.goalFlash) shrink(0.82, 22);
        else if (mood === 'walkon') { if (left <= 10 && left > 0) shrink(0.72, 16); else shrink(0.78, 2); }
        else if ((mood === 'matchday' || mood === 'warmup') && left <= ARENA_S && !big) shrink(0.94, -14);
        else if (this.holiday() === 'newyear' && !big) {
            const s = this._newYearS();
            if (s >= -60 && s < 600) { shrink(0.76, 6); p.mouthOpen = 0.6; p.mouthCurve = 0.95; p.blush = 1; if (s >= 0) p.eyeHappy = 1; else p.eyeOpen = 1.1; }
        } else if (['xmas', 'lucia'].includes(this.holiday()) && mood !== 'sleep' && !big) shrink(0.94, 20);
    },
};
