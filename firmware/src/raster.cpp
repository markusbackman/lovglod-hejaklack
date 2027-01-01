#pragma GCC optimize("O2")   // the pixel loops run ~25 % slower at the build's -Os
#include "raster.h"
#include "board.h"
#include <math.h>
#include <string.h>

#if DISP_W == 412
#include "fonts_412.h"
#else
#include "fonts_240.h"
#endif

namespace {

template <typename T>
T *allocArray(size_t n) {
    // PSRAM first. The lists are sized for the worst frame (~85 KB) but a
    // frame uses a few hundred bytes, which stay in the cache; in internal RAM
    // they left TLS too little to reach SHL. Internal RAM as fallback.
    void *p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return (T *)p;
}

inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline uint8_t covOf(float d) { return (uint8_t)(clamp01(0.5f - d) * 255.0f + 0.5f); }

// On the ESP32-S3 sqrtf, fminf and fmaxf are library calls, and newlib's
// sqrtf works bit by bit: hundreds of cycles, per pixel. These are inline.
// Two Newton steps put the root within ~5e-6 of exact, far below the 1/255
// steps coverage comes in.
inline float rsqrtFast(float x) {
    uint32_t i;
    memcpy(&i, &x, 4);
    i = 0x5f3759df - (i >> 1);
    float y;
    memcpy(&y, &i, 4);
    y *= 1.5f - 0.5f * x * y * y;
    y *= 1.5f - 0.5f * x * y * y;
    return y;
}
inline float sqrtFast(float x) { return x > 0 ? x * rsqrtFast(x) : 0; }
inline float minF(float a, float b) { return a < b ? a : b; }
inline float maxF(float a, float b) { return a > b ? a : b; }

const Glyph *findGlyph(const Font &f, uint32_t cp) {
    int lo = 0, hi = f.count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (f.glyphs[mid].cp == cp) return &f.glyphs[mid];
        if (f.glyphs[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return nullptr;
}

// Missing glyphs fall back to '?' rather than vanishing.
const Glyph *glyphOrFallback(const Font &f, uint32_t cp) {
    const Glyph *g = findGlyph(f, cp);
    return g ? g : findGlyph(f, '?');
}

float physWidth(const Font &f, const char *s) {
    float w = 0;
    while (*s) {
        const Glyph *g = glyphOrFallback(f, utf8Next(s));
        if (g) w += g->adv;
    }
    return w;
}

}  // namespace

uint32_t utf8Next(const char *&s) {
    const uint8_t c = (uint8_t)*s++;
    if (c < 0x80) return c;
    if ((c >> 5) == 0x6 && *s) return ((c & 0x1F) << 6) | ((uint8_t)*s++ & 0x3F);
    if ((c >> 4) == 0xE && s[0] && s[1]) {
        const uint32_t v = ((c & 0x0F) << 12) | (((uint8_t)s[0] & 0x3F) << 6) | ((uint8_t)s[1] & 0x3F);
        s += 2;
        return v;
    }
    return '?';
}

// ─────────────────────────────────────────────────────────────────────────────
void Raster::begin(int physW, int physH) {
    mCmds  = allocArray<Cmd>(MAX_CMDS);
    mPrims = allocArray<Prim>(MAX_PRIMS);
    mPts   = allocArray<Vec>(MAX_PTS);
    mStr   = allocArray<char>(MAX_STR);
    if (!mCmds || !mPrims || !mPts || !mStr) Serial.println("[raster] MINNET RÄCKER INTE");
    beginScratch(physW, physH);
}

void Raster::beginScratch(int physW, int physH) {
    mW = physW;
    mH = physH;
    mK = physW / LOGICAL;
    mRgb   = (uint8_t *)heap_caps_malloc(mW * BAND_LINES * 3, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    mCov   = (uint8_t *)heap_caps_malloc(mW * BAND_LINES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    mRow   = (float *)heap_caps_malloc((mW + 2) * sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    mEdgeBand = (uint16_t *)heap_caps_malloc(MAX_EDGES * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    mEdgeAct  = (uint16_t *)heap_caps_malloc(MAX_EDGES * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    mEdgeSlope = (float *)heap_caps_malloc(MAX_EDGES * sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (mRow) memset(mRow, 0, (mW + 2) * sizeof(float));
    if (!mRgb || !mCov || !mRow || !mEdgeBand || !mEdgeAct || !mEdgeSlope) Serial.println("[raster] MINNET RÄCKER INTE");
}

void Raster::shareFrame(const Raster &src) {
    mCmds = src.mCmds;   mCmdCount = src.mCmdCount;
    mPrims = src.mPrims; mPrimCount = src.mPrimCount;
    mPts = src.mPts;     mPtCount = src.mPtCount;
    mStr = src.mStr;     mStrLen = src.mStrLen;
    mBg = src.mBg;
}

void Raster::beginFrame(uint32_t bg) {
    mBg = bg;
    mCmdCount = mPrimCount = mPtCount = mStrLen = 0;
    mOverflow = false;
    setTransform();
}

void Raster::setTransform(float scale, float tx, float ty) {
    mS = scale; mTx = tx; mTy = ty;
}

void Raster::beginShape() { mShapePrim0 = mPrimCount; }

Raster::Prim *Raster::newPrim(PT t, Op op) {
    if (mPrimCount >= MAX_PRIMS) { mOverflow = true; return nullptr; }
    Prim *p = &mPrims[mPrimCount++];
    p->type = t;
    p->op   = op;
    p->npts = 0;
    return p;
}

static inline int16_t fl(float v) { return (int16_t)floorf(v); }
static inline int16_t ce(float v) { return (int16_t)ceilf(v); }

void Raster::circle(float cx, float cy, float r, Op op) {
    Prim *p = newPrim(PT::Circle, op);
    if (!p) return;
    const Vec c = map(cx, cy);
    p->a = c.x; p->b = c.y; p->c = len(r);
    p->x0 = fl(c.x - p->c - 1); p->x1 = ce(c.x + p->c + 1);
    p->y0 = fl(c.y - p->c - 1); p->y1 = ce(c.y + p->c + 1);
}

void Raster::ellipse(float cx, float cy, float rx, float ry, Op op) {
    Prim *p = newPrim(PT::Ellipse, op);
    if (!p) return;
    const Vec c = map(cx, cy);
    p->a = c.x; p->b = c.y; p->c = fmaxf(0.5f, len(rx)); p->d = fmaxf(0.5f, len(ry));
    p->x0 = fl(c.x - p->c - 1); p->x1 = ce(c.x + p->c + 1);
    p->y0 = fl(c.y - p->d - 1); p->y1 = ce(c.y + p->d + 1);
}

void Raster::rrect(float x, float y, float w, float h, float r, Op op) {
    Prim *p = newPrim(PT::RRect, op);
    if (!p) return;
    const Vec a = map(x, y);
    const float pw = len(w), ph = len(h);
    p->c = pw / 2; p->d = ph / 2;
    p->a = a.x + p->c; p->b = a.y + p->d;
    p->e = fminf(len(r), fminf(p->c, p->d));
    p->x0 = fl(a.x - 1); p->x1 = ce(a.x + pw + 1);
    p->y0 = fl(a.y - 1); p->y1 = ce(a.y + ph + 1);
}

void Raster::halfPlane(float px, float py, float nx, float ny, Op op) {
    Prim *p = newPrim(PT::Half, op);
    if (!p) return;
    const Vec a = map(px, py);
    const float l = sqrtf(nx * nx + ny * ny);
    p->a = a.x; p->b = a.y;
    p->c = l > 0 ? nx / l : 0; p->d = l > 0 ? ny / l : 1;
    p->x0 = -1; p->x1 = mW + 1; p->y0 = -1; p->y1 = mH + 1;
}

void Raster::polygon(const Vec *pts, int n, Op op) {
    if (n < 3) return;
    // A rectangle (confetti, mostly) has an exact distance function, far
    // cheaper per pixel than scan-converting four edges.
    if (n == 4) {
        Vec v[4];
        for (int i = 0; i < 4; i++) v[i] = map(pts[i].x, pts[i].y);
        const float ux = v[1].x - v[0].x, uy = v[1].y - v[0].y, wx = v[3].x - v[0].x, wy = v[3].y - v[0].y;
        const float lu = sqrtf(ux * ux + uy * uy), lw = sqrtf(wx * wx + wy * wy);
        const bool parallelogram = fabsf(v[0].x + v[2].x - v[1].x - v[3].x) < 0.01f &&
                                   fabsf(v[0].y + v[2].y - v[1].y - v[3].y) < 0.01f;
        if (parallelogram && lu > 0.01f && lw > 0.01f && fabsf(ux * wx + uy * wy) < 0.001f * lu * lw) {
            Prim *p = newPrim(PT::Box, op);
            if (!p) return;
            p->a = (v[0].x + v[2].x) / 2; p->b = (v[0].y + v[2].y) / 2;
            p->c = lu / 2; p->d = lw / 2; p->e = ux / lu; p->f = uy / lu;
            float x0 = v[0].x, y0 = v[0].y, x1 = x0, y1 = y0;
            for (const Vec &q : v) { x0 = fminf(x0, q.x); x1 = fmaxf(x1, q.x); y0 = fminf(y0, q.y); y1 = fmaxf(y1, q.y); }
            p->x0 = fl(x0) - 1; p->x1 = ce(x1) + 1; p->y0 = fl(y0) - 1; p->y1 = ce(y1) + 1;
            return;
        }
    }
    if (mPtCount + n > MAX_PTS) { mOverflow = true; return; }
    Prim *p = newPrim(PT::Poly, op);
    if (!p) return;
    p->pt0 = mPtCount; p->npts = n;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) {
        const Vec v = map(pts[i].x, pts[i].y);
        mPts[mPtCount++] = v;
        x0 = fminf(x0, v.x); x1 = fmaxf(x1, v.x);
        y0 = fminf(y0, v.y); y1 = fmaxf(y1, v.y);
    }
    p->x0 = fl(x0) - 1; p->x1 = ce(x1) + 1; p->y0 = fl(y0) - 1; p->y1 = ce(y1) + 1;
}

void Raster::polyline(const Vec *pts, int n, float width) {
    if (n < 2) return;
    if (mPtCount + n > MAX_PTS) { mOverflow = true; return; }
    Prim *p = newPrim(PT::Line, Op::Add);
    if (!p) return;
    p->pt0 = mPtCount; p->npts = n;
    p->a = len(width) / 2;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) {
        const Vec v = map(pts[i].x, pts[i].y);
        mPts[mPtCount++] = v;
        x0 = fminf(x0, v.x); x1 = fmaxf(x1, v.x);
        y0 = fminf(y0, v.y); y1 = fmaxf(y1, v.y);
    }
    const float m = p->a + 1;
    p->x0 = fl(x0 - m); p->x1 = ce(x1 + m); p->y0 = fl(y0 - m); p->y1 = ce(y1 + m);
}

void Raster::arc(float cx, float cy, float r, float a0, float a1, float width) {
    Prim *p = newPrim(PT::Arc, Op::Add);
    if (!p) return;
    const Vec c = map(cx, cy);
    p->a = c.x; p->b = c.y; p->c = len(r); p->d = a0; p->e = a1; p->f = len(width) / 2;
    const float m = p->c + p->f + 1;
    p->x0 = fl(c.x - m); p->x1 = ce(c.x + m); p->y0 = fl(c.y - m); p->y1 = ce(c.y + m);
}

void Raster::glow(float cx, float cy, float r, float w, uint32_t rgb, float alpha) {
    beginShape();
    Prim *p = newPrim(PT::Glow, Op::Add);
    if (!p) return;
    const Vec c = map(cx, cy);
    p->a = c.x; p->b = c.y; p->c = len(r); p->d = fmaxf(1, len(w));
    const float m = p->c + p->d;
    p->x0 = fl(fmaxf(-2, c.x - m)); p->x1 = ce(fminf(mW + 2, c.x + m));
    p->y0 = fl(fmaxf(-2, c.y - m)); p->y1 = ce(fminf(mH + 2, c.y + m));
    endShape(rgb, alpha);
}

void Raster::endShape(uint32_t rgb, float alpha) {
    const uint16_t n = mPrimCount - mShapePrim0;
    if (!n || alpha <= 0.004f) { mPrimCount = mShapePrim0; return; }
    if (mCmdCount >= MAX_CMDS) { mOverflow = true; mPrimCount = mShapePrim0; return; }

    // The shape's extent is the union of what it adds; cuts can only shrink it.
    int16_t x0 = INT16_MAX, y0 = INT16_MAX, x1 = INT16_MIN, y1 = INT16_MIN;
    for (uint16_t i = mShapePrim0; i < mPrimCount; i++) {
        const Prim &p = mPrims[i];
        if (p.op != Op::Add) continue;
        x0 = min(x0, p.x0); y0 = min(y0, p.y0); x1 = max(x1, p.x1); y1 = max(y1, p.y1);
    }
    x0 = max<int16_t>(x0, 0); y0 = max<int16_t>(y0, 0);
    x1 = min<int16_t>(x1, mW); y1 = min<int16_t>(y1, mH);
    if (x0 >= x1 || y0 >= y1) { mPrimCount = mShapePrim0; return; }

    Cmd &c = mCmds[mCmdCount++];
    c.isText = false;
    c.prim0 = mShapePrim0; c.nprims = n;
    c.rgb = rgb; c.alpha = (uint8_t)(clamp01(alpha) * 255 + 0.5f);
    c.x0 = x0; c.y0 = y0; c.x1 = x1; c.y1 = y1;
}

void Raster::text(FontId fid, const char *utf8, float x, float y, Align a, uint32_t rgb, float alpha) {
    if (!utf8 || !*utf8 || alpha <= 0.004f) return;
    const size_t n = strlen(utf8) + 1;
    if (mCmdCount >= MAX_CMDS || mStrLen + n > MAX_STR) { mOverflow = true; return; }
    const Font &f = *FONT_TABLE[fid];
    const Vec p = map(x, y);
    const float w = physWidth(f, utf8);
    const float pen = a == Align::Left ? p.x : (a == Align::Center ? p.x - w / 2 : p.x - w);

    Cmd &c = mCmds[mCmdCount++];
    c.isText = true;
    c.str0 = mStrLen;
    memcpy(mStr + mStrLen, utf8, n);
    mStrLen += n;
    c.font = fid; c.align = a;
    c.tx = pen; c.ty = p.y + f.midToBase;
    c.rgb = rgb; c.alpha = (uint8_t)(clamp01(alpha) * 255 + 0.5f);
    c.x0 = max(0, (int)floorf(pen) - 2);
    c.x1 = min(mW, (int)ceilf(pen + w) + 2);
    c.y0 = max(0, (int)floorf(c.ty - f.px * 1.1f));
    c.y1 = min(mH, (int)ceilf(c.ty + f.px * 0.4f));
    if (c.x0 >= c.x1 || c.y0 >= c.y1) mCmdCount--;
}

float Raster::textWidth(FontId fid, const char *utf8) const {
    return physWidth(*FONT_TABLE[fid], utf8) / (mK * mS);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Rasterizing
// ─────────────────────────────────────────────────────────────────────────────
void Raster::renderBand(int y0, int lines, uint16_t *out, bool rotated) {
    // In the logical frame a rotated display shows its band at the mirrored rows.
    const int by0 = rotated ? mH - y0 - lines : y0;
    const int by1 = by0 + lines;
    const uint16_t bv = ((mBg >> 8) & 0xF800) | ((mBg >> 5) & 0x07E0) | ((mBg >> 3) & 0x001F);
    const uint16_t bgOut = (uint16_t)((bv >> 8) | (bv << 8));

    // Nothing drawn here: the band is just the background.
    bool empty = true;
    for (uint16_t i = 0; i < mCmdCount && empty; i++)
        if (mCmds[i].y1 > by0 && mCmds[i].y0 < by1) empty = false;
    if (empty) {
        uint32_t *o = (uint32_t *)out;
        for (int i = 0, n = mW * lines / 2; i < n; i++) o[i] = bgOut * 0x10001u;
        return;
    }

    // Only the columns some command touches need the RGB888 buffer; the rest
    // of the band goes straight out as background.
    int sx0 = mW, sx1 = 0;
    for (uint16_t i = 0; i < mCmdCount; i++) {
        const Cmd &c = mCmds[i];
        if (c.y1 <= by0 || c.y0 >= by1) continue;
        sx0 = min<int>(sx0, max<int>(0, c.x0));
        sx1 = max<int>(sx1, min<int>(mW, c.x1));
    }
    if (sx1 < sx0) sx1 = sx0;

    const uint8_t bR = mBg >> 16, bG = mBg >> 8, bB = mBg;
    for (int y = 0; y < lines; y++) {
        uint8_t *px = mRgb + (y * mW + sx0) * 3;
        for (int x = sx0; x < sx1; x++) { *px++ = bR; *px++ = bG; *px++ = bB; }
    }

    for (uint16_t i = 0; i < mCmdCount; i++) {
        const Cmd &c = mCmds[i];
        if (c.y1 <= by0 || c.y0 >= by1) continue;
        if (c.isText) runText(c, by0, by1);
        else          runShape(c, by0, by1);
    }

    // RGB888 → RGB565, big-endian on the wire. Rotated, the band is written
    // back to front.
    const int n = mW * lines;
    const int step = rotated ? -1 : 1;
    for (int y = 0; y < lines; y++) {
        uint16_t *o = out + (rotated ? n - 1 - y * mW : y * mW);
        int x = 0;
        for (; x < sx0; x++, o += step) *o = bgOut;
        const uint8_t *s = mRgb + (y * mW + sx0) * 3;
        for (; x < sx1; x++, s += 3, o += step) {
            const uint16_t v = ((s[0] & 0xF8) << 8) | ((s[1] & 0xFC) << 3) | (s[2] >> 3);
            *o = (uint16_t)((v >> 8) | (v << 8));
        }
        for (; x < mW; x++, o += step) *o = bgOut;
    }
}

// Blends straight into the band, no coverage mask. Only walks the part of each
// row that is lit and on the round display; corners of the panel can't be seen.
void Raster::runGlow(const Cmd &c, int by0, int by1) {
    static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const Prim p = mPrims[c.prim0];
    const int ry0 = max<int>(c.y0, by0), ry1 = min<int>(c.y1, by1);
    const float out = p.c + p.d, in = p.c - p.d, out2 = out * out, in2 = in > 0 ? in * in : -1.0f;
    const float iw = 1.0f / p.d, half = mW * 0.5f;
    const int32_t cr = (c.rgb >> 16) & 0xFF, cg = (c.rgb >> 8) & 0xFF, cb = c.rgb & 0xFF;
    const float peak = c.alpha * 257.0f;                        // alpha in 1/65536
    for (int y = ry0; y < ry1; y++) {
        const float dy = y + 0.5f - p.b, dy2 = dy * dy, sy = y + 0.5f - mH * 0.5f;
        if (dy2 >= out2 || sy * sy >= half * half) continue;
        const float wo = sqrtFast(out2 - dy2), ws = sqrtFast(half * half - sy * sy);
        const int xa = max<int>(c.x0, max<int>((int)(p.a - wo), (int)(half - ws)));
        const int xb = min<int>(c.x1, min<int>((int)(p.a + wo) + 1, (int)(half + ws) + 1));
        int ha = xb, hb = xb;                                     // the dark hole in the middle
        if (in2 > dy2) {
            const float wi = sqrtFast(in2 - dy2);
            ha = (int)(p.a - wi) + 1; hb = (int)(p.a + wi);
            if (hb <= ha) ha = hb = xb;
        }
        const uint8_t *bay = BAYER[y & 3];
        for (int x = xa; x < xb; x++) {
            if (x >= ha && x < hb) { x = hb - 1; continue; }
            const float dx = x + 0.5f - p.a;
            const float d = sqrtFast(dx * dx + dy2) - p.c, k = 1 - (d < 0 ? -d : d) * iw;
            if (k <= 0) continue;
            const int32_t a = (int32_t)(peak * k * k);
            if (a < 256) continue;
            uint8_t *q = mRgb + ((y - by0) * mW + x) * 3;
            const int32_t n = bay[x & 3];
            const int32_t vr = q[0] + (((cr - q[0]) * a) >> 16) + (n >> 1);
            const int32_t vg = q[1] + (((cg - q[1]) * a) >> 16) + (n >> 2);
            const int32_t vb = q[2] + (((cb - q[2]) * a) >> 16) + (n >> 1);
            // stored already cut to RGB565, so a second glow on top starts clean
            q[0] = (uint8_t)(min<int32_t>(vr, 255) & 0xF8);
            q[1] = (uint8_t)(min<int32_t>(vg, 255) & 0xFC);
            q[2] = (uint8_t)(min<int32_t>(vb, 255) & 0xF8);
        }
    }
}

void Raster::runShape(const Cmd &c, int by0, int by1) {
    if (mPrims[c.prim0].type == PT::Glow) { runGlow(c, by0, by1); return; }
    const int rx0 = c.x0, rx1 = c.x1;
    const int ry0 = max<int>(c.y0, by0), ry1 = min<int>(c.y1, by1);
    for (int y = ry0; y < ry1; y++) memset(mCov + (y - by0) * mW + rx0, 0, rx1 - rx0);

    for (uint16_t i = 0; i < c.nprims; i++) primCoverage(mPrims[c.prim0 + i], rx0, ry0, rx1, ry1, by0);

    const uint8_t cr = c.rgb >> 16, cg = c.rgb >> 8, cb = c.rgb, alpha = c.alpha;
    for (int y = ry0; y < ry1; y++) {
        const uint8_t *cov = mCov + (y - by0) * mW;
        uint8_t *d = mRgb + ((y - by0) * mW + rx0) * 3;
        for (int x = rx0; x < rx1; x++, d += 3) {
            const uint8_t m = cov[x];
            if (!m) continue;
            const uint32_t a = (uint32_t)m * alpha / 255;
            if (a >= 255) { d[0] = cr; d[1] = cg; d[2] = cb; continue; }
            d[0] = (uint8_t)((cr * a + d[0] * (255 - a)) / 255);
            d[1] = (uint8_t)((cg * a + d[1] * (255 - a)) / 255);
            d[2] = (uint8_t)((cb * a + d[2] * (255 - a)) / 255);
        }
    }
}

void Raster::primCoverage(const Prim &shape, int rx0, int ry0, int rx1, int ry1, int by0) {
    // Coverage stores are uint8_t and may alias anything: work on a copy so
    // the shape stays in registers instead of being reloaded from PSRAM.
    const Prim p = shape;
    if (p.type == PT::Poly) { polyCoverage(p, rx0, ry0, rx1, ry1, by0); return; }
    if (p.type == PT::Line) { lineCoverage(p, rx0, ry0, rx1, ry1, by0); return; }
    if (p.type == PT::Arc)  { arcCoverage(p, rx0, ry0, rx1, ry1, by0); return; }

    // Add and Sub only touch the primitive's own box; Int clears everything outside it.
    int x0 = max<int>(rx0, p.x0), x1 = min<int>(rx1, p.x1);
    int y0 = max<int>(ry0, p.y0), y1 = min<int>(ry1, p.y1);
    if (p.op == Op::Int) {
        for (int y = ry0; y < ry1; y++) {
            uint8_t *row = mCov + (y - by0) * mW;
            for (int x = rx0; x < rx1; x++)
                if (y < y0 || y >= y1 || x < x0 || x >= x1) row[x] = 0;
        }
    }
    if (x0 >= x1 || y0 >= y1) return;

    // Coverage is 0 for d ≥ ½ and 255 for d ≤ −½. For circles and rounded
    // corners that's decidable on the squared distance, so sqrtf only runs on
    // the one-pixel anti-aliased rim.
    const float rr = p.type == PT::Circle ? p.c : p.e;
    const float outer2 = (rr + 0.5f) * (rr + 0.5f);
    const float inner2 = rr > 0.5f ? (rr - 0.5f) * (rr - 0.5f) : -1.0f;
    const float ellIc = p.type == PT::Ellipse ? 1.0f / p.c : 0, ellId = p.type == PT::Ellipse ? 1.0f / p.d : 0;

    for (int y = y0; y < y1; y++) {
        uint8_t *row = mCov + (y - by0) * mW;
        const float fy = y + 0.5f;
        // A rounded rect's rows between the corners are solid across the
        // middle: write that span in one go and evaluate only the edges.
        // Between the corners (qy ≤ 0) that's |dx| ≤ c − ½; on a corner row
        // only the part between the corner circles, |dx| ≤ c − e, if the row
        // is at least half a pixel inside.
        int solid0 = x1, solid1 = x1;
        if (p.type == PT::RRect && p.op == Op::Add) {
            const float qy = fabsf(fy - p.b) - (p.d - p.e);
            if (qy - p.e <= -0.5f) {
                const float hw = qy <= 0 ? p.c - 0.5f : p.c - p.e;
                solid0 = max<int>(x0, ce(p.a - hw - 0.5f));
                solid1 = min<int>(x1, fl(p.a + hw - 0.5f) + 1);
                if (solid1 <= solid0) solid0 = solid1 = x1;
            }
        }
        for (int x = x0; x < x1; x++) {
            if (x == solid0) { memset(row + x, 255, solid1 - x); x = solid1 - 1; continue; }
            const float fx = x + 0.5f;
            float d;
            switch (p.type) {
                case PT::Circle: {
                    const float dx = fx - p.a, dy = fy - p.b;
                    const float s2 = dx * dx + dy * dy;
                    d = s2 >= outer2 ? 1.0f : s2 <= inner2 ? -1.0f : sqrtFast(s2) - p.c;
                    break;
                }
                case PT::Ellipse: {
                    const float px = fx - p.a, py = fy - p.b;
                    const float u = px * ellIc, v = py * ellId;
                    const float k0 = sqrtFast(u * u + v * v);
                    const float u2 = px * ellIc * ellIc, v2 = py * ellId * ellId;
                    const float q1 = u2 * u2 + v2 * v2;          // k1², k1 > 1e-6
                    d = q1 > 1e-12f ? k0 * (k0 - 1) * rsqrtFast(q1) : -minF(p.c, p.d);
                    break;
                }
                case PT::RRect: {
                    const float qx = fabsf(fx - p.a) - (p.c - p.e);
                    const float qy = fabsf(fy - p.b) - (p.d - p.e);
                    if (qx <= 0 || qy <= 0) { d = maxF(qx, qy) - p.e; break; }    // straight edge or inside
                    const float s2 = qx * qx + qy * qy;                             // corner
                    d = s2 >= outer2 ? 1.0f : s2 <= inner2 ? -1.0f : sqrtFast(s2) - p.e;
                    break;
                }
                case PT::Box: {                                  // rotated rectangle
                    const float px = fx - p.a, py = fy - p.b;
                    const float qx = fabsf(px * p.e + py * p.f) - p.c;
                    const float qy = fabsf(py * p.e - px * p.f) - p.d;
                    d = qx > 0 && qy > 0 ? sqrtFast(qx * qx + qy * qy) : maxF(qx, qy);
                    break;
                }
                case PT::Half:
                    d = -((fx - p.a) * p.c + (fy - p.b) * p.d);
                    break;
                default: d = 1; break;
            }
            const uint8_t cv = covOf(d);
            switch (p.op) {
                case Op::Add: if (cv > row[x]) row[x] = cv; break;
                case Op::Sub: row[x] = (uint8_t)(row[x] * (255 - cv) / 255); break;
                case Op::Int: if (cv < row[x]) row[x] = cv; break;
            }
        }
    }
}

// A stroked arc with round caps; always Op::Add. Inside the sweep the distance
// is to the ring, outside it to the nearer cap. A pixel more than half a
// pixel off the ring is blank whatever its angle, so each row only walks the
// ring's spans; and since a cap is never closer than the ring it sits on, the
// caps can be added afterwards as two small discs without changing a pixel
// inside the sweep. Sweep membership is two cross products against the end
// directions, both ≥ 0 for sweeps up to half a turn, either for longer ones.
void Raster::arcCoverage(const Prim &shape, int rx0, int ry0, int rx1, int ry1, int by0) {
    const Prim p = shape;
    const int x0 = max<int>(rx0, p.x0), x1 = min<int>(rx1, p.x1);
    const int y0 = max<int>(ry0, p.y0), y1 = min<int>(ry1, p.y1);
    if (x0 >= x1 || y0 >= y1) return;

    const float out = p.c + p.f + 0.5f, in = p.c - p.f - 0.5f;
    const float out2 = out * out, in2 = in > 0 ? in * in : -1.0f;
    const float sIn = p.c - p.f + 0.5f, sOut = p.c + p.f - 0.5f;     // solid between these radii
    const float solidIn2 = sIn > 0 ? sIn * sIn : 0, solidOut2 = sOut > sIn ? sOut * sOut : -1.0f;
    const float ux0 = cosf(p.d), uy0 = sinf(p.d), ux1 = cosf(p.e), uy1 = sinf(p.e);
    const float span = p.e - p.d;
    enum { NONE, SHORT, LONG, FULL } sweep = span < 0 ? NONE : span <= 3.14159265f ? SHORT : span < 6.2831853f ? LONG : FULL;

    if (sweep != NONE)
        for (int y = y0; y < y1; y++) {
            const float dy = y + 0.5f - p.b, dy2 = dy * dy;
            if (dy2 >= out2) continue;
            // the row's outer span, and the hole inside the ring (both a pixel generous)
            const float wo = sqrtFast(out2 - dy2);
            const int xa = max<int>(x0, (int)(p.a - wo) - 1), xb = min<int>(x1, (int)(p.a + wo) + 2);
            int ha = xb, hb = xb;
            if (in2 > dy2) {
                const float wi = sqrtFast(in2 - dy2);
                ha = (int)(p.a - wi) + 2; hb = (int)(p.a + wi) - 2;
                if (hb <= ha) ha = hb = xb;
            }
            uint8_t *row = mCov + (y - by0) * mW;
            for (int x = xa; x < xb; x++) {
                if (x == ha) { x = hb - 1; continue; }
                const float dx = x + 0.5f - p.a, s2 = dx * dx + dy * dy;
                if (s2 >= out2 || s2 <= in2) continue;
                const bool from0 = ux0 * dy - uy0 * dx >= 0, to1 = dx * uy1 - dy * ux1 >= 0;
                if (!(sweep == FULL || (sweep == SHORT && from0 && to1) || (sweep == LONG && (from0 || to1)))) continue;
                if (s2 >= solidIn2 && s2 <= solidOut2) { row[x] = 255; continue; }
                const uint8_t cv = covOf(fabsf(sqrtFast(s2) - p.c) - p.f);
                if (cv > row[x]) row[x] = cv;
            }
        }

    const float cap2 = (p.f + 0.5f) * (p.f + 0.5f);
    const float ends[2][2] = {{p.a + ux0 * p.c, p.b + uy0 * p.c}, {p.a + ux1 * p.c, p.b + uy1 * p.c}};
    for (const auto &e : ends) {
        const int cx0 = max<int>(x0, fl(e[0] - p.f - 1)), cx1 = min<int>(x1, ce(e[0] + p.f + 1));
        const int cy0 = max<int>(y0, fl(e[1] - p.f - 1)), cy1 = min<int>(y1, ce(e[1] + p.f + 1));
        for (int y = cy0; y < cy1; y++) {
            uint8_t *row = mCov + (y - by0) * mW;
            const float dy = y + 0.5f - e[1];
            for (int x = cx0; x < cx1; x++) {
                const float dx = x + 0.5f - e[0], c2 = dx * dx + dy * dy;
                if (c2 >= cap2) continue;
                const uint8_t cv = covOf(sqrtFast(c2) - p.f);
                if (cv > row[x]) row[x] = cv;
            }
        }
    }
}

void Raster::lineCoverage(const Prim &shape, int rx0, int ry0, int rx1, int ry1, int by0) {
    const Prim p = shape;
    const Vec *v = mPts + p.pt0;
    const float hw = p.a;
    for (uint16_t i = 0; i + 1 < p.npts; i++) {
        const Vec a = v[i], b = v[i + 1];
        const int x0 = max<int>(rx0, fl(fminf(a.x, b.x) - hw - 1));
        const int x1 = min<int>(rx1, ce(fmaxf(a.x, b.x) + hw + 1));
        const int y0 = max<int>(ry0, fl(fminf(a.y, b.y) - hw - 1));
        const int y1 = min<int>(ry1, ce(fmaxf(a.y, b.y) + hw + 1));
        // distance to the segment, with the divide hoisted out and the root only on the rim
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float l2 = dx * dx + dy * dy;
        const float inv = l2 > 1e-6f ? 1.0f / l2 : 0;
        const float outer2 = (hw + 0.5f) * (hw + 0.5f);
        const float inner2 = hw > 0.5f ? (hw - 0.5f) * (hw - 0.5f) : -1.0f;
        for (int y = y0; y < y1; y++) {
            uint8_t *row = mCov + (y - by0) * mW;
            const float py = y + 0.5f - a.y;
            for (int x = x0; x < x1; x++) {
                if (row[x] == 255) continue;
                const float px = x + 0.5f - a.x;
                float t = (px * dx + py * dy) * inv;
                t = t < 0 ? 0 : (t > 1 ? 1 : t);
                const float ex = px - dx * t, ey = py - dy * t;
                const float s2 = ex * ex + ey * ey;
                if (s2 >= outer2) continue;
                const uint8_t cv = s2 <= inner2 ? 255 : covOf(sqrtFast(s2) - hw);
                if (cv > row[x]) row[x] = cv;
            }
        }
    }
}

void Raster::polyCoverage(const Prim &shape, int rx0, int ry0, int rx1, int ry1, int by0) {
    const Prim p = shape;
    const Vec *v = mPts + p.pt0;
    const int n = p.npts;
    const int y0 = max<int>(ry0, p.y0), y1 = min<int>(ry1, p.y1);
    const int x0 = max<int>(rx0, p.x0), x1 = min<int>(rx1, p.x1);

    if (p.op == Op::Int) {           // outside the polygon's box nothing survives
        for (int y = ry0; y < ry1; y++) {
            uint8_t *row = mCov + (y - by0) * mW;
            for (int x = rx0; x < rx1; x++)
                if (y < y0 || y >= y1 || x < x0 || x >= x1) row[x] = 0;
        }
    }
    if (x0 >= x1 || y0 >= y1) return;

    constexpr int SUB = 4;
    constexpr float W = 1.0f / SUB;
    float xs[48];
    int8_t ws[48];

    // Edges that reach into this band, then per row the ones that reach into
    // that row: a curve has hundreds of edges but a scanline crosses a few.
    // Kept in polygon order so crossings sort exactly as a full walk would.
    uint16_t *band = mEdgeBand, *act = mEdgeAct;
    int nb = 0;
    bool overflow = n > MAX_EDGES;
    float *slope = mEdgeSlope;                // dx/dy per band edge: one divide per edge, not per crossing
    if (!overflow)
        for (int i = 0, j = n - 1; i < n; j = i++)
            if (maxF(v[j].y, v[i].y) > y0 && minF(v[j].y, v[i].y) < y1) {
                const float dy = v[i].y - v[j].y;
                slope[nb] = dy != 0 ? (v[i].x - v[j].x) / dy : 0;
                band[nb++] = j;
            }

    // mRow is all zeros between polygons; each row clears what it touched.
    for (int y = y0; y < y1; y++) {
        int tx0 = x1, tx1 = x0;                  // columns this row touched
        int na = 0;
        if (!overflow)
            for (int k = 0; k < nb; k++) {
                const int j = band[k], i = j + 1 == n ? 0 : j + 1;
                if (maxF(v[j].y, v[i].y) > y && minF(v[j].y, v[i].y) < y + 1) act[na++] = k;
            }
        for (int s = 0; s < SUB; s++) {
            const float sy = y + (s + 0.5f) * W;
            int m = 0;
            const int edges = overflow ? n : na;
            for (int e = 0; e < edges; e++) {
                const int j = overflow ? (e + n - 1) % n : band[act[e]], i = j + 1 == n ? 0 : j + 1;
                const float ay = v[j].y, by = v[i].y;
                if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) {
                    if (m >= 48) break;
                    xs[m] = v[j].x + (sy - ay) * (overflow ? (v[i].x - v[j].x) / (by - ay) : slope[act[e]]);
                    ws[m] = by > ay ? 1 : -1;
                    // insertion sort as we go
                    int k = m++;
                    while (k > 0 && xs[k - 1] > xs[k]) {
                        const float tx = xs[k]; xs[k] = xs[k - 1]; xs[k - 1] = tx;
                        const int8_t tw = ws[k]; ws[k] = ws[k - 1]; ws[k - 1] = tw;
                        k--;
                    }
                }
            }
            int wind = 0;
            float start = 0;
            for (int k = 0; k < m; k++) {
                const int prev = wind;
                wind += ws[k];
                if (prev == 0 && wind != 0) start = xs[k];
                else if (prev != 0 && wind == 0) {
                    float xa = maxF(start, (float)x0), xb = minF(xs[k], (float)x1);
                    if (xb <= xa) continue;
                    const int ia = (int)xa, ib = (int)xb;
                    tx0 = min(tx0, ia); tx1 = max(tx1, min(ib + 1, x1));
                    if (ia == ib) { mRow[ia] += (xb - xa) * W; continue; }
                    mRow[ia] += (ia + 1 - xa) * W;
                    for (int q = ia + 1; q < ib; q++) mRow[q] += W;
                    if (ib < x1) mRow[ib] += (xb - ib) * W;
                }
            }
        }
        uint8_t *row = mCov + (y - by0) * mW;
        if (tx1 < tx0) tx1 = tx0;
        if (p.op == Op::Int) {                   // untouched columns are outside
            memset(row + x0, 0, tx0 - x0);
            memset(row + tx1, 0, x1 - tx1);
        }
        for (int x = tx0; x < tx1; x++) {
            const uint8_t cv = (uint8_t)(clamp01(mRow[x]) * 255 + 0.5f);
            mRow[x] = 0;
            switch (p.op) {
                case Op::Add: if (cv > row[x]) row[x] = cv; break;
                case Op::Sub: if (cv) row[x] = (uint8_t)(row[x] * (255 - cv) / 255); break;
                case Op::Int: if (cv < row[x]) row[x] = cv; break;
            }
        }
    }
}

void Raster::runText(const Cmd &c, int by0, int by1) {
    const Font &f = *FONT_TABLE[c.font];
    const uint8_t cr = c.rgb >> 16, cg = c.rgb >> 8, cb = c.rgb;
    const char *s = mStr + c.str0;
    float pen = c.tx;
    const int base = (int)lroundf(c.ty);
    while (*s) {
        const Glyph *g = glyphOrFallback(f, utf8Next(s));
        if (!g) continue;
        const int gx = (int)lroundf(pen) + g->x;
        const int gy = base + g->y;
        pen += g->adv;
        if (!g->w || gy >= by1 || gy + g->h <= by0) continue;
        const int stride = (g->w + 1) / 2;
        const uint8_t *bits = f.bits + g->off;
        for (int row = max(0, by0 - gy); row < g->h && gy + row < by1; row++) {
            const int y = gy + row;
            uint8_t *d = mRgb + ((y - by0) * mW) * 3;
            for (int col = 0; col < g->w; col++) {
                const int x = gx + col;
                if (x < 0 || x >= mW) continue;
                const uint8_t b = bits[row * stride + col / 2];
                const uint8_t nib = (col & 1) ? (b & 0x0F) : (b >> 4);
                if (!nib) continue;
                const uint32_t a = (uint32_t)nib * 17 * c.alpha / 255;
                uint8_t *p = d + x * 3;
                p[0] = (uint8_t)((cr * a + p[0] * (255 - a)) / 255);
                p[1] = (uint8_t)((cg * a + p[1] * (255 - a)) / 255);
                p[2] = (uint8_t)((cb * a + p[2] * (255 - a)) / 255);
            }
        }
    }
}
