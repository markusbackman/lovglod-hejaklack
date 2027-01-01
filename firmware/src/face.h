#pragma once
// ─────────────────────────────────────────────────────────────────────────────
//  The face engine — a C++ port of ../face/js/face.js.
//
//  Keep the two in step: the simulator is where expressions are designed, the
//  firmware is where they run. Names, numbers and the order of drawing follow
//  the JS so a change can be carried over line by line.
//
//  Two inputs only:
//    world   facts (last result, next match, table, live match, network,
//            held/tilt, time). A MOOD is derived from them every frame.
//    events  things that just happened. Each starts an ACT, a scripted
//            animation that takes over the face for a few seconds.
// ─────────────────────────────────────────────────────────────────────────────
#include <stdint.h>
#include <time.h>
#include <math.h>
#include "raster.h"

// ── colours ─────────────────────────────────────────────────────────────────
// The same roles as ROLES in face.js. 0xRRGGBB.
struct Colors {
    uint32_t bg, eye, mouth, mouthInside, tongue, blush, star, heart,
             accent, label, text, dim, confetti1, confetti2, confetti3;
};
constexpr int COLOR_ROLES = sizeof(Colors) / sizeof(uint32_t);
extern const char *const COLOR_ROLE_KEYS[COLOR_ROLES];   // "bg", "eye", … as in face.js

struct Theme { const char *key; const char *name; Colors c; };
extern const Theme THEMES[];
extern const int   THEME_COUNT;
const Theme *findTheme(const char *key);

// ── world ───────────────────────────────────────────────────────────────────
enum class Net : uint8_t { Ok, Boot, Portal, Connecting, NoData, Updating, PortalRetry };
enum class LiveState : uint8_t { Ongoing, Intermission, Overtime, Shootout, Decided };
enum class Manpower : uint8_t { Even, Us, Them };   // who has the power play

struct LastGame  { bool valid = false; char opp[8] = ""; bool home = false; int us = 0, them = 0;
                   time_t when = 0; bool won = false, ot = false, so = false; };
struct NextMatch { bool valid = false; char opp[8] = ""; bool home = false; time_t start = 0; };
struct Table     { bool valid = false; int pos = 0, teams = 14, points = 0, played = 0; char zone[20] = ""; };
struct Live      { bool valid = false; char opp[8] = ""; bool home = false; int us = 0, them = 0;
                   int period = 1; int clock = 0; LiveState state = LiveState::Ongoing;
                   Manpower pp = Manpower::Even; };

struct World {
    time_t    now = 0;                // UTC; 0 = clock not set yet
    LastGame  last;
    NextMatch next;
    Table     table;
    Live      live;
    Net       net = Net::Boot;
    float     updateProgress = 0;
    bool      held = false;
    float     tilt = 0;               // −1 … 1, gravity sideways
    int       sleepFrom = 23, sleepTo = 7;
    bool      scoreStrip = true;
};

// ── moods & events ──────────────────────────────────────────────────────────
enum class Mood : uint8_t {
    Idle, Sleep, Drowsy, Proud, Gloomy, Matchday, Walkon, Live, Leading, Trailing, Tense,
    PP, PK, Intermission, Overtime, Shootout, Victory, Defeat, Held,
    Boot, Portal, Connecting, NoData, Updating, Warmup, PortalRetry, COUNT
};
const char *moodKey(Mood m);          // "idle", … as in face.js
const char *moodLabel(Mood m);        // Swedish, as MOOD_LABELS

enum class Ev : uint8_t {
    GoalUs, GoalThem, PenaltyUs, PenaltyThem, ShotUs, ShotThem, Faceoff, PeriodEnd,
    FinalWin, FinalLoss, Tap, LongPress, Lift, PutDown, Shake, Motion, Yawn,
    // moments between games, in the order of A_SMILE … A_LOVE
    Smile, Wink, Puck, Leaf, Snow, Hum, Fika, Dream, Peek, Scarf, Cup, Retell, Love,
    Morning, Hello, WalkonIn, RankUp, RankDown, PenaltyKilled, Welcome,
    // overtime and shootout; the goals and shots of a shootout are GoalUs, ShotUs …
    OvertimeStart, ShootoutStart, CantLook, Nails, Hope, COUNT
};
const char *evKey(Ev e);
bool evFromKey(const char *key, Ev &out);

// ── pose ────────────────────────────────────────────────────────────────────
struct Pose {
    float eyeOpen, eyeHappy, eyeW, eyeH, eyeSpread, eyeY, browL, browR, squint, lookX, lookY,
          mouthW, mouthOpen, mouthCurve, mouthY, mouthX, mouthWavy, tongue,
          star, heart, spiral, cross, wink,
          sweat, tear, zzz, blush, question,
          faceY, faceX, faceScale;
    // wink: the right eye shut in a ∩
    static constexpr int N = 31;
    float       *f()       { return &eyeOpen; }
    const float *f() const { return &eyeOpen; }
    static Pose neutral();
    static Pose partial();            // every field unset (NaN)
};

// Days with a light of their own. Between games only.
enum class Holiday : uint8_t { None, Lucia, Xmas, NewYear };

// On the way to puck drop (seconds before it), as in life.js.
constexpr long ARENA_S = 6 * 3600, WARMUP_S = 15 * 60, WALKON_S = 150, WALKON_LINE_S = 30, WALKON_AFTER_S = 10 * 60;

struct Pen;

enum class Card : uint8_t { None, Live, Last, Next, Table };

class Face {
public:
    World  world;
    Colors colors;

    Face();
    void event(Ev e, float arg = NAN);   // arg: goal weight 0–1, or motion direction ±1
    void update(float dt);
    void render(Raster &r);

    Mood mood() const { return mMood; }
    Card card() const { return mCard; }
    const char *activeAct() const;       // biggest running reaction, or nullptr

private:
    struct Act { uint8_t id; float t0, dur, ax, ay; };
    struct Particle { float x, y, vx, vy, rot, vr, w, h, life, g; uint32_t c; };
    struct Eye { float x, y, w, h, brow; int side; };

    static constexpr int MAX_ACTS = 8;
    static constexpr int MAX_PARTICLES = 220;

    float mT = 0;
    Act   mActs[MAX_ACTS];
    int   mActCount = 0;
    Particle mParts[MAX_PARTICLES];
    int   mPartCount = 0;
    Card  mCard = Card::None;
    float mCardT0 = 0;
    bool  mGoalFlash = false;
    float mGoalT0 = 0, mGoalDur = 0, mGoalWeight = 0;
    float mAwakeUntil = 0;
    float mNextBlink = 2, mNextGlance = 4;
    Mood  mMood = Mood::Boot;
    Pose  mPose;

    void startAct(uint8_t id, float ax = 0, float ay = 0, float dur = -1);
    void nextCard(float delay = 0);
    bool cardAvailable(Card c) const;
    bool isAsleep() const;
    Mood deriveMood() const;
    Pose moodPose(Mood m, float t) const;
    void spawn(int n, float weight, float speed);

    void eyeGeometry(const Pose &p, Eye out[2]) const;
    void drawEyes(Raster &r, const Pose &p);
    void drawOpenEye(Raster &r, const Eye &e, const Pose &p, float open, bool noLine, float alpha);
    void drawHappyArc(Raster &r, const Eye &e, float k, float alpha);
    void drawStar(Raster &r, float x, float y, float rad, float a);
    void drawHeart(Raster &r, float x, float y, float rad, float a);
    void drawSpiral(Raster &r, float x, float y, float rad, float a);
    void drawCross(Raster &r, float x, float y, float rad, float a);
    void drawMouth(Raster &r, const Pose &p);
    void drawDecorations(Raster &r, const Pose &p);
    void drawParticles(Raster &r);
    void drawGoalText(Raster &r);
    void drawScoreStrip(Raster &r, const Live &L);
    void drawProgressRing(Raster &r, float k);
    void drawSystemText(Raster &r, const char *big, const char *small);
    void drawCard(Raster &r);
    // ── its own life (face_life.cpp, life.js) ──
    float    mNextMoment = 6;
    uint16_t mSeen = 0;                   // moments shown lately
    int8_t   mLastMoment = -1;
    char     mBanner[32] = "";
    float    mBannerT0 = 0, mBannerDur = 0;
    float    mPressure = 0;               // shots, −1 them … 1 us
    float    mBeat = 0;                   // heartbeat phase
    float    mPauseT0 = 0, mLastTouch = 0, mFireworks = 0;
    long     mPrevLeft = 0;
    bool     mHadLeft = false, mHadMood = false;
    Mood     mPrevMood = Mood::Boot;
    // extra time
    struct Kick { bool us, goal; float t; };
    static constexpr int MAX_KICKS = 24;
    Mood     mExtra = Mood::Live;         // Overtime or Shootout once the game has got there
    Kick     mKicks[MAX_KICKS];           // penalties seen in the shootout
    int      mKickCount = 0;
    float    mNextNerve = 0, mEndT0 = 0;
    uint8_t  mLastNerve = 0;

    bool    extra() const { return mExtra != Mood::Live; }
    bool    inShootout() const { return world.live.valid && world.live.state == LiveState::Shootout; }
    bool    staged() const;               // a scene is playing where the score usually is
    void    kicked(bool us, bool goal);
    void    party(Pen &pen) const;

    bool    busy() const;                 // something bigger than a blink is running
    bool    acting(uint8_t id) const;
    int     month() const;                // 0 without a clock
    bool    secondsLeft(long &left) const;
    int     daysLeft() const;
    void    dreamText(char *big, size_t nb, char *small, size_t ns) const;
    Holiday holiday() const;
    long    newYearS() const;
    bool    staysUp() const;
    void    say(const char *text, float dur);
    float   momentWeight(int i) const;
    int     pickMoment();
    void    updateLife(float dt);
    float   tension() const;
    void    firework();
    void    lifePose(Pose &p) const;
    template <typename F> void seats(Pen &pen, F fn) const;
    void    comets(Pen &pen, float a) const;
    void    snowfall(Pen &pen, int n, float a) const;
    void    drawRim(Pen &pen) const;
    void    drawNight(Pen &pen) const;
    void    drawHolidayRim(Pen &pen, Holiday h, float breath) const;
    void    drawProps(Pen &pen, const Act &act, float s, float a) const;
    void    drawLifeBack(Raster &r) const;
    void    drawLifeTop(Raster &r) const;
    void    drawHeadwear(Raster &r) const;

    void drop(Raster &r, float x, float y, float rad, uint32_t c, float a);
};
