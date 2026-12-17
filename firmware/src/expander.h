#pragma once
#include <Arduino.h>

// TCA9554 IO expander on the 1.46" board. It owns the LCD and touch reset
// lines. On boards without one every call is a no-op.
namespace Expander {
bool begin();                              // all pins output, high
void write(uint8_t pin, bool high);        // pin 1–8, as in Waveshare's EXIO numbering
void pulse(uint8_t pin, uint16_t lowMs);   // low for lowMs, then high, then lowMs settle
}
