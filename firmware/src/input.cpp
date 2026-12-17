#include "input.h"
#include "board.h"
#include "expander.h"
#include <Wire.h>
#include <math.h>

// ─────────────────────────────────────────────────────────────────────────────
//  Touch: SPD2010 (1.46" board). The controller runs a small state machine of
//  its own — after reset it sits in its BIOS and has to be told to start its
//  CPU, then switched to point mode. The sequence follows Waveshare's
//  Touch_SPD2010.cpp; registers are 16-bit, big-endian.
//
//  Motion: QMI8658 accelerometer on both boards. Gestures come from the
//  high-passed acceleration ("how much is it moving") and the low-passed
//  gravity vector ("which way is down").
// ─────────────────────────────────────────────────────────────────────────────

namespace {

Input::Callback gCb = nullptr;
bool  gRotated = false;
bool  gTouchOk = false;
bool  gImuOk   = false;

// ── I2C helpers ─────────────────────────────────────────────────────────────
bool i2cWrite16(uint8_t addr, uint16_t reg, const uint8_t *data, size_t n) {
    Wire.beginTransmission(addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    for (size_t i = 0; i < n; i++) Wire.write(data[i]);
    return Wire.endTransmission() == 0;
}

bool i2cRead16(uint8_t addr, uint16_t reg, uint8_t *out, size_t n) {
    Wire.beginTransmission(addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(true) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
    for (size_t i = 0; i < n; i++) out[i] = Wire.read();
    return true;
}

bool i2cWrite8(uint8_t addr, uint8_t reg, uint8_t v) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}

bool i2cRead8(uint8_t addr, uint8_t reg, uint8_t *out, size_t n) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
    for (size_t i = 0; i < n; i++) out[i] = Wire.read();
    return true;
}

// ── SPD2010 touch ───────────────────────────────────────────────────────────
#if HAS_TOUCH
void tpCmd(uint16_t reg, uint8_t lo, uint8_t hi) {
    const uint8_t d[2] = {lo, hi};
    i2cWrite16(I2C_ADDR_TOUCH, reg, d, 2);
    delayMicroseconds(200);
}

// One poll. Returns true with the first point when a finger is down.
bool tpRead(uint16_t &x, uint16_t &y, bool &down) {
    down = false;
    uint8_t st[4];
    if (!i2cRead16(I2C_ADDR_TOUCH, 0x2000, st, 4)) return false;
    delayMicroseconds(200);
    const bool ptExist  = st[0] & 0x01;
    const bool gesture  = st[0] & 0x02;
    const bool aux      = st[0] & 0x08;
    const bool inBios   = st[1] & 0x40;
    const bool inCpu    = st[1] & 0x20;
    const bool cpuRun   = st[1] & 0x08;
    const uint16_t len  = st[2] | (st[3] << 8);

    if (inBios) {
        tpCmd(0x0200, 0x01, 0x00);     // clear INT
        tpCmd(0x0400, 0x01, 0x00);     // CPU start
        return true;
    }
    if (inCpu) {
        tpCmd(0x5000, 0x00, 0x00);     // point mode
        tpCmd(0x4600, 0x00, 0x00);     // touch start
        tpCmd(0x0200, 0x01, 0x00);     // clear INT
        return true;
    }
    if (cpuRun && len == 0) { tpCmd(0x0200, 0x01, 0x00); return true; }
    if (ptExist || gesture) {
        uint8_t buf[4 + 10 * 6];
        const uint16_t n = min<uint16_t>(len, sizeof(buf));
        if (n >= 4 && i2cRead16(I2C_ADDR_TOUCH, 0x0003, buf, n)) {
            if (buf[4] <= 0x0A && ptExist && n >= 10) {
                x = ((buf[7] & 0xF0) << 4) | buf[5];
                y = ((buf[7] & 0x0F) << 8) | buf[6];
                down = buf[8] != 0;            // weight 0 = lifted
            }
        }
        // drain the rest of the packet
        for (int guard = 0; guard < 4; guard++) {
            uint8_t hs[8];
            if (!i2cRead16(I2C_ADDR_TOUCH, 0xFC02, hs, 8)) break;
            if (hs[5] == 0x82) { tpCmd(0x0200, 0x01, 0x00); break; }
            if (hs[5] != 0x00) break;
            const uint16_t rest = min<uint16_t>(hs[2] | (hs[3] << 8), sizeof(buf));
            if (!rest || !i2cRead16(I2C_ADDR_TOUCH, 0x0003, buf, rest)) break;
        }
        return true;
    }
    if (cpuRun && aux) tpCmd(0x0200, 0x01, 0x00);
    return true;
}

volatile bool gTpIrq = false;
void IRAM_ATTR tpIsr() { gTpIrq = true; }
#endif

// Touch gesture state
uint32_t gDownAt = 0, gLastSeen = 0;
bool     gFinger = false, gLongFired = false;
uint16_t gX0 = 0, gY0 = 0, gX = 0, gY = 0;

void serviceTouch() {
#if HAS_TOUCH
    if (!gTouchOk) return;
    const uint32_t now = millis();
    // The controller asserts INT for every report while a finger is down.
    if (gTpIrq || gFinger || digitalRead(PIN_TP_INT) == LOW) {
        gTpIrq = false;
        uint16_t x = 0, y = 0;
        bool down = false;
        if (tpRead(x, y, down) && down) {
            if (gRotated) { x = DISP_W - 1 - x; y = DISP_H - 1 - y; }
            gX = x; gY = y; gLastSeen = now;
            if (!gFinger) { gFinger = true; gLongFired = false; gDownAt = now; gX0 = x; gY0 = y; }
        }
    }
    if (!gFinger) return;
    const uint32_t held = now - gDownAt;
    if (!gLongFired && held >= 600) { gLongFired = true; if (gCb) gCb(Input::Gesture::LongPress); }
    // No report for 90 ms = released.
    if (now - gLastSeen > 90) {
        gFinger = false;
        const int moved = abs((int)gX - gX0) + abs((int)gY - gY0);
        if (!gLongFired && held < 600 && moved < 60 && gCb) gCb(Input::Gesture::Tap);
    }
#endif
}

// ── QMI8658 accelerometer ───────────────────────────────────────────────────
constexpr uint8_t QMI_WHO_AM_I = 0x00, QMI_CTRL1 = 0x02, QMI_CTRL2 = 0x03, QMI_CTRL7 = 0x08,
                  QMI_AX_L = 0x35, QMI_RESET = 0x60;
constexpr float   QMI_LSB_PER_G = 8192.0f;   // ±4 g

bool imuBegin() {
    uint8_t id = 0;
    if (!i2cRead8(I2C_ADDR_IMU, QMI_WHO_AM_I, &id, 1) || id != 0x05) {
        Serial.printf("[imu] QMI8658 svarar inte (id 0x%02X)\n", id);
        return false;
    }
    i2cWrite8(I2C_ADDR_IMU, QMI_RESET, 0xB0);
    delay(20);
    i2cWrite8(I2C_ADDR_IMU, QMI_CTRL1, 0x40);   // register auto-increment
    i2cWrite8(I2C_ADDR_IMU, QMI_CTRL2, 0x16);   // ±4 g, ~117 Hz
    i2cWrite8(I2C_ADDR_IMU, QMI_CTRL7, 0x01);   // accelerometer on
    delay(30);
    return true;
}

bool imuRead(float &x, float &y, float &z) {
    uint8_t b[6];
    if (!i2cRead8(I2C_ADDR_IMU, QMI_AX_L, b, 6)) return false;
    x = (int16_t)(b[0] | (b[1] << 8)) / QMI_LSB_PER_G;
    y = (int16_t)(b[2] | (b[3] << 8)) / QMI_LSB_PER_G;
    z = (int16_t)(b[4] | (b[5] << 8)) / QMI_LSB_PER_G;
    return true;
}

// Motion state
float gLp[3] = {0, 0, 0};            // gravity, low-passed (~1 s)
float gRest[3] = {0, 0, 0};          // gravity when last standing still
bool  gHaveRest = false;
float gEnergy = 0;                   // high-passed magnitude, smoothed
float gTilt = 0;
bool  gHeld = false;
uint32_t gStillSince = 0, gMovingSince = 0;
uint32_t gPeaks[6] = {0};            // times of recent shake peaks
uint8_t  gPeakIdx = 0;
uint32_t gLastShake = 0, gLastKnock = 0;
float    gPrevHp = 0;

float angleBetween(const float a[3], const float b[3]) {
    const float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    const float lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (la < 0.2f || lb < 0.2f) return 0;
    const float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    return acosf(fmaxf(-1, fminf(1, c))) * 57.2958f;
}

void serviceImu(float dt) {
    if (!gImuOk) return;
    float a[3];
    if (!imuRead(a[0], a[1], a[2])) return;
    const uint32_t now = millis();

    const float k = fminf(1, dt / 0.6f);
    for (int i = 0; i < 3; i++) gLp[i] += (a[i] - gLp[i]) * k;
    if (!gHaveRest) { memcpy(gRest, a, sizeof(gRest)); memcpy(gLp, a, sizeof(gLp)); gHaveRest = true; return; }

    const float hx = a[0] - gLp[0], hy = a[1] - gLp[1], hz = a[2] - gLp[2];
    const float hp = sqrtf(hx * hx + hy * hy + hz * hz);
    gEnergy += (hp - gEnergy) * fminf(1, dt / 0.25f);
    const float lean = angleBetween(gLp, gRest);

    // Shake: hard swings back and forth, ≥ 4 peaks inside a second.
    if (hp > 0.9f && gPrevHp <= 0.9f) {
        gPeaks[gPeakIdx++ % 6] = now;
        int recent = 0;
        for (uint32_t t : gPeaks) if (t && now - t < 1000) recent++;
        if (recent >= 4 && now - gLastShake > 3000) {
            gLastShake = now;
            if (gCb) gCb(Input::Gesture::Shake);
        }
    }
    // Knock: one sharp spike while standing still on the shelf.
    else if (!gHeld && hp > 0.35f && gPrevHp <= 0.35f && gEnergy < 0.12f && now - gLastKnock > 2500 &&
             now - gLastShake > 3000) {
        gLastKnock = now;
        if (gCb) gCb(Input::Gesture::Knock);
    }
    gPrevHp = hp;

    // Held: moving for a while, or leaning well away from how it stood.
    const bool moving = gEnergy > 0.06f || lean > 25;
    if (moving) { if (!gMovingSince) gMovingSince = now; gStillSince = 0; }
    else        { if (!gStillSince) gStillSince = now; gMovingSince = 0; }

    if (!gHeld && gMovingSince && now - gMovingSince > 350) {
        gHeld = true;
        if (gCb) gCb(Input::Gesture::Lift);
    } else if (gHeld && gEnergy < 0.025f && gStillSince && now - gStillSince > 1500) {
        gHeld = false;
        memcpy(gRest, gLp, sizeof(gRest));      // it stands here now
        if (gCb) gCb(Input::Gesture::PutDown);
    } else if (!gHeld && gEnergy < 0.02f && lean < 4) {
        // Creep: let the rest vector follow slow drift while standing.
        for (int i = 0; i < 3; i++) gRest[i] += (gLp[i] - gRest[i]) * 0.01f;
    }

    // Tilt: sideways component of gravity relative to rest, along the display's
    // horizontal axis. The sensor's X runs along the display on both boards.
    const float g = sqrtf(gLp[0] * gLp[0] + gLp[1] * gLp[1] + gLp[2] * gLp[2]);
    float side = g > 0.3f ? (gLp[0] - gRest[0]) / g : 0;
    if (gRotated) side = -side;
    const float dz = 0.12f;
    side = fabsf(side) < dz ? 0 : (side - copysignf(dz, side)) / (1 - dz);
    gTilt += (fmaxf(-1, fminf(1, side * 1.6f)) - gTilt) * fminf(1, dt / 0.2f);
}

void task(void *) {
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        serviceTouch();
        serviceImu(0.02f);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
    }
}

}  // namespace

namespace Input {

void begin(Callback cb, bool rotated) {
    gCb = cb;
    gRotated = rotated;
#if HAS_TOUCH
    Expander::pulse(EXIO_TP_RST, 50);
    uint8_t ver[18];
    gTouchOk = i2cRead16(I2C_ADDR_TOUCH, 0x2600, ver, sizeof(ver));
    Serial.printf("[touch] SPD2010 %s\n", gTouchOk ? "svarar" : "SVARAR INTE");
    pinMode(PIN_TP_INT, INPUT_PULLUP);
    attachInterrupt(PIN_TP_INT, tpIsr, FALLING);
#endif
    gImuOk = imuBegin();
    if (gImuOk) Serial.println("[imu] QMI8658 klar");
    xTaskCreatePinnedToCore(task, "input", 4096, nullptr, 3, nullptr, 1);
}

void setRotated(bool rotated) { gRotated = rotated; }
float tilt()     { return gTilt; }
bool  held()     { return gHeld; }
bool  hasTouch() { return gTouchOk; }
bool  hasImu()   { return gImuOk; }

String debugLine() {
    char b[160];
    snprintf(b, sizeof(b), "touch %s · imu %s · g (%.2f %.2f %.2f) · rörelse %.3f g · lutning %.2f · %s",
             gTouchOk ? "ok" : "–", gImuOk ? "ok" : "–", gLp[0], gLp[1], gLp[2], gEnergy, gTilt,
             gHeld ? "upplyft" : "står");
    return String(b);
}

}  // namespace Input
