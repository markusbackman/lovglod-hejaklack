#include "face_internal.h"
#include <string.h>
#include <stdio.h>

// ─────────────────────────────────────────────────────────────────────────────
//  Port of ../face/js/face.js. Section order follows the JS.
// ─────────────────────────────────────────────────────────────────────────────

static constexpr uint32_t RED = 0xF12D2D;   // LIVE, in every theme

// ── themes (THEMES in face.js) ──────────────────────────────────────────────
static constexpr uint32_t G_FOREST = 0x124734, G_LIVE = 0x2E9E6B, G_PALE = 0x9FE3C0;
static constexpr uint32_t GOLD = 0xFFD000, GOLD_WARM = 0xF8D12B, WHITE = 0xFFFFFF, BLACK = 0x000000,
                          CREAM = 0xFFF4D6;

const char *const COLOR_ROLE_KEYS[COLOR_ROLES] = {
    "bg", "eye", "mouth", "mouthInside", "tongue", "blush", "star", "heart",
    "accent", "label", "text", "dim", "confetti1", "confetti2", "confetti3",
};

const Theme THEMES[] = {
    {"klassisk", "Klassisk",
     {BLACK, WHITE, GOLD, G_FOREST, G_LIVE, G_LIVE, GOLD, G_LIVE, GOLD, G_LIVE, WHITE, 0x7A7A7A, G_LIVE, GOLD, WHITE}},
    {"guld", "SM-guld 1987",
     {BLACK, GOLD, GOLD_WARM, 0x3A2E00, WHITE, GOLD_WARM, WHITE, GOLD, GOLD, GOLD_WARM, CREAM, 0x8A7A3A, GOLD, GOLD_WARM, WHITE}},
    {"gront", "Grönt",
     {BLACK, G_LIVE, GOLD, G_FOREST, G_PALE, G_PALE, GOLD, G_PALE, G_PALE, G_LIVE, WHITE, 0x4F7A66, G_LIVE, G_PALE, GOLD}},
    {"vitt", "Vitt",
     {BLACK, CREAM, CREAM, G_FOREST, G_LIVE, G_LIVE, GOLD, G_LIVE, CREAM, G_LIVE, CREAM, 0x8C8578, WHITE, GOLD, G_LIVE}},
    {"visir", "Grönt visir",
     {G_FOREST, WHITE, GOLD, 0x071912, G_LIVE, GOLD, GOLD, GOLD, GOLD, G_PALE, WHITE, 0x9FBFB0, GOLD, WHITE, G_PALE}},
};
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

const Theme *findTheme(const char *key) {
    for (int i = 0; i < THEME_COUNT; i++)
        if (!strcmp(THEMES[i].key, key)) return &THEMES[i];
    return nullptr;
}

// Deterministic per boot is fine; this only picks blinks and confetti.
static uint32_t gRng = 0x9E3779B9;
float frand() {
    gRng ^= gRng << 13; gRng ^= gRng >> 17; gRng ^= gRng << 5;
    return (gRng & 0xFFFFFF) / 16777216.0f;
}

// ── pose ────────────────────────────────────────────────────────────────────
static_assert(sizeof(Pose) == Pose::N * sizeof(float), "Pose must be a flat float array");

Pose Pose::neutral() {
    Pose p;
    float *f = p.f();
    for (int i = 0; i < N; i++) f[i] = 0;
    p.eyeOpen = 1; p.eyeW = 1; p.eyeH = 1; p.eyeSpread = 1;
    p.mouthW = 1; p.mouthCurve = 0.45f; p.faceScale = 1;
    return p;
}

Pose Pose::partial() {
    Pose p;
    float *f = p.f();
    for (int i = 0; i < N; i++) f[i] = NAN;
    return p;
}

static void overlay(Pose &dst, const Pose &src, float k) {
    float *d = dst.f();
    const float *s = src.f();
    for (int i = 0; i < Pose::N; i++)
        if (!isnan(s[i])) d[i] = mix(d[i], s[i], k);
}

// ── names ───────────────────────────────────────────────────────────────────
static const char *const MOOD_KEYS[] = {
    "idle", "sleep", "drowsy", "proud", "gloomy", "matchday", "walkon", "live", "leading", "trailing", "tense",
    "pp", "pk", "intermission", "overtime", "shootout", "victory", "defeat", "held",
    "boot", "portal", "connecting", "nodata", "updating", "warmup", "portalretry",
};
static const char *const MOOD_LABELS[] = {
    "Vardag", "Sover", "Sömnig", "Vann senast", "Förlorade senast", "Matchdag", "Intåg", "Match pågår",
    "Leder", "Ligger under", "Slutspurt", "Powerplay", "Boxplay", "Paus", "Övertid", "Straffar",
    "Segerdans", "Förlust", "Upplyft", "Startar", "Setup", "Ansluter", "Ingen data", "Uppdaterar", "Uppvärmning", "WiFi svarar inte",
};
const char *moodKey(Mood m)   { return MOOD_KEYS[(int)m]; }
const char *moodLabel(Mood m) { return MOOD_LABELS[(int)m]; }

static const char *const EV_KEYS[] = {
    "goalUs", "goalThem", "penaltyUs", "penaltyThem", "shotUs", "shotThem", "faceoff", "periodEnd",
    "finalWin", "finalLoss", "tap", "longPress", "lift", "putDown", "shake", "motion", "yawn",
    "smile", "wink", "puck", "leaf", "snow", "hum", "fika", "dream", "peek", "scarf", "cup", "retell", "love",
    "morning", "hello", "walkonIn", "rankUp", "rankDown", "penaltyKilled", "welcome",
    "overtimeStart", "shootoutStart", "cantLook", "nails", "hope",
};
const char *evKey(Ev e) { return EV_KEYS[(int)e]; }
bool evFromKey(const char *key, Ev &out) {
    for (int i = 0; i < (int)Ev::COUNT; i++)
        if (!strcmp(EV_KEYS[i], key)) { out = (Ev)i; return true; }
    return false;
}

// ── MOODS ───────────────────────────────────────────────────────────────────
Pose Face::moodPose(Mood m, float t) const {
    Pose p = Pose::partial();
    switch (m) {
        case Mood::Idle:
            p.eyeOpen = 1; p.mouthCurve = 0.45f; p.eyeY = wob(t, 0.14f) * 2;
            break;
        case Mood::Sleep:
            p.eyeOpen = 0.04f; p.eyeH = 0.9f; p.mouthCurve = 0.2f; p.mouthW = 0.6f;
            p.eyeY = 8 + wob(t, 0.1f) * 3; p.mouthY = 6; p.zzz = 1; p.faceY = 6;
            break;
        case Mood::Drowsy:
            p.eyeOpen = 0.35f; p.squint = 0.3f; p.mouthCurve = 0.2f; p.mouthW = 0.7f;
            p.eyeY = 4 + wob(t, 0.12f) * 2;
            break;
        case Mood::Proud:
            p.eyeOpen = 1; p.eyeH = 1.04f; p.squint = 0.22f; p.mouthCurve = 0.95f; p.mouthOpen = 0.28f; p.mouthW = 1.1f;
            p.eyeY = wob(t, 0.14f) * 2; p.blush = 0.6f;
            break;
        case Mood::Gloomy:
            p.eyeOpen = 0.75f; p.browL = p.browR = -0.22f; p.mouthCurve = -0.35f; p.mouthW = 0.8f;
            p.eyeY = 4 + wob(t, 0.14f) * 2; p.lookY = 0.25f;
            break;
        case Mood::Matchday:
            p.eyeOpen = 1; p.eyeH = 1.05f; p.mouthCurve = 0.8f; p.mouthOpen = 0.2f;
            p.eyeY = wob(t, 0.5f) * 3; p.lookX = wob(t, 0.11f) * 0.25f;
            break;
        case Mood::Walkon:
            p.eyeOpen = 1; p.eyeH = 1.1f; p.eyeW = 1.05f; p.mouthCurve = 0.85f; p.mouthOpen = 0.45f; p.mouthW = 1.15f;
            p.eyeY = fabsf(wob(t, 1.0f)) * -6; p.faceY = fabsf(wob(t, 1.0f)) * -4;
            p.browL = p.browR = 0.08f;
            break;
        case Mood::Live:
            p.eyeOpen = 1; p.mouthCurve = 0.3f; p.mouthW = 0.9f;
            p.lookX = wob(t, 0.35f) * 0.45f + wob(t, 0.9f, 1) * 0.15f;
            p.lookY = wob(t, 0.23f, 2) * 0.1f;
            break;
        case Mood::Leading:
            p.eyeOpen = 1; p.squint = 0.35f; p.mouthCurve = 0.75f; p.mouthOpen = 0.15f;
            p.lookX = wob(t, 0.35f) * 0.4f; p.lookY = wob(t, 0.23f, 2) * 0.1f;
            break;
        case Mood::Trailing:
            p.eyeOpen = 0.9f; p.browL = p.browR = 0.22f; p.squint = 0.15f; p.mouthCurve = -0.1f; p.mouthW = 0.85f;
            p.lookX = wob(t, 0.45f) * 0.45f; p.lookY = wob(t, 0.3f, 2) * 0.1f;
            break;
        case Mood::Tense:
            p.eyeOpen = 1.05f; p.eyeW = 0.9f; p.eyeH = 1.08f; p.mouthCurve = 0.05f; p.mouthW = 0.7f; p.mouthWavy = 1;
            p.lookX = wob(t, 0.8f) * 0.5f; p.sweat = 1; p.browL = p.browR = -0.12f;
            p.faceX = wob(t, 2.3f) * 1.5f;
            break;
        case Mood::PP:
            p.eyeOpen = 0.85f; p.squint = 0.35f; p.browL = p.browR = 0.25f; p.mouthCurve = 0.7f; p.mouthOpen = 0.1f;
            p.mouthW = 1.15f; p.lookX = wob(t, 0.5f) * 0.3f;
            break;
        case Mood::PK:
            p.eyeOpen = 0.95f; p.browL = p.browR = -0.25f; p.mouthCurve = -0.15f; p.mouthW = 0.75f; p.mouthWavy = 0.5f;
            p.lookX = wob(t, 0.6f) * 0.5f; p.sweat = 0.6f;
            break;
        case Mood::Warmup:
            p.eyeOpen = 1.05f; p.eyeH = 1.1f; p.mouthCurve = 0.9f; p.mouthOpen = 0.35f; p.mouthW = 1.1f; p.blush = 0.5f;
            p.eyeY = fabsf(wob(t, 0.7f)) * -4; p.faceY = fabsf(wob(t, 0.7f)) * -4; p.lookX = wob(t, 0.2f) * 0.35f;
            break;
        case Mood::Intermission:
            p.eyeOpen = 0.7f; p.squint = 0.2f; p.mouthCurve = 0.35f; p.mouthW = 0.85f;
            p.eyeY = 3 + wob(t, 0.12f) * 2; p.lookX = wob(t, 0.07f) * 0.2f;
            break;
        case Mood::Overtime:
            p.eyeOpen = 1.1f; p.eyeW = 1.05f; p.eyeH = 1.12f; p.mouthOpen = 0.3f; p.mouthCurve = 0.1f; p.mouthW = 0.8f;
            p.lookX = wob(t, 1.1f) * 0.55f; p.browL = p.browR = 0.05f; p.sweat = 1;
            p.faceX = wob(t, 2.6f) * 2;
            break;
        case Mood::Shootout:
            p.eyeOpen = 0.55f; p.squint = 0.5f; p.eyeW = 1.1f; p.mouthOpen = 0; p.mouthCurve = 0; p.mouthW = 0.55f;
            p.lookX = 0; p.lookY = 0.2f; p.sweat = 1;
            break;
        case Mood::Victory:
            p.eyeHappy = 1; p.mouthCurve = 1; p.mouthOpen = 0.7f; p.mouthW = 1.25f; p.tongue = 0.5f;
            p.faceY = fabsf(wob(t, 1.6f)) * -10; p.eyeY = fabsf(wob(t, 1.6f)) * -4;
            p.faceX = wob(t, 0.8f) * 6; p.blush = 1;
            break;
        case Mood::Defeat:
            p.eyeOpen = 0.6f; p.browL = p.browR = -0.35f; p.mouthCurve = -0.6f; p.mouthW = 0.8f;
            p.eyeY = 10 + wob(t, 0.12f) * 2; p.lookY = 0.4f; p.faceY = 6; p.tear = 1;
            break;
        case Mood::Held:
            p.eyeOpen = 1.1f; p.eyeH = 1.08f; p.mouthCurve = 0.6f; p.mouthOpen = 0.25f;
            p.lookX = wob(t, 0.3f) * 0.6f; p.lookY = -0.3f + wob(t, 0.5f, 1) * 0.2f;
            break;
        case Mood::Boot:
            p.eyeOpen = 0.1f + bump(fmodf(t, 2) / 2) * 0.9f; p.mouthCurve = 0.2f; p.mouthW = 0.6f; p.mouthOpen = 0;
            break;
        case Mood::Portal:
            p.eyeOpen = 1; p.mouthCurve = 0.3f; p.mouthOpen = 0.15f; p.question = 1;
            p.lookX = wob(t, 0.3f) * 0.4f; p.lookY = -0.3f;
            break;
        case Mood::PortalRetry:
            p.eyeOpen = 0.85f; p.browL = p.browR = -0.28f; p.mouthCurve = -0.3f; p.mouthW = 0.75f; p.question = 1;
            p.lookX = wob(t, 0.3f) * 0.4f; p.lookY = -0.3f;
            break;
        case Mood::Connecting:
            p.eyeOpen = 1; p.mouthCurve = 0.3f; p.lookX = cosf(t * 4) * 0.7f; p.lookY = sinf(t * 4) * 0.5f;
            break;
        case Mood::NoData:
            p.eyeOpen = 0.8f; p.browL = p.browR = -0.2f; p.mouthCurve = -0.2f; p.mouthW = 0.7f; p.question = 1;
            p.lookX = wob(t, 0.2f) * 0.3f;
            break;
        case Mood::Updating:
            p.eyeOpen = 0.5f; p.squint = 0.4f; p.mouthCurve = 0.2f; p.mouthW = 0.6f; p.lookY = 0.5f;
            break;
        default: break;
    }
    return p;
}

// ── ACTS ────────────────────────────────────────────────────────────────────
const ActDef ACT_DEFS[A_COUNT] = {
    {"blink", 0.16f, 0}, {"doubleBlink", 0.42f, 0}, {"glance", 1.6f, 0}, {"yawn", 2.4f, 2},
    {"goalUs", 9, 8}, {"goalThem", 4.5f, 8}, {"penaltyUs", 3, 5}, {"penaltyThem", 3, 5},
    {"shotUs", 2.6f, 2}, {"shotThem", 2.6f, 2}, {"periodEnd", 2.5f, 4}, {"faceoff", 2.2f, 4},
    {"finalWin", 3.5f, 9}, {"finalLoss", 5, 9},
    {"tickle", 1.1f, 6}, {"hug", 2.6f, 6}, {"lifted", 1.0f, 7}, {"putDown", 1.6f, 7},
    {"shake", 2.8f, 7}, {"motion", 2.6f, 3}, {"wake", 2.4f, 3},
    {"smile", 3.6f, 1}, {"wink", 1.7f, 1}, {"puck", 6.8f, 1}, {"leaf", 7.6f, 1}, {"snow", 7, 1}, {"hum", 6.4f, 1},
    {"fika", 8.6f, 1}, {"dream", 7.2f, 1}, {"peek", 4.8f, 1}, {"scarf", 7, 1}, {"cup", 8, 1}, {"retell", 6.4f, 1}, {"love", 6, 1},
    {"morning", 7, 3}, {"hello", 3.4f, 3}, {"hop", 3.6f, 3}, {"walkonIn", 6, 4}, {"rankUp", 5, 4}, {"rankDown", 4, 4},
    {"penaltyKilled", 3.4f, 5}, {"welcome", 14, 6},
    {"overtimeStart", 6, 5}, {"shootoutStart", 6, 5}, {"soShotUs", 3.8f, 5}, {"soShotThem", 3.8f, 5}, {"soGoalUs", 4.8f, 8}, {"soGoalThem", 3.8f, 8},
    {"cantLook", 6.2f, 1}, {"nails", 5, 1}, {"hope", 5.4f, 1},
};

static Pose actPose(uint8_t id, float u, float s, float ax, float ay) {
    if (id >= FIRST_MOMENT) return lifeActPose(id, u, s);
    Pose p = Pose::partial();
    switch (id) {
        case A_BLINK: p.eyeOpen = 1 - bump(u); break;
        case A_DOUBLE_BLINK: p.eyeOpen = 1 - fmaxf(bump(u * 2.6f), bump((u - 0.6f) * 2.6f)); break;
        case A_GLANCE: { const float k = hold(u, 0.15f, 0.8f); p.lookX = ax * k; p.lookY = ay * k; break; }
        case A_YAWN:
            p.eyeOpen = 1 - bump(u) * 0.95f; p.mouthOpen = bump(u) * 0.9f; p.mouthCurve = -0.1f;
            p.mouthW = 0.8f + bump(u) * 0.2f; p.eyeY = bump(u) * 4; p.faceY = bump(u) * 3;
            break;
        case A_GOAL_US:
            if (s < 0.25f) { p.eyeOpen = 1.2f; p.eyeH = 1.25f; p.eyeW = 1.1f; p.mouthOpen = 0.3f; p.mouthCurve = 0; p.mouthW = 0.6f; break; }
            if (s < 0.7f) { p.eyeOpen = 0; p.eyeHappy = 1; p.mouthOpen = 1; p.mouthCurve = 0.6f; p.mouthW = 1.3f; p.tongue = 1; p.faceScale = 1.05f; break; }
            {
                const float dance = fabsf(wob(s, 2.2f));
                const float fade = u > 0.82f ? 1 - easeIO((u - 0.82f) / 0.18f) : 1;
                p.star = fade; p.eyeOpen = 1.15f; p.eyeH = 1.15f; p.eyeW = 1.15f;
                p.mouthOpen = fade; p.mouthCurve = 0.9f; p.mouthW = 1.3f; p.tongue = fade;
                p.faceY = -dance * 12 * fade; p.faceX = wob(s, 1.1f) * 8 * fade; p.eyeY = -dance * 5 * fade;
                p.blush = 1;
            }
            break;
        case A_GOAL_THEM:
            if (s < 0.9f) {
                p.eyeOpen = 1.25f; p.eyeH = 1.3f; p.eyeW = 1.1f; p.mouthOpen = 0.5f; p.mouthCurve = -0.1f; p.mouthW = 0.55f;
                p.browL = p.browR = -0.1f;
            } else {
                const float k = clampf((s - 0.9f) / 0.6f, 0, 1);
                const float sigh = clampf((s - 1.8f) / 2.0f, 0, 1);
                p.eyeOpen = mix(1.25f, 0.55f, k) + bump(sigh) * -0.3f; p.eyeH = mix(1.3f, 1, k);
                p.browL = p.browR = mix(-0.1f, -0.4f, k);
                p.mouthOpen = mix(0.5f, 0.15f, k) + bump(sigh) * 0.25f; p.mouthCurve = mix(-0.1f, -0.6f, k);
                p.mouthW = mix(0.55f, 0.9f, k);
                p.eyeY = 10 * k + bump(sigh) * 3; p.faceY = 8 * k + bump(sigh) * 4; p.lookY = 0.4f * k;
            }
            break;
        case A_PENALTY_US:
            p.eyeOpen = 0.75f; p.squint = 0.4f; p.browL = p.browR = 0.45f; p.mouthCurve = -0.5f; p.mouthW = 0.7f;
            p.mouthOpen = 0.05f; p.faceX = wob(s, 5) * 2 * (1 - u); p.eyeW = 1.05f; p.blush = 0.5f;
            break;
        case A_PENALTY_THEM:
            p.eyeOpen = 0.8f; p.squint = 0.4f; p.browL = 0.3f; p.mouthCurve = 0.8f; p.mouthOpen = 0.2f; p.mouthW = 1.2f;
            p.browR = 0.3f + wob(s, 3) * 0.15f; p.eyeHappy = 0.2f;
            break;
        case A_SHOT_US: {           // förväntansfull: up on the toes, looking at their net
            const float k = hold(u, 0.12f, 0.75f);
            p.lookX = 0.8f * k; p.lookY = -0.15f * k; p.eyeOpen = 1 + 0.2f * k; p.eyeH = 1 + 0.2f * k; p.eyeW = 1 + 0.08f * k;
            p.browL = p.browR = -0.08f * k; p.mouthOpen = 0.35f * k; p.mouthCurve = 0.55f; p.mouthW = 1 - 0.25f * k;
            p.faceScale = 1 + 0.05f * k; p.faceY = (-6 - fabsf(wob(s, 2.5f)) * 4) * k; p.blush = 0.4f * k;
            break;
        }
        case A_SHOT_THEM: {         // orolig: shrinks back, looking at our net
            const float k = hold(u, 0.12f, 0.75f);
            p.lookX = -0.8f * k; p.lookY = 0.1f * k; p.eyeOpen = 1 + 0.15f * k; p.eyeH = 1 + 0.12f * k; p.squint = bump(s / 0.8f) * 0.35f;
            p.browL = p.browR = -0.4f * k; p.mouthOpen = 0.12f * k; p.mouthCurve = -0.35f * k; p.mouthW = 1 - 0.4f * k;
            p.mouthWavy = 0.8f * k; p.faceScale = 1 - 0.05f * k; p.faceY = 4 * k; p.eyeY = 3 * k; p.faceX = wob(s, 7) * 1.5f * k;
            p.sweat = k;
            break;
        }
        case A_PERIOD_END:
            p.eyeOpen = 1 - bump(u) * 0.6f; p.mouthOpen = bump(u) * 0.5f; p.mouthCurve = 0.2f; p.mouthW = 0.8f;
            p.eyeY = bump(u) * 4; p.faceY = bump(u) * 4;
            break;
        case A_FACEOFF:
            p.eyeOpen = 1.1f; p.eyeH = 1.1f; p.lookY = 0.35f; p.lookX = 0; p.squint = 0.2f; p.mouthOpen = 0.1f;
            p.mouthCurve = 0.2f; p.mouthW = 0.7f; p.faceY = 3;
            break;
        case A_FINAL_WIN:
            if (s < 0.6f) { p.eyeOpen = 1.25f; p.eyeH = 1.3f; p.mouthOpen = 0.4f; p.mouthCurve = 0.2f; p.mouthW = 0.6f; break; }
            p.eyeHappy = 1; p.eyeOpen = 0; p.mouthOpen = 1; p.mouthCurve = 0.9f; p.mouthW = 1.35f; p.tongue = 1;
            p.faceScale = 1.08f; p.faceY = -fabsf(wob(s, 2)) * 10; p.blush = 1;
            break;
        case A_FINAL_LOSS: {
            const float k = easeIO(clampf(s / 1.5f, 0, 1));
            p.eyeOpen = mix(1, 0.5f, k); p.browL = p.browR = -0.4f; p.mouthCurve = -0.7f; p.mouthW = 0.75f;
            p.mouthOpen = 0.1f * bump(u); p.eyeY = 12 * k; p.faceY = 8 * k; p.tear = clampf(s - 1, 0, 1); p.lookY = 0.5f;
            break;
        }
        case A_TICKLE:
            p.eyeHappy = 1; p.eyeOpen = 0; p.mouthCurve = 1; p.mouthOpen = 0.5f + fabsf(wob(s, 7)) * 0.4f; p.mouthW = 1.2f;
            p.faceX = wob(s, 9) * 4; p.faceY = wob(s, 7) * 3; p.blush = 1; p.faceScale = 1.03f;
            break;
        case A_HUG:
            p.heart = u < 0.1f ? u / 0.1f : (u > 0.85f ? (1 - u) / 0.15f : 1); p.eyeOpen = 1.1f; p.mouthCurve = 1;
            p.mouthOpen = 0.35f; p.mouthW = 1.1f; p.blush = 1; p.faceScale = 1 + fabsf(wob(s, 1.2f)) * 0.04f;
            break;
        case A_LIFTED:
            p.eyeOpen = 1.3f; p.eyeH = 1.35f; p.eyeW = 1.1f; p.mouthOpen = 0.6f; p.mouthCurve = 0; p.mouthW = 0.55f;
            p.lookY = -0.4f; p.faceY = 6 * (1 - u); p.browL = p.browR = -0.15f;
            break;
        case A_PUT_DOWN:
            p.eyeOpen = 1 - bump(u) * 0.7f; p.eyeHappy = bump(u) * 0.6f; p.mouthOpen = bump(u) * 0.5f;
            p.mouthCurve = 0.5f; p.mouthW = 0.9f; p.sweat = bump(u); p.faceY = bump(u) * 5;
            break;
        case A_SHAKE:
            p.spiral = u < 0.1f ? u / 0.1f : (u > 0.8f ? (1 - u) / 0.2f : 1); p.mouthWavy = 1; p.mouthCurve = -0.2f;
            p.mouthW = 0.8f; p.mouthOpen = 0.15f; p.faceX = wob(s, 1.3f) * 10 * (1 - u);
            p.faceY = wob(s, 1.7f) * 6 * (1 - u); p.eyeY = wob(s, 1.3f) * 4;
            break;
        case A_MOTION:
            p.lookX = ax * hold(u, 0.12f, 0.75f) * 0.9f; p.lookY = -0.15f; p.eyeOpen = 1.05f; p.mouthCurve = 0.7f;
            p.mouthOpen = 0.2f * bump(u); p.eyeHappy = bump(u) * 0.3f;
            break;
        case A_WAKE:
            p.eyeOpen = easeIO(clampf(s / 0.9f, 0, 1)) * (1 - bump(clampf((s - 1) / 0.3f, 0, 1)));
            p.eyeY = 8 * (1 - easeIO(u)); p.mouthOpen = 0.4f * bump(clampf(s / 1.4f, 0, 1));
            p.mouthCurve = 0.2f; p.mouthW = 0.7f; p.zzz = 1 - u;
            break;
    }
    return p;
}

// ── text helpers (cards) ────────────────────────────────────────────────────
static const char *const SV_DAYS[]   = {"sön", "mån", "tis", "ons", "tor", "fre", "lör"};
static const char *const SV_MONTHS[] = {"jan", "feb", "mar", "apr", "maj", "jun",
                                        "jul", "aug", "sep", "okt", "nov", "dec"};
static const char *periodName(int p, char *buf) {
    if (p <= 3) { snprintf(buf, 8, "P%d", p); return buf; }
    return p == 4 ? "OT" : "STR";
}
static long dayIndex(time_t t) {        // local days since epoch
    struct tm lt;
    localtime_r(&t, &lt);
    return (lt.tm_year * 366L) + lt.tm_yday;   // only compared within a few days
}
static void relDate(time_t d, time_t now, char *out, size_t n, bool upper) {
    struct tm lt;
    localtime_r(&d, &lt);
    // Day difference across a year boundary: fall back to seconds.
    long diff = dayIndex(d) - dayIndex(now);
    struct tm ln;
    localtime_r(&now, &ln);
    if (lt.tm_year != ln.tm_year) diff = lroundf((d - now) / 86400.0f);
    const char *w = nullptr;
    if (diff == 0) w = upper ? "IDAG" : "idag";
    else if (diff == 1) w = upper ? "IMORGON" : "imorgon";
    else if (diff == -1) w = upper ? "IGÅR" : "igår";
    if (w) { snprintf(out, n, "%s", w); return; }
    snprintf(out, n, "%s %d %s", SV_DAYS[lt.tm_wday], lt.tm_mday, SV_MONTHS[lt.tm_mon]);
    if (upper) for (char *c = out; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    // "lör"/"sön"/"mån" keep ö/å lower-case bytes; uppercase them by hand.
    if (upper) {
        for (char *c = out; c[0] && c[1]; c++) {
            if ((uint8_t)c[0] == 0xC3 && (uint8_t)c[1] == 0xB6) c[1] = 0x96;   // ö → Ö
            if ((uint8_t)c[0] == 0xC3 && (uint8_t)c[1] == 0xA5) c[1] = 0x85;   // å → Å
        }
    }
}
static void countdown(long sec, char *out, size_t n) {
    if (sec <= 0) { snprintf(out, n, "nu"); return; }
    const long h = sec / 3600, m = (sec % 3600) / 60;
    if (h >= 48)     snprintf(out, n, "om %ld dagar", (h + 12) / 24);
    else if (h >= 1) snprintf(out, n, "om %ld h %ld min", h, m);
    else             snprintf(out, n, "om %ld min", m);
}
static int localHour(time_t t, float *frac = nullptr) {
    struct tm lt;
    localtime_r(&t, &lt);
    if (frac) *frac = lt.tm_hour + lt.tm_min / 60.0f;
    return lt.tm_hour;
}

// ─────────────────────────────────────────────────────────────────────────────
Face::Face() {
    colors = THEMES[0].c;
    mPose = Pose::neutral();
}

const char *Face::activeAct() const {
    int best = -1;
    for (int i = 0; i < mActCount; i++)
        if (ACT_DEFS[mActs[i].id].priority > 0 &&
            (best < 0 || ACT_DEFS[mActs[i].id].priority >= ACT_DEFS[mActs[best].id].priority))
            best = i;
    return best >= 0 ? ACT_DEFS[mActs[best].id].name : nullptr;
}

void Face::event(Ev e, float arg) {
    World &w = world;
    // Left alone for twenty minutes, and now somebody is here.
    const bool back = mT - mLastTouch > 1200 && !w.live.valid;
    if (e == Ev::Tap || e == Ev::LongPress || e == Ev::Lift || e == Ev::Motion) mLastTouch = mT;
    switch (e) {
        case Ev::GoalUs: {
            if (inShootout()) { kicked(true, true); break; }
            const float weight = clampf(isnan(arg) ? 0.5f : arg, 0, 1);
            const float dur = mix(7, 22, weight);
            startAct(A_GOAL_US, weight, 0, dur);
            spawn((int)mix(60, 160, weight), weight, 1);
            mGoalFlash = true; mGoalT0 = mT + 0.7f; mGoalDur = dur - 0.7f; mGoalWeight = weight;
            break;
        }
        case Ev::GoalThem:    if (inShootout()) kicked(false, true); else startAct(A_GOAL_THEM); break;
        case Ev::PenaltyUs:   startAct(A_PENALTY_US); break;
        case Ev::PenaltyThem: startAct(A_PENALTY_THEM); break;
        case Ev::ShotUs:      if (inShootout()) { kicked(true, false); break; }
                              mPressure = clampf(mPressure + 0.35f, -1, 1); startAct(A_SHOT_US); break;
        case Ev::ShotThem:    if (inShootout()) { kicked(false, false); break; }
                              mPressure = clampf(mPressure - 0.35f, -1, 1); startAct(A_SHOT_THEM); break;
        case Ev::Faceoff:
            if (w.live.valid && w.live.state == LiveState::Overtime) break;      // ÖVERTID! says it
            startAct(A_FACEOFF); say("NEDSLÄPP!", 2.2f); break;
        case Ev::PeriodEnd:   startAct(A_PERIOD_END); break;
        case Ev::FinalWin:    startAct(A_FINAL_WIN); spawn(180, 1, 1);
                              if (extra()) say(mExtra == Mood::Shootout ? "VINST PÅ STRAFFAR!" : "VINST I ÖVERTID!", 9);
                              break;
        case Ev::FinalLoss:   startAct(A_FINAL_LOSS); if (extra()) say("SÅ NÄRA!", 6); break;
        case Ev::Tap:
            if (mCard != Card::None) nextCard();
            else { startAct(A_TICKLE); nextCard(0.9f); }
            break;
        case Ev::LongPress: mCard = Card::None; startAct(A_HUG); break;
        case Ev::Lift:      w.held = true; mCard = Card::None; startAct(A_LIFTED); break;
        case Ev::PutDown:   w.held = false; startAct(A_PUT_DOWN); break;
        case Ev::Shake:     startAct(A_SHAKE); break;
        case Ev::Motion: {
            const bool asleep = isAsleep();
            mAwakeUntil = mT + 60;
            if (asleep) startAct(A_WAKE);
            else if (back) { startAct(A_HELLO); say("HEJ!", 3.2f); break; }
            startAct(A_MOTION, isnan(arg) ? (frand() < 0.5f ? -1 : 1) : arg);
            break;
        }
        case Ev::Yawn: startAct(A_YAWN); break;
        // the face's own life (face_life.cpp)
        case Ev::WalkonIn: startAct(A_WALKON_IN); say("HÄR KOMMER LÖVEN!", 5.8f); spawn(90, 0.6f, 1); break;
        case Ev::Hello:    startAct(A_HELLO); say("HEJ!", 3.2f); break;
        case Ev::Morning:  startAct(A_MORNING); say("GOD MORGON!", 6.6f); break;
        case Ev::RankUp:
        case Ev::RankDown: {
            const bool up = e == Ev::RankUp;
            char t[32];
            if (w.table.valid) snprintf(t, sizeof(t), up ? "UPPE PÅ PLATS %d!" : "NERE PÅ PLATS %d", w.table.pos);
            else snprintf(t, sizeof(t), up ? "UPPÅT!" : "NEDÅT");
            startAct(up ? A_RANK_UP : A_RANK_DOWN);
            say(t, up ? 4.8f : 3.8f);
            if (up) spawn(40, 0.3f, 1);
            break;
        }
        case Ev::PenaltyKilled: startAct(A_PENALTY_KILLED); say("BRA KÄMPAT!", 3.2f); break;
        case Ev::Welcome:  startAct(A_WELCOME); say("HEJ!", 13.6f); spawn(140, 0.8f, 1); break;
        case Ev::OvertimeStart: startAct(A_OVERTIME_START); say("ÖVERTID!", 5.6f); break;
        case Ev::ShootoutStart: startAct(A_SHOOTOUT_START); say("STRAFFAR!", 5.6f); break;
        case Ev::CantLook: startAct(A_CANT_LOOK); break;
        case Ev::Nails:    startAct(A_NAILS); break;
        case Ev::Hope:     startAct(A_HOPE); break;
        default:                                           // a moment, asked for
            if (e >= Ev::Smile && e <= Ev::Love) startAct(FIRST_MOMENT + ((int)e - (int)Ev::Smile));
            break;
    }
}

void Face::startAct(uint8_t id, float ax, float ay, float dur) {
    const uint8_t pr = ACT_DEFS[id].priority;
    uint8_t top = 0;
    for (int i = 0; i < mActCount; i++) top = top > ACT_DEFS[mActs[i].id].priority ? top : ACT_DEFS[mActs[i].id].priority;
    if (pr == 0) {
        if (top >= 5) return;
    } else {
        if (top > pr) return;
        int k = 0;
        for (int i = 0; i < mActCount; i++)
            if (ACT_DEFS[mActs[i].id].priority > pr) mActs[k++] = mActs[i];
        mActCount = k;
    }
    if (mActCount >= MAX_ACTS) {                    // drop the oldest
        memmove(mActs, mActs + 1, sizeof(Act) * (MAX_ACTS - 1));
        mActCount--;
    }
    mActs[mActCount++] = {id, mT, dur > 0 ? dur : ACT_DEFS[id].dur, ax, ay};
}

bool Face::cardAvailable(Card c) const {
    switch (c) {
        case Card::Live:  return world.live.valid;
        case Card::Last:  return world.last.valid;
        case Card::Next:  return world.next.valid;
        case Card::Table: return world.table.valid;
        default: return false;
    }
}

void Face::nextCard(float delay) {
    static const Card order[] = {Card::Live, Card::Last, Card::Next, Card::Table};
    Card avail[4];
    int n = 0;
    for (Card c : order) if (cardAvailable(c)) avail[n++] = c;
    if (!n) return;
    if (mCard != Card::None) {
        int i = 0;
        while (i < n && avail[i] != mCard) i++;
        if (i >= n - 1) { mCard = Card::None; return; }   // last card → back to the face
        mCard = avail[i + 1];
        mCardT0 = mT;
    } else {
        mCard = avail[0];
        mCardT0 = mT + delay;
    }
}

bool Face::isAsleep() const {
    const World &w = world;
    if (w.live.valid || w.held || w.net != Net::Ok || !w.now) return false;
    if (mT < mAwakeUntil || staysUp()) return false;
    float h;
    localHour(w.now, &h);
    const bool inWindow = w.sleepFrom > w.sleepTo ? (h >= w.sleepFrom || h < w.sleepTo)
                                                  : (h >= w.sleepFrom && h < w.sleepTo);
    if (!inWindow) return false;
    if (w.next.valid && w.next.start - w.now < 30 * 60 && w.next.start - w.now > -4 * 3600) return false;
    return true;
}

Mood Face::deriveMood() const {
    const World &w = world;
    switch (w.net) {
        case Net::Boot:       return Mood::Boot;
        case Net::Portal:     return Mood::Portal;
        case Net::PortalRetry: return Mood::PortalRetry;
        case Net::Connecting: return Mood::Connecting;
        case Net::NoData:     return Mood::NoData;
        case Net::Updating:   return Mood::Updating;
        default: break;
    }
    if (w.held) return Mood::Held;
    const Live &L = w.live;
    if (L.valid) {
        const int diff = L.us - L.them;
        switch (L.state) {
            case LiveState::Intermission: return Mood::Intermission;
            case LiveState::Overtime:     return Mood::Overtime;
            case LiveState::Shootout:     return Mood::Shootout;
            case LiveState::Decided:      return diff > 0 ? Mood::Victory : diff < 0 ? Mood::Defeat : Mood::Intermission;
            default: break;
        }
        if (L.pp == Manpower::Us)   return Mood::PP;
        if (L.pp == Manpower::Them) return Mood::PK;
        if (L.period == 3 && L.clock >= 12 * 60 && abs(diff) <= 1) return Mood::Tense;
        if (diff > 0) return Mood::Leading;
        if (diff < 0) return Mood::Trailing;
        return Mood::Live;
    }
    if (!w.now) return Mood::Idle;
    if (w.next.valid) {
        const long s = (long)(w.next.start - w.now);
        if (s > -WALKON_AFTER_S && s <= WALKON_S) return Mood::Walkon;
        if (s > 0 && s <= WARMUP_S) return Mood::Warmup;
        if (dayIndex(w.next.start) == dayIndex(w.now) && s > 0 && !isAsleep()) return Mood::Matchday;
    }
    if (isAsleep()) return Mood::Sleep;
    if (w.last.valid) {
        const long age = (long)(w.now - w.last.when);
        if (w.last.won && age < 14 * 86400L) return Mood::Proud;
        if (!w.last.won && age < 12 * 3600L) return Mood::Gloomy;
    }
    if (staysUp()) return Mood::Idle;
    const int h = localHour(w.now);
    if (h >= 22 || h < 8) return Mood::Drowsy;
    return Mood::Idle;
}

void Face::update(float dt) {
    mT += dt;
    const Mood mood = deriveMood();
    mMood = mood;
    updateLife(dt);

    const bool asleep = mood == Mood::Sleep;
    if (!asleep && mT > mNextBlink && !acting(A_HOPE)) {     // those eyes stay shut
        startAct(frand() < 0.15f ? A_DOUBLE_BLINK : A_BLINK);
        mNextBlink = mT + 2.2f + frand() * 4;
    }
    if (!asleep && !world.live.valid && mT > mNextGlance && !busy()) {
        startAct(A_GLANCE, (frand() - 0.5f) * 1.6f, (frand() - 0.5f) * 0.8f);
        mNextGlance = mT + 3 + frand() * 6;
    }
    if (mood == Mood::Drowsy && frand() < dt / 25) startAct(A_YAWN);

    Pose p = Pose::neutral();
    overlay(p, moodPose(mood, mT), 1);
    int k = 0;
    for (int i = 0; i < mActCount; i++) if (mT - mActs[i].t0 < mActs[i].dur) mActs[k++] = mActs[i];
    mActCount = k;
    for (int i = 0; i < mActCount; i++) {
        const Act &a = mActs[i];
        const ActDef &d = ACT_DEFS[a.id];
        const float s = mT - a.t0, u = s / a.dur;
        Pose ap = actPose(a.id, u, s, a.ax, a.ay);
        if (d.priority >= 5) {
            if (isnan(ap.sweat)) ap.sweat = 0;
            if (isnan(ap.tear)) ap.tear = 0;
            if (isnan(ap.zzz)) ap.zzz = 0;
            if (isnan(ap.question)) ap.question = 0;
        }
        const float kk = d.priority == 0 ? 1 : fminf(1, fminf(s / 0.18f, (a.dur - s) / 0.35f));
        overlay(p, ap, clampf(kk, 0, 1));
    }
    lifePose(p);
    if (world.tilt != 0) { p.lookX = clampf(p.lookX + world.tilt * 0.8f, -1, 1); p.faceX += world.tilt * 6; }
    mPose = p;

    int n = 0;
    for (int i = 0; i < mPartCount; i++) {
        Particle q = mParts[i];
        q.x += q.vx * dt; q.y += q.vy * dt; q.vy += q.g * dt; q.rot += q.vr * dt; q.life -= dt;
        if (q.life > 0 && q.y < SIZE + 40) mParts[n++] = q;
    }
    mPartCount = n;
    if (mood == Mood::Victory && frand() < dt * 6) spawn(1, 1, 0.4f);

    if (mCard != Card::None && mT - mCardT0 > 7) mCard = Card::None;
    if (mGoalFlash && mT > mGoalT0 + mGoalDur) mGoalFlash = false;
}

void Face::spawn(int n, float weight, float speed) {
    const uint32_t cs[3] = {colors.confetti1, colors.confetti2, colors.confetti3};
    for (int i = 0; i < n && mPartCount < MAX_PARTICLES; i++) {
        const float a = -KPI / 2 + (frand() - 0.5f) * 2.4f;
        const float v = mix(180, 420, frand()) * mix(0.8f, 1.3f, weight) * speed;
        Particle &q = mParts[mPartCount++];
        q.x = SIZE / 2 + (frand() - 0.5f) * 80; q.y = SIZE * 0.62f;
        q.vx = cosf(a) * v; q.vy = sinf(a) * v; q.rot = frand() * 6.28f; q.vr = (frand() - 0.5f) * 12;
        q.w = 6 + frand() * 8; q.h = 10 + frand() * 10; q.life = 2.5f + frand() * 2;
        q.g = 260;
        q.c = cs[(int)(frand() * 3) % 3];
    }
}

// ── drawing ─────────────────────────────────────────────────────────────────
void Face::render(Raster &r) {
    const World &w = world;
    const Pose &p = mPose;
    r.beginFrame(colors.bg);

    if (mCard != Card::None && mT >= mCardT0) { drawCard(r); return; }

    drawLifeBack(r);
    const bool strip = w.live.valid && w.scoreStrip && w.net == Net::Ok && !mGoalFlash;
    const float lift = strip ? -14.0f : 0.0f;

    // translate(SIZE/2 + faceX, SIZE/2 + faceY); scale(s); translate(−SIZE/2, −SIZE/2)
    const float s = p.faceScale;
    r.setTransform(s, SIZE / 2 + p.faceX - SIZE / 2 * s, SIZE / 2 + p.faceY + lift - SIZE / 2 * s);

    drawDecorations(r, p);
    drawEyes(r, p);
    drawMouth(r, p);
    drawHeadwear(r);

    r.setTransform();
    drawParticles(r);
    drawLifeTop(r);
    if (mGoalFlash) drawGoalText(r);
    else if (strip && !staged()) drawScoreStrip(r, w.live);
    if (w.net == Net::Updating)   drawProgressRing(r, w.updateProgress);
    if (w.net == Net::Portal)     drawSystemText(r, "SETUP", "anslut till Hejaklack-Setup");
    if (w.net == Net::PortalRetry) drawSystemText(r, "WIFI SVARAR INTE", "anslut till Hejaklack-Setup");
    if (w.net == Net::NoData)     drawSystemText(r, "INGEN DATA", "shl.se svarar inte");
    if (w.net == Net::Connecting) drawSystemText(r, "ANSLUTER", "wifi");
}

void Face::eyeGeometry(const Pose &p, Eye out[2]) const {
    const float cx = SIZE / 2, cy = SIZE * 0.42f + p.eyeY + p.lookY * 18;
    const float spread = 88 * p.eyeSpread;
    const float w = 78 * p.eyeW, h = 96 * p.eyeH;
    const float dx = p.lookX * 26;
    out[0] = {cx - spread + dx, cy, w, h, p.browL, -1};
    out[1] = {cx + spread + dx, cy, w, h, p.browR, 1};
}

void Face::drawEyes(Raster &r, const Pose &p) {
    Eye eyes[2];
    eyeGeometry(p, eyes);
    for (const Eye &e : eyes) {
        const float open = clampf(p.eyeOpen, 0, 1.4f);
        const float special = fmaxf(fmaxf(p.star, p.heart), fmaxf(p.spiral, p.cross));
        if (special < 1) {
            const float alpha = 1 - special;
            const float happy = e.side > 0 ? fmaxf(p.eyeHappy, p.wink) : p.eyeHappy;
            if (happy > 0.01f) {
                const float k = clampf(happy, 0, 1);
                if (k < 0.9f) drawOpenEye(r, e, p, open * (1 - k), true, alpha);
                drawHappyArc(r, e, k, alpha);
            } else {
                drawOpenEye(r, e, p, open, false, alpha);
            }
        }
        if (p.star > 0.01f)   drawStar(r, e.x, e.y, 46 * p.star, p.star);
        if (p.heart > 0.01f)  drawHeart(r, e.x, e.y, 44 * p.heart, p.heart);
        if (p.spiral > 0.01f) drawSpiral(r, e.x, e.y, 40, p.spiral);
        if (p.cross > 0.01f)  drawCross(r, e.x, e.y, 34, p.cross);
    }
}

void Face::drawOpenEye(Raster &r, const Eye &e, const Pose &p, float open, bool noLine, float alpha) {
    if (open <= 0.02f) {
        if (noLine) return;
        r.beginShape();
        r.rrect(e.x - e.w / 2, e.y - 6, e.w, 12, 6);
        r.endShape(colors.eye, alpha);
        return;
    }
    const float h = e.h * open;
    r.beginShape();
    r.rrect(e.x - e.w / 2, e.y - h / 2, e.w, h, fminf(e.w, h) * 0.42f);
    // Upper lid: the JS fills a rect rotated by −brow×side about the outer top
    // corner. Its lower edge is a line through the pivot; cut everything above it.
    if (fabsf(e.brow) > 0.005f) {
        const float ang = e.brow * e.side * -1;
        const float px = e.x - e.side * e.w / 2, py = e.y - h / 2;
        // Edge direction (cos, sin); the lid is on the −y side of it. Cut keeps
        // the 2 px overlap of the JS rect (fillRect height e.h*2 + 2).
        const float nx = -sinf(ang), ny = cosf(ang);         // normal pointing down/into the eye
        r.halfPlane(px + nx * 2, py + ny * 2, -nx, -ny, Op::Sub);
    }
    if (p.squint > 0.005f) {
        const float lid = h * 0.55f * p.squint;
        r.ellipse(e.x, e.y + h / 2 + lid * 0.4f, e.w * 0.9f, lid, Op::Sub);
    }
    r.endShape(colors.eye, alpha);
}

void Face::drawHappyArc(Raster &r, const Eye &e, float k, float alpha) {
    r.beginShape();
    r.arc(e.x, e.y + 16, e.w * 0.52f, KPI * 1.12f, KPI * 1.88f, 22 * k);
    r.endShape(colors.eye, alpha * k);
}

void Face::drawStar(Raster &r, float x, float y, float rad, float a) {
    Vec pts[10];
    const float rot = wob(mT, 0.5f) * 0.25f;
    for (int i = 0; i < 10; i++) {
        const float rr = (i % 2) ? rad * 0.45f : rad, an = -KPI / 2 + i * KPI / 5 + rot;
        pts[i] = {x + cosf(an) * rr, y + sinf(an) * rr};
    }
    r.beginShape();
    r.polygon(pts, 10);
    r.endShape(colors.star, a);
}

static void cubic(Vec *out, int &n, Vec p0, Vec p1, Vec p2, Vec p3, int steps) {
    for (int i = 1; i <= steps; i++) {
        const float t = (float)i / steps, u = 1 - t;
        out[n++] = {u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x,
                    u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y};
    }
}

static void quad(Vec *out, int &n, Vec p0, Vec p1, Vec p2, int steps) {
    for (int i = 1; i <= steps; i++) {
        const float t = (float)i / steps, u = 1 - t;
        out[n++] = {u * u * p0.x + 2 * u * t * p1.x + t * t * p2.x, u * u * p0.y + 2 * u * t * p1.y + t * t * p2.y};
    }
}

void Face::drawHeart(Raster &r, float x, float y, float rad, float a) {
    const float s = 1 + fabsf(wob(mT, 1.2f)) * 0.12f;
    const float cx = x, cy = y + rad * 0.1f, R = rad * s;
    Vec pts[34];
    int n = 0;
    pts[n++] = {cx, cy + R * 0.9f};
    cubic(pts, n, pts[0], {cx - R * 1.3f, cy + R * 0.1f}, {cx - R * 0.7f, cy - R * 0.9f}, {cx, cy - R * 0.35f}, 16);
    cubic(pts, n, pts[n - 1], {cx + R * 0.7f, cy - R * 0.9f}, {cx + R * 1.3f, cy + R * 0.1f}, {cx, cy + R * 0.9f}, 16);
    r.beginShape();
    r.polygon(pts, n);
    r.endShape(colors.heart, a);
}

void Face::drawSpiral(Raster &r, float x, float y, float rad, float a) {
    Vec pts[61];
    const float rot = mT * 7;
    for (int i = 0; i <= 60; i++) {
        const float t = i / 60.0f, an = t * KPI * 5 + rot, rr = rad * t;
        pts[i] = {x + cosf(an) * rr, y + sinf(an) * rr};
    }
    r.beginShape();
    r.polyline(pts, 61, 9);
    r.endShape(colors.eye, a);
}

void Face::drawCross(Raster &r, float x, float y, float rad, float a) {
    const Vec l1[2] = {{x - rad, y - rad}, {x + rad, y + rad}};
    const Vec l2[2] = {{x + rad, y - rad}, {x - rad, y + rad}};
    r.beginShape();
    r.polyline(l1, 2, 16);
    r.polyline(l2, 2, 16);
    r.endShape(colors.eye, a);
}

void Face::drawMouth(Raster &r, const Pose &p) {
    const float cx = SIZE / 2 + p.mouthX + p.lookX * 10, cy = SIZE * 0.68f + p.mouthY + p.lookY * 8;
    const float w = 110 * p.mouthW;
    const float curve = p.mouthCurve;
    const float open = clampf(p.mouthOpen, 0, 1);
    const float depth = 34 * curve;
    const float wavy = p.mouthWavy;
    const float lw = 16;
    const float lx = cx - w / 2, rx = cx + w / 2;
    const float ly = cy - depth * 0.5f, ry = ly;

    if (open < 0.03f) {
        Vec pts[25];
        int n = 0;
        pts[n++] = {lx, ly};
        if (wavy > 0.01f) {
            for (int i = 1; i <= 8; i++) {
                const float t = i / 8.0f, x = mix(lx, rx, t);
                const float base = ly + depth * sinf(t * KPI);
                pts[n++] = {x, base + sinf(t * KPI * 4 + mT * 14) * 5 * wavy};
            }
        } else {
            quad(pts, n, {lx, ly}, {cx, ly + depth * 2}, {rx, ry}, 16);
        }
        r.beginShape();
        r.polyline(pts, n, lw);
        r.endShape(colors.mouth);
        return;
    }

    // Open mouth: upper lip is the curve, lower lip hangs below it.
    const float h = 16 + 56 * open;
    const float lowerBow = depth * 2 + h * (curve > 0 ? 0.9f : 0.6f);
    Vec outline[34];
    int n = 0;
    outline[n++] = {lx, ly};
    quad(outline, n, {lx, ly}, {cx, ly + depth * 1.6f + (curve < 0 ? -h * 0.2f : 0)}, {rx, ry}, 16);
    quad(outline, n, {rx, ry}, {cx, ly + lowerBow + h * 0.3f}, {lx, ly}, 16);

    // fill + stroke of the same path
    r.beginShape();
    r.polygon(outline, n);
    r.polyline(outline, n, lw);
    r.endShape(colors.mouth);

    if (open > 0.25f) {
        const float inset = 12;
        Vec in[34];
        int m = 0;
        in[m++] = {lx + inset, ly + 6};
        quad(in, m, {lx + inset, ly + 6}, {cx, ly + depth * 1.6f + inset}, {rx - inset, ry + 6}, 16);
        quad(in, m, {rx - inset, ry + 6}, {cx, ly + lowerBow + h * 0.3f - inset}, {lx + inset, ly + 6}, 16);
        // the JS clips the inside to the mouth outline
        r.beginShape();
        r.polygon(in, m);
        r.polygon(outline, n, Op::Int);
        r.endShape(colors.mouthInside);
        if (p.tongue > 0.05f) {
            r.beginShape();
            r.ellipse(cx, ly + lowerBow * 0.75f + h * 0.1f, w * 0.26f, 22 * p.tongue);
            r.polygon(outline, n, Op::Int);
            r.endShape(colors.tongue);
        }
    }
}

void Face::drop(Raster &r, float x, float y, float rad, uint32_t c, float a) {
    Vec pts[34];
    int n = 0;
    pts[n++] = {x, y - rad * 1.6f};
    cubic(pts, n, pts[0], {x + rad, y - rad * 0.2f}, {x + rad, y + rad * 0.6f}, {x, y + rad * 0.6f}, 12);
    cubic(pts, n, pts[n - 1], {x - rad, y + rad * 0.6f}, {x - rad, y - rad * 0.2f}, {x, y - rad * 1.6f}, 12);
    r.beginShape();
    r.polygon(pts, n);
    r.endShape(c, a);
}

void Face::drawDecorations(Raster &r, const Pose &p) {
    Eye eyes[2];
    eyeGeometry(p, eyes);
    if (p.blush > 0.02f) {
        for (const Eye &e : eyes) {
            r.beginShape();
            r.ellipse(e.x + e.side * 30, e.y + e.h * 0.66f, 22, 8);
            r.endShape(colors.blush, 0.35f * p.blush);
        }
    }
    if (p.sweat > 0.02f) {
        const Eye &e = eyes[1];
        const float k = fmodf(mT * 0.6f, 1);
        drop(r, e.x + e.w * 0.8f, e.y - e.h * 0.55f + k * 60, 10 + k * 4, colors.eye, p.sweat * (1 - k * 0.6f));
    }
    if (p.tear > 0.02f) {
        for (const Eye &e : eyes) {
            const float k = fmodf(mT * 0.45f + (e.side > 0 ? 0.5f : 0), 1);
            drop(r, e.x + e.side * 10, e.y + e.h * 0.55f + k * 70, 9, colors.eye, p.tear * (1 - k));
        }
    }
    if (p.zzz > 0.02f) {
        // The JS writes "z" in Antonio at a growing size; a stroked Z reads the
        // same and needs no font in every size.
        for (int i = 0; i < 3; i++) {
            const float k = fmodf(mT * 0.35f + i / 3.0f, 1);
            const float sz = 26 + i * 10 + k * 10;
            const float x = SIZE * 0.72f + k * 40 + i * 6, y = SIZE * 0.30f - k * 90 - i * 8;
            const float hw = sz * 0.2f, hh = sz * 0.24f;
            const Vec z[4] = {{x - hw, y - hh}, {x + hw, y - hh}, {x - hw, y + hh}, {x + hw, y + hh}};
            r.beginShape();
            r.polyline(z, 4, sz * 0.12f);
            r.endShape(colors.accent, p.zzz * bump(k));
        }
    }
    if (p.question > 0.02f)
        r.text(F_A64, "?", SIZE * 0.78f, SIZE * 0.24f + wob(mT, 0.7f) * 5, Align::Center, colors.accent, p.question);
}

void Face::drawParticles(Raster &r) {
    for (int i = 0; i < mPartCount; i++) {
        const Particle &q = mParts[i];
        const float c = cosf(q.rot), s = sinf(q.rot), hw = q.w / 2, hh = q.h / 2;
        const Vec pts[4] = {
            {q.x + (-hw) * c - (-hh) * s, q.y + (-hw) * s + (-hh) * c},
            {q.x + (hw) * c - (-hh) * s,  q.y + (hw) * s + (-hh) * c},
            {q.x + (hw) * c - (hh) * s,   q.y + (hw) * s + (hh) * c},
            {q.x + (-hw) * c - (hh) * s,  q.y + (-hw) * s + (hh) * c},
        };
        r.beginShape();
        r.polygon(pts, 4);
        r.endShape(q.c, clampf(q.life, 0, 1));
    }
}

static void scoreLine(const Live &L, char *out, size_t n) {
    const char *home = L.home ? "IFB" : L.opp, *away = L.home ? L.opp : "IFB";
    const int hs = L.home ? L.us : L.them, as = L.home ? L.them : L.us;
    snprintf(out, n, "%s %d – %d %s", home, hs, as, away);
}

void Face::drawGoalText(Raster &r) {
    const float s = mT - mGoalT0;
    if (s < 0) return;
    const float inK = easeO(clampf(s / 0.35f, 0, 1));
    const float outK = 1 - easeI(clampf((s - (mGoalDur - 0.6f)) / 0.6f, 0, 1));
    const float a = inK * outK;
    const int n = (int)fminf(5, 2 + lroundf(mGoalWeight * 3));
    char text[24] = "M";
    for (int i = 0; i < n; i++) strcat(text, "Å");
    strcat(text, "L!");
    if (extra() && fmodf(s, 5) > 3) strcpy(text, "VI VANN!");     // sudden death: that was the game
    // The JS also swings the banner (rotate ±0.08 rad, stretch 8 %); a glyph
    // blitter can't, so it bobs instead.
    r.text(F_A64, text, SIZE / 2, 76 - (1 - inK) * 60 + wob(s, 1.3f) * 4, Align::Center, colors.accent, a);
    if (world.live.valid) {
        char line[32];
        scoreLine(world.live, line, sizeof(line));
        r.text(F_A34, line, SIZE / 2, SIZE - 46, Align::Center, colors.text, a);
    }
}

void Face::drawScoreStrip(Raster &r, const Live &L) {
    char line[32], status[40], pn[8];
    scoreLine(L, line, sizeof(line));
    if (L.state == LiveState::Intermission) snprintf(status, sizeof(status), "PAUS");
    else if (L.state == LiveState::Decided) snprintf(status, sizeof(status), "SLUT");
    else if (L.state == LiveState::Shootout) snprintf(status, sizeof(status), "STRAFFAR");
    else snprintf(status, sizeof(status), "%s %d:%02d", periodName(L.period, pn), L.clock / 60, L.clock % 60);
    r.text(F_A30, line, SIZE / 2, SIZE - 54, Align::Center, colors.text);
    uint32_t c = colors.dim;
    if (L.pp != Manpower::Even) {
        c = colors.accent;
        strncat(status, L.pp == Manpower::Us ? "  ·  PP" : "  ·  BP", sizeof(status) - strlen(status) - 1);
    }
    r.text(F_B18, status, SIZE / 2, SIZE - 28, Align::Center, c);
}

void Face::drawProgressRing(Raster &r, float k) {
    r.beginShape();
    r.arc(SIZE / 2, SIZE / 2, SIZE / 2 - 8, -KPI, KPI, 10);
    r.endShape(colors.mouthInside);
    const float kk = clampf(k, 0, 1);
    if (kk > 0.001f) {
        r.beginShape();
        r.arc(SIZE / 2, SIZE / 2, SIZE / 2 - 8, -KPI / 2, -KPI / 2 + 6.2832f * kk, 10);
        r.endShape(colors.accent);
    }
    char pct[8];
    snprintf(pct, sizeof(pct), "%d %%", (int)lroundf(kk * 100));
    drawSystemText(r, "UPPDATERAR", pct);
}

void Face::drawSystemText(Raster &r, const char *big, const char *small) {
    // High enough that "anslut till Hejaklack-Setup" fits the round edge
    r.text(F_A30, big, SIZE / 2, SIZE - 74, Align::Center, colors.accent);
    r.text(F_B18, small, SIZE / 2, SIZE - 46, Align::Center, colors.dim);
}

// ── info cards ──────────────────────────────────────────────────────────────
void Face::drawCard(Raster &r) {
    const World &w = world;
    const float s = mT - mCardT0;
    const float inK = easeO(clampf(s / 0.3f, 0, 1));
    const float A = inK;
    r.setTransform(1, 0, (1 - inK) * 40);

    for (float dx : {-30.0f, 30.0f}) {
        r.beginShape();
        r.rrect(SIZE / 2 + dx - 11, 46, 22, 30, 10);
        r.endShape(colors.eye, A);
    }
    auto label = [&](const char *t, float y) { r.text(F_B20, t, SIZE / 2, y, Align::Center, colors.label, A); };
    auto marker = [&](float y) {
        r.beginShape();
        r.rrect(SIZE / 2 - 20, y, 40, 5, 0);
        r.endShape(colors.label, A);
    };
    char buf[48], buf2[48];

    switch (mCard) {
        case Card::Last: {
            const LastGame &g = w.last;
            const char *home = g.home ? "IFB" : g.opp, *away = g.home ? g.opp : "IFB";
            const int hs = g.home ? g.us : g.them, as = g.home ? g.them : g.us;
            label("SENAST", 112); marker(130);
            r.text(F_A34, home, SIZE / 2 - 100, 190, Align::Center, colors.text, A);
            r.text(F_A34, away, SIZE / 2 + 100, 190, Align::Center, colors.text, A);
            snprintf(buf, sizeof(buf), "%d–%d", hs, as);
            r.text(F_A96, buf, SIZE / 2, 200, Align::Center, colors.accent, A);
            snprintf(buf, sizeof(buf), "%s%s", g.won ? "VINST" : "FÖRLUST",
                     g.ot ? (g.so ? " EFTER STRAFFAR" : " EFTER ÖVERTID") : "");
            r.text(F_A30, buf, SIZE / 2, 268, Align::Center, g.won ? colors.label : colors.dim, A);
            relDate(g.when, w.now, buf, sizeof(buf), false);
            r.text(F_B20, buf, SIZE / 2, 310, Align::Center, colors.dim, A);
            break;
        }
        case Card::Next: {
            const NextMatch &m = w.next;
            const char *home = m.home ? "IFB" : m.opp, *away = m.home ? m.opp : "IFB";
            label("NÄSTA MATCH", 112); marker(130);
            snprintf(buf, sizeof(buf), "%s – %s", home, away);
            r.text(F_A56, buf, SIZE / 2, 182, Align::Center, colors.text, A);
            struct tm lt;
            localtime_r(&m.start, &lt);
            relDate(m.start, w.now, buf2, sizeof(buf2), true);
            snprintf(buf, sizeof(buf), "%s %02d:%02d", buf2, lt.tm_hour, lt.tm_min);
            r.text(F_A40, buf, SIZE / 2, 240, Align::Center, colors.accent, A);
            countdown((long)(m.start - w.now), buf2, sizeof(buf2));
            snprintf(buf, sizeof(buf), "%s  ·  %s", buf2, m.home ? "hemma" : "borta");
            r.text(F_B20, buf, SIZE / 2, 290, Align::Center, colors.dim, A);
            break;
        }
        case Card::Table: {
            const Table &t = w.table;
            label("TABELLEN", 112); marker(130);
            snprintf(buf, sizeof(buf), "%d", t.pos);
            const char *suffix = (t.pos == 1 || t.pos == 2) ? ":A" : ":E";
            const float numW = r.textWidth(F_A120, buf), sufW = r.textWidth(F_A34, suffix);
            const float x0 = SIZE / 2 - (numW + 6 + sufW) / 2;
            r.text(F_A120, buf, x0, 205, Align::Left, colors.accent, A);
            r.text(F_A34, suffix, x0 + numW + 6, 225, Align::Left, colors.text, A);
            snprintf(buf, sizeof(buf), "%d POÄNG", t.points);
            r.text(F_A30, buf, SIZE / 2, 278, Align::Center, colors.text, A);
            snprintf(buf, sizeof(buf), "%d matcher  ·  %d lag", t.played, t.teams);
            r.text(F_B20, buf, SIZE / 2, 312, Align::Center, colors.dim, A);
            break;
        }
        case Card::Live: {
            const Live &L = w.live;
            const char *home = L.home ? "IFB" : L.opp, *away = L.home ? L.opp : "IFB";
            const int hs = L.home ? L.us : L.them, as = L.home ? L.them : L.us;
            if (L.state == LiveState::Decided) {
                r.text(F_B20, "SLUTRESULTAT", SIZE / 2, 112, Align::Center, RED, A);
            } else {
                // Barlow has no ●; draw the dot and centre dot + word together.
                const float tw = r.textWidth(F_B20, "LIVE"), x0 = SIZE / 2 - (tw + 16) / 2;
                r.beginShape();
                r.circle(x0 + 5, 112, 5);
                r.endShape(RED, A);
                r.text(F_B20, "LIVE", x0 + 16, 112, Align::Left, RED, A);
            }
            marker(130);
            r.text(F_A34, home, SIZE / 2 - 100, 190, Align::Center, colors.text, A);
            r.text(F_A34, away, SIZE / 2 + 100, 190, Align::Center, colors.text, A);
            snprintf(buf, sizeof(buf), "%d–%d", hs, as);
            r.text(F_A96, buf, SIZE / 2, 200, Align::Center, colors.accent, A);
            char pn[8];
            if (L.state == LiveState::Intermission) snprintf(buf, sizeof(buf), "PAUS EFTER %s", periodName(L.period, pn));
            else if (L.state == LiveState::Decided) snprintf(buf, sizeof(buf), "MATCHEN SLUT");
            else if (L.state == LiveState::Shootout) snprintf(buf, sizeof(buf), "STRAFFAR");
            else snprintf(buf, sizeof(buf), "%s  %d:%02d", periodName(L.period, pn), L.clock / 60, L.clock % 60);
            r.text(F_A30, buf, SIZE / 2, 268, Align::Center, colors.text, A);
            if (L.pp != Manpower::Even)
                r.text(F_B20, L.pp == Manpower::Us ? "POWERPLAY" : "BOXPLAY", SIZE / 2, 310, Align::Center, colors.label, A);
            break;
        }
        default: break;
    }

    // page dots
    static const Card order[] = {Card::Live, Card::Last, Card::Next, Card::Table};
    Card avail[4];
    int n = 0;
    for (Card c : order) if (cardAvailable(c)) avail[n++] = c;
    for (int i = 0; i < n; i++) {
        r.beginShape();
        r.circle(SIZE / 2 + (i - (n - 1) / 2.0f) * 18, SIZE - 46, 4);
        r.endShape(avail[i] == mCard ? colors.accent : colors.dim, A);
    }
    r.setTransform();
}
