#pragma once
#include <Arduino.h>
#include "face.h"

// What the admin page shows that only main.cpp knows. Filled in by main.cpp.
struct StatusInfo {
    String state       = "Startar";
    bool   timeSynced  = false;
    bool   otaOnTrial  = false;     // freshly installed, not confirmed yet
    String resetReason = "okänd";
    bool   pushMode    = false;     // match state comes from /api/push
    bool   sseLive     = false;
};
extern StatusInfo status;

// A match state pushed from the admin page's test mode or the mock server.
struct PushState {
    bool end     = false;           // back to SHL
    bool hasLive = false;
    Live live;
};

namespace Portal {
// Access point + wildcard DNS + setup page. Doesn't block.
void startAccessPoint();
// Web server only (station mode): admin page and API.
void startStationServer();
void stop();
void loop();
// The same API over USB serial, for when the board isn't reachable on the network.
void serialLoop();
bool isAccessPoint();

// Requests the web server takes but loop() carries out — nothing slow or
// face-changing happens inside an HTTP handler.
bool credentialsSubmitted();
bool refreshRequested();
void clearRefresh();
bool pushPending();
PushState takePush();
}
