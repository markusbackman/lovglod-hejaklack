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
// Team, servers, match window and the TV delay's limits: shared with LövGlöd.
#include <shl_config.h>

// ── Polling ─────────────────────────────────────────────────────────────────
#define POLL_SCHEDULE_MS      (6UL * 60 * 60 * 1000)  // schedule + last result
#define POLL_TABLE_MS         (3UL * 60 * 60 * 1000)  // league table
#define SCHEDULE_RETRY_MIN_MS (5UL * 60 * 1000)       // first retry, doubles up to POLL_SCHEDULE_MS
#define POLL_LIVE_FALLBACK_MS (45UL * 1000)           // fallback poll while live
#define RESULT_POLL_AFTER_MS  (2UL * 60 * 60 * 1000)  // poll played-games this long after puck drop
#define RESULT_POLL_MS        (5UL * 60 * 1000)

// ── TV delay ────────────────────────────────────────────────────────────────
// Live data runs ahead of the broadcast. Goals, the score and period changes
// wait so nobody in the room gets the goal spoiled. The setting is how far the
// broadcast is behind the arena, counted from when it happened (GOAL_DELAY_*
// in shl_config.h).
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
#define OTA_DEFAULT_SOURCE "markusbackman/bjorkloven-hejaklack"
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

// ── Statistics ──────────────────────────────────────────────────────────────
// Same health reports to the same fleet page as LövGlöd (telemetry in
// lovglod-core). The key isn't secret, it only keeps random noise out.
#define STATS_HOST    "lovglod-telemetri.lovglod.workers.dev"
#define STATS_KEY     "lovglod-telemetri-1"
#define STATS_PRODUCT "hejaklack"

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
