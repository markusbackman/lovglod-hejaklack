#pragma once
#include <Arduino.h>
#include "face.h"

// Owns the face and the render task. Everything that touches the face from
// another task (loop(), the web server, input) goes through withFace() or
// event(), which take the face lock.
namespace Screen {

bool begin();                         // display, raster, render task

// Runs fn with the face locked. Keep it short: the render task waits.
template <typename F> void withFace(F fn);
void event(Ev e, float arg = NAN);
// The latest reaction, for /api/state.
uint32_t    eventSeq();
const char *lastEvent();

void setColors(const Colors &c);
void setBrightness(uint8_t pct);

// Called every time round loop(). When it stops coming, loop() is stuck in a
// network call, and the animation gives it half the core until it is back.
void loopAlive();

// For the admin page.
struct Stats { float fps; uint32_t renderUs, pushUs; uint16_t cmds; uint16_t bandsSent; bool overflow; };
Stats stats();

// Lock primitives behind withFace().
void lock();
void unlock();
Face &face();

template <typename F> void withFace(F fn) {
    lock();
    fn(face());
    unlock();
}

}  // namespace Screen
