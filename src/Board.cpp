#include "Board.h"
#include <Wire.h>

namespace board {

namespace {
uint8_t pcaAddr = 0;
uint8_t pcaOut = 0;       // output register shadow
uint8_t pcaConfig = 0xFF; // 1 = input

#define PCA_REG_INPUT 0x00
#define PCA_REG_OUTPUT 0x01
#define PCA_REG_POLARITY 0x02
#define PCA_REG_CONFIG 0x03

bool present(uint8_t a) {
  Wire.beginTransmission(a);
  return Wire.endTransmission() == 0;
}

// The ES8311 answers its chip-ID registers 0xFD/0xFE with 0x83/0x11. The
// PCA9557 only decodes the low two register bits, so it answers differently.
bool isES8311(uint8_t a) {
  uint8_t id[2];
  return i2cRead(a, 0xFD, &id[0], 1) && i2cRead(a, 0xFE, &id[1], 1) && id[0] == 0x83 && id[1] == 0x11;
}

void pcaPinOutput(int bit, bool high) {
  if (!pcaAddr) return;
  if (high) pcaOut |= (1 << bit); else pcaOut &= ~(1 << bit);
  i2cWrite(pcaAddr, PCA_REG_OUTPUT, pcaOut);
  pcaConfig &= ~(1 << bit);
  i2cWrite(pcaAddr, PCA_REG_CONFIG, pcaConfig);
}

// ------------------------------------------------------------------ ES8311
// Speaker DAC, I2S slave, MCLK = 256 x fs from the ESP32, 16-bit Philips I2S.
bool es8311Init() {
  const uint8_t a = BOARD_ADDR_ES8311;
  if (!present(a)) return false;
  i2cWrite(a, 0x00, 0x1F);  // reset
  delay(20);
  i2cWrite(a, 0x00, 0x00);
  i2cWrite(a, 0x45, 0x00);
  // clocks: MCLK from pin, pre-div 1, x1, ADC/DAC div 1, OSR 0x10,
  // BCLK = MCLK/8, LRCK = MCLK/256
  i2cWrite(a, 0x01, 0x3F);
  i2cWrite(a, 0x02, 0x00);
  i2cWrite(a, 0x03, 0x10);
  i2cWrite(a, 0x04, 0x10);
  i2cWrite(a, 0x05, 0x00);
  i2cWrite(a, 0x06, 0x07);
  i2cWrite(a, 0x07, 0x00);
  i2cWrite(a, 0x08, 0xFF);
  // serial port: 16-bit I2S in and out
  i2cWrite(a, 0x09, 0x0C);
  i2cWrite(a, 0x0A, 0x0C);
  // analog + DAC power-up
  i2cWrite(a, 0x0B, 0x00);
  i2cWrite(a, 0x0C, 0x00);
  i2cWrite(a, 0x10, 0x1F);
  i2cWrite(a, 0x11, 0x7F);
  i2cWrite(a, 0x00, 0x80);  // power on, slave mode
  i2cWrite(a, 0x0D, 0x01);
  i2cWrite(a, 0x0E, 0x02);
  i2cWrite(a, 0x12, 0x00);
  i2cWrite(a, 0x13, 0x10);
  i2cWrite(a, 0x1C, 0x6A);
  i2cWrite(a, 0x37, 0x08);  // bypass DAC EQ
  i2cWrite(a, 0x32, 0xBF);  // DAC volume 0 dB (the melody sets loudness)
  i2cWrite(a, 0x31, 0x00);  // unmute
  return true;
}

// ------------------------------------------------------------------ ES7210
// 4-channel mic ADC, I2S slave. MIC1 -> left, MIC2 -> right, 16-bit I2S,
// MCLK 4.096 MHz / fs 16 kHz (ratio 256). Gain ~30 dB.
bool es7210Init() {
  const uint8_t a = BOARD_ADDR_ES7210;
  if (!present(a)) return false;
  i2cWrite(a, 0x00, 0xFF);  // reset
  i2cWrite(a, 0x00, 0x41);
  i2cWrite(a, 0x01, 0x3F);  // clocks off while configuring
  i2cWrite(a, 0x09, 0x30);  // power-up timing
  i2cWrite(a, 0x0A, 0x30);
  i2cWrite(a, 0x23, 0x2A);  // high-pass filters
  i2cWrite(a, 0x22, 0x0A);
  i2cWrite(a, 0x21, 0x2A);
  i2cWrite(a, 0x20, 0x0A);
  uint8_t mode = 0;
  i2cRead(a, 0x08, &mode, 1);
  i2cWrite(a, 0x08, mode & ~0x01);  // slave mode
  i2cWrite(a, 0x40, 0x43);  // analog: VMID, reference
  i2cWrite(a, 0x41, 0x70);  // MIC1/2 bias 2.87 V
  i2cWrite(a, 0x42, 0x70);  // MIC3/4 bias
  i2cWrite(a, 0x07, 0x20);  // OSR
  i2cWrite(a, 0x02, 0xC1);  // ADC div 1, doubler, DLL
  i2cWrite(a, 0x04, 0x01);  // LRCK divider high  (MCLK / 256)
  i2cWrite(a, 0x05, 0x00);  // LRCK divider low
  i2cWrite(a, 0x11, 0x60);  // 16-bit, I2S format
  i2cWrite(a, 0x12, 0x00);  // no TDM
  i2cWrite(a, 0x43, 0x1A);  // MIC1 on, gain 30 dB
  i2cWrite(a, 0x44, 0x1A);  // MIC2 on, gain 30 dB
  i2cWrite(a, 0x45, 0x00);  // MIC3 off
  i2cWrite(a, 0x46, 0x00);  // MIC4 off
  i2cWrite(a, 0x47, 0x08);  // MIC1..4 low-power settings
  i2cWrite(a, 0x48, 0x08);
  i2cWrite(a, 0x49, 0x08);
  i2cWrite(a, 0x4A, 0x08);
  i2cWrite(a, 0x4B, 0x00);  // MIC1/2 powered
  i2cWrite(a, 0x4C, 0xFF);  // MIC3/4 powered down
  i2cWrite(a, 0x06, 0x00);  // power on
  i2cWrite(a, 0x01, 0x00);  // all clocks on
  return true;
}
}  // namespace

bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t val) { return i2cWriteBuf(addr, reg, &val, 1); }

bool i2cWriteBuf(uint8_t addr, uint8_t reg, const uint8_t *buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(buf, n);
  return Wire.endTransmission() == 0;
}

bool i2cRead(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

void begin() {
  Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL, BOARD_I2C_FREQ);

  Serial.println("[I2C] scan:");
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (!present(a)) continue;
    const char *what = "?";
    if (a >= BOARD_ADDR_PCA9557_MIN && a <= BOARD_ADDR_PCA9557_MAX) {
      if (isES8311(a)) what = "ES8311 speaker codec";
      else { what = "PCA9557 expander"; if (!pcaAddr) pcaAddr = a; }
    } else if (a == BOARD_ADDR_ES7210) what = "ES7210 mic ADC";
    else if (a == BOARD_ADDR_PCF85063) what = "PCF85063 RTC";
    Serial.printf("[I2C]   0x%02X  %s\n", a, what);
  }

  if (pcaAddr) {
    i2cWrite(pcaAddr, PCA_REG_POLARITY, 0x00);  // undo power-on inversion of IO4-7
    i2cWrite(pcaAddr, PCA_REG_CONFIG, pcaConfig);
    pcaPinOutput(BOARD_PCA_AUDIO_PWR, true);    // power the audio section
  } else {
    Serial.println("[I2C]   PCA9557 not found: no wheel keys, audio power not switched");
  }
  pinMode(BOARD_AMP_EN, OUTPUT);
  digitalWrite(BOARD_AMP_EN, LOW);
}

uint32_t badKeyReads = 0;

uint8_t readKeys() {
  if (!pcaAddr) return 0;
  uint8_t in = 0xFF;
  if (!i2cRead(pcaAddr, PCA_REG_INPUT, &in, 1)) { badKeyReads++; return 0; }
  // Sanity check: the input register also shows the level of the pins the
  // expander drives itself, and the audio power pin is always high once the
  // clock has started. A byte without it is a corrupted read, not a key.
  if (!((in >> BOARD_PCA_AUDIO_PWR) & 1)) { badKeyReads++; return 0; }
  in = ~in;  // keys pull the line low when pressed
  uint8_t k = ((in >> BOARD_PCA_KEY1) & 1) | (((in >> BOARD_PCA_KEY2) & 1) << 1) | (((in >> BOARD_PCA_KEY3) & 1) << 2);
  if (k == 7) { badKeyReads++; return 0; }  // all three at once: the wheel can't do that
  return k;
}

void amp(bool on) { digitalWrite(BOARD_AMP_EN, on ? HIGH : LOW); }

volatile uint32_t txStarved = 0, rxDropped = 0;

bool audioBegin(uint32_t sampleRate, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx) {
  delay(30);  // let Audio_PWR_EN settle

  // Start the I2S clocks first: both codecs run from MCLK.
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6;
  cc.dma_frame_num = 256;
  cc.auto_clear = true;
  if (i2s_new_channel(&cc, tx, rx) != ESP_OK) return false;
  i2s_std_config_t sc = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sampleRate),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = (gpio_num_t)BOARD_I2S_MCLK,
      .bclk = (gpio_num_t)BOARD_I2S_BCLK,
      .ws = (gpio_num_t)BOARD_I2S_WS,
      .dout = (gpio_num_t)BOARD_I2S_DOUT,
      .din = (gpio_num_t)BOARD_I2S_DIN,
      .invert_flags = {false, false, false},
    },
  };
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  i2s_channel_init_std_mode(*tx, &sc);
  i2s_channel_init_std_mode(*rx, &sc);
  // count the times the speaker's DMA ran out of samples (it then plays
  // silence) and the mic's DMA had nowhere to put them (they're dropped)
  i2s_event_callbacks_t tcb = {};
  tcb.on_send_q_ovf = [](i2s_chan_handle_t, i2s_event_data_t *, void *) -> bool { txStarved = txStarved + 1; return false; };
  i2s_channel_register_event_callback(*tx, &tcb, nullptr);
  i2s_event_callbacks_t rcb = {};
  rcb.on_recv_q_ovf = [](i2s_chan_handle_t, i2s_event_data_t *, void *) -> bool { rxDropped = rxDropped + 1; return false; };
  i2s_channel_register_event_callback(*rx, &rcb, nullptr);
  i2s_channel_enable(*tx);
  i2s_channel_enable(*rx);
  delay(10);

  bool spk = es8311Init();
  bool mic = es7210Init();
  Serial.printf("[Audio] speaker codec %s, mic ADC %s\n", spk ? "ok" : "MISSING", mic ? "ok" : "MISSING");
  return spk && mic;
}

}  // namespace board
