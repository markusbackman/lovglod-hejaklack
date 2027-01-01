#include "portal.h"
#include "config.h"
#include "board.h"
#include "settings.h"
#include "screen.h"
#include "input.h"
#include "shl.h"
#include "updater.h"
#include "netcheck.h"
#include "telemetry.h"
#include "offlinelog.h"
#include "request_guard.h"
#include "web_assets.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>

StatusInfo status;

namespace {

WebServer  server(80);
DNSServer  dns;
bool       gApMode = false;
bool       gRunning = false;
bool       gRoutesRegistered = false;   // WebServer can't remove handlers: register once
bool       gSubmitted = false;
bool       gRefresh = false;
bool       gPushPending = false;
PushState  gPush;
String     gScanCache;
uint32_t   gScanAt = 0;

// The serial console runs the same handlers as the web server. While one of
// its commands is in flight, bodies come from the line and replies go back
// over USB instead of HTTP.
bool       gSerialReq = false;
String     gSerialBody;

// ── setup page (captive portal) ─────────────────────────────────────────────
// Server-rendered and script-free: captive-portal browsers are minimal, and
// there is no internet for fonts. Björklöven's language: forest green
// surfaces, gold only as an accent, square corners.
const char SETUP_CSS[] PROGMEM = R"CSS(
:root{--g8:#0C2A1F;--g7:#124734;--gold:#FFD000;--edge:#B5B5B5;--mut:#484848}
*{box-sizing:border-box}body{margin:0;background:#F7F7F7;font:16px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Arial,sans-serif}
.bar{background:var(--g8);color:#fff;height:50px;display:flex;align-items:center;gap:10px;padding:0 16px}
.bar i{width:7px;height:26px;background:var(--gold)}.bar b{font:700 22px "Arial Narrow",Impact,sans-serif;text-transform:uppercase}
.hero{background:var(--g7);color:#fff;padding:24px 16px}
.hero p{margin:0 0 6px;font-size:13px;font-weight:700;letter-spacing:.12em;text-transform:uppercase;color:var(--gold)}
h1{margin:0;font:700 40px/.95 "Arial Narrow",Impact,sans-serif;text-transform:uppercase}
main{max-width:520px;margin:0 auto;padding:20px 16px 40px}
.card{background:#fff;padding:20px}
label{display:block;margin:16px 0 6px;font-size:13px;font-weight:600;letter-spacing:.04em;text-transform:uppercase;color:var(--mut)}
label:first-child{margin-top:0}
input,select{width:100%;min-height:48px;padding:10px 12px;border:1px solid var(--edge);border-radius:0;font:16px inherit;background:#fff}
button{width:100%;min-height:48px;margin-top:20px;border:0;background:var(--g7);color:#fff;font:700 15px inherit;letter-spacing:.06em;text-transform:uppercase}
.check{display:flex;gap:12px;align-items:flex-start;text-transform:none;letter-spacing:0;font-size:15px;font-weight:400}
.check input{flex:none;width:22px;min-height:22px;height:22px;margin:0}
.note{font-size:14px;color:var(--mut)}
)CSS";

String htmlEscape(const String &s) {
    String o;
    o.reserve(s.length() + 8);
    for (char c : s) {
        switch (c) {
            case '&': o += F("&amp;"); break;
            case '<': o += F("&lt;"); break;
            case '>': o += F("&gt;"); break;
            case '"': o += F("&quot;"); break;
            case '\'': o += F("&#39;"); break;
            default: o += c;
        }
    }
    return o;
}

String page(const String &eyebrow, const String &title, const String &body) {
    String h = F("<!doctype html><html lang=sv><head><meta charset=utf-8>"
                 "<meta name=viewport content='width=device-width,initial-scale=1'><title>Hejaklack</title><style>");
    h += FPSTR(SETUP_CSS);
    h += F("</style></head><body><div class=bar><i></i><b>Hejaklack</b></div><div class=hero><p>");
    h += eyebrow;
    h += F("</p><h1>");
    h += title;
    h += F("</h1></div><main>");
    h += body;
    h += F("</main></body></html>");
    return h;
}

// A scan takes ~2 s and blocks the server; cache it.
String scanOptions() {
    if (gScanCache.length() && millis() - gScanAt < 30000) return gScanCache;
    const int n = WiFi.scanNetworks(false, false);
    String o = F("<option value=''>— välj nätverk —</option>");
    int saved = -1;                          // strongest access point of the saved network
    for (int i = 0; i < n; i++) {
        const String ssid = WiFi.SSID(i);
        if (!ssid.length()) continue;
        if (ssid == settings.wifiSsid && (saved < 0 || WiFi.RSSI(i) > WiFi.RSSI(saved))) saved = i;
        if (i >= 20) continue;
        o += "<option value='" + htmlEscape(ssid) + "'>" + htmlEscape(ssid) + "  (" + WiFi.RSSI(i) + " dBm)</option>";
    }
    if (saved >= 0) OfflineLog::noteScannedAp(WiFi.BSSID(saved), WiFi.channel(saved), WiFi.RSSI(saved));
    WiFi.scanDelete();
    gScanCache = o;
    gScanAt = millis();
    return o;
}

void handleSetup() {
    OfflineLog::notePortalOpened();
    String b = F("<form class=card method=post action=/save><label for=pick>Ditt WiFi</label><select id=pick name=pick>");
    b += scanOptions();
    b += F("</select><label for=ssid>…eller skriv namnet</label><input id=ssid name=ssid autocapitalize=none autocomplete=off>"
           "<label for=pass>Lösenord</label><input id=pass name=pass type=password autocomplete=current-password>"
           // The hidden field tells "unticked" from a form without the box.
           "<input type=hidden name=telef value=1><label class=check><input type=checkbox name=tele value=1");
    if (settings.statsExtended) b += F(" checked");
    b += F("><span>Skicka utökad driftstatistik till den som byggt Hejaklack: WiFi-signal, minne och "
           "inställningar. Inget om ditt nät eller hem.</span></label>"
           "<button>Anslut</button><p class=note>Hejaklack behöver 2,4 GHz-WiFi. När den är ansluten når du "
           "inställningarna på <b>http://hejaklack.local</b>.</p></form>");
    server.send(200, "text/html; charset=utf-8", page(F("Välkommen"), F("Anslut till WiFi"), b));
}

void handleSave() {
    String ssid = server.arg("ssid");
    ssid.trim();
    if (!ssid.length()) ssid = server.arg("pick");
    if (!ssid.length()) { handleSetup(); return; }
    if (ssid != settings.wifiSsid || server.arg("pass") != settings.wifiPass) OfflineLog::noteWifiChanged();
    settings.wifiSsid = ssid;
    settings.wifiPass = server.arg("pass");
    if (server.hasArg("telef")) settings.statsExtended = server.hasArg("tele");
    settings.save();
    gSubmitted = true;
    server.send(200, "text/html; charset=utf-8",
                page(F("Ansluter"), F("Nu kör vi"),
                     "<div class=card><p>Hejaklack ansluter till <b>" + htmlEscape(ssid) +
                     "</b>. Gå tillbaka till ditt vanliga WiFi och öppna <b>http://hejaklack.local</b>.</p>"
                     "<p class=note>Går det inte startar setup-nätet igen om en stund.</p></div>"));
}

// ── static assets ───────────────────────────────────────────────────────────
bool serveAsset(const String &url) {
    for (size_t i = 0; i < WEB_ASSET_COUNT; i++) {
        const WebAsset &a = WEB_ASSETS[i];
        if (url != a.url) continue;
        if (server.header("If-None-Match") == a.etag) { server.send(304); return true; }
        server.sendHeader("Content-Encoding", "gzip");
        server.sendHeader("ETag", a.etag);
        server.sendHeader("Cache-Control", "no-cache");
        server.send_P(200, a.type, (const char *)a.gz, a.len);
        return true;
    }
    return false;
}

// ── JSON helpers ────────────────────────────────────────────────────────────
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
    static const char *k[] = {"ok", "boot", "portal", "connecting", "nodata", "updating"};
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

void reply(int code, const char *type, const String &body) {
    if (!gSerialReq) { server.send(code, type, body); return; }
    Serial.printf("@%d ", code);
    Serial.println(body);
}
void sendJson(JsonDocument &doc, int code = 200) {
    String out;
    serializeJson(doc, out);
    reply(code, "application/json", out);
}
void sendOk(const char *msg = nullptr) {
    JsonDocument d;
    d["ok"] = true;
    if (msg) d["msg"] = msg;
    sendJson(d);
}
void sendErr(int code, const String &msg) { reply(code, "text/plain; charset=utf-8", msg); }

bool readBody(JsonDocument &doc) {
    if (deserializeJson(doc, gSerialReq ? gSerialBody : server.arg("plain"))) { sendErr(400, "Trasig JSON"); return false; }
    return true;
}

// ── API ─────────────────────────────────────────────────────────────────────
void handleState() {
    JsonDocument d;
    d["fw"] = FW_VERSION;
    d["board"] = BOARD_NAME;
    d["name"] = settings.name;
    d["ip"] = WiFi.localIP().toString();
    d["rssi"] = WiFi.RSSI();
    d["uptime"] = millis() / 1000;
    d["heap"] = ESP.getFreeHeap();
    d["psram"] = ESP.getFreePsram();
    d["time"] = (uint32_t)time(nullptr);
    d["timeSynced"] = status.timeSynced;
    d["state"] = status.state;
    d["push"] = status.pushMode;
    d["resetReason"] = status.resetReason;
    d["sensors"] = Input::debugLine();
    const Screen::Stats st = Screen::stats();
    d["fps"] = st.fps;
    d["renderUs"] = st.renderUs;
    d["pushUs"] = st.pushUs;
    d["bands"] = st.bandsSent;
    d["eventSeq"] = Screen::eventSeq();
    d["lastEvent"] = Screen::lastEvent();

    JsonObject w = d["world"].to<JsonObject>();
    Screen::withFace([&](Face &f) {
        d["mood"] = moodKey(f.mood());
        const char *act = f.activeAct();
        if (act) d["act"] = act;
        const World &W = f.world;
        w["net"] = netKey(W.net);
        w["held"] = W.held;
        w["tilt"] = W.tilt;
        if (W.last.valid) {
            JsonObject l = w["last"].to<JsonObject>();
            l["opp"] = W.last.opp; l["home"] = W.last.home; l["us"] = W.last.us; l["them"] = W.last.them;
            l["when"] = (uint32_t)W.last.when; l["won"] = W.last.won; l["ot"] = W.last.ot; l["so"] = W.last.so;
        }
        if (W.next.valid) {
            JsonObject n = w["next"].to<JsonObject>();
            n["opp"] = W.next.opp; n["home"] = W.next.home; n["start"] = (uint32_t)W.next.start;
        }
        if (W.table.valid) {
            JsonObject t = w["table"].to<JsonObject>();
            t["pos"] = W.table.pos; t["teams"] = W.table.teams; t["points"] = W.table.points; t["played"] = W.table.played;
            if (W.table.zone[0]) t["zone"] = W.table.zone;
        }
        if (W.live.valid) {
            JsonObject L = w["live"].to<JsonObject>();
            L["opp"] = W.live.opp; L["home"] = W.live.home; L["us"] = W.live.us; L["them"] = W.live.them;
            L["period"] = W.live.period; L["clock"] = W.live.clock; L["state"] = liveStateKey(W.live.state);
            if (W.live.pp == Manpower::Us) L["pp"] = "us";
            else if (W.live.pp == Manpower::Them) L["pp"] = "them";
            else L["pp"] = nullptr;
        }
    });

    JsonObject s = d["settings"].to<JsonObject>();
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
    s["goalDelayS"] = settings.goalDelayS;
    s["otaSource"] = settings.otaSource;
    s["otaBeta"] = settings.otaBeta;
    s["debugPush"] = settings.debugPush;
    s["name"] = settings.name;

    JsonObject o = d["ota"].to<JsonObject>();
    o["result"] = Updater::lastResult();
    o["checkedAt"] = (uint32_t)Updater::checkedAt();
    o["nextInMin"] = Updater::msUntilCheck() / 60000;
    o["onTrial"] = status.otaOnTrial;

    JsonObject te = d["stats"].to<JsonObject>();
    te["level"] = !settings.statsBasic ? 0 : settings.statsExtended ? 2 : 1;
    te["code"] = Telemetry::supportCode(settings.deviceId);
    te["result"] = Telemetry::statusText();

    JsonObject sh = d["shl"].to<JsonObject>();
    sh["sse"] = status.sseLive;
    sh["frames"] = Shl::sseFrames();
    sh["reconnects"] = Shl::sseReconnects();
    sh["httpErrors"] = Shl::httpErrors();
    sh["error"] = Shl::lastError();
    sendJson(d);
}

void handleSettings() {
    JsonDocument b;
    if (!readBody(b)) return;
    bool colorsChanged = false, lightChanged = false;

    if (b["theme"].is<const char *>() && findTheme(b["theme"])) { settings.theme = b["theme"].as<const char *>(); colorsChanged = true; }
    if (b["customColors"].is<bool>()) { settings.customColors = b["customColors"]; colorsChanged = true; }
    if (b["colors"].is<JsonObject>()) {
        uint32_t *cv = (uint32_t *)&settings.colors;
        for (int i = 0; i < COLOR_ROLES; i++) {
            uint32_t c;
            if (parseHex(b["colors"][COLOR_ROLE_KEYS[i]] | (const char *)nullptr, c)) cv[i] = c;
        }
        colorsChanged = true;
    }
    if (b["brightness"].is<int>())      { settings.brightness = constrain(b["brightness"].as<int>(), 5, 100); lightChanged = true; }
    if (b["nightBrightness"].is<int>()) { settings.nightBrightness = constrain(b["nightBrightness"].as<int>(), 0, 100); lightChanged = true; }
    if (b["sleepFrom"].is<int>())  settings.sleepFrom = constrain(b["sleepFrom"].as<int>(), 0, 23);
    if (b["sleepTo"].is<int>())    settings.sleepTo = constrain(b["sleepTo"].as<int>(), 0, 23);
    if (b["goalDelayS"].is<int>()) settings.goalDelayS = constrain(b["goalDelayS"].as<int>(), 0, GOAL_DELAY_MAX_S);
    if (b["scoreStrip"].is<bool>()) settings.scoreStrip = b["scoreStrip"];
    if (b["rotated"].is<bool>())   { settings.rotated = b["rotated"]; Screen::setRotated(settings.rotated); Input::setRotated(settings.rotated); }
    if (b["name"].is<const char *>()) { settings.name = b["name"].as<const char *>(); settings.name.trim(); }
    if (b["otaBeta"].is<bool>()) settings.otaBeta = b["otaBeta"];
    if (b["otaSource"].is<const char *>()) {
        String src = b["otaSource"].as<const char *>();
        src.trim();
        if (src != settings.otaSource) { settings.otaSource = src; settings.clearOtaFailures(); Updater::scheduleCheckIn(5000); }
    }
    if (b["statsLevel"].is<int>()) {
        const int level = constrain(b["statsLevel"].as<int>(), 0, 2);
        settings.statsBasic = level >= 1;
        settings.statsExtended = level >= 2;
    }
    if (b["debugPush"].is<bool>()) settings.debugPush = b["debugPush"];
    settings.save();

    if (colorsChanged) Screen::setColors(settings.activeColors());
    if (lightChanged) Screen::setBrightness(settings.brightness, settings.nightBrightness);
    Screen::withFace([](Face &f) {
        f.world.sleepFrom = settings.sleepFrom;
        f.world.sleepTo = settings.sleepTo;
        f.world.scoreStrip = settings.scoreStrip;
    });
    sendOk("Sparat");
}

void handleEvent() {
    JsonDocument b;
    if (!readBody(b)) return;
    Ev e;
    if (!evFromKey(b["name"] | "", e)) { sendErr(400, "Okänd händelse"); return; }
    Screen::event(e, b["arg"].is<float>() ? b["arg"].as<float>() : NAN);
    sendOk();
}

// Match state from the admin page's test mode or the mock server. The debug
// switch is the gate: off, and the endpoint doesn't exist.
void handlePush() {
    if (!settings.debugPush) { sendErr(404, "Testläget är av"); return; }
    JsonDocument b;
    if (!readBody(b)) return;
    PushState p;
    p.end = b["end"] | false;
    if (b["live"].is<JsonObject>()) {
        JsonObject L = b["live"];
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
    sendOk();
}

void handleRefresh()  { gRefresh = true; sendOk("Hämtar matchdata"); }
void handleOtaCheck() { Updater::requestCheck(); sendOk("Söker efter uppdatering"); }
// One full report now, whatever the setting says: the owner asked for help.
void handleStatsSend() { Telemetry::requestSend(/*full=*/true); sendOk("Skickar status till support"); }
void handleRestart()  { sendOk("Startar om"); delay(300); ESP.restart(); }
void handleForget() {
    sendOk("WiFi glömt — startar om");
    settings.clearWifi();
    delay(300);
    ESP.restart();
}

void handleDebug() {
    String t;
    t += "Hejaklack " FW_VERSION " · " BOARD_NAME "\n";
    t += "Upptid " + String(millis() / 1000) + " s · heap " + ESP.getFreeHeap() + " (min " + ESP.getMinFreeHeap() + ") · PSRAM " + ESP.getFreePsram() + "\n";
    t += "Omstart: " + status.resetReason + " · start nr " + settings.bootCount + " · onormala i rad " + settings.abnormalBoots + "\n";
    const Screen::Stats st = Screen::stats();
    t += "Rendering " + String(st.fps, 1) + " fps · " + st.renderUs + " + " + st.pushUs + " µs · " + st.cmds + " kommandon" + (st.overflow ? " · LISTAN FULL" : "") + "\n";
    t += "Sensorer: " + Input::debugLine() + "\n\n";
    t += "SHL: " + Shl::apiBaseUrl() + " · live " + Shl::liveBaseUrl() + "\n";
    t += "SSE " + String(status.sseLive ? "ansluten" : "nere") + " · ramar " + Shl::sseFrames() + " · återanslutningar " +
         Shl::sseReconnects() + " · HTTP-fel " + Shl::httpErrors() + "\n";
    t += "Senaste fel: " + Shl::lastError() + "\n";
    t += "Senaste ram: " + Shl::lastRawFrame() + "\n\n";
    t += "OTA: " + settings.otaSource + (settings.otaBeta ? " (beta)" : "") + " · " + Updater::lastResult() + "\n\n";
    t += NetCheck::report();
    t += "\n" + OfflineLog::summary() + "\n\nDriftstatistik: " + Telemetry::statusText() + "\n";
    if (Telemetry::lastTrace().length()) t += "Senaste försöket: " + Telemetry::lastTrace() + "\n";
    if (Telemetry::lastCrash().length()) t += "Senaste kraschen: " + Telemetry::lastCrash() + "\n";
    t += "Rapporten som den skulle se ut nu:\n" + Telemetry::preview() + "\n";
    reply(200, "text/plain; charset=utf-8", t);
}

void handleNotFound() {
    if (gApMode) {
        server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
        server.send(302, "text/plain", "");
        return;
    }
    if (serveAsset(server.uri())) return;
    server.send(404, "text/plain", "404");
}

void handleRoot() {
    if (gApMode) handleSetup();
    else if (!serveAsset("/")) server.send(500, "text/plain", "admin-sidan saknas i bygget");
}

// Same protection as LövGlöd: a web page elsewhere must not be able to steer
// the board through the visitor's browser. The Host has to be our own (stops
// DNS rebinding), and a POST has to come from our own page.
bool requestAllowed() {
    const std::string host = server.hostHeader().c_str();
    bool ok = gApMode || RequestGuard::hostAllowed(host, WiFi.localIP().toString().c_str(), DEVICE_HOSTNAME);
    if (ok && server.method() != HTTP_GET && server.method() != HTTP_HEAD)
        ok = RequestGuard::sameOrigin(host, server.header("Origin").c_str(), server.header("Referer").c_str());
    if (!ok) {
        Serial.printf("[portal] Avvisad: %s, Host %s\n", server.uri().c_str(), host.c_str());
        server.send(403, "text/plain", "403");
    }
    return ok;
}

// One gate per side: station routes don't exist in the portal and vice versa.
enum class Side { Setup, Station };
void route(const char *path, HTTPMethod method, Side side, void (*handler)()) {
    server.on(path, method, [side, handler] {
        if (!requestAllowed()) return;
        if ((side == Side::Setup) != gApMode) { server.send(404, "text/plain", "404"); return; }
        handler();
    });
}

void registerRoutes() {
    if (gRoutesRegistered) return;
    gRoutesRegistered = true;
    static const char *hdrs[] = {"If-None-Match", "Origin", "Referer"};
    server.collectHeaders(hdrs, 3);

    server.on("/", HTTP_GET, [] { if (requestAllowed()) handleRoot(); });
    // The OSes' "is there internet?" URLs. Answering with the setup page is
    // what makes the login sheet pop up.
    for (const char *probe : {"/hotspot-detect.html", "/library/test/success.html", "/generate_204", "/gen_204",
                              "/ncsi.txt", "/connecttest.txt", "/redirect", "/canonical.html"})
        route(probe, HTTP_GET, Side::Setup, handleSetup);
    route("/save", HTTP_POST, Side::Setup, handleSave);

    route("/api/state",     HTTP_GET, Side::Station, handleState);
    route("/api/settings",  HTTP_POST, Side::Station, handleSettings);
    route("/api/event",     HTTP_POST, Side::Station, handleEvent);
    route("/api/push",      HTTP_POST, Side::Station, handlePush);
    route("/api/refresh",   HTTP_POST, Side::Station, handleRefresh);
    route("/api/ota/check", HTTP_POST, Side::Station, handleOtaCheck);
    route("/api/stats/send", HTTP_POST, Side::Station, handleStatsSend);
    route("/api/restart",   HTTP_POST, Side::Station, handleRestart);
    route("/api/forget",    HTTP_POST, Side::Station, handleForget);
    route("/api/debug",     HTTP_GET, Side::Station, handleDebug);
    server.onNotFound([] { if (requestAllowed()) handleNotFound(); });
}

}  // namespace

namespace Portal {

void startAccessPoint() {
    stop();
    gApMode = true;
    gSubmitted = false;
    WiFi.mode(WIFI_AP_STA);          // STA too, so the setup page can scan
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_AP, mac);
    char ssid[40];
    snprintf(ssid, sizeof(ssid), "%s-%02X%02X", AP_SSID_PREFIX, mac[4], mac[5]);
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    WiFi.softAP(ssid, strlen(AP_PASSWORD) ? AP_PASSWORD : nullptr);
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", WiFi.softAPIP());
    registerRoutes();
    server.begin();
    gRunning = true;
    Serial.printf("[portal] AP %s → http://%s/\n", ssid, WiFi.softAPIP().toString().c_str());
}

void startStationServer() {
    stop();
    gApMode = false;
    registerRoutes();
    server.begin();
    gRunning = true;
    Serial.printf("[portal] admin: http://%s/ · http://" DEVICE_HOSTNAME ".local/\n", WiFi.localIP().toString().c_str());
}

void stop() {
    if (!gRunning) return;
    server.stop();
    dns.stop();
    gRunning = false;
}

void loop() {
    if (!gRunning) return;
    if (gApMode) dns.processNextRequest();
    server.handleClient();
}

// Serial only: the setup page's job for a board nobody can join over WiFi.
// {"ssid":"…","pass":"…"}; a board in setup mode connects right away.
void serialWifi() {
    JsonDocument b;
    if (!readBody(b)) return;
    String ssid = b["ssid"] | "";
    ssid.trim();
    if (!ssid.length()) { sendErr(400, "ssid saknas"); return; }
    settings.wifiSsid = ssid;
    settings.wifiPass = b["pass"] | "";
    settings.save();
    gSubmitted = true;
    sendOk("Ansluter");
}

// One command per line: "<path> [json]", e.g. `/api/event {"name":"goalUs"}`
// or `/api/state`. The reply is one line, "@<status> <body>".
void serialLoop() {
    static String line;
    while (Serial.available()) {
        const char c = Serial.read();
        if (c == '\r') continue;
        if (c != '\n') { if (line.length() < 1024) line += c; continue; }
        line.trim();
        if (!line.startsWith("/api/")) { line = ""; continue; }
        const int sp = line.indexOf(' ');
        const String path = sp < 0 ? line : line.substring(0, sp);
        gSerialBody = sp < 0 ? String("{}") : line.substring(sp + 1);
        line = "";
        gSerialReq = true;
        if      (path == "/api/state")     handleState();
        else if (path == "/api/settings")  handleSettings();
        else if (path == "/api/event")     handleEvent();
        else if (path == "/api/push")      handlePush();
        else if (path == "/api/refresh")   handleRefresh();
        else if (path == "/api/ota/check") handleOtaCheck();
        else if (path == "/api/stats/send") handleStatsSend();
        else if (path == "/api/restart")   handleRestart();
        else if (path == "/api/forget")    handleForget();
        else if (path == "/api/debug")     handleDebug();
        else if (path == "/api/wifi")      serialWifi();
        else                               sendErr(404, "404");
        gSerialReq = false;
    }
}

bool isAccessPoint()        { return gApMode; }
bool credentialsSubmitted() { return gSubmitted; }
bool refreshRequested()     { return gRefresh; }
void clearRefresh()         { gRefresh = false; }
bool pushPending()          { return gPushPending; }
PushState takePush()        { gPushPending = false; return gPush; }

}  // namespace Portal
