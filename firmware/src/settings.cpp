#include "settings.h"
#include "config.h"
#include "board.h"

Settings settings;

Settings::Settings() : CoreSettings("hejaklack", "name", OTA_DEFAULT_SOURCE) {}

bool Settings::loadOwn(Preferences &p) {
    theme      = p.getString("theme", "klassisk");
    brightness = p.getUChar("bright", BRIGHTNESS_DEFAULT);
    sleepFrom  = p.getUChar("sleepfr", SLEEP_FROM_DEFAULT);
    sleepTo    = p.getUChar("sleepto", SLEEP_TO_DEFAULT);

    if (!findTheme(theme.c_str())) theme = "klassisk";

    brightness = constrain(brightness, 5, 100);
    if (sleepFrom > 23) sleepFrom = SLEEP_FROM_DEFAULT;
    if (sleepTo > 23) sleepTo = SLEEP_TO_DEFAULT;
    // Older defaults: a wrong name, and the name before the repository was renamed.
    if (otaSource == "markusbackman/hejaklack" || otaSource == "markusbackman/bjorkloven-hejaklack")
        otaSource = OTA_DEFAULT_SOURCE;
    return false;
}

void Settings::saveOwn(Preferences &p) {
    p.putString("theme", theme);
    p.putUChar("bright", brightness);
    p.putUChar("sleepfr", sleepFrom);
    p.putUChar("sleepto", sleepTo);
}

Colors Settings::themeColors() const {
    const Theme *t = findTheme(theme.c_str());
    return t ? t->c : THEMES[0].c;
}
