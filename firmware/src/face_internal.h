#pragma once
// Shared by face.cpp and face_life.cpp, and nobody else.
#include "face.h"

static constexpr float SIZE = 412.0f;
static constexpr float KPI = 3.14159265f;

// ── math helpers ────────────────────────────────────────────────────────────
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float easeIO(float t) { return t < 0.5f ? 2 * t * t : 1 - powf(-2 * t + 2, 2) / 2; }
static inline float easeO(float t) { return 1 - powf(1 - t, 3); }
static inline float easeI(float t) { return t * t * t; }
static inline float bump(float t) { return sinf(clampf(t, 0, 1) * KPI); }
static inline float wob(float t, float f = 1, float p = 0) { return sinf(t * f * 6.2832f + p); }
// in-hold-out envelope
static inline float hold(float u, float in, float outFrom) {
    if (u < in) return easeO(u / in);
    if (u > outFrom) return 1 - easeIO((u - outFrom) / (1 - outFrom));
    return 1;
}

float frand();                        // 0 … 1

// ── acts ────────────────────────────────────────────────────────────────────
enum ActId : uint8_t {
    A_BLINK, A_DOUBLE_BLINK, A_GLANCE, A_YAWN, A_GOAL_US, A_GOAL_THEM, A_PENALTY_US, A_PENALTY_THEM,
    A_SHOT_US, A_SHOT_THEM, A_PERIOD_END, A_FACEOFF, A_FINAL_WIN, A_FINAL_LOSS,
    A_TICKLE, A_HUG, A_LIFTED, A_PUT_DOWN, A_SHAKE, A_MOTION, A_WAKE,
    // life.js: LIFE_ACTS. The moments come first, in the order of MOMENTS.
    A_SMILE, A_WINK, A_PUCK, A_LEAF, A_SNOW, A_HUM, A_FIKA, A_DREAM, A_PEEK, A_SCARF, A_CUP, A_RETELL, A_LOVE,
    A_MORNING, A_HELLO, A_HOP, A_WALKON_IN, A_RANK_UP, A_RANK_DOWN, A_PENALTY_KILLED, A_WELCOME,
    A_OVERTIME_START, A_SHOOTOUT_START, A_SO_SHOT_US, A_SO_SHOT_THEM, A_SO_GOAL_US, A_SO_GOAL_THEM,
    A_CANT_LOOK, A_NAILS, A_HOPE,         // NERVES
    A_COUNT
};
constexpr uint8_t FIRST_MOMENT = A_SMILE;
constexpr int     MOMENT_COUNT = A_LOVE - A_SMILE + 1;

struct ActDef { const char *name; float dur; uint8_t priority; };
extern const ActDef ACT_DEFS[A_COUNT];

Pose lifeActPose(uint8_t id, float u, float s);      // acts from A_SMILE on
