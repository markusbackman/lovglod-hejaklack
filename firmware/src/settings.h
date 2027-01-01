#pragma once
#include <Arduino.h>
#include <core_settings.h>
#include "face.h"

// Persistent configuration in NVS. WiFi, name, TV delay, updates, statistics
// and the match being followed are in CoreSettings, shared with LövGlöd; this
// is what only a Hejaklack has. Keys are never renumbered, only added.
struct Settings : CoreSettings {
    Settings();

    String   theme;               // key in THEMES, e.g. "klassisk"
    bool     customColors;        // colors below override the theme
    Colors   colors;
    uint8_t  brightness;          // 5–100 %
    uint8_t  nightBrightness;     // backlight while asleep, 0 = off
    uint8_t  sleepFrom, sleepTo;  // hours
    bool     rotated;             // image turned 180°; default per board (ROTATED_DEFAULT)
    bool     scoreStrip;          // score + clock under the face during a match

    // The colours the face should use right now.
    Colors activeColors() const;

protected:
    bool loadOwn(Preferences &p) override;
    void saveOwn(Preferences &p) override;
};

extern Settings settings;
