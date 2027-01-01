#include "settings.h"
#include "config.h"
#include "board.h"

Settings settings;

Settings::Settings() : CoreSettings("hejaklack", "name", OTA_DEFAULT_SOURCE) {}

bool Settings::loadOwn(Preferences &p) {
    theme           = p.getString("theme", "klassisk");
    customColors    = p.getBool("custcol", false);
    brightness      = p.getUChar("bright", BRIGHTNESS_DEFAULT);
    nightBrightness = p.getUChar("nightbr", DIM_AT_NIGHT_PCT);
    sleepFrom       = p.getUChar("sleepfr", SLEEP_FROM_DEFAULT);
    sleepTo         = p.getUChar("sleepto", SLEEP_TO_DEFAULT);
    rotated         = p.getBool("rotated", ROTATED_DEFAULT);
    scoreStrip      = p.getBool("strip", true);

    const Theme *t = findTheme(theme.c_str());
    if (!t) { theme = "klassisk"; t = &THEMES[0]; }
    colors = t->c;
    if (p.getBytesLength("colors") == sizeof(Colors)) p.getBytes("colors", &colors, sizeof(Colors));

    brightness = constrain(brightness, 5, 100);
    nightBrightness = min<uint8_t>(nightBrightness, 100);
    if (sleepFrom > 23) sleepFrom = SLEEP_FROM_DEFAULT;
    if (sleepTo > 23) sleepTo = SLEEP_TO_DEFAULT;
    if (otaSource == "markusbackman/hejaklack") otaSource = OTA_DEFAULT_SOURCE;   // old default, wrong name
    return false;
}

void Settings::saveOwn(Preferences &p) {
    p.putString("theme", theme);
    p.putBool("custcol", customColors);
    p.putBytes("colors", &colors, sizeof(Colors));
    p.putUChar("bright", brightness);
    p.putUChar("nightbr", nightBrightness);
    p.putUChar("sleepfr", sleepFrom);
    p.putUChar("sleepto", sleepTo);
    p.putBool("rotated", rotated);
    p.putBool("strip", scoreStrip);
}

Colors Settings::activeColors() const {
    if (customColors) return colors;
    const Theme *t = findTheme(theme.c_str());
    return t ? t->c : THEMES[0].c;
}
