#include "screen.h"
#include "board.h"
#include "config.h"
#include "display.h"
#include "raster.h"
#include <esp_heap_caps.h>
#include <freertos/semphr.h>

namespace {

constexpr int BANDS = (DISP_H + BAND_LINES - 1) / BAND_LINES;

Face              gFace;
Raster            gRaster;                 // records the frame, rasterizes even bands (core 1)
Raster            gHelper;                 // rasterizes odd bands (core 0)
SemaphoreHandle_t gLock = nullptr;
uint32_t          gBandHash[BANDS];

// Three tasks share a frame. The render task (core 1) records it and
// rasterizes the even bands, the helper (core 0) the odd ones, each into its
// own two DMA buffers. The push task (core 1) sends the bands to the panel in
// order as they become ready, so the DMA runs while both cores rasterize. A
// buffer goes back to its worker once the panel is done with it: unchanged
// bands at once, sent ones when the next push has returned (esp_lcd sends the
// next window only after the queued pixels are out).
struct Worker {
    Raster           *raster;
    int               first;               // band 0 or 1, then every other
    uint16_t         *buf[2];
    volatile bool     busy[2];
    SemaphoreHandle_t free;                // counts free buffers
};
Worker gWorkers[2] = {{&gRaster, 0, {}, {}, nullptr}, {&gHelper, 1, {}, {}, nullptr}};

struct Slot { volatile bool ready; uint8_t worker, buf; bool changed; };
Slot              gSlots[BANDS];
TaskHandle_t      gRenderTask = nullptr, gHelperTask = nullptr, gPushTask = nullptr;
volatile uint16_t gSent = 0;
bool              gFrameFull = true;   // this frame's, for all three
uint8_t           gBright = BRIGHTNESS_DEFAULT;
volatile bool     gForceFull = true;
Screen::Stats     gStats = {};
volatile uint32_t gEventSeq = 0;
volatile uint32_t gLoopBeat = 0;       // millis() the last time loop() came round
constexpr uint32_t LOOP_BUSY_MS = 100;
volatile Ev       gLastEvent = Ev::Tap;

uint32_t hashBand(const uint16_t *px, int n) {
    // FNV-1a over 32-bit words; only has to tell "same as last frame" apart.
    const uint32_t *w = (const uint32_t *)px;
    uint32_t h = 2166136261u;
    for (int i = 0; i < n / 2; i++) { h ^= w[i]; h *= 16777619u; }
    return h;
}

void renderBands(Worker &w) {
    for (int b = w.first; b < BANDS; b += 2) {
        xSemaphoreTake(w.free, portMAX_DELAY);
        const uint8_t i = w.busy[0] ? 1 : 0;
        w.busy[i] = true;
        const int y = b * BAND_LINES, lines = min(BAND_LINES, DISP_H - y);
        w.raster->renderBand(y, lines, w.buf[i], ROTATED);
        const uint32_t h = hashBand(w.buf[i], DISP_W * lines);
        Slot &s = gSlots[b];
        s.worker = &w - gWorkers;
        s.buf = i;
        s.changed = gFrameFull || h != gBandHash[b];
        gBandHash[b] = h;
        s.ready = true;
        xTaskNotifyGive(gPushTask);
    }
}

void release(int worker, int buf) {
    if (worker < 0) return;
    gWorkers[worker].busy[buf] = false;
    xSemaphoreGive(gWorkers[worker].free);
}

void helperTask(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);    // a frame is recorded
        renderBands(gWorkers[1]);
    }
}

void pushTask(void *) {
    int inFlightWorker = -1, inFlightBuf = 0;      // the buffer the panel may still be reading
    for (;;) {
        uint16_t sent = 0;
        for (int b = 0; b < BANDS; b++) {
            Slot &s = gSlots[b];
            while (!s.ready) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            s.ready = false;
            if (!s.changed) { release(s.worker, s.buf); continue; }
            const int y = b * BAND_LINES;
            Display::pushBand(y, min(BAND_LINES, DISP_H - y), gWorkers[s.worker].buf[s.buf]);
            release(inFlightWorker, inFlightBuf);
            inFlightWorker = s.worker;
            inFlightBuf = s.buf;
            sent++;
        }
        gSent = sent;
        xTaskNotifyGive(gRenderTask);
    }
}

void renderTask(void *) {
    const TickType_t period = pdMS_TO_TICKS(1000 / FACE_FPS);
    TickType_t last = xTaskGetTickCount();
    uint32_t prevUs = micros();
    float fpsAvg = FACE_FPS;
    bool firstFrame = true;
    Mood shownMood = Mood::Boot;

    for (;;) {
        const uint32_t t0 = micros();
        const float dt = min(0.1f, (t0 - prevUs) / 1e6f);
        prevUs = t0;

        // Update and record the display list under the lock; rasterize after.
        xSemaphoreTake(gLock, portMAX_DELAY);
        gFace.update(dt);
        gFace.render(gRaster);
        const Mood mood = gFace.mood();
        xSemaphoreGive(gLock);
        const uint32_t t1 = micros();

        // Even bands here, odd bands on the helper, the push task sends them;
        // wait for it so the next frame doesn't rewrite the list mid-band.
        gFrameFull = gForceFull;
        gForceFull = false;
        gHelper.shareFrame(gRaster);
        xTaskNotifyGive(gHelperTask);
        renderBands(gWorkers[0]);
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const uint16_t sent = gSent;
        const uint32_t t2 = micros();

        if (firstFrame) {                                   // light up once there's a face
            firstFrame = false;
            Display::setBrightness(gBright, 800);
        }
        if (mood != shownMood) {                            // dim while asleep
            if (mood == Mood::Sleep) Display::setBrightness(DIM_AT_NIGHT_PCT, 3000);
            else if (shownMood == Mood::Sleep) Display::setBrightness(gBright, 1200);
            shownMood = mood;
        }
        Display::serviceFade();

        const float fps = 1e6f / max<uint32_t>(1, micros() - t0 + 1);
        fpsAvg += (min(fps, (float)FACE_FPS) - fpsAvg) * 0.05f;
        // renderUs = face update + display list; pushUs = rasterizing + SPI
        // (those two overlap: a band rasterizes while the previous one is sent).
        gStats = {fpsAvg, t1 - t0, t2 - t1, gRaster.lastCmds(), sent, gRaster.overflowed()};

        // A frame that overran its slot makes vTaskDelayUntil return without
        // blocking, and this task outranks loop() on the same core: loop()
        // would never run again. Behind schedule, start over and yield anyway.
        // Those 3 ms are all loop() gets on a heavy face, and a TLS handshake
        // is seconds of pure computing: starved, it took so long that the
        // server hung up after two minutes. So while loop() is busy, rest as
        // long as the frame took.
        const TickType_t now = xTaskGetTickCount();
        if (millis() - gLoopBeat > LOOP_BUSY_MS) {
            const TickType_t work = pdMS_TO_TICKS((micros() - t0) / 1000) + 1;
            vTaskDelay(max(work, work < period ? period - work : 0));
            last = xTaskGetTickCount();
        } else if (now - last >= period) { last = now; vTaskDelay(pdMS_TO_TICKS(3)); }
        else vTaskDelayUntil(&last, period);
    }
}

}  // namespace

namespace Screen {

bool begin() {
    gLock = xSemaphoreCreateMutex();
    const bool ok = Display::begin();
    gRaster.begin(DISP_W, DISP_H);
    gHelper.beginScratch(DISP_W, DISP_H);
    for (Worker &w : gWorkers) {
        for (auto &b : w.buf)
            b = (uint16_t *)heap_caps_malloc(DISP_W * BAND_LINES * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!w.buf[0] || !w.buf[1]) { Serial.println("[screen] inget DMA-minne för banden"); return false; }
        w.free = xSemaphoreCreateCounting(2, 2);
    }
    // Render task on core 1 with loop(), above it so a slow HTTP call never
    // stalls the animation; the push task above that, as it mostly waits on
    // the DMA. The helper on core 0 under WiFi and lwIP, which only need it
    // in bursts.
    xTaskCreatePinnedToCore(pushTask, "push", 4096, nullptr, 5, &gPushTask, 1);
    xTaskCreatePinnedToCore(helperTask, "render2", 6144, nullptr, 3, &gHelperTask, 0);
    xTaskCreatePinnedToCore(renderTask, "render", 8192, nullptr, 4, &gRenderTask, 1);
    return ok;
}

void lock()   { xSemaphoreTake(gLock, portMAX_DELAY); }
void unlock() { xSemaphoreGive(gLock); }
Face &face()  { return gFace; }

void event(Ev e, float arg) {
    lock();
    gFace.event(e, arg);
    gLastEvent = e;
    gEventSeq = gEventSeq + 1;
    unlock();
}

uint32_t    eventSeq()  { return gEventSeq; }
const char *lastEvent() { return gEventSeq ? evKey(gLastEvent) : ""; }

void setColors(const Colors &c) {
    lock();
    gFace.colors = c;
    unlock();
}

void setBrightness(uint8_t pct) {
    gBright = pct;
    lock();
    const bool asleep = gFace.mood() == Mood::Sleep;
    unlock();
    Display::setBrightness(asleep ? DIM_AT_NIGHT_PCT : gBright, 400);
}

void loopAlive() { gLoopBeat = millis(); }

Stats stats() { return gStats; }

}  // namespace Screen
