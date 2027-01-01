// ─────────────────────────────────────────────────────────────────────────────
//  Hejaklack face engine
//
//  Draws the astro fan's face on a round display. The engine takes two kinds
//  of input and nothing else:
//
//    world   facts: last result, next match, league table, live match state,
//            network state, whether the figure is held, tilt, time of day.
//            From these a base MOOD is derived every frame.
//    events  things that just happened: a goal, a tap, being lifted. Each
//            starts an ACT, a short scripted animation that overrides the mood
//            for a few seconds and then hands back.
//
//  Everything is drawn in a 412×412 logical space (the 1.46" display) and
//  scaled, so the 240×240 1.28" display gets the same face. No DOM, no CSS:
//  the drawing code is kept primitive on purpose (rounded rects, arcs, bezier
//  mouths, polygons) so it can be ported to LVGL/C++ later.
//
//  Palette: black background, white eyes, gold mouth, Björklöven green and
//  gold for everything that celebrates.
// ─────────────────────────────────────────────────────────────────────────────

import { LIFE_ACTS, WALKON_S, WARMUP_S, WALKON_AFTER_S, lifeMethods, Pen } from './life.js';

export const SIZE = 412;

// Colour roles. Every theme fills the same roles; the drawing code never names
// a colour directly. `setTheme()` swaps the whole set at runtime.
export const ROLES = {
    bg:          'Bakgrund',
    eye:         'Ögon',
    mouth:       'Mun',
    mouthInside: 'Munnens insida',
    tongue:      'Tunga',
    blush:       'Rodnad',
    star:        'Stjärnögon',
    heart:       'Hjärtögon',
    accent:      'Accent (MÅL, zzz, siffror)',
    label:       'Etiketter på korten',
    text:        'Text',
    dim:         'Dämpad text',
    confetti1:   'Konfetti 1',
    confetti2:   'Konfetti 2',
    confetti3:   'Konfetti 3',
};

// Björklöven: forest green #124734, crest gold #FFD000, white, black. The
// greens are lifted a little where they have to glow on a black display.
const G_FOREST = '#124734', G_LIVE = '#2E9E6B', G_PALE = '#9FE3C0';
const GOLD = '#FFD000', GOLD_WARM = '#F8D12B', WHITE = '#FFFFFF', BLACK = '#000000', CREAM = '#FFF4D6';

export const THEMES = {
    klassisk: {
        name: 'Klassisk', note: 'vita ögon, guldmun, grönt som glimtar',
        bg: BLACK, eye: WHITE, mouth: GOLD, mouthInside: G_FOREST, tongue: G_LIVE, blush: G_LIVE,
        star: GOLD, heart: G_LIVE, accent: GOLD, label: G_LIVE, text: WHITE, dim: '#7A7A7A',
        confetti1: G_LIVE, confetti2: GOLD, confetti3: WHITE,
    },
    guld: {
        name: 'SM-guld 1987', note: 'allt i guld, vitt bara i munnen',
        bg: BLACK, eye: GOLD, mouth: GOLD_WARM, mouthInside: '#3A2E00', tongue: WHITE, blush: GOLD_WARM,
        star: WHITE, heart: GOLD, accent: GOLD, label: GOLD_WARM, text: CREAM, dim: '#8A7A3A',
        confetti1: GOLD, confetti2: GOLD_WARM, confetti3: WHITE,
    },
    gront: {
        name: 'Grönt', note: 'gröna ögon, guldmun, vitt som accent',
        bg: BLACK, eye: G_LIVE, mouth: GOLD, mouthInside: G_FOREST, tongue: G_PALE, blush: G_PALE,
        star: GOLD, heart: G_PALE, accent: G_PALE, label: G_LIVE, text: WHITE, dim: '#4F7A66',
        confetti1: G_LIVE, confetti2: G_PALE, confetti3: GOLD,
    },
    vitt: {
        name: 'Vitt', note: 'som renderingen: gräddvitt ansikte, grönt inuti',
        bg: BLACK, eye: CREAM, mouth: CREAM, mouthInside: G_FOREST, tongue: G_LIVE, blush: G_LIVE,
        star: GOLD, heart: G_LIVE, accent: CREAM, label: G_LIVE, text: CREAM, dim: '#8C8578',
        confetti1: WHITE, confetti2: GOLD, confetti3: G_LIVE,
    },
    visir: {
        name: 'Grönt visir', note: 'skogsgrön bakgrund, vita ögon, guldmun',
        bg: G_FOREST, eye: WHITE, mouth: GOLD, mouthInside: '#071912', tongue: G_LIVE, blush: GOLD,
        star: GOLD, heart: GOLD, accent: GOLD, label: G_PALE, text: WHITE, dim: '#9FBFB0',
        confetti1: GOLD, confetti2: WHITE, confetti3: G_PALE,
    },
};

// The live palette. Mutated in place so every Face shares it.
export const COLORS = { ...THEMES.klassisk, red: '#F12D2D' };   // red means LIVE, in every theme

export function setTheme(nameOrColors) {
    const src = typeof nameOrColors === 'string' ? THEMES[nameOrColors] : nameOrColors;
    if (!src) return;
    for (const k of Object.keys(ROLES)) if (src[k]) COLORS[k] = src[k];
}

export const FONT_DISPLAY = '"Antonio", "Impact", "Arial Narrow", sans-serif';
export const FONT_TEXT    = '"Barlow", "Arial", sans-serif';

// ── small math helpers ───────────────────────────────────────────────────────
export const clamp  = (v, a, b) => Math.max(a, Math.min(b, v));
export const lerp   = (a, b, t) => a + (b - a) * t;
export const easeIO = t => (t < 0.5 ? 2 * t * t : 1 - Math.pow(-2 * t + 2, 2) / 2);
export const easeO  = t => 1 - Math.pow(1 - t, 3);
export const easeI  = t => t * t * t;
// 0→1→0 bump over [0,1]
export const bump   = t => Math.sin(clamp(t, 0, 1) * Math.PI);
// seeded-ish noise from time, for organic wobble
export const wob    = (t, f = 1, p = 0) => Math.sin(t * f * 6.2832 + p);

// ── the neutral pose: every parameter the drawing code reads ────────────────
//  Poses are plain objects; moods and acts return partial poses that are
//  blended on top of this.
export const NEUTRAL = Object.freeze({
    // eyes
    eyeOpen:   1,      // 0 closed … 1 open (lid height)
    eyeHappy:  0,      // 0 open shape … 1 closed ∩ arc (the reference face)
    eyeW:      1,      // width scale
    eyeH:      1,      // height scale
    eyeSpread: 1,      // distance between the eyes
    eyeY:      0,      // vertical offset, logical px
    browL:     0,      // lid tilt, radians. + = inner corner down (angry), − = inner up (sad)
    browR:     0,
    squint:    0,      // lower lid raise 0…1
    lookX:     0,      // −1…1, both eyes slide together
    lookY:     0,
    // mouth
    mouthW:    1,
    mouthOpen: 0,      // 0 a line … 1 wide open
    mouthCurve: 0.45,  // −1 frown … 1 smile
    mouthY:    0,
    mouthX:    0,
    mouthWavy: 0,      // nervous wobble 0…1
    tongue:    0,
    // special eye renderings (crossfaded in over the normal eye)
    star:      0,
    heart:     0,
    spiral:    0,
    cross:     0,
    wink:      0,      // right eye shut in a ∩
    // decorations
    sweat:     0,
    tear:      0,
    zzz:       0,
    blush:     0,
    question:  0,
    // whole-face transform
    faceY:     0,
    faceX:     0,
    faceScale: 1,
});

// ── MOODS: the base expression for a world state ────────────────────────────
//  Each mood is a function of (t seconds, world) → partial pose. The t-based
//  wobble gives them life without any event happening.
export const MOODS = {
    idle: t => ({
        eyeOpen: 1, mouthCurve: 0.45,
        eyeY: wob(t, 0.14) * 2,                      // slow breathing
    }),
    sleep: t => ({
        eyeOpen: 0.04, eyeH: 0.9, mouthCurve: 0.2, mouthW: 0.6,
        eyeY: 8 + wob(t, 0.1) * 3, mouthY: 6, zzz: 1, faceY: 6,
    }),
    drowsy: t => ({
        eyeOpen: 0.35, squint: 0.3, mouthCurve: 0.2, mouthW: 0.7,
        eyeY: 4 + wob(t, 0.12) * 2,
    }),
    proud: t => ({                                  // won last — till next drop
        eyeOpen: 1, eyeH: 1.04, squint: 0.22, mouthCurve: 0.95, mouthOpen: 0.28, mouthW: 1.1,
        eyeY: wob(t, 0.14) * 2, blush: 0.6,
    }),
    gloomy: t => ({                                 // lost last
        eyeOpen: 0.75, browL: -0.22, browR: -0.22, mouthCurve: -0.35, mouthW: 0.8,
        eyeY: 4 + wob(t, 0.14) * 2, lookY: 0.25,
    }),
    matchday: t => ({                               // match later today
        eyeOpen: 1, eyeH: 1.05, mouthCurve: 0.8, mouthOpen: 0.2,
        eyeY: wob(t, 0.5) * 3, lookX: wob(t, 0.11) * 0.25,
    }),
    walkon: t => ({                                 // minutes before puck drop
        eyeOpen: 1, eyeH: 1.1, eyeW: 1.05, mouthCurve: 0.85, mouthOpen: 0.45, mouthW: 1.15,
        eyeY: Math.abs(wob(t, 1.0)) * -6, faceY: Math.abs(wob(t, 1.0)) * -4,
        browL: 0.08, browR: 0.08,
    }),
    live: t => ({                                   // puck in play, level
        eyeOpen: 1, mouthCurve: 0.3, mouthW: 0.9,
        lookX: wob(t, 0.35) * 0.45 + wob(t, 0.9, 1) * 0.15,   // following the puck
        lookY: wob(t, 0.23, 2) * 0.1,
    }),
    leading: t => ({
        eyeOpen: 1, squint: 0.35, mouthCurve: 0.75, mouthOpen: 0.15,
        lookX: wob(t, 0.35) * 0.4, lookY: wob(t, 0.23, 2) * 0.1,
    }),
    trailing: t => ({
        eyeOpen: 0.9, browL: 0.22, browR: 0.22, squint: 0.15, mouthCurve: -0.1, mouthW: 0.85,
        lookX: wob(t, 0.45) * 0.45, lookY: wob(t, 0.3, 2) * 0.1,
    }),
    tense: t => ({                                  // late third, one goal in it
        eyeOpen: 1.05, eyeW: 0.9, eyeH: 1.08, mouthCurve: 0.05, mouthW: 0.7, mouthWavy: 1,
        lookX: wob(t, 0.8) * 0.5, sweat: 1,
        browL: -0.12, browR: -0.12,
        faceX: wob(t, 2.3) * 1.5,                   // heartbeat-ish tremble
    }),
    pp: t => ({                                     // power play for us
        eyeOpen: 0.85, squint: 0.35, browL: 0.25, browR: 0.25, mouthCurve: 0.7, mouthOpen: 0.1,
        mouthW: 1.15, lookX: wob(t, 0.5) * 0.3,
    }),
    pk: t => ({                                     // we are a man down
        eyeOpen: 0.95, browL: -0.25, browR: -0.25, mouthCurve: -0.15, mouthW: 0.75, mouthWavy: 0.5,
        lookX: wob(t, 0.6) * 0.5, sweat: 0.6,
    }),
    warmup: t => ({                                 // the last quarter of an hour
        eyeOpen: 1.05, eyeH: 1.1, mouthCurve: 0.9, mouthOpen: 0.35, mouthW: 1.1, blush: 0.5,
        eyeY: Math.abs(wob(t, 0.7)) * -4, faceY: Math.abs(wob(t, 0.7)) * -4, lookX: wob(t, 0.2) * 0.35,
    }),
    intermission: t => ({
        eyeOpen: 0.7, squint: 0.2, mouthCurve: 0.35, mouthW: 0.85,
        eyeY: 3 + wob(t, 0.12) * 2, lookX: wob(t, 0.07) * 0.2,
    }),
    overtime: t => ({
        eyeOpen: 1.1, eyeW: 1.05, eyeH: 1.12, mouthOpen: 0.3, mouthCurve: 0.1, mouthW: 0.8,
        lookX: wob(t, 1.1) * 0.55, browL: 0.05, browR: 0.05, sweat: 1,
        faceX: wob(t, 2.6) * 2,
    }),
    shootout: t => ({
        eyeOpen: 0.55, squint: 0.5, eyeW: 1.1, mouthOpen: 0, mouthCurve: 0, mouthW: 0.55,
        lookX: 0, lookY: 0.2, sweat: 1,
    }),
    victory: t => ({
        eyeHappy: 1, mouthCurve: 1, mouthOpen: 0.7, mouthW: 1.25, tongue: 0.5,
        faceY: Math.abs(wob(t, 1.6)) * -10, eyeY: Math.abs(wob(t, 1.6)) * -4,
        faceX: wob(t, 0.8) * 6, blush: 1,
    }),
    defeat: t => ({
        eyeOpen: 0.6, browL: -0.35, browR: -0.35, mouthCurve: -0.6, mouthW: 0.8,
        eyeY: 10 + wob(t, 0.12) * 2, lookY: 0.4, faceY: 6, tear: 1,
    }),
    held: t => ({                                   // lifted and carried
        eyeOpen: 1.1, eyeH: 1.08, mouthCurve: 0.6, mouthOpen: 0.25,
        lookX: wob(t, 0.3) * 0.6, lookY: -0.3 + wob(t, 0.5, 1) * 0.2,
    }),
    // system
    boot: t => ({ eyeOpen: 0.1 + bump((t % 2) / 2) * 0.9, mouthCurve: 0.2, mouthW: 0.6, mouthOpen: 0 }),
    portalretry: t => ({ eyeOpen: 0.85, browL: -0.28, browR: -0.28, mouthCurve: -0.3, mouthW: 0.75, question: 1, lookX: wob(t, 0.3) * 0.4, lookY: -0.3 }),
    portal: t => ({ eyeOpen: 1, mouthCurve: 0.3, mouthOpen: 0.15, question: 1, lookX: wob(t, 0.3) * 0.4, lookY: -0.3 }),
    connecting: t => ({ eyeOpen: 1, mouthCurve: 0.3, lookX: Math.cos(t * 4) * 0.7, lookY: Math.sin(t * 4) * 0.5 }),
    nodata: t => ({ eyeOpen: 0.8, browL: -0.2, browR: -0.2, mouthCurve: -0.2, mouthW: 0.7, question: 1, lookX: wob(t, 0.2) * 0.3 }),
    updating: t => ({ eyeOpen: 0.5, squint: 0.4, mouthCurve: 0.2, mouthW: 0.6, lookY: 0.5 }),
};

// ── ACTS: scripted reactions. (u = 0…1 progress, s = seconds since start) ───
//  Each act: { dur, pose(u, s, ctx) → partial pose, draw?(g, u, s), priority }
//  Higher priority interrupts lower; equal priority queues.
const ACTS = {
    ...LIFE_ACTS,
    blink: { dur: 0.16, priority: 0, pose: u => ({ eyeOpen: 1 - bump(u) }) },
    doubleBlink: { dur: 0.42, priority: 0, pose: u => ({ eyeOpen: 1 - Math.max(bump(u * 2.6), bump((u - 0.6) * 2.6)) }) },
    glance: { dur: 1.6, priority: 0, pose: (u, s, a) => ({ lookX: a.x * (u < 0.15 ? easeO(u / 0.15) : u > 0.8 ? 1 - easeIO((u - 0.8) / 0.2) : 1), lookY: a.y * (u < 0.15 ? easeO(u / 0.15) : u > 0.8 ? 1 - easeIO((u - 0.8) / 0.2) : 1) }) },
    yawn: { dur: 2.4, priority: 2, pose: u => ({ eyeOpen: 1 - bump(u) * 0.95, mouthOpen: bump(u) * 0.9, mouthCurve: -0.1, mouthW: 0.8 + bump(u) * 0.2, eyeY: bump(u) * 4, faceY: bump(u) * 3 }) },

    // ── match events ──
    goalUs: {
        dur: 9, priority: 8,
        pose: (u, s, a) => {
            if (s < 0.25) return { eyeOpen: 1.2, eyeH: 1.25, eyeW: 1.1, mouthOpen: 0.3, mouthCurve: 0, mouthW: 0.6 };      // !
            if (s < 0.7) return { eyeOpen: 0, eyeHappy: 1, mouthOpen: 1, mouthCurve: 0.6, mouthW: 1.3, tongue: 1, faceScale: 1.05 }; // gasp shut
            const dance = Math.abs(wob(s, 2.2));
            const fade = u > 0.82 ? 1 - easeIO((u - 0.82) / 0.18) : 1;
            return {
                star: fade, eyeOpen: 1.15, eyeH: 1.15, eyeW: 1.15,
                mouthOpen: 1 * fade, mouthCurve: 0.9, mouthW: 1.3, tongue: fade,
                faceY: -dance * 12 * fade, faceX: wob(s, 1.1) * 8 * fade, eyeY: -dance * 5 * fade,
                blush: 1,
            };
        },
    },
    goalThem: {
        dur: 4.5, priority: 8,
        pose: (u, s) => {
            if (s < 0.9) return { eyeOpen: 1.25, eyeH: 1.3, eyeW: 1.1, mouthOpen: 0.5, mouthCurve: -0.1, mouthW: 0.55, browL: -0.1, browR: -0.1 };  // shock
            const k = clamp((s - 0.9) / 0.6, 0, 1);                                          // deflate
            const sigh = clamp((s - 1.8) / 2.0, 0, 1);
            return {
                eyeOpen: lerp(1.25, 0.55, k) + bump(sigh) * -0.3, eyeH: lerp(1.3, 1, k),
                browL: lerp(-0.1, -0.4, k), browR: lerp(-0.1, -0.4, k),
                mouthOpen: lerp(0.5, 0.15, k) + bump(sigh) * 0.25, mouthCurve: lerp(-0.1, -0.6, k), mouthW: lerp(0.55, 0.9, k),
                eyeY: 10 * k + bump(sigh) * 3, faceY: 8 * k + bump(sigh) * 4, lookY: 0.4 * k,
            };
        },
    },
    penaltyUs: {
        dur: 3, priority: 5,
        pose: (u, s) => ({
            eyeOpen: 0.75, squint: 0.4, browL: 0.45, browR: 0.45, mouthCurve: -0.5, mouthW: 0.7,
            mouthOpen: 0.05, faceX: wob(s, 5) * 2 * (1 - u), eyeW: 1.05, blush: 0.5,
        }),
    },
    penaltyThem: {
        dur: 3, priority: 5,
        pose: (u, s) => ({
            eyeOpen: 0.8, squint: 0.4, browL: 0.3, browR: 0.3, mouthCurve: 0.8, mouthOpen: 0.2, mouthW: 1.2,
            browR: 0.3 + wob(s, 3) * 0.15, eyeHappy: 0.2,
        }),
    },
    // Shots last long enough to read: up on the toes looking at their net for
    // ours, shrinking back with a worried look at our own net for theirs.
    shotUs: {                                       // förväntansfull
        dur: 2.6, priority: 2,
        pose: (u, s) => {
            const k = u < 0.12 ? easeO(u / 0.12) : u > 0.75 ? 1 - easeIO((u - 0.75) / 0.25) : 1;
            return {
                lookX: 0.8 * k, lookY: -0.15 * k, eyeOpen: 1 + 0.2 * k, eyeH: 1 + 0.2 * k, eyeW: 1 + 0.08 * k,
                browL: -0.08 * k, browR: -0.08 * k, mouthOpen: 0.35 * k, mouthCurve: 0.55, mouthW: 1 - 0.25 * k,
                faceScale: 1 + 0.05 * k, faceY: (-6 - Math.abs(wob(s, 2.5)) * 4) * k, blush: 0.4 * k,
            };
        },
    },
    shotThem: {                                     // orolig
        dur: 2.6, priority: 2,
        pose: (u, s) => {
            const k = u < 0.12 ? easeO(u / 0.12) : u > 0.75 ? 1 - easeIO((u - 0.75) / 0.25) : 1;
            return {
                lookX: -0.8 * k, lookY: 0.1 * k, eyeOpen: 1 + 0.15 * k, eyeH: 1 + 0.12 * k, squint: bump(s / 0.8) * 0.35,
                browL: -0.4 * k, browR: -0.4 * k, mouthOpen: 0.12 * k, mouthCurve: -0.35 * k, mouthW: 1 - 0.4 * k,
                mouthWavy: 0.8 * k, faceScale: 1 - 0.05 * k, faceY: 4 * k, eyeY: 3 * k, faceX: wob(s, 7) * 1.5 * k,
                sweat: k,
            };
        },
    },
    periodEnd: { dur: 2.5, priority: 4, pose: (u, s) => ({ eyeOpen: 1 - bump(u) * 0.6, mouthOpen: bump(u) * 0.5, mouthCurve: 0.2, mouthW: 0.8, eyeY: bump(u) * 4, faceY: bump(u) * 4 }) },
    faceoff: { dur: 2.2, priority: 4, pose: (u, s) => ({ eyeOpen: 1.1, eyeH: 1.1, lookY: 0.35, lookX: 0, squint: 0.2, mouthOpen: 0.1, mouthCurve: 0.2, mouthW: 0.7, faceY: 3 }) },
    finalWin: {
        dur: 3.5, priority: 9,
        pose: (u, s) => {
            if (s < 0.6) return { eyeOpen: 1.25, eyeH: 1.3, mouthOpen: 0.4, mouthCurve: 0.2, mouthW: 0.6 };
            return { eyeHappy: 1, eyeOpen: 0, mouthOpen: 1, mouthCurve: 0.9, mouthW: 1.35, tongue: 1, faceScale: 1.08, faceY: -Math.abs(wob(s, 2)) * 10, blush: 1 };
        },
    },
    finalLoss: {
        dur: 5, priority: 9,
        pose: (u, s) => ({
            eyeOpen: lerp(1, 0.5, easeIO(clamp(s / 1.5, 0, 1))), browL: -0.4, browR: -0.4,
            mouthCurve: -0.7, mouthW: 0.75, mouthOpen: 0.1 * bump(u), eyeY: 12 * easeIO(clamp(s / 1.5, 0, 1)),
            faceY: 8 * easeIO(clamp(s / 1.5, 0, 1)), tear: clamp((s - 1) / 1, 0, 1), lookY: 0.5,
        }),
    },

    // ── touch & motion ──
    tickle: {
        dur: 1.1, priority: 6,
        pose: (u, s) => ({ eyeHappy: 1, eyeOpen: 0, mouthCurve: 1, mouthOpen: 0.5 + Math.abs(wob(s, 7)) * 0.4, mouthW: 1.2, faceX: wob(s, 9) * 4, faceY: wob(s, 7) * 3, blush: 1, faceScale: 1.03 }),
    },
    hug: {
        dur: 2.6, priority: 6,
        pose: (u, s) => ({ heart: u < 0.1 ? u / 0.1 : u > 0.85 ? (1 - u) / 0.15 : 1, eyeOpen: 1.1, mouthCurve: 1, mouthOpen: 0.35, mouthW: 1.1, blush: 1, faceScale: 1 + Math.abs(wob(s, 1.2)) * 0.04 }),
    },
    lifted: {
        dur: 1.0, priority: 7,
        pose: (u, s) => ({ eyeOpen: 1.3, eyeH: 1.35, eyeW: 1.1, mouthOpen: 0.6, mouthCurve: 0, mouthW: 0.55, lookY: -0.4, faceY: 6 * (1 - u), browL: -0.15, browR: -0.15 }),
    },
    putDown: {
        dur: 1.6, priority: 7,
        pose: (u, s) => ({ eyeOpen: 1 - bump(u) * 0.7, eyeHappy: bump(u) * 0.6, mouthOpen: bump(u) * 0.5, mouthCurve: 0.5, mouthW: 0.9, sweat: bump(u), faceY: bump(u) * 5 }),
    },
    shake: {
        dur: 2.8, priority: 7,
        pose: (u, s) => ({ spiral: u < 0.1 ? u / 0.1 : u > 0.8 ? (1 - u) / 0.2 : 1, mouthWavy: 1, mouthCurve: -0.2, mouthW: 0.8, mouthOpen: 0.15, faceX: wob(s, 1.3) * 10 * (1 - u), faceY: wob(s, 1.7) * 6 * (1 - u), eyeY: wob(s, 1.3) * 4 }),
    },
    motion: {
        dur: 2.6, priority: 3,
        pose: (u, s, a) => ({ lookX: a.dir * (u < 0.12 ? easeO(u / 0.12) : u > 0.75 ? 1 - easeIO((u - 0.75) / 0.25) : 1) * 0.9, lookY: -0.15, eyeOpen: 1.05, mouthCurve: 0.7, mouthOpen: 0.2 * bump(u), eyeHappy: bump(u) * 0.3 }),
    },
    wake: {
        dur: 2.4, priority: 3,
        pose: (u, s) => ({ eyeOpen: easeIO(clamp(s / 0.9, 0, 1)) * (1 - bump(clamp((s - 1) / 0.3, 0, 1))), eyeY: 8 * (1 - easeIO(u)), mouthOpen: 0.4 * bump(clamp(s / 1.4, 0, 1)), mouthCurve: 0.2, mouthW: 0.7, zzz: 1 - u }),
    },
};

// ── info cards (what a tap shows) ────────────────────────────────────────────
export const CARDS = ['live', 'last', 'next', 'table'];
const CARD_SECONDS = 7;

const SV_DAYS = ['sön', 'mån', 'tis', 'ons', 'tor', 'fre', 'lör'];
const SV_MONTHS = ['jan', 'feb', 'mar', 'apr', 'maj', 'jun', 'jul', 'aug', 'sep', 'okt', 'nov', 'dec'];
const pad2 = n => String(n).padStart(2, '0');
const fmtClock = s => `${Math.floor(s / 60)}:${pad2(s % 60)}`;
const periodName = p => (p <= 3 ? `P${p}` : p === 4 ? 'OT' : 'STR');

function relDate(d, now) {
    const dayDiff = Math.round((startOfDay(d) - startOfDay(now)) / 86400000);
    if (dayDiff === 0) return 'idag';
    if (dayDiff === 1) return 'imorgon';
    if (dayDiff === -1) return 'igår';
    return `${SV_DAYS[d.getDay()]} ${d.getDate()} ${SV_MONTHS[d.getMonth()]}`;
}
function startOfDay(d) { const c = new Date(d); c.setHours(0, 0, 0, 0); return +c; }
function countdown(ms) {
    if (ms <= 0) return 'nu';
    const h = Math.floor(ms / 3600000), m = Math.floor((ms % 3600000) / 60000);
    if (h >= 48) return `om ${Math.round(h / 24)} dagar`;
    if (h >= 1) return `om ${h} h ${m} min`;
    return `om ${m} min`;
}

// ─────────────────────────────────────────────────────────────────────────────
export class Face {
    constructor() {
        this.t = 0;                       // engine seconds
        this.world = {
            now: new Date(),
            team: 'IFB',
            last: null,                   // { opp, home, us, them, when: Date, won, ot }
            next: null,                   // { opp, home, start: Date }
            table: null,                  // { pos, teams, points, played }
            live: null,                   // { opp, home, us, them, period, clock, state, pp: null|'us'|'them' }
            net: 'ok',                    // ok | boot | portal | connecting | nodata | updating
            updateProgress: 0,
            held: false,
            tilt: 0,
            sleepFrom: 23, sleepTo: 7,
            scoreStrip: true,
        };
        this.acts = [];                   // running acts, newest last
        this.particles = [];
        this.card = null;                 // { kind, t0 }
        this.goalFlash = null;            // { us, them, t0, dur, weight }
        this.awakeUntil = 0;              // motion keeps a sleeping face up a while
        this.nextBlink = 2;
        this.nextGlance = 4;
        this.mood = 'idle';
        this.pose = { ...NEUTRAL };
        this._listeners = [];
        this._cardIndex = -1;
        this._initLife();
    }

    onChange(fn) { this._listeners.push(fn); }
    _emit(kind, detail) { for (const fn of this._listeners) fn(kind, detail); }

    setWorld(patch) { Object.assign(this.world, patch); }

    // ── events in ──
    event(name, payload = {}) {
        const w = this.world;
        // Left alone for twenty minutes, and now somebody is here.
        const back = this.t - this.lastTouch > 1200 && !w.live;
        if (['tap', 'longPress', 'lift', 'motion'].includes(name)) this.lastTouch = this.t;
        switch (name) {
            case 'goalUs': {
                if (w.live && w.live.state === 'shootout') { this._kick(true, true); break; }
                const weight = clamp(payload.weight ?? 0.5, 0, 1);
                const dur = lerp(7, 22, weight) * (payload.speed ?? 1);
                this._startAct('goalUs', { ...payload, weight }, dur);
                this._burst(lerp(60, 160, weight), weight);
                this.goalFlash = { t0: this.t + 0.7, dur: dur - 0.7, weight, ...payload };
                break;
            }
            case 'goalThem': if (w.live && w.live.state === 'shootout') this._kick(false, true); else this._startAct('goalThem'); break;
            case 'penaltyUs': this._startAct('penaltyUs'); break;
            case 'penaltyThem': this._startAct('penaltyThem'); break;
            case 'shotUs': if (w.live && w.live.state === 'shootout') { this._kick(true, false); break; } this.pressure = clamp(this.pressure + 0.35, -1, 1); this._startAct('shotUs'); break;
            case 'shotThem': if (w.live && w.live.state === 'shootout') { this._kick(false, false); break; } this.pressure = clamp(this.pressure - 0.35, -1, 1); this._startAct('shotThem'); break;
            case 'faceoff': if (w.live && w.live.state === 'overtime') break;      // ÖVERTID! says it
                this._startAct('faceoff'); this._say('NEDSLÄPP!', 2.2); break;
            case 'periodEnd': this._startAct('periodEnd'); break;
            case 'finalWin': this._startAct('finalWin'); this._burst(180, 1); if (this.extra) this._say(this.extra === 'shootout' ? 'VINST PÅ STRAFFAR!' : 'VINST I ÖVERTID!', 9); break;
            case 'finalLoss': this._startAct('finalLoss'); if (this.extra) this._say('SÅ NÄRA!', 6); break;

            case 'tap':
                if (this.card) this._nextCard();                 // already reading: flip the page
                else { this._startAct('tickle'); this._nextCard(0.9); }   // giggle first, then the card
                break;
            case 'longPress':
                this.card = null;
                this._startAct('hug');
                break;
            case 'lift':
                w.held = true; this.card = null;
                this._startAct('lifted');
                break;
            case 'putDown':
                w.held = false;
                this._startAct('putDown');
                break;
            case 'shake': this._startAct('shake'); break;
            case 'motion': {
                const asleep = this._isAsleep();
                this.awakeUntil = this.t + 60;
                if (asleep) this._startAct('wake');
                else if (back) { this._startAct('hello'); this._say('HEJ!', 3.2); break; }
                this._startAct('motion', { dir: payload.dir ?? (Math.random() < 0.5 ? -1 : 1) });
                break;
            }
            case 'yawn': this._startAct('yawn'); break;
            // the face's own life (life.js)
            case 'walkonIn': this._startAct('walkonIn'); this._say('HÄR KOMMER LÖVEN!', 5.8); this._burst(90, 0.6); break;
            case 'hello': this._startAct('hello'); this._say('HEJ!', 3.2); break;
            case 'morning': this._startAct('morning'); this._say('GOD MORGON!', 6.6); break;
            case 'rankUp': this._startAct('rankUp'); this._say(w.table ? `UPPE PÅ PLATS ${w.table.pos}!` : 'UPPÅT!', 4.8); this._burst(40, 0.3); break;
            case 'rankDown': this._startAct('rankDown'); this._say(w.table ? `NERE PÅ PLATS ${w.table.pos}` : 'NEDÅT', 3.8); break;
            case 'penaltyKilled': this._startAct('penaltyKilled'); this._say('BRA KÄMPAT!', 3.2); break;
            case 'overtimeStart': this._startAct('overtimeStart'); this._say('ÖVERTID!', 5.6); break;
            case 'shootoutStart': this._startAct('shootoutStart'); this._say('STRAFFAR!', 5.6); break;
            case 'welcome': this._startAct('welcome'); this._say('HEJ!', 13.6); this._burst(140, 0.8); break;
            default:
                if (ACTS[name] && ACTS[name].priority === 1) this._startAct(name);      // a moment, asked for
                else console.warn('unknown event', name);
        }
        this._emit('event', { name, payload });
    }

    _startAct(name, args = {}, durOverride) {
        const def = ACTS[name];
        if (!def) return;
        // Something bigger running? Then this one is dropped. Otherwise it
        // replaces everything smaller or equal. Blinks and glances (priority 0)
        // layer on top of anything that isn't a big reaction.
        const top = this.acts.reduce((m, a) => Math.max(m, a.def.priority), 0);
        if (def.priority === 0) {
            if (top >= 5) return;
        } else {
            if (top > def.priority) return;
            this.acts = this.acts.filter(a => a.def.priority > def.priority);
        }
        this.acts.push({ name, def, args, t0: this.t, dur: durOverride ?? def.dur });
    }

    _nextCard(delay = 0) {
        const avail = CARDS.filter(k => this._cardAvailable(k));
        if (!avail.length) return;
        if (this.card) {
            const i = avail.indexOf(this.card.kind);
            if (i === avail.length - 1) { this.card = null; this._emit('card', null); return; }   // last card → back to the face
            this.card = { kind: avail[i + 1], t0: this.t };
        } else {
            this.card = { kind: avail[0], t0: this.t + delay };
        }
        this._emit('card', this.card.kind);
    }
    _cardAvailable(k) {
        const w = this.world;
        return k === 'live' ? !!w.live : k === 'last' ? !!w.last : k === 'next' ? !!w.next : !!w.table;
    }

    _isAsleep() {
        const w = this.world;
        if (w.live || w.held || w.net !== 'ok') return false;
        if (this.t < this.awakeUntil || this._staysUp()) return false;
        const h = w.now.getHours() + w.now.getMinutes() / 60;
        const inWindow = w.sleepFrom > w.sleepTo ? (h >= w.sleepFrom || h < w.sleepTo) : (h >= w.sleepFrom && h < w.sleepTo);
        if (!inWindow) return false;
        if (w.next && w.next.start - w.now < 30 * 60000 && w.next.start - w.now > -4 * 3600000) return false;
        return true;
    }

    // ── mood from world ──
    deriveMood() {
        const w = this.world, now = +w.now;
        if (w.net !== 'ok') return w.net;
        if (w.held) return 'held';
        const L = w.live;
        if (L) {
            const diff = L.us - L.them;
            switch (L.state) {
                case 'intermission': return 'intermission';
                case 'overtime': return 'overtime';
                case 'shootout': return 'shootout';
                case 'decided': return diff > 0 ? 'victory' : diff < 0 ? 'defeat' : 'intermission';
                default: break;
            }
            if (L.pp === 'us') return 'pp';
            if (L.pp === 'them') return 'pk';
            if (L.period === 3 && L.clock >= 12 * 60 && Math.abs(diff) <= 1) return 'tense';
            if (diff > 0) return 'leading';
            if (diff < 0) return 'trailing';
            return 'live';
        }
        if (w.next) {
            const ms = w.next.start - now;
            if (ms > -WALKON_AFTER_S * 1000 && ms <= WALKON_S * 1000) return 'walkon';
            if (ms > 0 && ms <= WARMUP_S * 1000) return 'warmup';
            if (startOfDay(w.next.start) === startOfDay(w.now) && ms > 0 && !this._isAsleep()) return 'matchday';
        }
        if (this._isAsleep()) return 'sleep';
        if (w.last) {
            const age = now - +w.last.when;
            if (w.last.won && age < 14 * 86400000) return 'proud';
            if (!w.last.won && age < 12 * 3600000) return 'gloomy';
        }
        const h = w.now.getHours();
        if (this._staysUp()) return 'idle';
        if (h >= 22 || h < 8) return 'drowsy';
        return 'idle';
    }

    // ── per-frame ──
    update(dt) {
        this.t += dt;
        const w = this.world;
        const mood = this.deriveMood();
        if (mood !== this.mood) { this.mood = mood; this._emit('mood', mood); }

        this._updateLife(dt);

        // autonomous life: blinks and glances when nothing bigger runs
        const asleep = mood === 'sleep';
        if (!asleep && this.t > this.nextBlink && !this.acts.some(a => a.name === 'hope')) {   // those eyes stay shut
            this._startAct(Math.random() < 0.15 ? 'doubleBlink' : 'blink');
            this.nextBlink = this.t + 2.2 + Math.random() * 4;
        }
        if (!asleep && !w.live && this.t > this.nextGlance && !this.acts.some(a => a.def.priority > 0)) {
            this._startAct('glance', { x: (Math.random() - 0.5) * 1.6, y: (Math.random() - 0.5) * 0.8 });
            this.nextGlance = this.t + 3 + Math.random() * 6;
        }
        if (mood === 'drowsy' && Math.random() < dt / 25) this._startAct('yawn');

        // compose pose: neutral ← mood ← acts (oldest to newest)
        const p = { ...NEUTRAL, ...MOODS[mood](this.t, w) };
        this.acts = this.acts.filter(a => this.t - a.t0 < a.dur);
        for (const a of this.acts) {
            const s = this.t - a.t0, u = s / a.dur;
            const ap = a.def.pose(u, s, a.args);
            // a big reaction takes the whole face: the mood's sweat, tears and zzz go
            if (a.def.priority >= 5) for (const key of ['sweat', 'tear', 'zzz', 'question']) if (!(key in ap)) ap[key] = 0;
            // soft in/out so acts don't snap (except blinks, which are the snap)
            const k = a.def.priority === 0 ? 1 : Math.min(1, s / 0.18, (a.dur - s) / 0.35);
            for (const key in ap) p[key] = lerp(p[key], ap[key], clamp(k, 0, 1));
        }
        this._lifePose(p);
        // tilt: gravity pulls the eyes
        if (w.tilt) { p.lookX = clamp(p.lookX + w.tilt * 0.8, -1, 1); p.faceX += w.tilt * 6; }
        this.pose = p;

        // particles
        for (const q of this.particles) {
            q.x += q.vx * dt; q.y += q.vy * dt; q.vy += (q.g ?? 260) * dt; q.rot += q.vr * dt; q.life -= dt;
        }
        this.particles = this.particles.filter(q => q.life > 0 && q.y < SIZE + 40);
        if (mood === 'victory' && Math.random() < dt * 6) this._spawn(1, 1, 0.4);

        if (this.card && this.t - this.card.t0 > CARD_SECONDS) { this.card = null; this._emit('card', null); }
        if (this.goalFlash && this.t > this.goalFlash.t0 + this.goalFlash.dur) this.goalFlash = null;
    }

    _burst(n, weight) { this._spawn(n, weight, 1); }
    _spawn(n, weight, speed) {
        for (let i = 0; i < n; i++) {
            const a = -Math.PI / 2 + (Math.random() - 0.5) * 2.4;
            const v = lerp(180, 420, Math.random()) * lerp(0.8, 1.3, weight) * speed;
            this.particles.push({
                x: SIZE / 2 + (Math.random() - 0.5) * 80, y: SIZE * 0.62,
                vx: Math.cos(a) * v, vy: Math.sin(a) * v, rot: Math.random() * 6.28, vr: (Math.random() - 0.5) * 12,
                w: 6 + Math.random() * 8, h: 10 + Math.random() * 10, life: 2.5 + Math.random() * 2,
                c: [COLORS.confetti1, COLORS.confetti2, COLORS.confetti3][Math.floor(Math.random() * 3)],
            });
        }
    }

    // ── drawing ──
    //  g is a CanvasRenderingContext2D already scaled so that the display is SIZE×SIZE.
    render(g) {
        const w = this.world, p = this.pose;
        g.save();
        g.fillStyle = COLORS.bg; g.fillRect(0, 0, SIZE, SIZE);
        g.beginPath(); g.arc(SIZE / 2, SIZE / 2, SIZE / 2, 0, 6.2832); g.clip();

        if (this.card && this.t >= this.card.t0) { this._drawCard(g, this.card); g.restore(); return; }
        const pen = new Pen(g);
        this._drawLifeBack(pen);
        // the score strip takes the bottom; lift the face a little to make room
        const strip = w.live && w.scoreStrip && w.net === 'ok' && !this.goalFlash;
        if (strip) g.translate(0, -14);

        // face transform
        g.translate(SIZE / 2 + p.faceX, SIZE / 2 + p.faceY);
        g.scale(p.faceScale, p.faceScale);
        g.translate(-SIZE / 2, -SIZE / 2);

        this._drawDecorations(g, p);
        this._drawEyes(g, p);
        this._drawMouth(g, p);
        this._drawHeadwear(pen);

        g.restore();
        g.save();
        g.beginPath(); g.arc(SIZE / 2, SIZE / 2, SIZE / 2, 0, 6.2832); g.clip();
        this._drawParticles(g);
        this._drawLifeTop(pen);
        if (this.goalFlash) this._drawGoalText(g, this.goalFlash);
        else if (w.live && w.scoreStrip && w.net === 'ok' && !this._stage()) this._drawScoreStrip(g, w.live);
        if (w.net === 'updating') this._drawProgressRing(g, w.updateProgress);
        if (w.net === 'portal') this._drawSystemText(g, 'SETUP', 'anslut till Hejaklack-Setup');
        if (w.net === 'portalretry') this._drawSystemText(g, 'WIFI SVARAR INTE', 'anslut till Hejaklack-Setup');
        if (w.net === 'nodata') this._drawSystemText(g, 'INGEN DATA', 'shl.se svarar inte');
        if (w.net === 'connecting') this._drawSystemText(g, 'ANSLUTER', 'wifi');
        g.restore();
    }

    _eyeGeometry(p) {
        const cx = SIZE / 2, cy = SIZE * 0.42 + p.eyeY + p.lookY * 18;
        const spread = 88 * p.eyeSpread + Math.abs(p.lookX) * 0;
        const w = 78 * p.eyeW, h = 96 * p.eyeH;
        const dx = p.lookX * 26;
        return [
            { x: cx - spread + dx, y: cy, w, h, brow: p.browL, side: -1 },
            { x: cx + spread + dx, y: cy, w, h, brow: p.browR, side: 1 },
        ];
    }

    _drawEyes(g, p) {
        const eyes = this._eyeGeometry(p);
        for (const e of eyes) {
            const open = clamp(p.eyeOpen, 0, 1.4);
            const special = Math.max(p.star, p.heart, p.spiral, p.cross);
            if (special < 1) {
                g.save();
                g.globalAlpha = 1 - special;
                const happy = e.side > 0 ? Math.max(p.eyeHappy, p.wink) : p.eyeHappy;
                if (happy > 0.01) {
                    // morph: the open eye flattens while the ∩ arc grows out of it
                    const k = clamp(happy, 0, 1);
                    if (k < 0.9) this._drawOpenEye(g, e, p, open * (1 - k), true);
                    this._drawHappyArc(g, e, k);
                } else {
                    this._drawOpenEye(g, e, p, open);
                }
                g.restore();
            }
            if (p.star > 0.01) this._drawStar(g, e.x, e.y, 46 * p.star, p.star);
            if (p.heart > 0.01) this._drawHeart(g, e.x, e.y, 44 * p.heart, p.heart);
            if (p.spiral > 0.01) this._drawSpiral(g, e.x, e.y, 40, p.spiral);
            if (p.cross > 0.01) this._drawCross(g, e.x, e.y, 34, p.cross);
        }
    }

    _drawOpenEye(g, e, p, open, noLine = false) {
        if (open <= 0.02) {
            if (noLine) return;
            // closed: a soft line
            g.fillStyle = COLORS.eye;
            roundRect(g, e.x - e.w / 2, e.y - 6, e.w, 12, 6); g.fill();
            return;
        }
        const h = e.h * open;
        g.save();
        // the eye shape
        g.beginPath();
        roundRect(g, e.x - e.w / 2, e.y - h / 2, e.w, h, Math.min(e.w, h) * 0.42);
        g.clip();
        g.fillStyle = COLORS.eye;
        g.fillRect(e.x - e.w, e.y - e.h, e.w * 2, e.h * 2);
        // upper lid tilt (brow): a black wedge rotated about the outer corner
        if (Math.abs(e.brow) > 0.005) {
            g.save();
            g.fillStyle = COLORS.bg;
            const pivotX = e.x - e.side * e.w / 2, pivotY = e.y - h / 2;
            g.translate(pivotX, pivotY);
            g.rotate(e.brow * e.side * -1);
            g.fillRect(-e.w * 2, -e.h * 2, e.w * 4, e.h * 2 + 2);
            g.restore();
        }
        // lower lid (squint)
        if (p.squint > 0.005) {
            g.fillStyle = COLORS.bg;
            const lid = h * 0.55 * p.squint;
            g.beginPath();
            g.ellipse(e.x, e.y + h / 2 + lid * 0.4, e.w * 0.9, lid, 0, 0, 6.2832);
            g.fill();
        }
        g.restore();
    }

    _drawHappyArc(g, e, k) {
        // the ∩ of the reference render: thick white stroke, rounded caps
        g.save();
        g.strokeStyle = COLORS.eye; g.lineCap = 'round'; g.lineWidth = 22 * k;
        g.globalAlpha = k;
        g.beginPath();
        g.arc(e.x, e.y + 16, e.w * 0.52, Math.PI * 1.12, Math.PI * 1.88);
        g.stroke();
        g.restore();
    }

    _drawStar(g, x, y, r, a) {
        g.save(); g.globalAlpha = a; g.fillStyle = COLORS.star;
        g.translate(x, y); g.rotate(wob(this.t, 0.5) * 0.25);
        g.beginPath();
        for (let i = 0; i < 10; i++) {
            const rr = i % 2 ? r * 0.45 : r, an = -Math.PI / 2 + i * Math.PI / 5;
            g.lineTo(Math.cos(an) * rr, Math.sin(an) * rr);
        }
        g.closePath(); g.fill(); g.restore();
    }
    _drawHeart(g, x, y, r, a) {
        g.save(); g.globalAlpha = a; g.fillStyle = COLORS.heart;
        const s = 1 + Math.abs(wob(this.t, 1.2)) * 0.12;
        g.translate(x, y + r * 0.1); g.scale(s, s);
        g.beginPath();
        g.moveTo(0, r * 0.9);
        g.bezierCurveTo(-r * 1.3, r * 0.1, -r * 0.7, -r * 0.9, 0, -r * 0.35);
        g.bezierCurveTo(r * 0.7, -r * 0.9, r * 1.3, r * 0.1, 0, r * 0.9);
        g.fill(); g.restore();
    }
    _drawSpiral(g, x, y, r, a) {
        g.save(); g.globalAlpha = a; g.strokeStyle = COLORS.eye; g.lineWidth = 9; g.lineCap = 'round';
        g.translate(x, y); g.rotate(this.t * 7);
        g.beginPath();
        for (let i = 0; i <= 60; i++) { const t = i / 60, an = t * Math.PI * 5, rr = r * t; g.lineTo(Math.cos(an) * rr, Math.sin(an) * rr); }
        g.stroke(); g.restore();
    }
    _drawCross(g, x, y, r, a) {
        g.save(); g.globalAlpha = a; g.strokeStyle = COLORS.eye; g.lineWidth = 16; g.lineCap = 'round';
        g.beginPath(); g.moveTo(x - r, y - r); g.lineTo(x + r, y + r); g.moveTo(x + r, y - r); g.lineTo(x - r, y + r); g.stroke();
        g.restore();
    }

    _drawMouth(g, p) {
        const cx = SIZE / 2 + p.mouthX + p.lookX * 10, cy = SIZE * 0.68 + p.mouthY + p.lookY * 8;
        const w = 110 * p.mouthW;
        const curve = p.mouthCurve;
        const open = clamp(p.mouthOpen, 0, 1);
        const depth = 34 * curve;                 // how far the centre sits below (smile) / above (frown) the corners
        const wavy = p.mouthWavy;
        const lw = 16;

        g.save();
        g.fillStyle = COLORS.mouth; g.strokeStyle = COLORS.mouth; g.lineWidth = lw; g.lineCap = 'round'; g.lineJoin = 'round';
        const lx = cx - w / 2, rx = cx + w / 2;
        const ly = cy - depth * 0.5, ry = ly;
        if (open < 0.03) {
            g.beginPath(); g.moveTo(lx, ly);
            if (wavy > 0.01) {
                const n = 8;
                for (let i = 1; i <= n; i++) {
                    const t = i / n, x = lerp(lx, rx, t);
                    const base = ly + depth * Math.sin(t * Math.PI);
                    g.lineTo(x, base + Math.sin(t * Math.PI * 4 + this.t * 14) * 5 * wavy);
                }
            } else {
                g.quadraticCurveTo(cx, ly + depth * 2, rx, ry);
            }
            g.stroke();
        } else {
            // open mouth: upper lip is the curve, lower lip hangs below it
            const h = 16 + 56 * open;
            const lowerBow = depth * 2 + h * (curve > 0 ? 0.9 : 0.6);
            g.beginPath();
            g.moveTo(lx, ly);
            g.quadraticCurveTo(cx, ly + depth * 1.6 + (curve < 0 ? -h * 0.2 : 0), rx, ry);
            g.quadraticCurveTo(cx, ly + lowerBow + h * 0.3, lx, ly);
            g.closePath();
            g.fill(); g.stroke();
            // inside
            if (open > 0.25) {
                g.save();
                g.clip();
                g.fillStyle = COLORS.mouthInside;
                const inset = 12;
                g.beginPath();
                g.moveTo(lx + inset, ly + 6);
                g.quadraticCurveTo(cx, ly + depth * 1.6 + inset, rx - inset, ry + 6);
                g.quadraticCurveTo(cx, ly + lowerBow + h * 0.3 - inset, lx + inset, ly + 6);
                g.fill();
                if (p.tongue > 0.05) {
                    g.fillStyle = COLORS.tongue;
                    g.beginPath();
                    g.ellipse(cx, ly + lowerBow * 0.75 + h * 0.1, w * 0.26, 22 * p.tongue, 0, 0, 6.2832);
                    g.fill();
                }
                g.restore();
            }
        }
        g.restore();
    }

    _drawDecorations(g, p) {
        const eyes = this._eyeGeometry(p);
        if (p.blush > 0.02) {
            g.save(); g.globalAlpha = 0.35 * p.blush; g.fillStyle = COLORS.blush;
            for (const e of eyes) { g.beginPath(); g.ellipse(e.x + e.side * 30, e.y + e.h * 0.66, 22, 8, 0, 0, 6.2832); g.fill(); }
            g.restore();
        }
        if (p.sweat > 0.02) {
            const e = eyes[1], k = (this.t * 0.6) % 1;
            g.save(); g.globalAlpha = p.sweat * (1 - k * 0.6); g.fillStyle = COLORS.eye;
            drop(g, e.x + e.w * 0.8, e.y - e.h * 0.55 + k * 60, 10 + k * 4); g.fill(); g.restore();
        }
        if (p.tear > 0.02) {
            g.save(); g.fillStyle = COLORS.eye;
            for (const e of eyes) {
                const k = ((this.t * 0.45) + (e.side > 0 ? 0.5 : 0)) % 1;
                g.globalAlpha = p.tear * (1 - k);
                drop(g, e.x + e.side * 10, e.y + e.h * 0.55 + k * 70, 9);
                g.fill();
            }
            g.restore();
        }
        if (p.zzz > 0.02) {
            g.save(); g.fillStyle = COLORS.accent; g.textAlign = 'center'; g.textBaseline = 'middle';
            for (let i = 0; i < 3; i++) {
                const k = ((this.t * 0.35) + i / 3) % 1;
                g.globalAlpha = p.zzz * bump(k);
                g.font = `700 ${26 + i * 10 + k * 10}px ${FONT_DISPLAY}`;
                g.fillText('z', SIZE * 0.72 + k * 40 + i * 6, SIZE * 0.30 - k * 90 - i * 8);
            }
            g.restore();
        }
        if (p.question > 0.02) {
            g.save(); g.globalAlpha = p.question; g.fillStyle = COLORS.accent; g.textAlign = 'center'; g.textBaseline = 'middle';
            g.font = `700 64px ${FONT_DISPLAY}`;
            g.fillText('?', SIZE * 0.78, SIZE * 0.24 + wob(this.t, 0.7) * 5);
            g.restore();
        }
    }

    _drawParticles(g) {
        for (const q of this.particles) {
            g.save(); g.translate(q.x, q.y); g.rotate(q.rot); g.globalAlpha = clamp(q.life, 0, 1);
            g.fillStyle = q.c; g.fillRect(-q.w / 2, -q.h / 2, q.w, q.h); g.restore();
        }
    }

    _drawGoalText(g, f) {
        const s = this.t - f.t0;
        if (s < 0) return;
        const w = this.world, L = w.live;
        const inK = easeO(clamp(s / 0.35, 0, 1));
        const outK = 1 - easeI(clamp((s - (f.dur - 0.6)) / 0.6, 0, 1));
        g.save();
        g.globalAlpha = inK * outK;
        g.textAlign = 'center'; g.textBaseline = 'middle';
        // "MÅL" banner swings at the top
        const n = Math.min(5, 2 + Math.round(f.weight * 3));
        // sudden death: that was the game
        const text = this.extra && s % 5 > 3 ? 'VI VANN!' : 'M' + 'Å'.repeat(n) + 'L!';
        g.save();
        g.translate(SIZE / 2, 76 - (1 - inK) * 60);
        g.rotate(wob(s, 1.3) * 0.08);
        g.scale(1 + Math.abs(wob(s, 2.6)) * 0.08, 1);
        g.font = `700 64px ${FONT_DISPLAY}`;
        g.fillStyle = COLORS.accent;
        g.fillText(text, 0, 0);
        g.restore();
        // the score at the bottom, with the goal we just scored
        if (L) {
            g.font = `700 34px ${FONT_DISPLAY}`;
            g.fillStyle = COLORS.text;
            const home = L.home ? w.team : L.opp, away = L.home ? L.opp : w.team;
            const hs = L.home ? L.us : L.them, as = L.home ? L.them : L.us;
            g.fillText(`${home} ${hs} – ${as} ${away}`, SIZE / 2, SIZE - 46);
        }
        g.restore();
    }

    _drawScoreStrip(g, L) {
        const w = this.world;
        g.save();
        g.textAlign = 'center'; g.textBaseline = 'middle';
        g.fillStyle = COLORS.text; g.font = `700 30px ${FONT_DISPLAY}`;
        const home = L.home ? w.team : L.opp, away = L.home ? L.opp : w.team;
        const hs = L.home ? L.us : L.them, as = L.home ? L.them : L.us;
        let status;
        if (L.state === 'intermission') status = 'PAUS';
        else if (L.state === 'decided') status = 'SLUT';
        else if (L.state === 'shootout') status = 'STRAFFAR';
        else status = `${periodName(L.period)} ${fmtClock(L.clock)}`;
        g.fillText(`${home} ${hs} – ${as} ${away}`, SIZE / 2, SIZE - 54);
        g.font = `500 18px ${FONT_TEXT}`; g.fillStyle = COLORS.dim;
        if (L.pp) { g.fillStyle = COLORS.accent; status += L.pp === 'us' ? '  ·  PP' : '  ·  BP'; }
        g.fillText(status, SIZE / 2, SIZE - 28);
        g.restore();
    }

    _drawProgressRing(g, k) {
        g.save();
        g.strokeStyle = COLORS.mouthInside; g.lineWidth = 10;
        g.beginPath(); g.arc(SIZE / 2, SIZE / 2, SIZE / 2 - 8, 0, 6.2832); g.stroke();
        g.strokeStyle = COLORS.accent; g.lineCap = 'round';
        g.beginPath(); g.arc(SIZE / 2, SIZE / 2, SIZE / 2 - 8, -Math.PI / 2, -Math.PI / 2 + 6.2832 * clamp(k, 0, 1)); g.stroke();
        this._drawSystemText(g, 'UPPDATERAR', `${Math.round(k * 100)} %`);
        g.restore();
    }
    _drawSystemText(g, big, small) {
        g.save(); g.textAlign = 'center'; g.textBaseline = 'middle';
        // high enough that "anslut till Hejaklack-Setup" fits the round edge
        g.fillStyle = COLORS.accent; g.font = `700 30px ${FONT_DISPLAY}`;
        g.fillText(big, SIZE / 2, SIZE - 74);
        g.fillStyle = COLORS.dim; g.font = `500 17px ${FONT_TEXT}`;
        g.fillText(small, SIZE / 2, SIZE - 46);
        g.restore();
    }

    // ── info cards ──
    _drawCard(g, card) {
        const w = this.world, s = this.t - card.t0;
        const inK = easeO(clamp(s / 0.3, 0, 1));
        g.save();
        g.translate(0, (1 - inK) * 40); g.globalAlpha = inK;
        g.textAlign = 'center'; g.textBaseline = 'middle';

        // small peeking eyes above the card keep it "the face talking"
        g.fillStyle = COLORS.eye;
        for (const dx of [-30, 30]) { roundRect(g, SIZE / 2 + dx - 11, 46, 22, 30, 10); g.fill(); }

        const label = (txt, y) => { g.fillStyle = COLORS.label; g.font = `600 20px ${FONT_TEXT}`; g.fillText(txt.toUpperCase(), SIZE / 2, y); };
        const marker = (y) => { g.fillStyle = COLORS.label; g.fillRect(SIZE / 2 - 20, y, 40, 5); };

        switch (card.kind) {
            case 'last': {
                const r = w.last;
                const home = r.home ? w.team : r.opp, away = r.home ? r.opp : w.team;
                const hs = r.home ? r.us : r.them, as = r.home ? r.them : r.us;
                label('Senast', 112); marker(130);
                g.fillStyle = COLORS.text; g.font = `700 34px ${FONT_DISPLAY}`;
                g.fillText(home, SIZE / 2 - 100, 190); g.fillText(away, SIZE / 2 + 100, 190);
                g.fillStyle = COLORS.accent; g.font = `700 96px ${FONT_DISPLAY}`;
                g.fillText(`${hs}–${as}`, SIZE / 2, 200);
                g.fillStyle = r.won ? COLORS.label : COLORS.dim; g.font = `700 30px ${FONT_DISPLAY}`;
                g.fillText((r.won ? 'VINST' : 'FÖRLUST') + (r.ot ? ' EFTER ' + (r.so ? 'STRAFFAR' : 'ÖVERTID') : ''), SIZE / 2, 268);
                g.fillStyle = COLORS.dim; g.font = `500 20px ${FONT_TEXT}`;
                g.fillText(relDate(r.when, w.now), SIZE / 2, 310);
                break;
            }
            case 'next': {
                const n = w.next;
                const home = n.home ? w.team : n.opp, away = n.home ? n.opp : w.team;
                label('Nästa match', 112); marker(130);
                g.fillStyle = COLORS.text; g.font = `700 56px ${FONT_DISPLAY}`;
                g.fillText(`${home} – ${away}`, SIZE / 2, 182);
                g.fillStyle = COLORS.accent; g.font = `700 40px ${FONT_DISPLAY}`;
                const d = n.start;
                g.fillText(`${relDate(d, w.now).toUpperCase()} ${pad2(d.getHours())}:${pad2(d.getMinutes())}`, SIZE / 2, 240);
                g.fillStyle = COLORS.dim; g.font = `500 20px ${FONT_TEXT}`;
                g.fillText(countdown(d - w.now) + (n.home ? '  ·  hemma' : '  ·  borta'), SIZE / 2, 290);
                break;
            }
            case 'table': {
                const t = w.table;
                label('Tabellen', 112); marker(130);
                g.font = `700 120px ${FONT_DISPLAY}`;
                const numW = g.measureText(`${t.pos}`).width;
                g.font = `700 34px ${FONT_DISPLAY}`;
                const suffix = t.pos === 1 || t.pos === 2 ? ':A' : ':E';
                const sufW = g.measureText(suffix).width;
                const x0 = SIZE / 2 - (numW + 6 + sufW) / 2;
                g.textAlign = 'left';
                g.fillStyle = COLORS.accent; g.font = `700 120px ${FONT_DISPLAY}`;
                g.fillText(`${t.pos}`, x0, 205);
                g.fillStyle = COLORS.text; g.font = `700 34px ${FONT_DISPLAY}`;
                g.fillText(suffix, x0 + numW + 6, 225);
                g.textAlign = 'center';
                g.fillStyle = COLORS.text; g.font = `700 30px ${FONT_DISPLAY}`;
                g.fillText(`${t.points} POÄNG`, SIZE / 2, 278);
                g.fillStyle = COLORS.dim; g.font = `500 20px ${FONT_TEXT}`;
                g.fillText(`${t.played} matcher  ·  ${t.teams} lag`, SIZE / 2, 312);
                break;
            }
            case 'live': {
                const L = w.live;
                const home = L.home ? w.team : L.opp, away = L.home ? L.opp : w.team;
                const hs = L.home ? L.us : L.them, as = L.home ? L.them : L.us;
                g.fillStyle = COLORS.red; g.font = `700 20px ${FONT_TEXT}`;
                g.fillText(L.state === 'decided' ? 'SLUTRESULTAT' : '● LIVE', SIZE / 2, 112); marker(130);
                g.fillStyle = COLORS.text; g.font = `700 34px ${FONT_DISPLAY}`;
                g.fillText(home, SIZE / 2 - 100, 190); g.fillText(away, SIZE / 2 + 100, 190);
                g.fillStyle = COLORS.accent; g.font = `700 96px ${FONT_DISPLAY}`;
                g.fillText(`${hs}–${as}`, SIZE / 2, 200);
                g.fillStyle = COLORS.text; g.font = `700 30px ${FONT_DISPLAY}`;
                const st = L.state === 'intermission' ? `PAUS EFTER ${periodName(L.period)}` : L.state === 'decided' ? 'MATCHEN SLUT' : L.state === 'shootout' ? 'STRAFFAR' : `${periodName(L.period)}  ${fmtClock(L.clock)}`;
                g.fillText(st, SIZE / 2, 268);
                if (L.pp) { g.fillStyle = COLORS.label; g.font = `600 20px ${FONT_TEXT}`; g.fillText(L.pp === 'us' ? 'POWERPLAY' : 'BOXPLAY', SIZE / 2, 310); }
                break;
            }
        }
        // page dots
        const avail = CARDS.filter(k => this._cardAvailable(k));
        avail.forEach((k, i) => {
            g.fillStyle = k === card.kind ? COLORS.accent : COLORS.dim;
            g.beginPath(); g.arc(SIZE / 2 + (i - (avail.length - 1) / 2) * 18, SIZE - 46, 4, 0, 6.2832); g.fill();
        });
        g.restore();
    }
}

Object.assign(Face.prototype, lifeMethods);

// ── primitives ───────────────────────────────────────────────────────────────
function roundRect(g, x, y, w, h, r) {
    r = Math.min(r, w / 2, h / 2);
    g.beginPath();
    g.moveTo(x + r, y);
    g.arcTo(x + w, y, x + w, y + h, r);
    g.arcTo(x + w, y + h, x, y + h, r);
    g.arcTo(x, y + h, x, y, r);
    g.arcTo(x, y, x + w, y, r);
    g.closePath();
}
function drop(g, x, y, r) {
    g.beginPath();
    g.moveTo(x, y - r * 1.6);
    g.bezierCurveTo(x + r, y - r * 0.2, x + r, y + r * 0.6, x, y + r * 0.6);
    g.bezierCurveTo(x - r, y + r * 0.6, x - r, y - r * 0.2, x, y - r * 1.6);
    g.closePath();
}

export const MOOD_LABELS = {
    idle: 'Vardag', sleep: 'Sover', drowsy: 'Sömnig', proud: 'Vann senast', gloomy: 'Förlorade senast',
    matchday: 'Matchdag', warmup: 'Uppvärmning', walkon: 'Intåg', live: 'Match pågår', leading: 'Leder', trailing: 'Ligger under',
    tense: 'Slutspurt', pp: 'Powerplay', pk: 'Boxplay', intermission: 'Paus', overtime: 'Övertid',
    shootout: 'Straffar', victory: 'Segerdans', defeat: 'Förlust', held: 'Upplyft',
    boot: 'Startar', portal: 'Setup', portalretry: 'WiFi svarar inte', connecting: 'Ansluter', nodata: 'Ingen data', updating: 'Uppdaterar',
};
