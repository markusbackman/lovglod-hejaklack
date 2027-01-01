#include "settings.h"
#include "config.h"
#include "board.h"
#include <Preferences.h>
#include <telemetry.h>

Settings settings;
static Preferences prefs;
static const char *NS = "hejaklack";

void Settings::load() {
    prefs.begin(NS, /*readOnly=*/true);
    wifiSsid          = prefs.getString("ssid", "");
    wifiPass          = prefs.getString("pass", "");
    name              = prefs.getString("name", "");
    theme             = prefs.getString("theme", "klassisk");
    customColors      = prefs.getBool("custcol", false);
    brightness        = prefs.getUChar("bright", BRIGHTNESS_DEFAULT);
    nightBrightness   = prefs.getUChar("nightbr", DIM_AT_NIGHT_PCT);
    sleepFrom         = prefs.getUChar("sleepfr", SLEEP_FROM_DEFAULT);
    sleepTo           = prefs.getUChar("sleepto", SLEEP_TO_DEFAULT);
    rotated           = prefs.getBool("rotated", ROTATED_DEFAULT);
    scoreStrip        = prefs.getBool("strip", true);
    goalDelayS        = prefs.getUChar("goaldly", GOAL_DELAY_DEFAULT_S);
    const bool delayArena = prefs.getBool("goaldlyarena", false);
    otaSource         = prefs.getString("otasrc", OTA_DEFAULT_SOURCE);
    if (otaSource == "markusbackman/hejaklack") otaSource = OTA_DEFAULT_SOURCE;   // old default, wrong name
    otaBeta           = prefs.getBool("otabeta", false);
    otaBadVersion     = prefs.getString("otabadv", "");
    otaBadCount       = prefs.getUChar("otabadc", 0);
    otaPendingVersion = prefs.getString("otapend", "");
    statsBasic        = prefs.getBool("telebas", true);    // same keys as LövGlöd
    statsExtended     = prefs.getBool("tele", true);
    deviceId          = prefs.getString("lampid", "");
    debugPush         = prefs.getBool("dbgpush", false);
    liveUuid          = prefs.getString("liveuuid", "");
    liveStart         = prefs.getULong("livestart", 0);
    liveHome          = prefs.getString("livehome", "");
    liveAway          = prefs.getString("liveaway", "");
    liveScoreHome     = prefs.getChar("livesh", -1);
    liveScoreAway     = prefs.getChar("livesa", -1);
    bootCount         = prefs.getULong("boots", 0);
    abnormalBoots     = prefs.getULong("badboots", 0);

    const Theme *t = findTheme(theme.c_str());
    if (!t) { theme = "klassisk"; t = &THEMES[0]; }
    colors = t->c;
    if (prefs.getBytesLength("colors") == sizeof(Colors)) prefs.getBytes("colors", &colors, sizeof(Colors));
    prefs.end();

    brightness = constrain(brightness, 5, 100);
    nightBrightness = min<uint8_t>(nightBrightness, 100);
    if (sleepFrom > 23) sleepFrom = SLEEP_FROM_DEFAULT;
    if (sleepTo > 23) sleepTo = SLEEP_TO_DEFAULT;
    if (goalDelayS > GOAL_DELAY_MAX_S) goalDelayS = GOAL_DELAY_MAX_S;
    // The delay used to count from when SHL reported the goal; it now counts
    // from when it was scored, so an old value is too low. Raised once, like
    // LövGlöd does; lowering it afterwards sticks.
    if (!delayArena && goalDelayS < GOAL_DELAY_DEFAULT_S) goalDelayS = GOAL_DELAY_DEFAULT_S;
    const bool newId = deviceId.length() != 16;
    if (newId) deviceId = Telemetry::newId();
    if (!delayArena || newId) save();
}

void Settings::save() {
    prefs.begin(NS, /*readOnly=*/false);
    prefs.putString("ssid", wifiSsid);
    prefs.putString("pass", wifiPass);
    prefs.putString("name", name);
    prefs.putString("theme", theme);
    prefs.putBool("custcol", customColors);
    prefs.putBytes("colors", &colors, sizeof(Colors));
    prefs.putUChar("bright", brightness);
    prefs.putUChar("nightbr", nightBrightness);
    prefs.putUChar("sleepfr", sleepFrom);
    prefs.putUChar("sleepto", sleepTo);
    prefs.putBool("rotated", rotated);
    prefs.putBool("strip", scoreStrip);
    prefs.putUChar("goaldly", goalDelayS);
    prefs.putBool("goaldlyarena", true);    // see load()
    prefs.putString("otasrc", otaSource);
    prefs.putBool("otabeta", otaBeta);
    prefs.putString("otabadv", otaBadVersion);
    prefs.putUChar("otabadc", otaBadCount);
    prefs.putString("otapend", otaPendingVersion);
    prefs.putBool("telebas", statsBasic);
    prefs.putBool("tele", statsExtended);
    prefs.putString("lampid", deviceId);
    prefs.putBool("dbgpush", debugPush);
    prefs.end();
}

Colors Settings::activeColors() const {
    if (customColors) return colors;
    const Theme *t = findTheme(theme.c_str());
    return t ? t->c : THEMES[0].c;
}

// Only the counters: this runs on every boot, also in a boot loop.
void Settings::noteBoot(bool poweredOn, bool abnormal) {
    bootCount++;
    if (poweredOn)     abnormalBoots = 0;
    else if (abnormal) abnormalBoots++;
    prefs.begin(NS, false);
    prefs.putULong("boots", bootCount);
    prefs.putULong("badboots", abnormalBoots);
    prefs.end();
}

void Settings::clearWifi() {
    wifiSsid = "";
    wifiPass = "";
    save();
}

void Settings::noteLiveGame(const String &uuid, uint32_t startUtc, const String &home, const String &away) {
    if (uuid == liveUuid && startUtc == liveStart) return;
    liveUuid = uuid; liveStart = startUtc; liveHome = home; liveAway = away;
    liveScoreHome = liveScoreAway = -1;
    prefs.begin(NS, false);
    prefs.putString("liveuuid", liveUuid);
    prefs.putULong("livestart", liveStart);
    prefs.putString("livehome", liveHome);
    prefs.putString("liveaway", liveAway);
    prefs.putChar("livesh", -1);
    prefs.putChar("livesa", -1);
    prefs.end();
}

void Settings::noteLiveScore(int home, int away) {
    if (home == liveScoreHome && away == liveScoreAway) return;
    liveScoreHome = home; liveScoreAway = away;
    prefs.begin(NS, false);
    prefs.putChar("livesh", liveScoreHome);
    prefs.putChar("livesa", liveScoreAway);
    prefs.end();
}

// A new version always gets a fair try: the counter restarts per version.
void Settings::noteOtaFailure(const String &version) {
    if (otaBadVersion != version) { otaBadVersion = version; otaBadCount = 0; }
    if (otaBadCount < 255) otaBadCount++;
    save();
}

// Installed, booted and rolled back: proven unusable here, blocked at once.
void Settings::noteOtaRollback(const String &version) {
    otaBadVersion     = version;
    otaBadCount       = OTA_MAX_FAILURES;
    otaPendingVersion = "";
    save();
}

void Settings::noteOtaPending(const String &version) { otaPendingVersion = version; save(); }

void Settings::clearOtaPending() {
    if (!otaPendingVersion.length()) return;
    otaPendingVersion = "";
    save();
}

void Settings::clearOtaFailures() {
    if (!otaBadVersion.length() && !otaBadCount) return;
    otaBadVersion = "";
    otaBadCount   = 0;
    save();
}

bool Settings::otaBlocked(const String &version) const {
    return otaBadVersion == version && otaBadCount >= OTA_MAX_FAILURES;
}
