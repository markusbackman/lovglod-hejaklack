#pragma once
#include "face.h"

// What only a Hejaklack has on the admin page: the face, its colours and the
// reaction buttons. The page itself, WiFi setup and the rest of the API are
// in lovglod-core (portal.h); web/product.js is the browser half of this.

// A match state pushed from the page's test mode or the mock server.
struct PushState {
    bool end     = false;           // back to SHL
    bool hasLive = false;
    Live live;
};

namespace Admin {
void begin();                       // before Portal::start...
// Taken by the web server, carried out by loop(): nothing face-changing
// happens inside an HTTP handler.
bool pushPending();
PushState takePush();
}
