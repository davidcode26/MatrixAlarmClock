// ============================================================================
//  board_pins.h  --  Seengreat "RGB Matrix HUB75 S3" pin & bus map
//
//  Sources: Seengreat printed user manual (wiki 214) and the board schematic
//  "RGB Matrix HUB75 S3 V1.0". Module: ESP32-S3-WROOM-1-N16R8 (16 MB flash,
//  8 MB octal PSRAM).
//
//  Items marked [VERIFY] are not stated in either document. The firmware
//  prints an I2C scan at boot so they can be confirmed.
//
//  All names use a BOARD_ prefix so they never collide with the
//  R1_PIN / A_PIN etc. macros that main.cpp already defines.
// ============================================================================
#pragma once
#include <stdint.h>

// ----------------------------------------------------------------------------
// 1. HUB75 matrix connector (both the boxed header and the plug-in header)
// ----------------------------------------------------------------------------
#define BOARD_HUB75_R1    5    // R upper-half data
#define BOARD_HUB75_G1    4    // G upper-half data
#define BOARD_HUB75_B1    6    // B upper-half data
#define BOARD_HUB75_R2   15    // R lower-half data
#define BOARD_HUB75_G2    7    // G lower-half data
#define BOARD_HUB75_B2   17    // B lower-half data
#define BOARD_HUB75_A     8    // row select A
#define BOARD_HUB75_B    18    // row select B
#define BOARD_HUB75_C    10    // row select C
#define BOARD_HUB75_D     9    // row select D
#define BOARD_HUB75_E    16    // row select E (64-row / 1/32-scan panels)
#define BOARD_HUB75_CLK  12    // clock
#define BOARD_HUB75_LAT  11    // latch
#define BOARD_HUB75_OE   13    // output enable

// ----------------------------------------------------------------------------
// 2. Audio: ES8311 codec (speaker DAC), ES7210 4-ch ADC (dual mics),
//    NS4150 class-D speaker amp. All share one I2S bus.
// ----------------------------------------------------------------------------
#define BOARD_I2S_MCLK   38    // master clock
#define BOARD_I2S_BCLK   48    // "SCLK" - bit clock
#define BOARD_I2S_WS     21    // "LRCK" - left/right word select
#define BOARD_I2S_DOUT   14    // ESP32 -> codec "DSDIN" (speaker audio)
#define BOARD_I2S_DIN    47    // ES7210 SDOUT1 -> ESP32 (microphones; schematic)
#define BOARD_AMP_EN      3    // NS4150 enable, active HIGH, LOW at reset.
                               // Note: GPIO3 is an ESP32-S3 strapping pin
                               // (JTAG source) - fine as an output after boot.

// ----------------------------------------------------------------------------
// 3. Micro SD card (SPI)
// ----------------------------------------------------------------------------
#define BOARD_SD_MISO    42
#define BOARD_SD_SCK     41
#define BOARD_SD_MOSI    40
#define BOARD_SD_CS      39

// ----------------------------------------------------------------------------
// 4. I2C bus (onboard chips + 1.0 mm 4-pin expansion connector)
// ----------------------------------------------------------------------------
#define BOARD_I2C_SDA     1
#define BOARD_I2C_SCL     2
#define BOARD_I2C_FREQ   400000

// I2C addresses (7-bit) -- none are printed in the manual.
#define BOARD_ADDR_ES8311      0x18   // schematic
#define BOARD_ADDR_ES7210      0x40   // schematic
#define BOARD_ADDR_PCF85063    0x51   // RTC, fixed address
#define BOARD_ADDR_PCA9557     0x19   // confirmed by I2C scan on this board
#define BOARD_ADDR_PCA9557_MIN 0x18   // scan range used for auto-detection
#define BOARD_ADDR_PCA9557_MAX 0x1F

// ----------------------------------------------------------------------------
// 5. PCA9557 I/O expander (bit numbers on the expander, NOT ESP32 GPIOs)
// ----------------------------------------------------------------------------
#define BOARD_PCA_KEY1    1    // scroll wheel key 1 (manual: K1 -> IO1)
#define BOARD_PCA_KEY2    3    // scroll wheel key 2 (manual: K2 -> IO3)
#define BOARD_PCA_KEY3    2    // scroll wheel key 3 (manual: K3 -> IO2)
#define BOARD_PCA_HEADER  4    // IO4 -> expansion header P1 (10k pull)
#define BOARD_PCA_AUDIO_PWR 5  // IO5 -> Audio_PWR_EN: powers the codec/mic/amp
                               // section. Driven HIGH at boot. [VERIFY polarity]
// IO0, IO6, IO7: not identified on the schematic; left as inputs.

// PCA9557 registers
#define PCA9557_REG_INPUT     0x00
#define PCA9557_REG_OUTPUT    0x01
#define PCA9557_REG_POLARITY  0x02   // power-on value 0xF0 (IO4-7 inverted!)
#define PCA9557_REG_CONFIG    0x03   // 1 = input (power-on 0xFF)

// ----------------------------------------------------------------------------
// 6. Reserved / free pins on the debug header
// ----------------------------------------------------------------------------
#define BOARD_UART_TX    43    // TX0
#define BOARD_UART_RX    44    // RX0
#define BOARD_IO45       45    // strapping pin (flash voltage) - keep LOW at boot
#define BOARD_IO46       46    // strapping pin (boot mode)     - keep LOW at boot
#define BOARD_BOOT_BTN    0    // BOOT button (strapping; readable after boot)

// Do not use: GPIO19/20 (USB), GPIO26-32 (flash), GPIO33-37 (octal PSRAM).
