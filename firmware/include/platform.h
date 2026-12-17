#pragma once
// Lets the renderer (raster.cpp, face.cpp) build both for the ESP32 and on a
// desktop for tools/host_render — the latter draws the face to PNG files so
// expressions can be checked against the browser simulator without hardware.
#include <stdint.h>
#include <stddef.h>

#if defined(ARDUINO)
#include <Arduino.h>
#include <esp_heap_caps.h>
#else
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
using std::min;
using std::max;
#define MALLOC_CAP_INTERNAL 0
#define MALLOC_CAP_SPIRAM   0
#define MALLOC_CAP_8BIT     0
inline void *heap_caps_malloc(size_t n, int) { return malloc(n); }
struct HostSerial { void println(const char *s) { fprintf(stderr, "%s\n", s); } };
static HostSerial Serial;
#endif
