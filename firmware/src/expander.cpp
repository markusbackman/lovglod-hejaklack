#include "expander.h"
#include "board.h"
#include <Wire.h>

namespace {
uint8_t gOut = 0xFF;

#if HAS_EXPANDER
constexpr uint8_t REG_OUTPUT = 0x01;
constexpr uint8_t REG_CONFIG = 0x03;

bool writeReg(uint8_t reg, uint8_t v) {
    Wire.beginTransmission(I2C_ADDR_EXPANDER);
    Wire.write(reg);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}
#endif
}  // namespace

namespace Expander {

bool begin() {
#if HAS_EXPANDER
    gOut = 0xFF;
    const bool ok = writeReg(REG_OUTPUT, gOut) && writeReg(REG_CONFIG, 0x00);
    if (!ok) Serial.println("[exio] TCA9554 svarar inte");
    return ok;
#else
    return true;
#endif
}

void write(uint8_t pin, bool high) {
#if HAS_EXPANDER
    if (pin < 1 || pin > 8) return;
    const uint8_t bit = 1 << (pin - 1);
    gOut = high ? (gOut | bit) : (gOut & ~bit);
    writeReg(REG_OUTPUT, gOut);
#else
    (void)pin; (void)high;
#endif
}

void pulse(uint8_t pin, uint16_t lowMs) {
    write(pin, false);
    delay(lowMs);
    write(pin, true);
    delay(lowMs);
}

}  // namespace Expander
