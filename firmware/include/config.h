#pragma once
// ─────────────────────────────────────────────────────────────────────────────
//  Hejaklack — settings that are fixed at build time.
//  Board pins live in board.h; settings a user can change live in NVS
//  (settings.h) and on the admin page.
// ─────────────────────────────────────────────────────────────────────────────

// Injected by the release workflow (PLATFORMIO_BUILD_FLAGS); this is the
// fallback for local builds. Must match the tag without the leading "v".
#ifndef FW_VERSION
#define FW_VERSION      "0.1.0-dev"
#endif

#define DEVICE_HOSTNAME "hejaklack"          // http://hejaklack.local
#define USER_AGENT      "Hejaklack/" FW_VERSION

// ── Björklöven / SHL ────────────────────────────────────────────────────────
// Same sources as LövGlöd (../björklöven-esp32): SHL's public API for the
// schedule, results and table, the live SSE stream for the match itself.
#define SHL_TEAM_UUID   "4519-4519Rdei6"
#define SHL_TEAM_CODE   "IFB"
#define SHL_API_HOST    "www.shl.se"
#define SHL_LIVE_HOST   "game-broadcaster.s8y.se"
// The club site lists the game that is being played right now, which is in
// neither upcoming-games nor played-games. Only way to pick up a match after
// a reboot mid-game when nothing was saved.
#define SHL_CLUB_HOST   "www.bjorkloven.com"

// ── Polling ─────────────────────────────────────────────────────────────────
#define POLL_SCHEDULE_MS      (6UL * 60 * 60 * 1000)  // schedule + last result
#define POLL_TABLE_MS         (3UL * 60 * 60 * 1000)  // league table
#define SCHEDULE_RETRY_MIN_MS (5UL * 60 * 1000)       // first retry, doubles up to POLL_SCHEDULE_MS
#define POLL_LIVE_FALLBACK_MS (45UL * 1000)           // fallback poll while live
#define RESULT_POLL_AFTER_MS  (2UL * 60 * 60 * 1000)  // poll played-games this long after puck drop
#define RESULT_POLL_MS        (5UL * 60 * 1000)

// Match window: the face belongs to the match from 15 min before puck drop
// until four hours after it (or the final result, whichever is first).
#define LIVE_WINDOW_PRE_MS  (15UL * 60 * 1000)
#define LIVE_WINDOW_POST_MS (4UL * 60 * 60 * 1000)

// ── Live stream details used by shl.cpp (kept from LövGlöd) ─────────────────
#define MOOD_SHOT_HALF_LIFE_S 180   // shot pressure half-life
#define MOOD_SHOT_MAX_AGE_S   180   // older shots in a resend burst are ignored
#define PP_MAX                12    // penalties remembered per game
#define PP_STALE_S            180   // older penalties in a resend burst are ignored

// ── TV delay ────────────────────────────────────────────────────────────────
// Live data runs ahead of the broadcast. Goals, the score and period changes
// wait this long so nobody in the room gets the goal spoiled.
#define GOAL_DELAY_DEFAULT_S 0
#define GOAL_DELAY_MAX_S     180
#define EVENT_QUEUE_MAX      16

// ── Face ────────────────────────────────────────────────────────────────────
#define FACE_FPS             30
#define SLEEP_FROM_DEFAULT   23     // the face sleeps 23–07 unless a match is near
#define SLEEP_TO_DEFAULT     7
#define BRIGHTNESS_DEFAULT   70     // percent
#define DIM_AT_NIGHT_PCT     15     // backlight while asleep

// ── OTA ─────────────────────────────────────────────────────────────────────
//   "owner/repo"               → GitHub Releases (firmware.bin + firmware.json)
//   "https://…/firmware.json"  → own manifest on any web server
// Everything is fetched anonymously, so the source must be public.
#define OTA_DEFAULT_SOURCE "markusbackman/hejaklack"
// One release carries a binary per board; the device picks its own.
#if defined(BOARD_LCD128)
#define OTA_ASSET_NAME    "firmware-lcd128.bin"
#define OTA_MANIFEST_NAME "firmware-lcd128.json"
#else
#define OTA_ASSET_NAME    "firmware-lcd146.bin"
#define OTA_MANIFEST_NAME "firmware-lcd146.json"
#endif
#define OTA_CHECK_MS       (12UL * 60 * 60 * 1000)
#define OTA_CHECK_BETA_MS  (3UL * 60 * 60 * 1000)
#define OTA_MAX_FAILURES   3
// A freshly installed image is on trial until WiFi has been up and it has run
// this long. If it never gets there it reboots so the bootloader can roll back.
#define OTA_VALIDATE_AFTER_MS    (3UL * 60 * 1000)
#define OTA_VALIDATE_DEADLINE_MS (10UL * 60 * 1000)

// ── Network ─────────────────────────────────────────────────────────────────
#define AP_SSID_PREFIX          "Hejaklack-Setup"
#define AP_PASSWORD             ""      // open network, simplest for a captive portal
#define WIFI_CONNECT_TIMEOUT_MS 25000
#define PORTAL_RETRY_MS         (5UL * 60 * 1000)
#define TZ_STOCKHOLM            "CET-1CEST,M3.5.0,M10.5.0/3"
#define NTP_SERVER_1            "pool.ntp.org"
#define NTP_SERVER_2            "time.google.com"
#define TIME_RETRY_MS           (5UL * 60 * 1000)

// Debug push (mock server / admin page "Testa"): a pushed match state holds
// for this long after the last push, then the device goes back to SHL.
#define PUSH_LEASE_MS (5UL * 60 * 1000)
