#include "face_internal.h"
#include <string.h>
#include <stdio.h>

// ─────────────────────────────────────────────────────────────────────────────
//  Port of ../face/js/life.js: what the face does because Hejaklack loves
//  Björklöven. Section order, names and numbers follow the JS; change them
//  there first, where they can be seen.
// ─────────────────────────────────────────────────────────────────────────────

static constexpr float C = 206, TAU = 6.2831853f;
static constexpr uint32_t ICE = 0x9EC5FF, SNOW = 0xFFFFFF, RED_HAT = 0xC8202C, PUCK = 0x3A3F42, PUCK_TOP = 0x5C6468, PUCK_LIT = 0xA9B4BA,
                          AURORA = 0x3FD6A0;
static constexpr float PAUSE_S = 17 * 60, PAUSE_OT_S = 90;

static inline float frac(float v) { return v - floorf(v); }
static inline float hash(int i) { return frac(sinf(i * 12.9898f + 4.1f) * 43758.547f); }
static inline float ramp(float s, float a, float b) { return clampf((s - a) / (b - a), 0, 1); }

// ── Pen ─────────────────────────────────────────────────────────────────────
struct Pen {
    Raster &r;
    void circle(float x, float y, float rad, uint32_t c, float a = 1) { r.beginShape(); r.circle(x, y, rad); r.endShape(c, a); }
    void ellipse(float x, float y, float rx, float ry, uint32_t c, float a = 1) { r.beginShape(); r.ellipse(x, y, rx, ry); r.endShape(c, a); }
    void rrect(float x, float y, float w, float h, float rad, uint32_t c, float a = 1) { r.beginShape(); r.rrect(x, y, w, h, rad); r.endShape(c, a); }
    void poly(const Vec *p, int n, uint32_t c, float a = 1) { r.beginShape(); r.polygon(p, n); r.endShape(c, a); }
    void line(const Vec *p, int n, float w, uint32_t c, float a = 1) { r.beginShape(); r.polyline(p, n, w); r.endShape(c, a); }
    void line(Vec p, Vec q, float w, uint32_t c, float a = 1) { const Vec v[2] = {p, q}; line(v, 2, w, c, a); }
    void line(Vec p, Vec q, Vec s, float w, uint32_t c, float a = 1) { const Vec v[3] = {p, q, s}; line(v, 3, w, c, a); }
    void arc(float x, float y, float rad, float a0, float a1, float w, uint32_t c, float a = 1) { r.beginShape(); r.arc(x, y, rad, a0, a1, w); r.endShape(c, a); }
    void glow(float x, float y, float R, float W, uint32_t c, float a) { r.glow(x, y, R, W, c, a); }
    void text(FontId f, const char *s, float x, float y, uint32_t c, float a = 1) { r.text(f, s, x, y, Align::Center, c, a); }
    float width(FontId f, const char *s) { return r.textWidth(f, s); }
};

// ── small drawings ──────────────────────────────────────────────────────────
static void leaf(Pen &pen, float x, float y, float r, float rot, uint32_t c, uint32_t vein, float a = 1) {
    const float co = cosf(rot), si = sinf(rot);
    auto at = [&](float px, float py) { return Vec{x + px * co - py * si, y + px * si + py * co}; };
    constexpr int N2 = 14;
    Vec pts[2 * N2 + 2];
    int n = 0;
    pts[n++] = at(0, -r);
    for (int side = 1; side >= -1; side -= 2)
        for (int i = 1; i < N2; i++) {
            const float k = side > 0 ? (float)i / N2 : 1 - (float)i / N2;
            const float w = sinf(KPI * powf(k, 0.72f)) * 0.62f * (i % 2 ? 1 : 0.86f);
            pts[n++] = at(side * w * r, mix(-r, r * 0.8f, k));
            if (side > 0 && i == N2 - 1) pts[n++] = at(0, r * 0.8f);
        }
    pen.poly(pts, n, c, a);
    pen.line(at(0, -r * 0.6f), at(0, r * 1.25f), r * 0.09f, vein, a);
    for (float k : {-0.25f, 0.1f, 0.42f})
        for (float sd : {-1.0f, 1.0f}) pen.line(at(0, r * k), at(sd * r * 0.34f, r * (k - 0.26f)), r * 0.06f, vein, a);
}
static void heart(Pen &pen, float x, float y, float r, uint32_t c, float a = 1) {
    Vec pts[24];
    for (int i = 0; i < 24; i++) {
        const float t = i / 24.0f * TAU, s = sinf(t);
        pts[i] = {x + r * s * s * s, y - r * (0.8125f * cosf(t) - 0.3125f * cosf(2 * t) - 0.125f * cosf(3 * t) - 0.0625f * cosf(4 * t))};
    }
    pen.poly(pts, 24, c, a);
}
static void flake(Pen &pen, float x, float y, float r, float rot, float a = 1) {
    for (int i = 0; i < 3; i++) {
        const float an = rot + i * KPI / 3, dx = cosf(an) * r, dy = sinf(an) * r;
        pen.line(Vec{x - dx, y - dy}, Vec{x + dx, y + dy}, r * 0.22f, SNOW, a);
    }
}
static void note(Pen &pen, float x, float y, float r, uint32_t c, float a) {
    pen.ellipse(x, y, r, r * 0.78f, c, a);
    pen.line(Vec{x + r * 0.8f, y - 2}, Vec{x + r * 0.8f, y - r * 3.2f}, Vec{x + r * 1.9f, y - r * 2.5f}, r * 0.42f, c, a);
}
static void puck(Pen &pen, float x, float y, float k = 1) {
    pen.ellipse(x, y + 9 * k, 31 * k, 10 * k, PUCK);
    pen.rrect(x - 31 * k, y - 7 * k, 62 * k, 16 * k, 2, PUCK);
    pen.ellipse(x, y - 7 * k, 31 * k, 10 * k, PUCK_TOP);
}
static void trophy(Pen &pen, const Colors &col, float x, float y, float k, float a = 1) {
    const uint32_t g = col.accent;
    pen.arc(x - 27 * k, y - 16 * k, 15 * k, KPI * 0.45f, KPI * 1.6f, 7 * k, g, a);
    pen.arc(x + 27 * k, y - 16 * k, 15 * k, KPI * 1.4f, KPI * 2.55f, 7 * k, g, a);
    Vec pts[20];
    int n = 0;
    pts[n++] = {x - 31 * k, y - 38 * k};
    pts[n++] = {x + 31 * k, y - 38 * k};
    for (int i = 0; i <= 8; i++) { const float t = i / 8.0f * KPI / 2; pts[n++] = {x + 31 * k * cosf(t), y - 20 * k + 32 * k * sinf(t)}; }
    for (int i = 8; i >= 0; i--) { const float t = i / 8.0f * KPI / 2; pts[n++] = {x - 31 * k * cosf(t), y - 20 * k + 32 * k * sinf(t)}; }
    pen.poly(pts, n, g, a);
    pen.rrect(x - 5 * k, y + 8 * k, 10 * k, 18 * k, 2, g, a);
    pen.rrect(x - 24 * k, y + 24 * k, 48 * k, 11 * k, 3, g, a);
    pen.line(Vec{x - 18 * k, y - 29 * k}, Vec{x - 15 * k, y - 11 * k}, 5 * k, SNOW, a * 0.7f);
}
// One player skating: helmet, green jersey with gold stripes, stick. dir −1 skates left.
static void skater(Pen &pen, const Colors &col, float x, float y, float k, float stride, float dir, uint32_t jersey, uint32_t trim) {
    const float d = k * dir;
    const float b = fabsf(sinf(stride)) * -4 * k, sw = sinf(stride) * 9 * k;
    pen.line(Vec{x - 2 * d, y + 20 * k + b}, Vec{x - 8 * d - sw, y + 40 * k}, 8 * k, col.text);
    pen.line(Vec{x + 4 * d, y + 20 * k + b}, Vec{x + 8 * d + sw, y + 40 * k}, 8 * k, col.text);
    pen.rrect(x - 15 * k, y - 8 * k + b, 31 * k, 33 * k, 10 * k, jersey);
    pen.rrect(x - 15 * k, y + 9 * k + b, 31 * k, 6 * k, 0, trim);
    pen.line(Vec{x + 9 * d, y + 3 * k + b}, Vec{x + 24 * d, y + 14 * k + b}, 8 * k, jersey);
    pen.line(Vec{x + 20 * d, y + 2 * k + b}, Vec{x + 38 * d, y + 40 * k}, Vec{x + 48 * d, y + 40 * k}, 3.4f * k, trim);
    pen.circle(x + 5 * d, y - 18 * k + b, 11 * k, col.text);
    pen.rrect(x + 5 * k + (dir < 0 ? -22 * k : 0), y - 20 * k + b, 12 * k, 6 * k, 2, col.mouthInside);
}
static void skater(Pen &pen, const Colors &col, float x, float y, float k, float stride) {
    skater(pen, col, x, y, k, stride, 1, col.label, col.accent);
}
// A mitten, thumb on the inside: side −1 is the left one.
static void mitten(Pen &pen, const Colors &col, float x, float y, float k, float side) {
    pen.ellipse(x - side * 31 * k, y + 8 * k, 14 * k, 21 * k, col.label);
    pen.rrect(x - 32 * k, y - 48 * k, 64 * k, 84 * k, 30 * k, col.label);
    pen.rrect(x - 29 * k, y + 30 * k, 58 * k, 24 * k, 8 * k, col.accent);
}
// One against one: the skater, the puck, the goalie and the net. The shot goes
// 1.7 s in. Our player shoots to the right, theirs to the left.
static float kickX(float s) { return mix(-150, 2, easeIO(clampf(s / 1.6f, 0, 1))); }
static Vec kickPuck(float s, bool goal) {
    if (s < 1.7f) return {kickX(s) + 46 + wob(s, 2.2f) * 5, 376};
    if (s < 2) return {mix(48, goal ? 124 : 92, (s - 1.7f) / 0.3f), mix(376, goal ? 322 : 350, (s - 1.7f) / 0.3f)};
    if (goal) return {124, fminf(374, 322 + 150 * (s - 2) * (s - 2))};
    return {mix(92, 20, easeO(clampf((s - 2) / 0.7f, 0, 1))), mix(350, 378, clampf((s - 2) / 0.4f, 0, 1))};
}
static void kick(Pen &pen, const Colors &col, float s, bool us, bool goal, float a) {
    const float d = us ? 1 : -1;
    auto X = [&](float v) { return C + d * v; };
    const Vec q = kickPuck(s, goal);
    const uint32_t ours = col.label, gold = col.accent;
    pen.line(Vec{60, 382}, Vec{352, 382}, 3, col.dim, 0.5f * a);
    for (int i = 0; i < 4; i++) pen.line(Vec{X(106 + i * 11), 308}, Vec{X(106 + i * 11), 380}, 1.6f, col.dim, 0.7f * a);
    for (int i = 0; i < 4; i++) pen.line(Vec{X(104), 322.0f + i * 16}, Vec{X(144), 322.0f + i * 16}, 1.6f, col.dim, 0.7f * a);
    if (goal && s > 2) pen.glow(X(124), 340, 0, 80, us ? gold : ICE, 0.7f * a * fabsf(wob(s, 1.5f)));
    const Vec frame[4] = {{X(100), 380}, {X(100), 306}, {X(146), 306}, {X(146), 380}};
    pen.line(frame, 4, 5, col.text, a);
    // the goalie reaches: the right way on a save, down and too late on a goal
    const float r = clampf((s - 1.75f) / 0.25f, 0, 1), gx = X(88 + (goal ? -10 : 0) * r), gy = 346 + (goal ? 14 : -3) * r;
    const uint32_t gj = us ? ICE : ours, gt = us ? col.text : gold;
    pen.line(Vec{gx, gy}, Vec{gx - d * 20, gy + (goal ? 14 : -14) * r}, 9, gj, a);
    pen.rrect(gx - 14, gy - 12, 28, 30, 9, gj, a);
    pen.rrect(gx - 16, gy + 14, 14, 376 - gy - 6, 4, gt, a);
    pen.rrect(gx + 2, gy + 14, 14, 376 - gy - 6, 4, gt, a);
    pen.circle(gx, gy - 21, 11, col.text, a);
    skater(pen, col, X(kickX(s)), 340, 0.95f, s < 1.6f ? s * 9 : 1, d, us ? ours : ICE, us ? gold : col.text);
    pen.ellipse(X(q.x), q.y, 9, 5, s > 1.7f && s < 2.1f ? col.text : PUCK_LIT, a);
}

// ── acts ────────────────────────────────────────────────────────────────────
static float puckX(float s) {
    return s < 1.5f ? mix(-40, 322, easeO(s / 1.5f)) : s < 3.1f ? mix(322, 92, easeIO((s - 1.5f) / 1.6f))
         : s < 4.3f ? mix(92, C, easeO((s - 3.1f) / 1.2f)) : s < 5.0f ? C : mix(C, 560, easeI(clampf((s - 5.0f) / 0.45f, 0, 1)));
}
struct Spot { float x, y, rot; };
static Spot leafAt(float s) {
    const float p = clampf(s / 3.8f, 0, 1);
    if (s < 3.8f) return {C + sinf(p * 9) * 78 * (1 - p), mix(-40, 158, p), sinf(p * 9 + 1) * 0.8f * (1 - p) + 0.15f};
    if (s < 5.3f) return {C, 158, 0.15f + wob(s, 0.8f) * 0.04f};
    const float q = (s - 5.3f) / 1.2f;
    return {C + 120 * q * q, 158 - 230 * q, 0.15f + q * 7};
}
static Spot bigFlake(float s) {
    const float p = clampf((s - 0.6f) / 3.2f, 0, 1);
    return {C + sinf(p * 8) * 60 * (1 - p), mix(-20, 300, p), 0};
}
static float mugY(float s) {
    return s < 1.2f ? mix(470, 348, easeO(s / 1.2f)) : s < 2.8f ? 348 : s < 3.5f ? mix(348, 290, easeIO((s - 2.8f) / 0.7f))
         : s < 5.0f ? 290 : s < 5.7f ? mix(290, 348, easeIO((s - 5.0f) / 0.7f)) : s < 7.3f ? 348
         : mix(348, 480, easeI(clampf((s - 7.3f) / 1.1f, 0, 1)));
}

// How far the mittens part, 0 … 1
static float lookPeek(float s) { return fmaxf(bump((s - 1.9f) / 1.1f), ramp(s, 3.9f, 4.2f) * (1 - ramp(s, 5.0f, 5.3f))); }
// Watching a penalty: the eyes stay on the puck.
static Pose kickPose(float s, bool us, bool goal) {
    const float d = us ? 1 : -1, after = ramp(s, 2.05f, 2.35f);
    const Vec q = kickPuck(s, goal);
    Pose p = Pose::partial();
    p.lookX = clampf(d * q.x / 130, -1, 1); p.lookY = 0.55f; p.eyeOpen = 1.15f; p.eyeH = 1.1f; p.mouthW = 0.6f; p.mouthCurve = 0;
    p.mouthOpen = 0.15f + 0.35f * bump((s - 1.6f) / 0.6f); p.sweat = 1 - after; p.faceScale = 0.74f; p.faceY = -22;
    if (us && goal) {
        p.star = after; p.mouthOpen = mix(p.mouthOpen, 1, after); p.mouthCurve = 0.95f * after; p.mouthW = mix(0.6f, 1.2f, after);
        p.tongue = after; p.blush = after; p.faceY = -2 - 12 * fabsf(wob(s, 1.7f)) * after;
        return p;
    }
    if (!us && !goal) { p.eyeHappy = after; p.mouthCurve = 0.9f * after; p.mouthW = mix(0.6f, 1.1f, after); p.blush = after; return p; }     // phew
    const float chin = us || !goal ? 0 : ramp(s, 3.9f, 4.5f);     // it isn't over: chin up
    p.lookX *= 1 - after; p.eyeOpen = mix(1.15f, mix(0.65f, 1, chin), after);
    p.browL = p.browR = mix(0, mix(-0.3f, 0.25f, chin), after);
    p.mouthCurve = mix(0, mix(-0.5f, 0.35f, chin), after); p.mouthW = mix(0.6f, 0.85f, after);
    return p;
}

Pose lifeActPose(uint8_t id, float u, float s) {
    Pose p = Pose::partial();
    switch (id) {
        // ── moments between games ──
        case A_SMILE: {
            const float k = hold(u, 0.2f, 0.8f);
            p.lookX = 0; p.lookY = 0; p.eyeHappy = k; p.mouthCurve = mix(0.45f, 1, k); p.mouthOpen = 0.28f * k;
            p.mouthW = 1 + 0.15f * k; p.blush = k; p.faceScale = 1 + 0.04f * k; p.faceY = wob(s, 0.5f) * 2 * k;
            break;
        }
        case A_WINK: {
            const float k = hold(u, 0.18f, 0.75f);
            p.lookX = 0; p.lookY = 0; p.wink = k; p.mouthCurve = 0.95f; p.mouthOpen = 0.15f * k; p.mouthX = 7 * k;
            p.faceX = 5 * k; p.blush = 0.6f * k;
            break;
        }
        case A_PUCK: {
            const float x = puckX(s), away = ramp(s, 5.0f, 5.3f), nod = bump((s - 4.7f) / 0.5f);
            p.lookX = clampf((x - C) / 130, -1, 1) * (1 - 0.3f * away); p.lookY = mix(0.75f, 0.1f, away); p.faceY = -10 + 16 * nod;
            p.eyeOpen = 1.05f; p.eyeH = 1.05f; p.eyeHappy = ramp(s, 5.5f, 5.8f);
            p.mouthCurve = mix(0.35f, 1, away); p.mouthOpen = 0.12f + 0.5f * away; p.blush = away;
            break;
        }
        case A_LEAF: {
            const Spot q = leafAt(s);
            const float on = ramp(s, 3.6f, 3.9f) * (1 - ramp(s, 5.2f, 5.4f)), puff = bump((s - 5.0f) / 0.7f), after = ramp(s, 6.0f, 6.3f);
            p.lookX = clampf((q.x - C) / 110, -1, 1) * (1 - after); p.lookY = clampf((q.y - 190) / 130, -1, 0.15f) * (1 - after);
            p.eyeSpread = 1 + 0.06f * on; p.squint = 0.15f * on; p.browL = p.browR = -0.12f * on;
            p.mouthW = mix(1, 0.45f, fmaxf(on, puff)); p.mouthOpen = 0.1f + 0.3f * puff; p.mouthCurve = mix(0.5f, 1, after) * (1 - 0.7f * on);
            p.eyeHappy = after; p.blush = fmaxf(after, on * 0.5f);
            break;
        }
        case A_SNOW: {
            const Spot q = bigFlake(s);
            const float open = ramp(s, 2.2f, 2.8f) * (1 - ramp(s, 3.75f, 3.95f)), yum = ramp(s, 4.1f, 4.4f);
            p.lookX = clampf((q.x - C) / 110, -1, 1) * (1 - yum); p.lookY = clampf((q.y - 190) / 130, -1, 0.7f) * (1 - yum);
            p.mouthOpen = 0.95f * open + 0.1f * yum; p.tongue = open; p.mouthCurve = mix(0.5f, 0.95f, yum); p.mouthW = 1 - 0.1f * yum;
            p.mouthX = wob(s, 1.6f) * 4 * yum; p.eyeHappy = yum; p.blush = yum;
            break;
        }
        case A_HUM: {
            const float k = hold(u, 0.1f, 0.88f);
            p.eyeHappy = 0.95f * k; p.mouthW = mix(1, 0.5f, k); p.mouthOpen = (0.2f + 0.16f * fabsf(wob(s, 1.1f))) * k; p.mouthCurve = 0.5f;
            p.faceX = wob(s, 0.55f) * 12 * k; p.faceY = -fabsf(wob(s, 1.1f)) * 5 * k; p.blush = 0.5f * k; p.lookX = 0; p.lookY = 0;
            break;
        }
        case A_FIKA: {
            const float sip = ramp(s, 3.0f, 3.5f) * (1 - ramp(s, 5.0f, 5.5f)), ah = ramp(s, 5.5f, 5.9f) * (1 - ramp(s, 8.0f, 8.5f)),
                        want = ramp(s, 0.5f, 1.2f) * (1 - ramp(s, 2.8f, 3.2f));
            p.lookX = 0; p.lookY = 0.55f * want; p.eyeHappy = fmaxf(sip, ah); p.mouthCurve = mix(0.6f, 1, ah); p.mouthOpen = 0.1f + 0.4f * ah;
            p.mouthW = 1 - 0.3f * sip; p.blush = fmaxf(ah, want * 0.4f); p.faceY = -18 + 8 * sip; p.faceScale = 0.94f;
            break;
        }
        case A_DREAM: {
            const float k = hold(u, 0.1f, 0.9f), y = ramp(s, 1.2f, 1.6f) * k;
            p.lookX = 0.25f * k; p.lookY = -0.9f * k; p.squint = 0; p.faceScale = 1 - 0.2f * k; p.faceY = 42 * k; p.mouthCurve = 0.9f;
            p.mouthOpen = 0.25f * y; p.blush = 0.8f * y; p.eyeH = 1.05f;
            break;
        }
        case A_PEEK: {
            const float y = s < 0.7f ? 330 * easeI(s / 0.7f) : s < 1.5f ? 330 : s < 2.1f ? mix(330, 176, easeO((s - 1.5f) / 0.6f))
                          : s < 3.4f ? 176 : mix(176, 0, easeO(clampf((s - 3.4f) / 0.35f, 0, 1)));
            const float out = ramp(s, 3.4f, 3.7f);
            p.faceY = y - 14 * bump((s - 3.6f) / 0.5f); p.lookX = s > 2.1f && s < 3.4f ? wob(s - 2.1f, 0.77f) * 0.9f : 0; p.lookY = 0;
            p.eyeOpen = 1.1f; p.eyeHappy = out; p.mouthOpen = 0.7f * out; p.mouthCurve = 0.95f; p.tongue = 0.7f * out; p.blush = out;
            break;
        }
        case A_SCARF: {
            const float k = hold(u, 0.12f, 0.88f);
            p.lookX = 0; p.lookY = 0; p.faceY = (-30 - fabsf(wob(s, 1.0f)) * 7) * k; p.faceScale = 1 - 0.06f * k; p.eyeHappy = 0.95f * k;
            p.mouthOpen = (0.35f + 0.5f * fabsf(wob(s, 1.0f))) * k; p.mouthCurve = 0.8f; p.mouthW = 1.1f; p.blush = k; p.tongue = 0.4f * k;
            break;
        }
        case A_CUP: {
            const float k = hold(u, 0.12f, 0.9f), st = ramp(s, 1.6f, 2.0f) * k;
            p.lookX = 0; p.lookY = 0.5f * (1 - st); p.faceScale = 1 - 0.24f * k; p.faceY = -20 * k - fabsf(wob(s, 0.8f)) * 4 * k;
            p.star = st; p.mouthOpen = 0.25f + 0.5f * st; p.mouthCurve = 0.95f; p.blush = k;
            break;
        }
        case A_RETELL: {
            const float k = hold(u, 0.1f, 0.88f);
            p.lookX = wob(s, 0.3f) * 0.3f; p.lookY = 0; p.faceScale = 1 - 0.22f * k; p.faceY = (-24 - fabsf(wob(s, 1.3f)) * 6) * k;
            p.eyeHappy = ramp(s, 2.6f, 2.9f) * k; p.eyeOpen = 1.1f; p.mouthOpen = (0.2f + 0.45f * fabsf(wob(s, 1.9f))) * k; p.mouthCurve = 0.95f; p.blush = k;
            break;
        }
        case A_LOVE: {
            const float k = hold(u, 0.12f, 0.88f);
            p.lookX = 0; p.lookY = 0; p.heart = k; p.faceScale = 1 - 0.14f * k + 0.03f * fabsf(wob(s, 0.6f)) * k; p.faceY = -18 * k;
            p.mouthCurve = 1; p.mouthOpen = 0.3f * k; p.blush = k;
            break;
        }
        // ── the day ──
        case A_MORNING: {
            const float open = easeIO(clampf(s / 1.6f, 0, 1)), stretch = bump((s - 1.4f) / 1.8f), glad = ramp(s, 3.3f, 3.7f);
            p.zzz = 0; p.eyeOpen = open * (1 - 0.9f * stretch); p.eyeY = 8 * (1 - open); p.mouthOpen = 0.85f * stretch + 0.25f * glad;
            p.mouthCurve = mix(0.2f, 0.95f, glad); p.mouthW = 1 - 0.2f * stretch; p.faceY = 4 - 8 * stretch; p.faceScale = 0.94f;
            p.eyeHappy = glad; p.blush = glad;
            break;
        }
        case A_HELLO: {
            const float glad = ramp(s, 0.5f, 0.75f);
            p.lookX = 0; p.lookY = 0; p.zzz = 0; p.eyeOpen = 1.25f; p.eyeH = 1.15f; p.eyeHappy = glad; p.mouthOpen = 0.3f + 0.45f * glad;
            p.mouthCurve = mix(0.2f, 1, glad); p.mouthW = mix(0.7f, 1.2f, glad); p.tongue = 0.6f * glad; p.blush = glad;
            p.faceY = 12 - fabsf(wob(s, 1.5f)) * 12 * glad;
            break;
        }
        // ── towards puck drop ──
        case A_HOP: {
            const float k = hold(u, 0.1f, 0.85f);
            p.lookX = 0; p.lookY = 0; p.eyeHappy = k; p.mouthOpen = 0.7f * k; p.mouthCurve = 0.95f; p.mouthW = 1.15f; p.tongue = 0.5f * k; p.blush = k;
            p.faceScale = 1 - 0.08f * k; p.faceY = 20 * k - fabsf(wob(s, 1.4f)) * 14 * k;
            break;
        }
        case A_WALKON_IN:
            if (s < 0.5f) { p.eyeOpen = 1.3f; p.eyeH = 1.25f; p.mouthOpen = 0.4f; p.mouthCurve = 0.1f; p.mouthW = 0.6f; break; }
            p.star = 1; p.mouthOpen = 1; p.mouthCurve = 0.9f; p.mouthW = 1.25f; p.tongue = 1; p.blush = 1;
            p.faceY = 6 - fabsf(wob(s, 1.8f)) * 14; p.faceX = wob(s, 0.9f) * 6;
            break;
        // ── news ──
        case A_RANK_UP: {
            const float k = hold(u, 0.1f, 0.88f);
            p.lookX = 0; p.lookY = -0.5f * (1 - ramp(s, 0.6f, 0.9f)); p.star = ramp(s, 0.6f, 0.9f) * k; p.mouthOpen = 0.75f * k; p.mouthCurve = 0.95f;
            p.mouthW = 1.2f; p.blush = k; p.tongue = 0.6f * k; p.faceScale = 1 - 0.08f * k; p.faceY = 20 * k - fabsf(wob(s, 1.3f)) * 14 * k;
            break;
        }
        case A_RANK_DOWN: {
            const float k = hold(u, 0.15f, 0.85f);
            p.lookX = 0; p.lookY = -0.4f * k; p.mouthOpen = 0.1f; p.browL = p.browR = -0.3f * k; p.mouthCurve = mix(0.45f, -0.45f, k); p.mouthW = 0.8f;
            p.mouthWavy = 0.4f * k; p.faceScale = 1 - 0.08f * k; p.faceY = 20 * k;
            break;
        }
        case A_PENALTY_KILLED: {
            const float puff = bump(s / 1.1f), glad = ramp(s, 1.1f, 1.4f);
            p.eyeOpen = 1 - 0.7f * puff; p.eyeHappy = glad; p.mouthOpen = fmaxf(0.4f * puff, 0.45f * glad); p.mouthCurve = mix(0.2f, 0.95f, glad);
            p.mouthW = mix(0.6f, 1.15f, glad); p.sweat = 1 - glad; p.blush = glad; p.faceScale = 0.92f;
            p.faceY = 18 + 5 * puff - fabsf(wob(s, 1.5f)) * 8 * glad;
            break;
        }
        // ── overtime and shootout ──
        case A_OVERTIME_START: {
            const float k = ramp(s, 0.7f, 1.1f);
            p.eyeOpen = mix(1.3f, 0.95f, k); p.eyeH = mix(1.25f, 1, k); p.squint = 0.3f * k; p.browL = p.browR = 0.28f * k;
            p.lookX = wob(s, 0.35f) * 0.6f * k; p.lookY = 0.3f * k; p.mouthOpen = 0.35f * (1 - k); p.mouthCurve = mix(0, 0.55f, k);
            p.mouthW = mix(0.55f, 1, k); p.faceScale = 0.76f; p.faceY = 2 - fabsf(wob(s, 1.1f)) * 6 * k;
            break;
        }
        case A_SHOOTOUT_START: {
            const float gulp = bump((s - 1.6f) / 0.7f);
            p.eyeOpen = 1.15f - 0.2f * gulp; p.eyeH = 1.15f; p.eyeW = 0.95f; p.lookX = s < 2.6f ? 0 : wob(s - 2.6f, 0.4f) * 0.7f;
            p.lookY = s < 2.6f ? 0 : 0.5f; p.mouthOpen = 0.25f * gulp; p.mouthCurve = 0; p.mouthW = 0.55f; p.mouthWavy = 0.5f;
            p.faceScale = 0.76f; p.faceY = 2 + 7 * gulp; p.sweat = 1;
            break;
        }
        case A_SO_SHOT_US:   return kickPose(s, true, false);
        case A_SO_SHOT_THEM: return kickPose(s, false, false);
        case A_SO_GOAL_US:   return kickPose(s + 1.7f, true, true);
        case A_SO_GOAL_THEM: return kickPose(s + 1.7f, false, true);
        case A_CANT_LOOK: {
            const float pk = lookPeek(s), k = hold(u, 0.1f, 0.9f);
            p.eyeOpen = 1.1f; p.eyeH = 1; p.lookX = 0.5f * pk * (s > 3.4f ? 1 : -1); p.lookY = 0.2f; p.mouthOpen = 0.12f * k; p.mouthCurve = -0.1f;
            p.mouthW = 0.7f; p.mouthWavy = 0.9f * k; p.faceX = wob(s, 4) * 1.5f * k; p.sweat = 1;
            break;
        }
        case A_NAILS: {
            const float k = hold(u, 0.12f, 0.88f);
            p.eyeOpen = 1.15f; p.lookX = wob(s, 0.7f) * 0.9f * k; p.browL = p.browR = -0.2f * k; p.mouthOpen = 0.3f * k; p.mouthCurve = 0;
            p.mouthW = 0.8f; p.mouthWavy = 0.5f * k; p.mouthX = wob(s, 5) * 2 * k;
            break;
        }
        case A_HOPE: {
            const float k = hold(u, 0.12f, 0.88f);
            p.eyeOpen = 1 - k; p.mouthOpen = 0.14f * fabsf(wob(s, 2)) * k; p.mouthCurve = 0.25f; p.mouthW = 0.5f; p.lookX = 0;
            p.faceY = -20 * k; p.sweat = 0; p.blush = 0.6f * k;
            break;
        }
        case A_WELCOME: {
            const float k = hold(u, 0.05f, 0.9f);
            p.eyeHappy = k; p.mouthOpen = 0.9f * k; p.mouthCurve = 0.9f; p.mouthW = 1.25f; p.tongue = k; p.blush = k; p.question = 0;
            p.lookX = 0; p.lookY = 0; p.faceScale = 1 - 0.14f * k; p.faceX = wob(s, 0.8f) * 8 * k; p.faceY = (-14 - fabsf(wob(s, 1.6f)) * 8) * k;
            break;
        }
        default: break;
    }
    return p;
}

// PROPS and BACK_PROPS in the JS
void Face::drawProps(Pen &pen, const Act &act, float s, float a) const {
    switch (act.id) {
        case A_PUCK: {
            const float x = puckX(s);
            pen.line(Vec{70, 372}, Vec{342, 372}, 3, colors.dim, 0.5f * hold(s / 6.8f, 0.1f, 0.85f));
            if (s > 5.0f) pen.line(Vec{fmaxf(C, x - 170), 358}, Vec{x - 30, 358}, 6, colors.dim, 0.5f);
            puck(pen, x, 358);
            break;
        }
        case A_LEAF: {
            const Spot q = leafAt(s);
            const int m = month();
            if (s < 6.6f) leaf(pen, q.x, q.y, 31, q.rot, m >= 9 && m <= 11 ? colors.accent : colors.label, colors.mouthInside);
            break;
        }
        case A_SNOW:
            snowfall(pen, 16, a * 0.75f);
            if (s < 3.85f) { const Spot q = bigFlake(s); flake(pen, q.x, q.y, 15, s * 0.9f, a); }
            break;
        case A_HUM:
            for (int i = 0; i < 4; i++) {
                const float k = frac(s * 0.3f + i / 4.0f), side = i % 2 ? 1 : -1;
                note(pen, C + side * (112 + 44 * k) + wob(s, 0.5f, i) * 8, 290 - 190 * k, 10, i % 2 ? colors.accent : colors.label, a * bump(k));
            }
            break;
        case A_FIKA: {
            const float y = mugY(s);
            pen.arc(C + 52, y + 4, 21, -KPI * 0.45f, KPI * 0.45f, 11, colors.label);
            pen.rrect(C - 54, y - 38, 108, 88, 16, colors.label);
            pen.rrect(C - 54, y + 22, 108, 9, 0, colors.accent);
            heart(pen, C, y - 6, 15, colors.accent);
            if (y > 320)
                for (int i = -1; i <= 1; i++) {
                    Vec pts[7];
                    const float k = frac(s * 0.35f + i * 0.37f);
                    for (int j = 0; j <= 6; j++) pts[j] = {C + i * 27 + sinf(j * 0.9f + s * 3 + i) * 5, y - 50 - j * 6 - k * 10};
                    pen.line(pts, 7, 5, colors.text, 0.35f * a * bump(k));
                }
            break;
        }
        case A_DREAM: {
            const float k = easeO(ramp(s, 0.7f, 1.2f)) * a;
            char big[24], small[32];
            dreamText(big, sizeof(big), small, sizeof(small));
            pen.circle(292, 176, 6, colors.mouthInside, ramp(s, 0.3f, 0.5f) * a);
            pen.circle(277, 153, 10, colors.mouthInside, ramp(s, 0.5f, 0.7f) * a);
            if (k <= 0) break;
            static const float PUFFS[5][4] = {{0, 0, 104, 42}, {-74, 8, 46, 32}, {74, 8, 46, 32}, {-38, -18, 48, 34}, {40, -18, 48, 34}};
            for (const auto &q : PUFFS) pen.ellipse(C + q[0] * k, 86 + q[1] * k + wob(s, 0.3f) * 2, q[2] * k, q[3] * k, colors.mouthInside);
            pen.text(F_A34, big, C, 76 + wob(s, 0.3f) * 2, colors.accent, ramp(s, 1.1f, 1.5f) * a);
            pen.text(F_B18, small, C, 106 + wob(s, 0.3f) * 2, colors.text, ramp(s, 1.3f, 1.7f) * a);
            break;
        }
        case A_SCARF: {
            const float rise = 130 * (1 - easeO(ramp(s, 0, 0.6f))) + 130 * easeI(ramp(s, 6.3f, 7));
            auto y = [&](float x) { return 340 + rise + sinf(x * 0.022f + s * 5.2f) * 9; };
            for (int i = 0; i < 14; i++) {
                const float x0 = 24 + i * 26, x1 = x0 + 26.5f;
                const Vec q[4] = {{x0, y(x0) - 25}, {x1, y(x1) - 25}, {x1, y(x1) + 25}, {x0, y(x0) + 25}};
                pen.poly(q, 4, (i >= 4 && i < 10) || i % 2 ? colors.label : colors.accent);
            }
            pen.text(F_A30, "HEJA LÖVEN", C, y(C), colors.text, a);
            break;
        }
        case A_CUP: {
            const float y = 352 + 130 * (1 - easeO(ramp(s, 0.2f, 1.3f))) + 150 * easeI(ramp(s, 7.2f, 8));
            pen.glow(C, y - 10, 0, 105, colors.accent, 0.4f * a);
            trophy(pen, colors, C, y, 1.15f);
            for (int i = 0; i < 5; i++) {
                const float k = frac(s * 0.5f + hash(i)), an = hash(i + 9) * TAU;
                flake(pen, C + cosf(an) * 74, y - 12 + sinf(an) * 44, 8 * bump(k), 0.5f, a * bump(k));
            }
            pen.text(F_A40, "SM-GULD 1987", C, 66, colors.accent, ramp(s, 1.4f, 1.9f) * a);
            break;
        }
        case A_RETELL: {
            const LastGame &g = world.last;
            if (!g.valid) break;
            const float k = ramp(s, 0.5f, 0.9f) * a;
            char t[24];
            snprintf(t, sizeof(t), "%d–%d!", g.us, g.them);
            pen.text(F_A64, t, C, 334 + wob(s, 0.9f) * 3, colors.accent, k);
            snprintf(t, sizeof(t), "mot %s", g.opp);
            pen.text(F_B20, t, C, 378, colors.text, k);
            break;
        }
        case A_LOVE: {
            for (int i = 0; i < 7; i++) {
                const float k = frac(s * 0.26f + hash(i + 3)), side = i % 2 ? 1 : -1;
                heart(pen, C + side * (122 + 46 * hash(i)) + wob(s, 0.4f, i) * 7, 330 - 250 * k, 9 + 7 * hash(i + 20),
                      i % 3 ? colors.label : colors.accent, a * bump(k));
            }
            const char *t = world.last.valid && !world.last.won ? "ALLTID LÖVEN" : "LÖVEN";
            const float w = pen.width(F_A40, t) / 2 + 26, k = ramp(s, 0.5f, 0.9f) * a;
            pen.text(F_A40, t, C, 348, colors.text, k);
            for (float side : {-1.0f, 1.0f}) heart(pen, C + side * w, 348, 12 + 2 * fabsf(wob(s, 1.1f)), colors.heart, k);
            break;
        }
        case A_OVERTIME_START:
            for (int i = 0; i < 3; i++)
                skater(pen, colors, mix(-170, 128, easeO(ramp(s, 0.5f, 2))) + i * 78 + 420 * easeI(ramp(s, 2.6f, 3.4f)), 338, 0.95f,
                       s < 2 || s > 2.6f ? s * 9 + i * 1.3f : i);
            pen.text(F_A34, "NÄSTA MÅL VINNER", C, 344, colors.text, ramp(s, 3.2f, 3.6f) * a);
            break;
        case A_SHOOTOUT_START: {
            const float q = fminf(s * 0.5f, 0.55f);
            if (s > 1.2f) kick(pen, colors, s < 4.6f ? q * ramp(s, 1.2f, 2.4f) : q, true, false, a * ramp(s, 1.2f, 1.8f));
            break;
        }
        case A_SO_SHOT_US:   kick(pen, colors, s, true, false, a); break;
        case A_SO_SHOT_THEM: kick(pen, colors, s, false, false, a); break;
        case A_SO_GOAL_US:   kick(pen, colors, s + 1.7f, true, true, a); break;
        case A_SO_GOAL_THEM: kick(pen, colors, s + 1.7f, false, true, a); break;
        case A_CANT_LOOK: {
            const float y = 168 + 330 * (1 - easeO(ramp(s, 0, 0.6f))) + 330 * easeI(ramp(s, 5.5f, 6.2f)), pk = lookPeek(s);
            const float pk2 = s > 3.4f ? pk : 0;                  // first one eye, then both
            mitten(pen, colors, C - 84 - 12 * pk, y + 66 * pk, 1.45f, -1);
            mitten(pen, colors, C + 84 + 12 * pk2, y + 66 * pk2, 1.45f, 1);
            break;
        }
        case A_NAILS: {
            const float y = 296 + 190 * (1 - easeO(ramp(s, 0, 0.5f))) + 190 * easeI(ramp(s, 4.4f, 5));
            mitten(pen, colors, C - 36, y + wob(s, 5) * 3, 0.72f, -1);
            mitten(pen, colors, C + 36, y + wob(s, 5, 1.6f) * 3, 0.72f, 1);
            break;
        }
        case A_HOPE: {
            const float y = 294 + 190 * (1 - easeO(ramp(s, 0, 0.6f))) + 190 * easeI(ramp(s, 4.7f, 5.4f));
            for (float sd : {-1.0f, 1.0f})
                for (int i = 0; i < 2; i++) {
                    const float k = frac(s * 0.34f + i / 2.0f + (sd > 0 ? 0.25f : 0));
                    heart(pen, C + sd * (70 + 40 * k), 300 - 170 * k, 9, colors.accent, a * bump(k));
                }
            mitten(pen, colors, C - 15, y, 0.78f, 1);
            mitten(pen, colors, C + 15, y, 0.78f, -1);
            break;
        }
        default: break;
    }
}

bool Face::staged() const {
    for (int i = 0; i < mActCount; i++) if (mActs[i].id >= A_OVERTIME_START && mActs[i].id <= A_SO_GOAL_THEM) return true;
    return false;
}
// A penalty in the shootout. The feed may send the shot, the goal or both, in
// either order; twenty seconds is less than one side's next try.
void Face::kicked(bool us, bool goal) {
    Kick *l = mKickCount ? &mKicks[mKickCount - 1] : nullptr;
    if (l && l->us == us && mT - l->t < 20) {
        if (!goal && l->goal) return;
        l->goal = l->goal || goal;
    } else {
        if (mKickCount == MAX_KICKS) { memmove(mKicks, mKicks + 1, sizeof(Kick) * (MAX_KICKS - 1)); mKickCount--; }
        mKicks[mKickCount++] = {us, goal, mT};
    }
    startAct(goal ? (us ? A_SO_GOAL_US : A_SO_GOAL_THEM) : us ? A_SO_SHOT_US : A_SO_SHOT_THEM);
    mBanner[0] = 0;
    if (goal && us) { say("JAAA!", 4.4f); spawn(60, 0.5f, 1); }
}

void Face::snowfall(Pen &pen, int n, float a) const {
    for (int i = 0; i < n; i++) {
        const float sp = 0.07f + 0.07f * hash(i), k = frac(mT * sp + hash(i + 50));
        const float x = 20 + 372 * hash(i + 100) + wob(mT, 0.15f, i) * 14, r = 2.2f + 3 * hash(i + 150);
        pen.circle(x, -10 + 440 * k, r, SNOW, a * (0.45f + 0.55f * hash(i + 7)));
    }
}

// ── facts ───────────────────────────────────────────────────────────────────
bool Face::busy() const {
    for (int i = 0; i < mActCount; i++) if (ACT_DEFS[mActs[i].id].priority > 0) return true;
    return false;
}
bool Face::acting(uint8_t id) const {
    for (int i = 0; i < mActCount; i++) if (mActs[i].id == id) return true;
    return false;
}
static struct tm localTm(time_t t) { struct tm lt; localtime_r(&t, &lt); return lt; }
int Face::month() const { return world.now ? localTm(world.now).tm_mon + 1 : 0; }
bool Face::secondsLeft(long &left) const {
    if (!world.next.valid || world.live.valid || !world.now) return false;
    left = (long)(world.next.start - world.now);
    return true;
}
int Face::daysLeft() const {
    struct tm a = localTm(world.next.start), b = localTm(world.now);
    a.tm_hour = b.tm_hour = 12; a.tm_min = b.tm_min = a.tm_sec = b.tm_sec = 0;
    a.tm_isdst = b.tm_isdst = -1;
    return (int)lroundf((float)(mktime(&a) - mktime(&b)) / 86400.0f);
}
void Face::dreamText(char *big, size_t nb, char *small, size_t ns) const {
    const NextMatch &n = world.next;
    if (!n.valid) { snprintf(big, nb, "HOCKEY!"); snprintf(small, ns, "snart är det höst"); return; }
    const int d = daysLeft();
    if (d <= 0) snprintf(big, nb, "IDAG!");
    else if (d == 1) snprintf(big, nb, "IMORGON!");
    else snprintf(big, nb, "%d DAGAR", d);
    snprintf(small, ns, "till %s %s", n.opp, n.home ? "hemma" : "borta");
}

// ── calendar ────────────────────────────────────────────────────────────────
Holiday Face::holiday() const {
    const World &w = world;
    if (w.live.valid || w.net != Net::Ok || w.held || !w.now) return Holiday::None;
    const struct tm lt = localTm(w.now);
    const int mon = lt.tm_mon + 1, day = lt.tm_mday;
    if (mon == 12 && day == 13) return Holiday::Lucia;
    if (mon == 12 && day >= 24 && day <= 26) return Holiday::Xmas;
    if ((mon == 12 && day == 31 && lt.tm_hour >= 18) || (mon == 1 && day == 1 && lt.tm_hour < 3)) return Holiday::NewYear;
    return Holiday::None;
}
// Seconds from midnight on New Year's Eve, negative before.
long Face::newYearS() const {
    const struct tm lt = localTm(world.now);
    const long s = lt.tm_hour * 3600L + lt.tm_min * 60 + lt.tm_sec;
    return s > 43200 ? s - 86400 : s;
}
bool Face::staysUp() const { return holiday() == Holiday::NewYear && newYearS() < 20 * 60; }

void Face::say(const char *text, float dur) {
    snprintf(mBanner, sizeof(mBanner), "%s", text);
    mBannerT0 = mT;
    mBannerDur = dur;
}

// ── moments ─────────────────────────────────────────────────────────────────
float Face::momentWeight(int i) const {
    const World &w = world;
    const int m = month(), h = w.now ? localTm(w.now).tm_hour : 12;
    const bool sad = mMood == Mood::Gloomy, tired = mMood == Mood::Drowsy, game = mMood == Mood::Matchday || mMood == Mood::Warmup;
    const bool won = w.last.valid && w.last.won && w.now - w.last.when < 14 * 86400L;
    switch (FIRST_MOMENT + i) {
        case A_SMILE:  return sad ? 0.7f : 3;
        case A_WINK:   return sad || tired ? 0 : 1.5f;
        case A_PUCK:   return 2;
        case A_LEAF:   return m >= 4 && m <= 11 ? 2 : 0.5f;
        case A_SNOW:   return m >= 11 || (m >= 1 && m <= 3) ? 2 : 0;
        case A_HUM:    return sad ? 0 : 1.5f;
        case A_FIKA:   return h == 9 || h == 14 ? 4 : h >= 7 && h < 18 ? 0.7f : 0;
        case A_DREAM:  return game ? 0 : w.next.valid && w.now ? (daysLeft() <= 1 ? 5 : 3) : w.now ? 1 : 0;
        case A_PEEK:   return sad || tired ? 0 : 1;
        case A_SCARF:  return sad || tired ? 0 : game ? 5 : 1.5f;
        case A_CUP:    return sad ? 0 : 0.3f;
        case A_RETELL: return won && !game ? 2 : 0;
        case A_LOVE:   return game || sad ? 3 : 1.5f;
        default: return 0;
    }
}
// Weighted pick among the ones not seen lately; when what's left is thin, all
// of them are fresh again except the one just shown.
int Face::pickMoment() {
    auto total = [&] {
        float sum = 0;
        for (int i = 0; i < MOMENT_COUNT; i++) if (!(mSeen >> i & 1)) sum += momentWeight(i);
        return sum;
    };
    float sum = total();
    if (sum < 1.2f) { mSeen = mLastMoment >= 0 ? 1u << mLastMoment : 0; sum = total(); }
    float r = frand() * sum;
    for (int i = 0; i < MOMENT_COUNT; i++) {
        if (mSeen >> i & 1) continue;
        r -= momentWeight(i);
        if (r < 0) { mSeen |= 1u << i; mLastMoment = i; return i; }
    }
    return -1;
}

static bool isCalm(Mood m) {
    return m == Mood::Idle || m == Mood::Proud || m == Mood::Gloomy || m == Mood::Drowsy || m == Mood::Matchday || m == Mood::Warmup;
}

// Runs every frame, after the mood is known.
void Face::updateLife(float dt) {
    const World &w = world;
    const Mood mood = mMood;
    const bool occupied = busy() || mCard != Card::None;
    mPressure *= powf(0.5f, dt / 60);
    if (!mHadMood || mood != mPrevMood) {
        if (mHadMood && mPrevMood == Mood::Sleep && !occupied && isCalm(mood) && mood != Mood::Warmup && w.now && localTm(w.now).tm_hour < 12) {
            startAct(A_MORNING);
            say("GOD MORGON!", 6.6f);
        }
        if (mood == Mood::Intermission) mPauseT0 = mT;
        if (mood == Mood::Victory || mood == Mood::Defeat) mEndT0 = mT;
        if ((mood == Mood::Overtime || mood == Mood::Shootout) && mExtra != mood) {
            mExtra = mood; mKickCount = 0; mPressure = 0;
            mNextNerve = mT + 14;
            if (mood == Mood::Shootout) event(Ev::ShootoutStart);
            else if (w.live.clock < 60) event(Ev::OvertimeStart);
        }
        mPrevMood = mood;
        mHadMood = true;
    }

    if (!w.live.valid) mExtra = Mood::Live;
    // nerves: it can't sit still when the next goal decides
    if (mood == Mood::Overtime || mood == Mood::Shootout) {
        if (occupied) mNextNerve = fmaxf(mNextNerve, mT + 4);
        else if (mT > mNextNerve) {
            uint8_t id;
            do id = A_CANT_LOOK + (int)(frand() * 3) % 3; while (id == mLastNerve);
            startAct(mLastNerve = id);
            mNextNerve = mT + 11 + frand() * 12;
        }
    }

    // marks on the way to puck drop
    long left = 0;
    const bool has = secondsLeft(left);
    if (has && mHadLeft && mood != Mood::Sleep && w.net == Net::Ok) {
        auto passed = [&](long m) { return mPrevLeft > m && left <= m && mPrevLeft - left < 120; };
        static const struct { long at; const char *text; } MARKS[] = {
            {3 * 3600, "3 TIMMAR KVAR!"}, {3600, "1 TIMME KVAR!"}, {1800, "30 MIN KVAR!"}, {900, "15 MIN KVAR!"}, {300, "5 MIN KVAR!"}};
        for (const auto &m : MARKS)
            if (passed(m.at)) { startAct(A_HOP); say(m.text, 3.4f); }
        if (passed(WALKON_S)) event(Ev::WalkonIn);
    }
    mPrevLeft = left;
    mHadLeft = has;

    // heartbeat: 55 a minute, 140 at the end of a tight third
    mBeat = frac(mBeat + dt * mix(55, 140, tension()) / 60);

    if (holiday() == Holiday::NewYear) {
        const long s = newYearS();
        if (s >= 0 && s < 600) {
            mFireworks -= dt;
            if (mFireworks <= 0) { firework(); mFireworks = s < 60 ? 0.45f + frand() * 0.5f : 1.5f + frand() * 3; }
        }
    }

    if (!isCalm(mood) || occupied) mNextMoment = fmaxf(mNextMoment, mT + 8);
    else if (mT > mNextMoment) {
        const int i = pickMoment();
        if (i >= 0) startAct(FIRST_MOMENT + i);
        const bool game = mood == Mood::Matchday || mood == Mood::Warmup, slow = mood == Mood::Gloomy || mood == Mood::Drowsy;
        const float lo = game ? 14 : slow ? 35 : 20, hi = game ? 32 : slow ? 80 : 50;
        mNextMoment = mT + lo + frand() * (hi - lo);
    }
    if (mBanner[0] && mT > mBannerT0 + mBannerDur) mBanner[0] = 0;
}
float Face::tension() const {
    if (mMood == Mood::Overtime && world.live.valid) return 0.3f + 0.6f * clampf(world.live.clock / 300.0f, 0, 1);
    if (mMood == Mood::Shootout) return 0.75f;
    return mMood == Mood::Tense && world.live.valid ? powf(clampf((world.live.clock - 720) / 480.0f, 0, 1), 1.6f) : 0;
}
void Face::firework() {
    const uint32_t cols[6] = {0xFF5A5A, 0x5AA9FF, 0xC77DFF, 0x9EE8FF, colors.accent, colors.label};
    const float x = 90 + frand() * 232, y = 60 + frand() * 120;
    const uint32_t c = cols[(int)(frand() * 6) % 6];
    for (int i = 0; i < 26 && mPartCount < MAX_PARTICLES; i++) {
        const float a = i / 26.0f * TAU, v = 95 + frand() * 45;
        Particle &q = mParts[mPartCount++];
        q.x = x; q.y = y; q.vx = cosf(a) * v; q.vy = sinf(a) * v - 30; q.rot = a; q.vr = 0; q.w = 9; q.h = 4;
        q.life = 1.1f + frand() * 0.5f; q.c = c; q.g = 70;
    }
}

// ── the rim ─────────────────────────────────────────────────────────────────
struct Seat { uint32_t c; float a, r; };
// 60 seats round the edge. fn(i, d) → colour, alpha, radius; d is the distance
// from the top, 0 … 1 at the bottom.
template <typename F> void Face::seats(Pen &pen, F fn) const {
    for (int i = 0; i < 60; i++) {
        const float an = -KPI / 2 + i / 60.0f * TAU;
        const Seat s = fn(i, 1 - fabsf(1 - i / 30.0f));
        pen.circle(C + cosf(an) * 198, C + sinf(an) * 198, s.r, s.c, s.a);
    }
}
void Face::comets(Pen &pen, float a) const {
    for (int i = 0; i < 3; i++) {
        const float k = frac(mT / 5 + i / 3.0f);
        for (float side : {-1.0f, 1.0f})
            for (int j = 0; j < 3; j++) {
                const float an = -KPI / 2 + side * fmaxf(0, k - j * 0.035f) * KPI;
                pen.glow(C + cosf(an) * 196, C + sinf(an) * 196, 0, 24 - j * 6, j ? colors.label : colors.text,
                         (j ? 1 : 0.6f) * a * fminf(1, k * 4) * (1 - k) * (1 - j * 0.25f));
            }
    }
}
void Face::drawRim(Pen &pen) const {
    const World &w = world;
    const Live &L = w.live;
    const float t = mT, breath = 0.5f + 0.5f * wob(t, 0.15f);      // LövGlöd's slow breath, 6.7 s
    auto ring = [&](uint32_t c, float a) { pen.glow(C, C, 212, 62, c, a); };
    const Act *act = nullptr;
    for (int i = 0; i < mActCount && !act; i++) if (ACT_DEFS[mActs[i].id].priority > 0) act = &mActs[i];
    const uint8_t id = act ? act->id : (uint8_t)A_COUNT;
    const bool warmAct = id == A_SMILE || id == A_WINK || id == A_LOVE || id == A_HUG || id == A_HELLO || id == A_TICKLE || id == A_FIKA;
    const float warm = warmAct ? hold((t - act->t0) / act->dur, 0.2f, 0.75f) * 0.28f : 0;
    const Holiday hol = holiday();
    const Mood mood = mMood;

    if (mGoalFlash) { ring(wob(t, 0.9f) > 0 ? colors.label : colors.accent, 0.25f + 0.5f * fabsf(wob(t, 0.9f))); if (extra()) party(pen); return; }
    if (hol != Holiday::None && mood != Mood::Sleep && mood != Mood::Matchday && mood != Mood::Warmup && mood != Mood::Walkon) {
        drawHolidayRim(pen, hol, breath);
        return;
    }
    long left = 0;
    secondsLeft(left);
    switch (mood) {
        case Mood::Idle:
        case Mood::Held:    ring(colors.accent, 0.14f + 0.26f * breath + warm); break;
        case Mood::Drowsy:  ring(colors.accent, 0.08f + 0.14f * breath + warm); break;
        case Mood::Gloomy:  ring(colors.label, 0.08f + 0.14f * breath + warm); break;
        case Mood::Proud:   ring(colors.label, 0.18f + 0.27f * breath + warm); comets(pen, 0.9f); break;
        case Mood::Victory: ring(colors.label, 0.35f + 0.3f * breath); if (extra()) party(pen); else comets(pen, 1); break;
        case Mood::Defeat:                                        // so close: the lights go out, one by one
            if (extra()) {
                const float n = (t - mEndT0) * 7;
                seats(pen, [&](int i, float) -> Seat { return {ICE, i * 37 % 60 < n ? 0.07f : 0.7f, 3.6f}; });
            }
            break;
        case Mood::Sleep:   drawNight(pen); break;
        case Mood::Matchday:
        case Mood::Warmup: {
            ring(colors.accent, 0.12f + 0.2f * breath + warm);
            if (left > ARENA_S) break;
            countdownLine(pen, 1 - (float)left / ARENA_S, colors.accent, mood == Mood::Warmup ? 0.3f : 0.15f);
            break;
        }
        case Mood::Walkon:
            ring(colors.label, 0.25f + 0.2f * fabsf(wob(t, 0.5f)));
            if (left > WALKON_LINE_S || left <= 0) countdownLine(pen, 1, colors.accent, 0.5f);
            else {                                                // the green line growing from the top
                const float q = fmodf(t, 3) / 1.5f, fade = 1 - clampf((q - 1.4f) / 0.35f, 0, 1), an = KPI * fminf(1, q);
                pen.arc(C, C, 198, -KPI, KPI, 10, colors.mouthInside);
                pen.arc(C, C, 198, -KPI / 2 - an, -KPI / 2 + an, 11, colors.label, fade);
            }
            break;
        case Mood::Live:
        case Mood::Leading:
        case Mood::Trailing: ring(colors.accent, 0.1f + 0.12f * (0.5f + 0.5f * wob(t, 0.3f))); break;
        case Mood::PP:       ring(colors.label, 0.2f + 0.25f * fabsf(wob(t, 0.45f))); break;
        case Mood::Tense: {
            const float k = tension(), ph = mBeat;
            const float b = fmaxf(bump(ph / 0.2f), 0.6f * bump((ph - 0.24f) / 0.2f));
            ring(colors.accent, 0.1f + (0.3f + 0.35f * k) * b);
            if (L.us > L.them) {                                  // gold rain
                for (int i = 0; i < 6 + 16 * k; i++) {
                    const float q = frac(t * (0.25f + 0.2f * hash(i)) + hash(i + 60)), x = 30 + 352 * hash(i + 30);
                    pen.circle(x, 400 * q, 2.4f + 2 * hash(i), colors.accent, 0.8f * bump(q));
                }
            } else if (L.us < L.them) {                           // attack waves, rolling up both sides
                seats(pen, [&](int, float d) -> Seat { return {colors.label, 0.12f + 0.88f * powf(fmaxf(0, wob(t, 0.6f + 0.5f * k, d * 9)), 3), 3.6f}; });
            }
            break;
        }
        case Mood::Intermission: {                                // an hourglass: the light runs out towards the top
            const float k = clampf((t - mPauseT0) / (L.valid && L.period >= 3 ? PAUSE_OT_S : PAUSE_S), 0, 1);
            seats(pen, [&](int i, float d) -> Seat { return {colors.accent, d < 1 - k ? 0.75f + 0.2f * wob(t, 0.2f, i) : 0.1f, 3.6f}; });
            break;
        }
        case Mood::Shootout: {                                    // a dark arena, and two spotlights looking for the next one
            const float ph = mBeat, b = fmaxf(bump(ph / 0.2f), 0.6f * bump((ph - 0.24f) / 0.2f));
            const float s1 = wob(t, 0.09f) * 2.6f, s2 = wob(t, 0.07f, 2) * 2.6f;
            pen.glow(C, 400, 0, 170, colors.text, 0.2f);          // the ice
            ring(colors.accent, 0.3f * b);
            seats(pen, [&](int i, float) -> Seat {
                const float an = (i > 30 ? i - 60 : i) / 60.0f * TAU, k = fmaxf(0, 1 - fminf(fabsf(an - s1), fabsf(an - s2)) / 0.34f);
                return {k > 0 ? colors.text : colors.dim, 0.25f + 0.75f * k, 3.4f + 1.8f * k};
            });
            break;
        }
        case Mood::Overtime: {                                    // tug of war, home on the left as on TV, to a heartbeat
            const float ph = mBeat, h = fmaxf(bump(ph / 0.2f), 0.6f * bump((ph - 0.24f) / 0.2f));
            ring(colors.accent, 0.08f + (0.2f + 0.35f * tension()) * h);
            const float b = clampf((L.home ? 1 : -1) * mPressure * 0.45f + 0.13f * wob(t, 0.23f) + 0.07f * wob(t, 0.61f, 1), -0.8f, 0.8f);
            seats(pen, [&](int i, float) -> Seat {
                const float x = cosf(-KPI / 2 + i / 60.0f * TAU);
                const bool ours = (x < b) == L.home, edge = fabsf(x - b) < 0.12f;
                return {ours ? colors.accent : ICE, edge ? 0.6f + 0.4f * wob(t, 2) : 0.9f, edge ? 5.2f : 4.0f};
            });
            break;
        }
        default: break;
    }
    // a shot lights the end it was aimed at
    if (id == A_SHOT_US)   pen.glow(412, 200, 0, 130, colors.label, 0.7f * bump((t - act->t0) / 1.2f));
    if (id == A_SHOT_THEM) pen.glow(0, 200, 0, 130, ICE, 0.6f * bump((t - act->t0) / 1.2f));
}
// The countdown: the line from the update screen, filled to k. It swells and
// dims a little at hz, like breathing, and its tip glows.
void Face::countdownLine(Pen &pen, float k, uint32_t c, float hz) const {
    const float b = 0.5f + 0.5f * wob(mT, hz), end = -KPI / 2 + TAU * clampf(k, 0, 1);
    pen.arc(C, C, 198, -KPI, KPI, 10, colors.mouthInside);
    if (k <= 0.001f) return;
    pen.arc(C, C, 198, -KPI / 2, end, 8.5f + 3.5f * b, c, 0.78f + 0.22f * b);
    if (k < 1) pen.glow(C + cosf(end) * 198, C + sinf(end) * 198, 0, 20, colors.text, 0.25f + 0.5f * b);
}
void Face::party(Pen &pen) const {                                // won it in extra time: gold and green race round the rim
    const float t = mT;
    seats(pen, [&](int i, float) -> Seat {
        const float v = i / 20.0f - t * 0.7f, k = frac(v);
        return {(int)floorf(v) & 1 ? colors.label : colors.accent, 0.25f + 0.75f * k, 3.2f + 2.4f * k};
    });
}
void Face::drawNight(Pen &pen) const {
    // northern lights from September to March, otherwise a summer-night sky
    const float t = mT;
    const int m = month();
    if (m >= 9 || m <= 3) {
        for (int i = 0; i < 5; i++)
            pen.glow(60 + i * 73 + wob(t, 0.035f, i * 1.3f) * 42, 44 + wob(t, 0.05f, i * 2.1f) * 20, 0, 88, i % 2 ? colors.label : AURORA,
                     0.34f + 0.24f * wob(t, 0.07f, i * 1.9f));
    } else pen.glow(C, 470, 0, 250, colors.accent, 0.3f + 0.08f * wob(t, 0.06f));
    // and now and then a dream
    const float s = fmodf(t, 50);
    const int n = (int)(t / 50);
    if (s < 9) {
        const float a = hold(s / 9, 0.12f, 0.88f), y = 74 + wob(t, 0.2f) * 3;
        pen.circle(150, 138, 5, colors.mouthInside, a);
        pen.circle(141, 124, 8, colors.mouthInside, a);
        pen.circle(118, y, 44, colors.mouthInside, a);
        if (n % 3 == 0) heart(pen, 118, y, 19 + 2 * fabsf(wob(t, 0.6f)), colors.heart == colors.mouthInside ? colors.accent : colors.heart, a);
        else if (n % 3 == 1) trophy(pen, colors, 118, y + 2, 0.62f, a);
        else if (a > 0.5f) puck(pen, 118 + wob(t, 0.3f) * 8, y, 0.72f);
    }
}
void Face::drawHolidayRim(Pen &pen, Holiday hol, float breath) const {
    const float t = mT;
    auto ring = [&](uint32_t c, float a) { pen.glow(C, C, 212, 62, c, a); };
    if (hol == Holiday::Lucia) ring(colors.accent, 0.3f + 0.2f * breath);
    else if (hol == Holiday::Xmas) { ring(RED_HAT, 0.45f + 0.25f * breath); snowfall(pen, 22, 0.9f); }
    else {
        const long s = newYearS();
        ring(colors.accent, 0.2f + 0.2f * breath);
        if (s >= -60 && s < 0) seats(pen, [&](int i, float) -> Seat { return {colors.accent, i <= 60 + s ? 1 : 0.15f, 4.2f}; });
        for (int i = 0; i < 18; i++) {                            // champagne
            const float k = frac(t * (0.1f + 0.1f * hash(i)) + hash(i + 40));
            pen.arc(26 + 360 * hash(i + 80) + wob(t, 0.3f, i) * 6, 420 - 430 * k, 3 + 4 * hash(i), 0, TAU, 1.6f, colors.accent, 0.75f * bump(k));
        }
    }
}
// On the head, inside the face's transform.
void Face::drawHeadwear(Raster &r) const {
    if (mBanner[0] || acting(A_DREAM) || acting(A_CUP) || acting(A_MORNING) || acting(A_HOP)) return;
    const Holiday hol = holiday();
    Pen pen{r};
    const float t = mT, ey = mPose.eyeY;
    if (hol == Holiday::Xmas) {
        const Vec tip = {322 + wob(t, 0.3f) * 4, 92 + wob(t, 0.23f) * 3};
        const Vec hat[7] = {{112, 92 + ey}, {140, 48 + ey}, {196, 16 + ey}, {258, 20 + ey}, {304, 50 + ey}, tip, {300, 92 + ey}};
        pen.poly(hat, 7, RED_HAT);
        pen.rrect(98, 82 + ey, 214, 27, 13, SNOW);
        pen.circle(tip.x + 4, tip.y + 6, 17, SNOW);
    } else if (hol == Holiday::Lucia) {
        pen.rrect(108, 88 + ey, 196, 17, 8, colors.label);
        for (int i = 0; i < 5; i++) {
            const float x = 128 + i * 39, y = 90 + ey - (i == 2 ? 8 : i % 2 ? 5 : 0), fl = wob(t, 2.3f, i * 2) * 1.5f;
            pen.rrect(x - 6, y - 30, 12, 32, 3, SNOW);
            pen.glow(x, y - 42, 0, 30, colors.accent, 0.5f + 0.1f * wob(t, 1.7f, i));
            pen.ellipse(x + fl, y - 41, 5, 10 + fl, colors.accent);
        }
    }
}

// ── text and props on top ───────────────────────────────────────────────────
void Face::drawLifeTop(Raster &r) const {
    const World &w = world;
    const float t = mT;
    const Mood mood = mMood;
    Pen pen{r};
    bool moment = false;
    for (int i = 0; i < mActCount; i++) {
        const Act &a = mActs[i];
        const float s = t - a.t0;
        if (ACT_DEFS[a.id].priority == 1) moment = true;
        drawProps(pen, a, s, clampf(fminf(1, fminf(s / 0.3f, (a.dur - s) / 0.4f)), 0, 1));
    }
    long left = 0;
    secondsLeft(left);
    char buf[32];

    if ((mood == Mood::Matchday || mood == Mood::Warmup) && left <= ARENA_S && !moment) {
        const NextMatch &n = w.next;
        if (left < 3600) snprintf(buf, sizeof(buf), "%ld:%02ld", left / 60, left % 60);
        else if (left % 3600 >= 60) snprintf(buf, sizeof(buf), "%ld H %ld MIN", left / 3600, left % 3600 / 60);
        else snprintf(buf, sizeof(buf), "%ld H", left / 3600);
        pen.text(left < 3600 ? F_A40 : F_A30, buf, C, 340, colors.text);
        snprintf(buf, sizeof(buf), "till %s – %s", n.home ? "IFB" : n.opp, n.home ? n.opp : "IFB");
        pen.text(F_B18, buf, C, 371, colors.dim);
    }
    if (mood == Mood::Walkon) {
        for (int i = 0; i < 6; i++)                               // the team, skating by in a row
            skater(pen, colors, -60 + fmodf(t * 74 + i * 92, 552), 338, 0.92f, t * 7 + i * 1.3f);
        if (!mBanner[0]) {
            if (left > 10) snprintf(buf, sizeof(buf), "%ld:%02ld", left / 60, left % 60);
            else snprintf(buf, sizeof(buf), "%ld", left);
            if (left > 10) pen.text(F_A56, buf, C, 62, colors.accent);
            else if (left > 0) pen.text(F_A96, buf, C, 66, colors.accent);
            else pen.text(F_A40, "SNART SLÄPPS PUCKEN", C, 66, colors.accent, 0.6f + 0.4f * fabsf(wob(t, 0.4f)));
        }
    }
    if (holiday() == Holiday::NewYear) {
        const long s = newYearS();
        if (s >= -10 && s < 0) { snprintf(buf, sizeof(buf), "%ld", -s); pen.text(F_A96, buf, C, 66, colors.accent); }
        else if (s >= -60 && s < -10) { snprintf(buf, sizeof(buf), "%ld:%02ld", -s / 60, -s % 60); pen.text(F_A56, buf, C, 62, colors.accent); }
        else if (s >= 0 && s < 600) {
            pen.text(F_A40, "GOTT NYTT ÅR!", C, 64, colors.accent);
            snprintf(buf, sizeof(buf), "%d", localTm(w.now).tm_year + 1900);
            pen.text(F_A56, buf, C, 354, colors.text);
        }
    }
    if (mood == Mood::Shootout && mKickCount && !staged()) {      // how the penalties went, home on the left
        int n[2] = {0, 0}, seen[2] = {0, 0};
        for (int i = 0; i < mKickCount; i++) n[mKicks[i].us ? 0 : 1]++;
        for (int i = 0; i < mKickCount; i++) {
            const Kick &q = mKicks[i];
            const int j = q.us ? 0 : 1;
            const float x = C + (q.us == w.live.home ? -1 : 1) * (30 + 22 * (n[j] - 1 - seen[j]++));
            if (fabsf(x - C) > 125) continue;
            if (q.goal) pen.circle(x, 322, 8, q.us ? colors.accent : ICE);
            else pen.arc(x, 322, 6.5f, 0, TAU, 2.6f, colors.dim);
        }
    }
    if (mBanner[0] && !mGoalFlash) {
        const float s = t - mBannerT0, in = easeO(ramp(s, 0, 0.35f)), a = in * (1 - easeI(ramp(s, mBannerDur - 0.5f, mBannerDur)));
        FontId f = F_A30;
        for (FontId q : {F_A64, F_A56, F_A40, F_A34}) if (pen.width(q, mBanner) < 262) { f = q; break; }
        pen.text(f, mBanner, C, 68 - 50 * (1 - in) + wob(s, 0.9f) * 2, colors.accent, a);
    }
}
void Face::drawLifeBack(Raster &r) const {
    Pen pen{r};
    drawRim(pen);
    for (int i = 0; i < mActCount; i++) {
        const Act &act = mActs[i];
        if (act.id != A_MORNING) continue;                        // the sun comes up behind the face
        const float s = mT - act.t0, a = clampf(fminf(1, fminf(s / 0.3f, (act.dur - s) / 0.6f)), 0, 1);
        const float y = 470 - 120 * easeO(ramp(s, 0.5f, 4));
        pen.glow(C, y, 0, 290, colors.accent, 0.55f * a * ramp(s, 0.3f, 2.5f));
        pen.circle(C, y + 92, 105, colors.accent, a * ramp(s, 0.3f, 1));
    }
}
// The face makes room for what stands above or below it.
void Face::lifePose(Pose &p) const {
    long left = 0;
    secondsLeft(left);
    auto shrink = [&](float k, float dy) { p.faceScale *= k; p.faceY += dy; };
    const bool big = busy();
    const Holiday hol = holiday();
    if (mMood == Mood::Shootout && !big) shrink(0.9f, -14);
    else if ((mMood == Mood::Victory || mMood == Mood::Defeat) && extra() && mBanner[0] && !mGoalFlash) shrink(0.82f, 22);
    else if (mMood == Mood::Walkon) { if (left <= 10 && left > 0) shrink(0.72f, 16); else shrink(0.78f, 2); }
    else if ((mMood == Mood::Matchday || mMood == Mood::Warmup) && left <= ARENA_S && !big) shrink(0.94f, -14);
    else if (hol == Holiday::NewYear && !big) {
        const long s = newYearS();
        if (s >= -60 && s < 600) {
            shrink(0.76f, 6);
            p.mouthOpen = 0.6f; p.mouthCurve = 0.95f; p.blush = 1;
            if (s >= 0) p.eyeHappy = 1; else p.eyeOpen = 1.1f;
        }
    } else if ((hol == Holiday::Xmas || hol == Holiday::Lucia) && mMood != Mood::Sleep && !big) shrink(0.94f, 20);
}
