#include "admin.h"
#include "config.h"
#include "board.h"
#include "settings.h"
#include "screen.h"
#include "input.h"
#include <portal.h>
#include "web_assets.h"

namespace {

bool      gPushPending = false;
PushState gPush;

String hexColor(uint32_t c) {
    char b[8];
    snprintf(b, sizeof(b), "#%06lX", (unsigned long)(c & 0xFFFFFF));
    return String(b);
}
bool parseHex(const char *s, uint32_t &out) {
    if (!s || s[0] != '#' || strlen(s) != 7) return false;
    char *end = nullptr;
    out = strtoul(s + 1, &end, 16);
    return end && *end == 0;
}
const char *netKey(Net n) {
    static const char *k[] = {"ok", "boot", "portal", "connecting", "nodata", "updating", "portalretry"};
    return k[(int)n];
}
const char *liveStateKey(LiveState s) {
    static const char *k[] = {"ongoing", "intermission", "overtime", "shootout", "decided"};
    return k[(int)s];
}
bool liveStateFromKey(const char *s, LiveState &out) {
    static const char *k[] = {"ongoing", "intermission", "overtime", "shootout", "decided"};
    for (int i = 0; i < 5; i++) if (s && !strcmp(s, k[i])) { out = (LiveState)i; return true; }
    return false;
}

void addState(JsonObject d, JsonObject match, JsonObject s) {
    d["board"] = BOARD_NAME;
    d["psram"] = ESP.getFreePsram();
    d["sensors"] = Input::debugLine();
    const Screen::Stats st = Screen::stats();
    d["fps"] = st.fps;
    d["renderUs"] = st.renderUs;
    d["pushUs"] = st.pushUs;
    d["bands"] = st.bandsSent;
    d["eventSeq"] = Screen::eventSeq();
    d["lastEvent"] = Screen::lastEvent();

    JsonObject face = d["face"].to<JsonObject>();
    Screen::withFace([&](Face &f) {
        d["mood"] = moodKey(f.mood());
        const char *act = f.activeAct();
        if (act) d["act"] = act;
        const World &W = f.world;
        face["net"] = netKey(W.net);
        face["held"] = W.held;
        face["tilt"] = W.tilt;
        if (W.last.valid) {
            JsonObject l = match["last"].to<JsonObject>();
            l["opp"] = W.last.opp; l["home"] = W.last.home; l["us"] = W.last.us; l["them"] = W.last.them;
            l["when"] = (uint32_t)W.last.when; l["won"] = W.last.won; l["ot"] = W.last.ot; l["so"] = W.last.so;
        }
        if (W.next.valid) {
            JsonObject n = match["next"].to<JsonObject>();
            n["opp"] = W.next.opp; n["home"] = W.next.home; n["start"] = (uint32_t)W.next.start;
        }
        if (W.table.valid) {
            JsonObject t = match["table"].to<JsonObject>();
            t["pos"] = W.table.pos; t["teams"] = W.table.teams; t["points"] = W.table.points; t["played"] = W.table.played;
            if (W.table.zone[0]) t["zone"] = W.table.zone;
        }
        if (W.live.valid) {
            JsonObject L = match["live"].to<JsonObject>();
            L["opp"] = W.live.opp; L["home"] = W.live.home; L["us"] = W.live.us; L["them"] = W.live.them;
            L["period"] = W.live.period; L["clock"] = W.live.clock; L["state"] = liveStateKey(W.live.state);
            if (W.live.pp == Manpower::Us) L["pp"] = "us";
            else if (W.live.pp == Manpower::Them) L["pp"] = "them";
            else L["pp"] = nullptr;
        }
    });

    s["theme"] = settings.theme;
    s["customColors"] = settings.customColors;
    JsonObject cols = s["colors"].to<JsonObject>();
    const uint32_t *cv = (const uint32_t *)&settings.colors;
    for (int i = 0; i < COLOR_ROLES; i++) cols[COLOR_ROLE_KEYS[i]] = hexColor(cv[i]);
    s["brightness"] = settings.brightness;
    s["nightBrightness"] = settings.nightBrightness;
    s["sleepFrom"] = settings.sleepFrom;
    s["sleepTo"] = settings.sleepTo;
    s["rotated"] = settings.rotated;
    s["scoreStrip"] = settings.scoreStrip;
}

bool gColorsChanged = false, gLightChanged = false;

void takeSettings(JsonObjectConst b) {
    gColorsChanged = gLightChanged = false;
    if (b["theme"].is<const char *>() && findTheme(b["theme"])) { settings.theme = b["theme"].as<const char *>(); gColorsChanged = true; }
    if (b["customColors"].is<bool>()) { settings.customColors = b["customColors"]; gColorsChanged = true; }
    if (b["colors"].is<JsonObjectConst>()) {
        uint32_t *cv = (uint32_t *)&settings.colors;
        for (int i = 0; i < COLOR_ROLES; i++) {
            uint32_t c;
            if (parseHex(b["colors"][COLOR_ROLE_KEYS[i]] | (const char *)nullptr, c)) cv[i] = c;
        }
        gColorsChanged = true;
    }
    if (b["brightness"].is<int>())      { settings.brightness = constrain(b["brightness"].as<int>(), 5, 100); gLightChanged = true; }
    if (b["nightBrightness"].is<int>()) { settings.nightBrightness = constrain(b["nightBrightness"].as<int>(), 0, 100); gLightChanged = true; }
    if (b["sleepFrom"].is<int>())  settings.sleepFrom = constrain(b["sleepFrom"].as<int>(), 0, 23);
    if (b["sleepTo"].is<int>())    settings.sleepTo = constrain(b["sleepTo"].as<int>(), 0, 23);
    if (b["scoreStrip"].is<bool>()) settings.scoreStrip = b["scoreStrip"];
    if (b["rotated"].is<bool>())   { settings.rotated = b["rotated"]; Screen::setRotated(settings.rotated); Input::setRotated(settings.rotated); }
}

void applySettings() {
    if (gColorsChanged) Screen::setColors(settings.activeColors());
    if (gLightChanged) Screen::setBrightness(settings.brightness, settings.nightBrightness);
    Screen::withFace([](Face &f) {
        f.world.sleepFrom = settings.sleepFrom;
        f.world.sleepTo = settings.sleepTo;
        f.world.scoreStrip = settings.scoreStrip;
    });
}

void handleEvent() {
    JsonDocument b;
    if (!Portal::readBody(b)) return;
    Ev e;
    if (!evFromKey(b["name"] | "", e)) { Portal::sendErr(400, "Okänd händelse"); return; }
    Screen::event(e, b["arg"].is<float>() ? b["arg"].as<float>() : NAN);
    Portal::sendOk();
}

void takePushed(JsonObjectConst b) {
    PushState p;
    p.end = b["end"] | false;
    if (b["live"].is<JsonObjectConst>()) {
        JsonObjectConst L = b["live"];
        p.hasLive = true;
        p.live.valid = true;
        strlcpy(p.live.opp, L["opp"] | "LHF", sizeof(p.live.opp));
        p.live.home = L["home"] | true;
        p.live.us = max(0, (int)(L["us"] | 0));
        p.live.them = max(0, (int)(L["them"] | 0));
        p.live.period = constrain((int)(L["period"] | 1), 1, 5);
        p.live.clock = constrain((int)(L["clock"] | 0), 0, 1200);
        liveStateFromKey(L["state"] | "ongoing", p.live.state);
        const char *pp = L["pp"] | "";
        p.live.pp = !strcmp(pp, "us") ? Manpower::Us : !strcmp(pp, "them") ? Manpower::Them : Manpower::Even;
    }
    gPush = p;
    gPushPending = true;
}

void addDebug(String &t) {
    const Screen::Stats st = Screen::stats();
    t += BOARD_NAME " · PSRAM " + String(ESP.getFreePsram()) + "\n";
    t += "Rendering " + String(st.fps, 1) + " fps · " + st.renderUs + " + " + st.pushUs + " µs · " + st.cmds + " kommandon" + (st.overflow ? " · LISTAN FULL" : "") + "\n";
    t += "Sensorer: " + Input::debugLine() + "\n";
}

}  // namespace

namespace Admin {

void begin() {
    Portal::Extension x = {};
    x.assets        = WEB_ASSETS;
    x.assetCount    = WEB_ASSET_COUNT;
    x.state         = addState;
    x.settings      = takeSettings;
    x.settingsSaved = applySettings;
    x.push          = takePushed;
    x.debug         = addDebug;
    x.routes        = [] { Portal::on("/api/event", /*post=*/true, Portal::Side::Station, handleEvent); };
    Portal::begin(x);
}

bool pushPending()   { return gPushPending; }
PushState takePush() { gPushPending = false; return gPush; }

}  // namespace Admin
