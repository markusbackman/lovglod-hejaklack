#pragma once
#include <Arduino.h>
#include "face.h"

// Persistent configuration in NVS. Survives reboots and OTA updates.
// Keys are never renumbered; new ones are only added (see settings.cpp).
struct Settings {
    String   wifiSsid;
    String   wifiPass;
    String   name;                // optional nickname shown on the admin page

    // ── face ──
    String   theme;               // key in THEMES, e.g. "klassisk"
    bool     customColors;        // colors below override the theme
    Colors   colors;
    uint8_t  brightness;          // 5–100 %
    uint8_t  nightBrightness;     // backlight while asleep, 0 = off
    uint8_t  sleepFrom, sleepTo;  // hours
    bool     rotated;             // image turned 180°; default per board (ROTATED_DEFAULT)
    bool     scoreStrip;          // score + clock under the face during a match
    uint8_t  goalDelayS;          // TV delay

    // ── OTA ──
    String   otaSource;           // "owner/repo" or manifest URL; empty = off
    bool     otaBeta;
    String   otaBadVersion;
    uint8_t  otaBadCount;
    String   otaPendingVersion;   // installed, rebooting into it, not yet confirmed

    // ── statistics (telemetry in lovglod-core) ──
    bool     statsBasic;          // version, restarts, updates; once a day
    bool     statsExtended;       // the whole health report, every 6 hours
    String   deviceId;            // 16 hex, random, made on first boot

    // ── debug ──
    bool     debugPush;           // accept POST /api/push from the mock server

    // ── the match being followed (survives a reboot mid-game) ──
    String   liveUuid;
    uint32_t liveStart;
    String   liveHome, liveAway;
    int8_t   liveScoreHome, liveScoreAway;

    uint32_t bootCount;
    uint32_t abnormalBoots;

    void load();
    void save();
    void noteBoot(bool poweredOn, bool abnormal);
    void clearWifi();
    void noteLiveGame(const String &uuid, uint32_t startUtc, const String &home, const String &away);
    void noteLiveScore(int home, int away);
    void noteOtaFailure(const String &version);
    void noteOtaRollback(const String &version);
    void noteOtaPending(const String &version);
    void clearOtaPending();
    void clearOtaFailures();
    bool otaBlocked(const String &version) const;
    bool hasWifi() const { return wifiSsid.length() > 0; }

    // The colours the face should use right now.
    Colors activeColors() const;
};

extern Settings settings;
