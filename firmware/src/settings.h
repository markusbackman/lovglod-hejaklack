#pragma once
#include <Arduino.h>
#include <core_settings.h>
#include "face.h"

// Persistent configuration in NVS. WiFi, name, TV delay, updates, statistics
// and the match being followed are in CoreSettings, shared with LövGlöd; this
// is what only a Hejaklack has. Keys are never renumbered, only added; "custcol",
// "colors", "nightbr", "rotated" and "strip" are old ones, left alone.
struct Settings : CoreSettings {
    Settings();

    String   theme;               // key in THEMES, e.g. "klassisk"
    uint8_t  brightness;          // 5–100 %
    uint8_t  sleepFrom, sleepTo;  // hours

    Colors themeColors() const;

protected:
    bool loadOwn(Preferences &p) override;
    void saveOwn(Preferences &p) override;
};

extern Settings settings;
