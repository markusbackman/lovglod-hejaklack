#pragma once
#include "platform.h"
#include "font.h"

// ─────────────────────────────────────────────────────────────────────────────
//  A small anti-aliased vector rasterizer for the face.
//
//  The face draws into a display list in face.js's 412×412 logical space.
//  renderBand() then rasterizes the list one horizontal band at a time into a
//  small buffer, so no full framebuffer is needed and the band in flight over
//  SPI overlaps with rendering the next one.
//
//  A *shape* is a list of primitives combined into one coverage mask and then
//  filled with one colour and alpha:
//      ADD  union          (max)
//      SUB  cut away       (cov × (1 − c))   — eyelids cutting into an eye
//      INT  intersect      (min)             — tongue clipped to the mouth
//  Circles, ellipses, rounded rects, half-planes and arcs use signed distance
//  fields; polygons use scanline coverage with 4 sub-rows; polylines are
//  capsules per segment. Text is blitted from 4-bit glyph tables.
// ─────────────────────────────────────────────────────────────────────────────

enum class Op : uint8_t { Add, Sub, Int };
enum class Align : uint8_t { Left, Center, Right };

struct Vec { float x, y; };

class Raster {
public:
    static constexpr float LOGICAL = 412.0f;

    void begin(int physW, int physH);
    // A second rasterizer for another core: its own band scratch, no display
    // list of its own. shareFrame() points it at the owner's finished frame;
    // renderBand() only reads the list, so both can render bands at once.
    void beginScratch(int physW, int physH);
    void shareFrame(const Raster &src);
    int  width()  const { return mW; }
    int  height() const { return mH; }

    // ── building the frame ──
    void beginFrame(uint32_t bg);
    // Logical-space transform applied to everything added after it:
    // p' = p × scale + (tx, ty). Mirrors the canvas translate/scale in face.js.
    void setTransform(float scale = 1, float tx = 0, float ty = 0);

    void beginShape();
    void circle(float cx, float cy, float r, Op op = Op::Add);
    void ellipse(float cx, float cy, float rx, float ry, Op op = Op::Add);
    void rrect(float x, float y, float w, float h, float r, Op op = Op::Add);
    // Inside is where dot(p − p0, n) > 0; n need not be unit length.
    void halfPlane(float px, float py, float nx, float ny, Op op = Op::Add);
    void polygon(const Vec *pts, int n, Op op = Op::Add);
    void polyline(const Vec *pts, int n, float width);               // round caps, Add only
    void arc(float cx, float cy, float r, float a0, float a1, float width);  // round caps, Add only
    void endShape(uint32_t rgb, float alpha = 1);
    // Soft light, a shape of its own: strongest at distance r from the centre,
    // gone at r ± w. r = 0 is a spot, r near the edge lights the rim. Dithered,
    // since a fade to black in RGB565 shows its steps.
    void glow(float cx, float cy, float r, float w, uint32_t rgb, float alpha);

    // y is the em middle (canvas textBaseline = 'middle').
    void text(FontId f, const char *utf8, float x, float y, Align a, uint32_t rgb, float alpha = 1);
    float textWidth(FontId f, const char *utf8) const;   // logical units

    // ── output ──
    // Rasterizes physical lines y0 … y0+lines-1 into out (RGB565, panel byte
    // order). rotated = the display is mounted upside down.
    void renderBand(int y0, int lines, uint16_t *out, bool rotated);

    // Stats for the debug page.
    uint16_t lastCmds() const { return mCmdCount; }
    bool     overflowed() const { return mOverflow; }

private:
    enum class PT : uint8_t { Circle, Ellipse, RRect, Half, Poly, Line, Arc, Box, Glow };
    struct Prim {
        PT   type;
        Op   op;
        uint16_t pt0, npts;       // into mPts (Poly, Line)
        float a, b, c, d, e, f;   // shape parameters, physical pixels
        int16_t x0, y0, x1, y1;   // bbox, physical, inclusive-exclusive
    };
    struct Cmd {
        bool     isText;
        uint16_t prim0, nprims;   // shape
        uint16_t str0;            // text: into mStr
        FontId   font;
        Align    align;
        float    tx, ty;          // text pen (physical)
        uint32_t rgb;
        uint8_t  alpha;
        int16_t  x0, y0, x1, y1;
    };

    static constexpr int MAX_CMDS  = 480;
    static constexpr int MAX_PRIMS = 900;
    static constexpr int MAX_PTS   = 4000;
    static constexpr int MAX_STR   = 1024;
    static constexpr int MAX_EDGES = 512;     // polygons with more are walked whole

    int   mW = 0, mH = 0;
    float mK = 1;                         // logical → physical
    float mS = 1, mTx = 0, mTy = 0;       // logical transform
    uint32_t mBg = 0;

    Cmd   *mCmds = nullptr;   uint16_t mCmdCount = 0;
    Prim  *mPrims = nullptr;  uint16_t mPrimCount = 0;
    Vec   *mPts = nullptr;    uint16_t mPtCount = 0;
    char  *mStr = nullptr;    uint16_t mStrLen = 0;
    bool   mOverflow = false;
    uint16_t mShapePrim0 = 0;

    uint8_t *mRgb = nullptr;              // band in RGB888, w × BAND_LINES × 3
    uint8_t *mCov = nullptr;              // coverage mask, w × BAND_LINES
    float   *mRow = nullptr;              // polygon row accumulator, w + 2
    uint16_t *mEdgeBand = nullptr, *mEdgeAct = nullptr;   // polygon edges in the band / row
    float    *mEdgeSlope = nullptr;                       // dx/dy of each band edge

    Vec  map(float x, float y) const { return {(x * mS + mTx) * mK, (y * mS + mTy) * mK}; }
    float len(float l) const { return l * mS * mK; }
    Prim *newPrim(PT t, Op op);

    void runShape(const Cmd &c, int by0, int by1);
    void runGlow(const Cmd &c, int by0, int by1);
    void runText(const Cmd &c, int by0, int by1);
    void primCoverage(const Prim &p, int rx0, int ry0, int rx1, int ry1, int by0);
    void polyCoverage(const Prim &p, int rx0, int ry0, int rx1, int ry1, int by0);
    void lineCoverage(const Prim &p, int rx0, int ry0, int rx1, int ry1, int by0);
    void arcCoverage(const Prim &p, int rx0, int ry0, int rx1, int ry1, int by0);
};

// UTF-8 → code point; advances s.
uint32_t utf8Next(const char *&s);
