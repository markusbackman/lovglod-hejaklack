#pragma once
#include <Arduino.h>

// Touch and motion, turned into the face's gestures. Runs its own task at
// 50 Hz so a TLS handshake in loop() never makes a tap feel late.
namespace Input {

enum class Gesture : uint8_t {
    Tap,          // short touch
    LongPress,    // held ≥ 0.6 s (fires while still held)
    Lift,         // picked up
    PutDown,      // set down and still again
    Shake,        // shaken back and forth
    Knock,        // a single bump while standing: someone touched the figure
};
using Callback = void (*)(Gesture g);

// Wire must already be started. Starts the task.
void begin(Callback cb, bool rotated);
void setRotated(bool rotated);

float tilt();             // −1 … 1, sideways lean (0 when standing straight)
bool  held();
bool  hasTouch();         // touch controller answered
bool  hasImu();           // IMU answered

// For the debug page.
String debugLine();

}  // namespace Input
