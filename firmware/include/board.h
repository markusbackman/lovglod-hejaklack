#pragma once
// ─────────────────────────────────────────────────────────────────────────────
//  Pins and capabilities per board. Exactly one BOARD_* is defined by the
//  PlatformIO environment.
//
//  ROTATED_DEFAULT: how the display sits in the figure (see ../README.md).
//  1.46: USB-C at the bottom, the panel's own orientation, no rotation.
//  1.28: USB-C at the top, so the image is rotated 180°.
// ─────────────────────────────────────────────────────────────────────────────

#if defined(BOARD_LCD146)
// Waveshare ESP32-S3-Touch-LCD-1.46 (wiki "Internal Hardware Connection").
#define BOARD_NAME        "ESP32-S3-Touch-LCD-1.46"
#define DISP_W            412
#define DISP_H            412
#define HAS_TOUCH         1
#define HAS_EXPANDER      1
#define ROTATED_DEFAULT   false               // USB-C at the bottom of the visor

#define PIN_LCD_CS        21
#define PIN_LCD_SCK       40
#define PIN_LCD_D0        46
#define PIN_LCD_D1        45
#define PIN_LCD_D2        42
#define PIN_LCD_D3        41
#define PIN_LCD_TE        18
#define PIN_LCD_BL        5
#define LCD_SPI_HZ        (40 * 1000 * 1000)  // what Waveshare ships; 80 MHz is untested

#define PIN_I2C_SDA       11                  // touch, IMU, RTC, IO expander
#define PIN_I2C_SCL       10
#define PIN_TP_INT        4
#define PIN_PWR_KEY       6                   // the side button
#define PIN_PWR_HOLD      7                   // keeps the board on when running on battery

#define I2C_ADDR_TOUCH    0x53                // SPD2010
#define I2C_ADDR_EXPANDER 0x20                // TCA9554
#define I2C_ADDR_IMU      0x6B                // QMI8658
#define EXIO_TP_RST       1                   // expander pins
#define EXIO_LCD_RST      2

#elif defined(BOARD_LCD128)
// Waveshare ESP32-S3-LCD-1.28 (wiki "Pin connection").
#define BOARD_NAME        "ESP32-S3-LCD-1.28"
#define DISP_W            240
#define DISP_H            240
#define HAS_TOUCH         0
#define HAS_EXPANDER      0
#define ROTATED_DEFAULT   true                // USB-C at the top of the visor

#define PIN_LCD_DC        8
#define PIN_LCD_CS        9
#define PIN_LCD_SCK       10
#define PIN_LCD_MOSI      11
#define PIN_LCD_RST       12
#define PIN_LCD_BL        40
#define LCD_SPI_HZ        (80 * 1000 * 1000)

#define PIN_I2C_SDA       6
#define PIN_I2C_SCL       7
#define I2C_ADDR_IMU      0x6B

#else
#error "Define BOARD_LCD146 or BOARD_LCD128 (pick a PlatformIO environment)"
#endif

// Rendering happens in horizontal bands of this many lines, split between the
// two cores, each double-buffered in internal DMA RAM: 412 × 12 × 2 bytes
// ≈ 10 kB per buffer. Internal RAM is tight: TLS to SHL needs ~45 kB of it.
#define BAND_LINES 12
