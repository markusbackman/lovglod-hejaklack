#include "display.h"
#include "board.h"
#include "expander.h"
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>

#if defined(BOARD_LCD146)
#include "panel_spd2010.h"
#else
#include "panel_gc9a01.h"
#endif

namespace {

esp_lcd_panel_handle_t gPanel = nullptr;
esp_lcd_panel_io_handle_t gIo = nullptr;

constexpr uint32_t BL_FREQ = 20000;
constexpr uint8_t  BL_BITS = 10;

float    gBlNow    = 0;          // percent
float    gBlFrom   = 0;
float    gBlTo     = 0;
uint32_t gBlT0     = 0;
uint16_t gBlFadeMs = 0;

void writeBacklight(float pct) {
    // Perceptual: a linear duty looks like it jumps at the bottom. Square it.
    const float k = constrain(pct, 0.0f, 100.0f) / 100.0f;
    const uint32_t duty = (uint32_t)(k * k * ((1 << BL_BITS) - 1) + 0.5f);
    ledcWrite(PIN_LCD_BL, duty);
}

bool initBus() {
    spi_bus_config_t bus = {};
#if defined(BOARD_LCD146)
    bus.data0_io_num = PIN_LCD_D0;
    bus.data1_io_num = PIN_LCD_D1;
    bus.data2_io_num = PIN_LCD_D2;
    bus.data3_io_num = PIN_LCD_D3;
    bus.sclk_io_num  = PIN_LCD_SCK;
    bus.flags        = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
#else
    bus.mosi_io_num   = PIN_LCD_MOSI;
    bus.miso_io_num   = -1;
    bus.sclk_io_num   = PIN_LCD_SCK;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.flags         = SPICOMMON_BUSFLAG_MASTER;
#endif
    bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
    bus.max_transfer_sz = DISP_W * BAND_LINES * 2;
    return spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) == ESP_OK;
}

bool initPanel() {
    esp_lcd_panel_io_spi_config_t io = {};
    io.cs_gpio_num       = PIN_LCD_CS;
    io.pclk_hz           = LCD_SPI_HZ;
    io.trans_queue_depth = 4;
#if defined(BOARD_LCD146)
    io.dc_gpio_num    = -1;
    io.spi_mode       = 3;
    io.lcd_cmd_bits   = 32;      // SPD2010 QSPI: opcode + 24-bit address
    io.lcd_param_bits = 8;
    io.flags.quad_mode = 1;
#else
    io.dc_gpio_num    = PIN_LCD_DC;
    io.spi_mode       = 0;
    io.lcd_cmd_bits   = 8;
    io.lcd_param_bits = 8;
#endif
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &gIo) != ESP_OK) return false;

    esp_lcd_panel_dev_config_t dev = {};
    dev.rgb_ele_order  = LCD_RGB_ELEMENT_ORDER_RGB;
    dev.bits_per_pixel = 16;
#if defined(BOARD_LCD146)
    // Reset goes through the IO expander, not a GPIO.
    dev.reset_gpio_num = -1;
    static spd2010_vendor_config_t vendor = {};
    vendor.flags.use_qspi_interface = 1;
    dev.vendor_config = &vendor;
    Expander::pulse(EXIO_LCD_RST, 50);
    if (esp_lcd_new_panel_spd2010(gIo, &dev, &gPanel) != ESP_OK) return false;
#else
    dev.reset_gpio_num = PIN_LCD_RST;
    if (esp_lcd_new_panel_gc9a01(gIo, &dev, &gPanel) != ESP_OK) return false;
#endif
    if (esp_lcd_panel_reset(gPanel) != ESP_OK) return false;
    if (esp_lcd_panel_init(gPanel) != ESP_OK) return false;
#if defined(BOARD_LCD128)
    esp_lcd_panel_invert_color(gPanel, true);   // GC9A01 modules are wired inverted
#endif
    esp_lcd_panel_disp_on_off(gPanel, true);
    return true;
}

}  // namespace

namespace Display {

bool begin() {
    ledcAttach(PIN_LCD_BL, BL_FREQ, BL_BITS);
    writeBacklight(0);                       // dark until the first frame is out

    if (!initBus())   { Serial.println("[disp] SPI-bussen gick inte att starta"); return false; }
    if (!initPanel()) { Serial.println("[disp] panelen svarar inte");             return false; }

    // Black first, so the panel's power-on garbage never shows.
    static uint16_t black[DISP_W * 8];
    memset(black, 0, sizeof(black));
    for (int y = 0; y < DISP_H; y += 8) pushBand(y, min(8, DISP_H - y), black);
    Serial.printf("[disp] %s %dx%d klar\n", BOARD_NAME, DISP_W, DISP_H);
    return true;
}

int width()  { return DISP_W; }
int height() { return DISP_H; }

void setBrightness(uint8_t pct, uint16_t fadeMs) {
    gBlFrom   = gBlNow;
    gBlTo     = min<uint8_t>(pct, 100);
    gBlT0     = millis();
    gBlFadeMs = fadeMs;
    if (!fadeMs) { gBlNow = gBlTo; writeBacklight(gBlNow); }
}

void serviceFade() {
    if (gBlNow == gBlTo) return;
    const float u = gBlFadeMs ? min(1.0f, (millis() - gBlT0) / (float)gBlFadeMs) : 1.0f;
    gBlNow = gBlFrom + (gBlTo - gBlFrom) * u;
    writeBacklight(gBlNow);
}

void pushBand(int y0, int lines, const uint16_t *px) {
    if (!gPanel) return;
    esp_lcd_panel_draw_bitmap(gPanel, 0, y0, DISP_W, y0 + lines, px);
}

}  // namespace Display
