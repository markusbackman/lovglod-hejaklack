#pragma once
#include <Arduino.h>

// The round panel: init, backlight and pushing full-width bands of pixels.
// Pixels are RGB565 in panel byte order (big-endian), see Raster.
namespace Display {

bool begin();                       // panel + backlight; false if the panel didn't answer
int  width();
int  height();

// 0–100 %. Fades over fadeMs so night dimming isn't a jump.
void setBrightness(uint8_t pct, uint16_t fadeMs = 600);
void serviceFade();                 // call from the render task every frame

// Sends lines y0 … y0+lines-1. Returns once the transfer is queued; the
// buffer must stay untouched until the next pushBand() call has returned
// (esp_lcd drains the queue before it sends the next window).
void pushBand(int y0, int lines, const uint16_t *px);

}  // namespace Display
