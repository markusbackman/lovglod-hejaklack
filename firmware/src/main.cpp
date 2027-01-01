// ─────────────────────────────────────────────────────────────────────────────
//  Hejaklack
//
//  The astro fan's face on a round display, following IF Björklöven.
//
//  Between games   proud after a win, gloomy after a loss, sleepy at night,
//                  excited on match day, bouncing at the walk-on
//  During a game   follows the puck, sweats in the last minutes, star eyes and
//                  confetti on a goal, a sigh on theirs, power play, overtime
//  Touch / motion  tap = giggle + info cards, hold = heart eyes, lift = surprise,
//                  shake = dizzy, knock = looks up, tilt = eyes follow gravity
//  Network         captive portal for WiFi, admin page on http://hejaklack.local,
//                  signed self-update from GitHub Releases
//
//  Data: SHL's public API + the live SSE stream, same as LövGlöd
//  (../björklöven-esp32). The face itself is a port of ../face/js/face.js.
// ─────────────────────────────────────────────────────────────────────────────
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <ESPmDNS.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_heap_caps.h>

#include "config.h"
#include "board.h"
#include "settings.h"
#include "expander.h"
#include "screen.h"
#include "input.h"
#include "portal.h"
#include "admin.h"
#include "shl.h"
#include "updater.h"
#include "netcheck.h"
#include "telemetry.h"
#include "offlinelog.h"
#include "lovglod_core.h"
#include "ota_pubkey.h"

// Defer the OTA "valid" mark: the Arduino core would otherwise confirm the
// image in initArduino(), before setup() — then rollback only catches images
// that don't boot at all. See serviceOtaValidation().
extern "C" bool verifyRollbackLater() { return true; }

// All networking runs in loop(); a TLS handshake needs several kB of stack.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

// ── state ───────────────────────────────────────────────────────────────────
enum class AppState { Boot, Portal, Connecting, Online };
static AppState gState = AppState::Boot;

static NextGame   gNext;
static LastResult gLast;
static Standing   gTable;
static LiveScore  gScore;                // latest score from SHL (home/away)
static bool       gInLiveWindow = false;
static bool       gTimeSynced   = false;
static bool       gDataOk       = true;
static bool       gFetchNow     = true;
static uint32_t   gNextScheduleFetch = 0, gScheduleRetryMs = 0;
static uint32_t   gNextTableFetch = 0;
static uint32_t   gNextLivePoll = 0, gNextResultPoll = 0;
static bool       gPortalRetry = false;        // in the portal because saved WiFi didn't answer
static uint32_t   gConnectStarted = 0, gPortalSince = 0, gNextTimeRetry = 0;
static bool       gOtaOnTrial = false, gWifiEverUp = false;
static bool       gUpdating = false;
static int        gRankMove = 0;         // places climbed (+) or dropped (−), not yet shown
static bool       gNetCheckOnFail = false;     // diagnose the network if the first fetch fails

static uint32_t   gPushUntil = 0;        // test mode lease
static PushState  gPushed;

// ── TV delay ────────────────────────────────────────────────────────────────
// Every change in the live match is recorded as a snapshot with the time it
// arrived, or for a goal the time it was scored. The face is shown the newest
// snapshot that is at least goalDelayS old, and goals / period changes are
// found by comparing consecutive shown snapshots. With no delay that's simply "now".
struct Snap {
    uint32_t  ms;
    int       us, them;
    LiveState state;
    bool      started;                   // puck has dropped
    int       period;
    uint16_t  elapsedS;                  // clock at clockRxMs
    uint32_t  clockRxMs;
    Manpower  pp;
};
static constexpr int SNAP_MAX = 48;
static Snap     gSnaps[SNAP_MAX];
static int      gSnapCount = 0;
static bool     gShownValid = false;
static Snap     gShown;
static uint32_t gDecidedAt = 0;          // when "decided" reached the face

struct Delayed { uint32_t due; Ev ev; };
static constexpr int DELAYED_MAX = EVENT_QUEUE_MAX;
static Delayed  gDelayed[DELAYED_MAX];
static int      gDelayedCount = 0;

static void resetLive() {
    gSnapCount = 0;
    gShownValid = false;
    gDelayedCount = 0;
    gDecidedAt = 0;
}

static void queueEvent(Ev e, const LiveEvent &ev) {
    if (gDelayedCount >= DELAYED_MAX) return;
    gDelayed[gDelayedCount++] = {ev.rxMs + Shl::tvWaitMs(ev.utc, settings.goalDelayS), e};
}

static void recordSnap(const Snap &s) {
    if (gSnapCount) {
        const Snap &p = gSnaps[gSnapCount - 1];
        if (p.us == s.us && p.them == s.them && p.state == s.state && p.started == s.started &&
            p.period == s.period && p.elapsedS == s.elapsedS && p.pp == s.pp) return;
    }
    if (gSnapCount == SNAP_MAX) { memmove(gSnaps, gSnaps + 1, sizeof(Snap) * (SNAP_MAX - 1)); gSnapCount--; }
    gSnaps[gSnapCount++] = s;
}

// How much a goal matters, 0–1: late and tight is everything (same idea as
// goalWeightAuto() in the simulator and goalImportance() in LövGlöd).
static float goalWeight(const Snap &s) {
    if (s.state == LiveState::Overtime || s.state == LiveState::Shootout) return 1;
    const int before = s.us - 1 - s.them;
    const float late = s.period >= 3 ? s.elapsedS / 1200.0f : (s.period - 1) / 3.0f * 0.5f;
    float w = 0.25f + late * 0.45f;
    if (before == 0) w += 0.2f;          // go-ahead
    if (before == -1) w += 0.15f;        // equaliser
    if (before >= 2) w -= 0.2f;          // piling on
    return constrain(w, 0.1f, 1.0f);
}

// Compare the newly shown snapshot with the previous one and react.
static void reactTo(const Snap &prev, const Snap &now) {
    for (int i = 0; i < now.us - prev.us; i++) {
        Snap at = now;
        at.us = prev.us + i + 1;
        Serial.printf("[MÅL] Björklöven! %d–%d\n", at.us, now.them);
        Screen::event(Ev::GoalUs, goalWeight(at));
    }
    if (now.them > prev.them) {
        Serial.printf("[mål] motståndaren, %d–%d\n", now.us, now.them);
        Screen::event(Ev::GoalThem);
    }
    if (now.started && !prev.started) Screen::event(Ev::Faceoff);
    if (now.state != prev.state) {
        if (now.state == LiveState::Intermission) Screen::event(Ev::PeriodEnd);
        else if (prev.state == LiveState::Intermission &&
                 (now.state == LiveState::Ongoing || now.state == LiveState::Overtime)) Screen::event(Ev::Faceoff);
        else if (now.state == LiveState::Decided) Screen::event(now.us > now.them ? Ev::FinalWin : Ev::FinalLoss);
    } else if (prev.pp == Manpower::Them && now.pp == Manpower::Even && now.them == prev.them) {
        Screen::event(Ev::PenaltyKilled);
    }
}

static void serviceShown() {
    const uint32_t now = millis();
    const uint32_t delay = (uint32_t)settings.goalDelayS * 1000;
    int idx = -1;
    for (int i = gSnapCount - 1; i >= 0; i--)
        if (now - gSnaps[i].ms >= delay) { idx = i; break; }
    if (idx >= 0) {
        const Snap &s = gSnaps[idx];
        if (!gShownValid) { gShown = s; gShownValid = true; }   // first sight: calibrate, no fireworks
        else if (memcmp(&s, &gShown, sizeof(Snap)) != 0) { reactTo(gShown, s); gShown = s; }
        if (gShown.state == LiveState::Decided && !gDecidedAt) gDecidedAt = now;
        // older snapshots are no longer needed
        if (idx > 0) { memmove(gSnaps, gSnaps + idx, sizeof(Snap) * (gSnapCount - idx)); gSnapCount -= idx; }
    }
    int k = 0;
    for (int i = 0; i < gDelayedCount; i++) {
        if ((int32_t)(now - gDelayed[i].due) >= 0) Screen::event(gDelayed[i].ev);
        else gDelayed[k++] = gDelayed[i];
    }
    gDelayedCount = k;
}

// ── time ────────────────────────────────────────────────────────────────────
static bool clockIsSane() { return time(nullptr) > 1700000000; }

static void syncTime() {
    configTzTime(TZ_STOCKHOLM, NTP_SERVER_1, NTP_SERVER_2);
    const uint32_t deadline = millis() + 10000;
    while (!clockIsSane() && millis() < deadline) delay(50);
    if (clockIsSane()) {
        gTimeSynced = status.timeSynced = true;
        Serial.println("[tid] synkad");
    } else {
        Serial.println("[tid] NTP gick inte fram — prövar vidare i bakgrunden");
        gNextTimeRetry = millis() + TIME_RETRY_MS;
    }
}

static void serviceTimeSync() {
    if (gTimeSynced || (int32_t)(millis() - gNextTimeRetry) < 0) return;
    gNextTimeRetry = millis() + TIME_RETRY_MS;
    if (!clockIsSane()) { configTzTime(TZ_STOCKHOLM, NTP_SERVER_1, NTP_SERVER_2); return; }
    gTimeSynced = status.timeSynced = true;
    gFetchNow = true;                     // what we fetched without a clock was judged against 1970
}

// ── data ────────────────────────────────────────────────────────────────────
static bool insideWindowOf(time_t startUtc) {
    if (!startUtc || !gTimeSynced) return false;
    const time_t now = time(nullptr);
    return now >= startUtc - (time_t)(LIVE_WINDOW_PRE_MS / 1000) &&
           now <= startUtc + (time_t)(LIVE_WINDOW_POST_MS / 1000);
}

static bool rememberedLiveGame(NextGame &out) {
    if (!settings.liveUuid.length() || !insideWindowOf((time_t)settings.liveStart)) return false;
    out = NextGame();
    out.valid = true;
    out.uuid = settings.liveUuid;
    out.startUtc = settings.liveStart;
    out.homeCode = settings.liveHome;
    out.awayCode = settings.liveAway;
    out.homeIsUs = out.homeCode == SHL_TEAM_CODE;
    return true;
}

// Logs internal memory before a call to SHL and how long the call took. TLS
// needs large blocks of internal RAM, and a stalled call stops the main loop.
struct NetCall {
    const char *what;
    uint32_t t0;
    explicit NetCall(const char *w) : what(w), t0(millis()) {
        const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        Serial.printf("[net] %s: ledigt %u, största block %u\n", what,
                      (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps));
    }
    ~NetCall() { Serial.printf("[net] %s: %lu ms\n", what, (unsigned long)(millis() - t0)); }
};

static void refreshSchedule() {
    gFetchNow = false;
    LastResult lr;
    bool resultOk;
    { NetCall c("resultat"); resultOk = Shl::fetchLastResult(lr); }
    if (resultOk) gLast = lr;

    NextGame n;
    bool nextOk;
    { NetCall c("nästa match"); nextOk = Shl::fetchNextGame(n); }
    NextGame live;
    if (rememberedLiveGame(live) && (!nextOk || n.uuid != live.uuid)) {
        n = live; nextOk = true;
    } else if ((!nextOk || !insideWindowOf(n.startUtc)) && Shl::fetchOngoingGame(live)) {
        n = live; nextOk = true;
    }
    if (nextOk) {
        if (n.uuid != gNext.uuid) { gScore = LiveScore(); resetLive(); }
        gNext = n;
    } else {
        gNext = NextGame();
    }
    gDataOk = resultOk || nextOk;
    Serial.printf("[shl] nästa: %s, senast: %s\n",
                  nextOk ? (gNext.homeCode + "–" + gNext.awayCode).c_str() : "ingen",
                  resultOk ? gLast.summary.c_str() : Shl::lastError().c_str());

    if (gDataOk && gNext.valid) {
        gScheduleRetryMs = 0;
        gNextScheduleFetch = millis() + POLL_SCHEDULE_MS;
    } else {
        // SHL sometimes answers with an empty schedule. Without a next game the
        // match window never opens, so don't wait six hours to ask again.
        const uint32_t cap = gDataOk ? SCHEDULE_EMPTY_MAX_MS : POLL_SCHEDULE_MS;
        gScheduleRetryMs = min<uint32_t>(gScheduleRetryMs ? gScheduleRetryMs * 2 : SCHEDULE_RETRY_MIN_MS, cap);
        gNextScheduleFetch = millis() + gScheduleRetryMs;
    }
}

static void refreshTable() {
    Standing s;
    bool ok;
    { NetCall c("tabell"); ok = Shl::fetchStanding(s); }
    if (ok) {
        // Same season (games played didn't go backwards): a changed place is news.
        if (gTable.valid && s.valid && s.played >= gTable.played) gRankMove += (int)gTable.rank - (int)s.rank;
        gTable = s;
        Serial.printf("[shl] tabell: %u:a av %u, %d p\n", s.rank, s.teams, s.points);
        gNextTableFetch = millis() + POLL_TABLE_MS;
    } else {
        gNextTableFetch = millis() + SCHEDULE_RETRY_MIN_MS * 2;
    }
}

static GameState gPrevGameState = GameState::Unknown;

static LiveState toLiveState(GameState g) {
    switch (g) {
        case GameState::Intermission: return LiveState::Intermission;
        case GameState::Overtime:     return LiveState::Overtime;
        case GameState::Shootout:     return LiveState::Shootout;
        case GameState::Decided:      return LiveState::Decided;
        default:                      return LiveState::Ongoing;
    }
}

// Power play from the penalty list: whoever has more players in the box.
static Manpower manpower() {
    uint8_t n = 0;
    const Penalty *p = Shl::penalties(n);
    int us = 0, them = 0;
    for (uint8_t i = 0; i < n; i++) {
        if (p[i].doneMs || p[i].cancelled) continue;
        (p[i].us ? us : them)++;
    }
    return us > them ? Manpower::Them : them > us ? Manpower::Us : Manpower::Even;
}

static void applyScore(const LiveScore &fresh) {
    if (!fresh.valid || fresh.home < 0 || fresh.away < 0) return;
    if (!gScore.valid) {
        gScore = fresh;
        // After a reboot mid-game the score we already celebrated wins over an
        // older one from a lagging server.
        if (settings.liveUuid == gNext.uuid && settings.liveScoreHome >= 0) {
            gScore.home = max(gScore.home, (int)settings.liveScoreHome);
            gScore.away = max(gScore.away, (int)settings.liveScoreAway);
        }
    } else {
        // Never let the score go backwards: servers lag differently and an old
        // score would make the same goal fire twice when it caught up.
        gScore.home = max(gScore.home, fresh.home);
        gScore.away = max(gScore.away, fresh.away);
    }
    if (settings.liveUuid == gNext.uuid) settings.noteLiveScore(gScore.home, gScore.away);
}

static void serviceLive() {
    const bool inWindow = gNext.valid && insideWindowOf(gNext.startUtc);
    if (inWindow != gInLiveWindow) {
        gInLiveWindow = inWindow;
        if (inWindow) {
            Serial.println("[live] matchfönstret öppet");
            settings.noteLiveGame(gNext.uuid, (uint32_t)gNext.startUtc, gNext.homeCode, gNext.awayCode);
            Shl::sseStart(gNext.uuid, gNext.startUtc);
            gNextLivePoll = millis();
            gNextResultPoll = millis();
            gPrevGameState = GameState::Unknown;
        } else {
            Serial.println("[live] matchfönstret stängt");
            Shl::sseStop();
            gScore = LiveScore();
            resetLive();
            gNextScheduleFetch = millis() + 60000;
        }
    }
    if (!inWindow) { status.sseLive = false; return; }

    LiveScore fresh;
    if (Shl::ssePump(fresh)) applyScore(fresh);
    if ((int32_t)(millis() - gNextLivePoll) >= 0) {
        gNextLivePoll = millis() + POLL_LIVE_FALLBACK_MS;
        LiveScore polled;
        if (Shl::pollLiveScore(gNext.uuid, polled)) applyScore(polled);
    }
    status.sseLive = Shl::sseConnected();

    // Shots and penalties: straight to the face, after the TV delay.
    LiveEvent ev;
    while (Shl::popEvent(ev)) {
        if (ev.type == LiveEventType::Shot)    queueEvent(ev.us ? Ev::ShotUs : Ev::ShotThem, ev);
        if (ev.type == LiveEventType::Penalty) queueEvent(ev.us ? Ev::PenaltyUs : Ev::PenaltyThem, ev);
    }

    const LiveInfo &li = Shl::liveInfo();
    const time_t now = time(nullptr);
    const bool started = li.state != GameState::Unknown || (gScore.valid && now > gNext.startUtc + 60);
    if (started || gScore.valid) {
        Snap s = {};
        // A goal counts from when it was scored: SHL's own lag comes off the TV
        // delay. Everything else has no timestamp and counts from arrival.
        s.ms = millis();
        long lag = 0;
        static int lagHome = -1, lagAway = -1;       // the score already timed
        if (gScore.valid && (gScore.home != lagHome || gScore.away != lagAway)) {
            lagHome = gScore.home; lagAway = gScore.away;
            if (Shl::lagSeconds(Shl::goalUtc(gScore.home, gScore.away), lag) && lag > 0)
                s.ms -= (uint32_t)lag * 1000;
        }
        s.us = gScore.valid ? (gNext.homeIsUs ? gScore.home : gScore.away) : 0;
        s.them = gScore.valid ? (gNext.homeIsUs ? gScore.away : gScore.home) : 0;
        s.state = toLiveState(li.state);
        s.started = started;
        s.period = li.period ? li.period : 1;
        s.elapsedS = li.elapsedS;
        s.clockRxMs = li.clockRxMs;
        s.pp = manpower();
        recordSnap(s);
    }

    // Near the end, ask played-games often so the result lands on the face
    // right after the game rather than at the next six-hour fetch.
    if (gTimeSynced && now >= gNext.startUtc + (time_t)(RESULT_POLL_AFTER_MS / 1000) &&
        (int32_t)(millis() - gNextResultPoll) >= 0) {
        gNextResultPoll = millis() + RESULT_POLL_MS;
        LastResult lr;
        if (Shl::fetchLastResult(lr) && lr.startUtc == gNext.startUtc) {
            gLast = lr;
            gNextTableFetch = millis();          // the table moved too
        }
    }
}

// ── test mode (admin page / mock server) ────────────────────────────────────
static bool pushActive() { return gPushUntil && (int32_t)(millis() - gPushUntil) < 0; }

static void applyPush(const PushState &p) {
    if (p.end) {
        gPushUntil = 0;
        resetLive();
        Serial.println("[push] tillbaka till SHL");
        return;
    }
    if (!pushActive()) resetLive();
    gPushUntil = millis() + PUSH_LEASE_MS;
    gPushed = p;
    if (p.hasLive) {
        Snap s = {};
        s.ms = millis() - (uint32_t)settings.goalDelayS * 1000;   // test mode ignores the TV delay
        s.us = p.live.us; s.them = p.live.them; s.state = p.live.state; s.started = true;
        s.period = p.live.period; s.elapsedS = p.live.clock; s.clockRxMs = millis(); s.pp = p.live.pp;
        recordSnap(s);
    }
}

// ── the face's world ────────────────────────────────────────────────────────
static int liveClock(const Snap &s) {
    if (s.state != LiveState::Ongoing && s.state != LiveState::Overtime) return s.elapsedS;
    // The stream reports the clock every 20–60 s; run it forward in between
    // (shown with the TV delay, so measure from the delayed "now").
    const uint32_t shownNow = millis() - (uint32_t)settings.goalDelayS * 1000;
    const uint32_t since = s.clockRxMs && (int32_t)(shownNow - s.clockRxMs) > 0 ? (shownNow - s.clockRxMs) / 1000 : 0;
    const int cap = s.state == LiveState::Overtime ? 300 : 1200;     // regular-season OT is 5 min
    return min<int>(cap, s.elapsedS + (int)min<uint32_t>(since, 90));   // don't run away if the feed stalls
}

static void syncWorld() {
    const bool push = pushActive();
    status.pushMode = push;
    const Net net = gUpdating ? Net::Updating
                  : gState == AppState::Portal ? (gPortalRetry ? Net::PortalRetry : Net::Portal)
                  : gState == AppState::Connecting ? Net::Connecting
                  : gState != AppState::Online ? Net::Boot
                  : (!gDataOk && !push) ? Net::NoData : Net::Ok;

    // A decided game stays on the face for the victory dance (or the sulk),
    // then the face goes back to between-games with the new last result.
    const bool decidedLong = gDecidedAt && millis() - gDecidedAt > 30UL * 60 * 1000;

    Screen::withFace([&](Face &f) {
        World &w = f.world;
        w.now = gTimeSynced ? time(nullptr) : 0;
        w.net = net;
        w.tilt = Input::tilt();
        w.sleepFrom = settings.sleepFrom;
        w.sleepTo = settings.sleepTo;
        w.scoreStrip = settings.scoreStrip;

        w.next.valid = gNext.valid && gTimeSynced;
        if (w.next.valid) {
            const String &opp = gNext.homeIsUs ? gNext.awayCode : gNext.homeCode;
            strlcpy(w.next.opp, opp.c_str(), sizeof(w.next.opp));
            w.next.home = gNext.homeIsUs;
            w.next.start = gNext.startUtc;
        }
        w.last.valid = gLast.valid && gLast.startUtc;
        if (w.last.valid) {
            strlcpy(w.last.opp, gLast.opp.c_str(), sizeof(w.last.opp));
            w.last.home = gLast.home; w.last.us = gLast.us; w.last.them = gLast.them;
            // "when" is the end of the game, roughly: puck drop + 2.5 h.
            w.last.when = gLast.startUtc + 9000;
            w.last.won = gLast.won; w.last.ot = gLast.overtime || gLast.shootout; w.last.so = gLast.shootout;
        }
        w.table.valid = gTable.valid;
        if (gTable.valid) {
            w.table.pos = gTable.rank; w.table.teams = gTable.teams; w.table.points = gTable.points;
            w.table.played = gTable.played;
            strlcpy(w.table.zone, gTable.zone.c_str(), sizeof(w.table.zone));
        }

        w.live.valid = gShownValid && gShown.started && !decidedLong && (push || gInLiveWindow);
        if (w.live.valid) {
            const String opp = push ? String(gPushed.live.opp) : (gNext.homeIsUs ? gNext.awayCode : gNext.homeCode);
            strlcpy(w.live.opp, opp.c_str(), sizeof(w.live.opp));
            w.live.home = push ? gPushed.live.home : gNext.homeIsUs;
            w.live.us = gShown.us; w.live.them = gShown.them;
            w.live.period = gShown.period;
            w.live.clock = liveClock(gShown);
            w.live.state = gShown.state;
            w.live.pp = gShown.pp;
        }
    });

    // Climbing or dropping in the table, told when nothing else is going on.
    if (gRankMove && net == Net::Ok && !push && !gInLiveWindow) {
        bool asleep = false;
        Screen::withFace([&](Face &f) { asleep = f.mood() == Mood::Sleep; });
        if (!asleep) { Screen::event(gRankMove > 0 ? Ev::RankUp : Ev::RankDown); gRankMove = 0; }
    }

    // status line for the admin page
    if (gUpdating) status.state = "Uppdaterar";
    else if (net == Net::Portal || net == Net::PortalRetry) status.state = "Setup-läge";
    else if (net == Net::Connecting) status.state = "Ansluter till WiFi";
    else if (net == Net::NoData) status.state = "Ingen kontakt med SHL";
    else if (push) status.state = "Testläge";
    else if (gInLiveWindow) status.state = gShownValid && gShown.started ? "Match pågår" : "Matchdag – väntar på nedsläpp";
    else status.state = "Mellan matcherna";
}

// ── input → face ────────────────────────────────────────────────────────────
static void onGesture(Input::Gesture g) {
    switch (g) {
        case Input::Gesture::Tap:       Screen::event(Ev::Tap); break;
        case Input::Gesture::LongPress: Screen::event(Ev::LongPress); break;
        case Input::Gesture::Lift:      Screen::event(Ev::Lift); break;
        case Input::Gesture::PutDown:   Screen::event(Ev::PutDown); break;
        case Input::Gesture::Shake:     Screen::event(Ev::Shake); break;
        case Input::Gesture::Knock:     Screen::event(Ev::Motion); break;
    }
}

static void onOtaProgress(int pct) {
    gUpdating = pct >= 0;
    Screen::withFace([&](Face &f) {
        f.world.net = gUpdating ? Net::Updating : Net::Ok;
        f.world.updateProgress = pct >= 0 ? pct / 100.0f : 0;
    });
}

// ── WiFi ────────────────────────────────────────────────────────────────────
static void beginConnect() {
    Serial.printf("[wifi] ansluter till \"%s\"\n", settings.wifiSsid.c_str());
    Portal::stop();
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(DEVICE_HOSTNAME);
    OfflineLog::beginConnect(settings.wifiSsid, gPortalRetry);
    WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPass.c_str());
    gConnectStarted = millis();
    gState = AppState::Connecting;
}

static void enterPortal(bool credentialsFailed) {
    Serial.printf("[wifi] %s — startar portalen\n", credentialsFailed ? "sparat WiFi svarar inte" : "inget WiFi sparat");
    gPortalRetry = credentialsFailed;
    if (credentialsFailed) OfflineLog::noteSetup();
    Portal::startAccessPoint();
    gPortalSince = millis();
    gState = AppState::Portal;
}

static void goOnline() {
    OfflineLog::noteOnline();
    gPortalRetry = false;
    Serial.printf("[wifi] ansluten, IP %s\n", WiFi.localIP().toString().c_str());
    gWifiEverUp = true;
    syncTime();
    gNetCheckOnFail = true;
    if (MDNS.begin(DEVICE_HOSTNAME)) MDNS.addService("http", "tcp", 80);
    Portal::startStationServer();
    gState = AppState::Online;
    gFetchNow = true;
    gNextTableFetch = millis() + 5000;
    Updater::scheduleCheckIn(60000);
}

// ── reset reason ────────────────────────────────────────────────────────────
static const char *resetReasonText() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:  return "strömpåslag";
        case ESP_RST_SW:       return "omstart från koden";
        case ESP_RST_BROWNOUT: return "BROWNOUT — matningen sviktade";
        case ESP_RST_PANIC:    return "KRASCH — undantag i koden";
        case ESP_RST_INT_WDT:  return "WATCHDOG — avbrott blockerat";
        case ESP_RST_TASK_WDT: return "WATCHDOG — task svarade inte";
        case ESP_RST_WDT:      return "WATCHDOG";
        case ESP_RST_USB:      return "USB-reset";
        case ESP_RST_EXT:      return "extern reset";
        default:               return "okänd";
    }
}
static bool resetWasAbnormal() {
    const esp_reset_reason_t r = esp_reset_reason();
    return r != ESP_RST_POWERON && r != ESP_RST_SW && r != ESP_RST_USB;
}

// ── OTA validation (as in LövGlöd) ──────────────────────────────────────────
static void checkRollbackState() {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        gOtaOnTrial = true;
        Serial.println("[ota] ny firmware på prov");
        return;
    }
    if (!settings.otaPendingVersion.length()) return;
    if (settings.otaPendingVersion == FW_VERSION) { settings.clearOtaPending(); return; }
    // Running something else than what was installed. Only a rollback if the
    // bootloader actually rejected a partition — a USB flash looks the same.
    if (esp_ota_get_last_invalid_partition() == nullptr) { settings.clearOtaPending(); return; }
    Serial.printf("[ota] %s rullades tillbaka\n", settings.otaPendingVersion.c_str());
    Telemetry::event("ota_rollback", settings.otaPendingVersion);
    settings.noteOtaRollback(settings.otaPendingVersion);
}

static void serviceOtaValidation() {
    if (!gOtaOnTrial) return;
    const bool healthy = gWifiEverUp && millis() >= OTA_VALIDATE_AFTER_MS;
    const bool expired = millis() >= OTA_VALIDATE_DEADLINE_MS;
    if (healthy || (expired && !settings.hasWifi())) {
        if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) return;
        gOtaOnTrial = status.otaOnTrial = false;
        settings.clearOtaPending();
        Telemetry::event("ota_ok", FW_VERSION);
        Serial.println("[ota] kvitterad som frisk");
        return;
    }
    if (!expired) return;
    Serial.println("[ota] blev aldrig frisk — startar om så bootloadern kan rulla tillbaka");
    delay(200);
    ESP.restart();
}

static void serviceOta() {
    const bool manual = Updater::checkRequested();
#if defined(LIVE_TRACE) || defined(NO_AUTO_OTA)
    const bool due = false;
#else
    const bool due = Updater::checkDue();
#endif
    if (!manual && !due) return;
    if (gOtaOnTrial) {                       // can't install while on trial anyway
        Updater::clearRequest();
        Updater::scheduleCheckIn(60000);
        return;
    }
    Updater::clearRequest();
    if (!settings.otaSource.length()) return;
    Updater::scheduleCheckIn(settings.otaBeta ? OTA_CHECK_BETA_MS : OTA_CHECK_MS);
    // Never automatically during a match — a reboot in the third period would be sad.
    if (manual || !gInLiveWindow) Updater::checkAndApply(settings.otaSource);
}

// ── shared code (lovglod-core) ──────────────────────────────────────────────
// What only a Hejaklack has; the rest of the report is the same as LövGlöd's.
static void statsFields(JsonObject r) {
    r["board"]     = BOARD_NAME;
    r["theme"]     = settings.customColors ? String("egna") : settings.theme;
    r["bright"]    = settings.brightness;
    r["goalDelay"] = settings.goalDelayS;
    r["rotated"]   = settings.rotated;
    r["fps"]       = (int)(Screen::stats().fps + 0.5f);
    r["psram"]     = ESP.getFreePsram();
}

static void beginCore() {
    LovGlodCore::Product p = {};
    p.title        = "Hejaklack";
    p.hostname     = DEVICE_HOSTNAME;
    p.apPrefix     = AP_SSID_PREFIX;
    p.userAgent    = USER_AGENT;
    p.version      = FW_VERSION;
    p.otaPublicKey = OTA_PUBLIC_KEY_PEM;
    p.otaAsset     = OTA_ASSET_NAME;
    p.otaManifest  = OTA_MANIFEST_NAME;
    p.statsHost    = STATS_HOST;
    p.statsKey     = STATS_KEY;
    p.statsProduct = STATS_PRODUCT;
    LovGlodCore::Hooks h = {};
    h.otaProgress = onOtaProgress;
    h.statsFields = statsFields;
    LovGlodCore::begin(p, h, settings, Serial);
    Admin::begin();
}

// ─────────────────────────────────────────────────────────────────────────────
void setup() {
#ifdef PIN_PWR_HOLD
    pinMode(PIN_PWR_HOLD, OUTPUT);           // on battery the board turns off without this
    digitalWrite(PIN_PWR_HOLD, HIGH);
#endif
    Serial.begin(115200);
    delay(150);
    Serial.println("\n\n== Hejaklack v" FW_VERSION " · " BOARD_NAME " ==");

    status.resetReason = resetReasonText();
    settings.load();
    beginCore();
    settings.noteBoot(esp_reset_reason() == ESP_RST_POWERON, resetWasAbnormal());
    OfflineLog::begin(settings.bootCount, esp_reset_reason(), /*nightly=*/false);
    Telemetry::event("boot");
    Telemetry::checkCrashedInSend();
    checkRollbackState();
    status.otaOnTrial = gOtaOnTrial;

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
    Expander::begin();

    if (!Screen::begin()) Serial.println("[boot] displayen startade inte — fortsätter utan");
    Screen::setRotated(settings.rotated);
    Screen::setBrightness(settings.brightness, settings.nightBrightness);
    Screen::setColors(settings.activeColors());
    Screen::withFace([](Face &f) { f.world.net = Net::Boot; });

    Input::begin(onGesture, settings.rotated);

    delay(1200);                             // let the boot blink show
    if (settings.hasWifi()) beginConnect();
    else {
        enterPortal(false);
        if (esp_reset_reason() == ESP_RST_POWERON) Screen::event(Ev::Welcome);   // hello, new home
    }
}

void loop() {
    Portal::loop();
    Portal::serialLoop();
    serviceOtaValidation();

    switch (gState) {
        case AppState::Connecting:
            if (WiFi.status() == WL_CONNECTED) goOnline();
            else if (millis() - gConnectStarted > WIFI_CONNECT_TIMEOUT_MS) {
                OfflineLog::connectTimedOut();
                WiFi.disconnect(true);
                enterPortal(true);
            }
            break;

        case AppState::Portal:
            if (Portal::credentialsSubmitted()) { delay(400); beginConnect(); }
            else if (settings.hasWifi() && millis() - gPortalSince > PORTAL_RETRY_MS) beginConnect();
            break;

        case AppState::Online:
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println("[wifi] tappade anslutningen");
                Shl::sseStop();
                gInLiveWindow = false;
                beginConnect();
                break;
            }
            serviceTimeSync();
            if (Admin::pushPending()) applyPush(Admin::takePush());
            {
                // Test mode ran out: forget the pushed match, or its score
                // would be diffed against SHL's and fire goals that never were.
                static bool wasPush = false;
                const bool push = pushActive();
                if (wasPush && !push) { gPushUntil = 0; resetLive(); }
                wasPush = push;
            }
            if (Portal::refreshRequested()) {
                Portal::clearRefresh();
                gFetchNow = true;
                gNextTableFetch = millis();
            }
            if (!pushActive()) {
                if (gFetchNow || (int32_t)(millis() - gNextScheduleFetch) >= 0) {
                    refreshSchedule();
                    if (gNetCheckOnFail && !gDataOk) NetCheck::run();
                    gNetCheckOnFail = false;
                }
                if ((int32_t)(millis() - gNextTableFetch) >= 0) refreshTable();
                serviceLive();
            } else if (gInLiveWindow) {
                // test mode owns the match; keep the stream drained so it
                // doesn't pile up, but ignore what it says
                LiveScore ignore;
                Shl::ssePump(ignore);
                LiveEvent ev;
                while (Shl::popEvent(ev)) {}
            }
            serviceShown();
            serviceOta();
            Telemetry::loop(gInLiveWindow);      // last, and never during a match
            break;

        default:
            break;
    }

    OfflineLog::loop(gInLiveWindow);
    syncWorld();
    delay(10);
}
