// Board.h -- on-board chips of the Seengreat RGB Matrix HUB75 S3.
#pragma once
#include <Arduino.h>
#include <driver/i2s_std.h>
#include "board_pins.h"

namespace board {

// I2C bus, expander, power. Call first in setup(); prints an I2C scan.
void begin();

// Scroll wheel: bit0 = K1, bit1 = K2, bit2 = K3; set = pressed.
uint8_t readKeys();
extern uint32_t badKeyReads;  // wheel reads thrown away as corrupt (see readKeys)

// Speaker amplifier on/off (off between phrases so the mics hear the room).
void amp(bool on);

// Audio: powers and configures ES8311 (speaker) + ES7210 (mics) and opens
// one full-duplex I2S port. Returns false if a codec did not answer.
bool audioBegin(uint32_t sampleRate, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx);
extern volatile uint32_t txStarved, rxDropped;  // speaker DMA ran dry / mic DMA overflowed (counts)

// Raw I2C helpers (shared with the RTC driver).
bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t val);
bool i2cWriteBuf(uint8_t addr, uint8_t reg, const uint8_t *buf, size_t n);
bool i2cRead(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n);

}  // namespace board
