// gif_writer.h -- minimal animated GIF encoder (LZW, fixed 256-colour palette).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

class GifWriter {
 public:
  bool begin(const char *path, int w, int h, int delayCs) {
    f_ = fopen(path, "wb");
    if (!f_) return false;
    w_ = w; h_ = h; delay_ = delayCs;
    buildPalette();
    fwrite("GIF89a", 1, 6, f_);
    u16(w); u16(h);
    put(0xF7); put(0); put(0);                 // global colour table, 256 entries
    for (int i = 0; i < 256; i++) { put(pal_[i][0]); put(pal_[i][1]); put(pal_[i][2]); }
    // loop forever
    const uint8_t loop[] = {0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 0x03, 0x01, 0, 0, 0};
    fwrite(loop, 1, sizeof(loop), f_);
    return true;
  }

  // rgb: w*h*3 bytes
  void frame(const std::vector<uint8_t> &rgb) {
    std::vector<uint8_t> idx((size_t)w_ * h_);
    for (size_t i = 0; i < idx.size(); i++) idx[i] = nearest(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    const uint8_t gce[] = {0x21, 0xF9, 0x04, 0x00, (uint8_t)(delay_ & 0xFF), (uint8_t)(delay_ >> 8), 0x00, 0x00};
    fwrite(gce, 1, sizeof(gce), f_);
    put(0x2C); u16(0); u16(0); u16(w_); u16(h_); put(0);
    put(8);  // LZW minimum code size
    lzw(idx);
    put(0);  // block terminator
  }

  void end() {
    if (!f_) return;
    put(0x3B);
    fclose(f_);
    f_ = nullptr;
  }

 private:
  FILE *f_ = nullptr;
  int w_ = 0, h_ = 0, delay_ = 7;
  uint8_t pal_[256][3];

  void put(uint8_t b) { fputc(b, f_); }
  void u16(int v) { put(v & 0xFF); put((v >> 8) & 0xFF); }

  // 6x6x6 colour cube (216) + 40 greys.
  void buildPalette() {
    int n = 0;
    for (int r = 0; r < 6; r++)
      for (int g = 0; g < 6; g++)
        for (int b = 0; b < 6; b++) { pal_[n][0] = r * 51; pal_[n][1] = g * 51; pal_[n][2] = b * 51; n++; }
    for (int i = 0; i < 40; i++) { uint8_t v = (uint8_t)(i * 255 / 39); pal_[n][0] = pal_[n][1] = pal_[n][2] = v; n++; }
  }

  uint8_t nearest(int r, int g, int b) {
    int ri = (r + 25) / 51, gi = (g + 25) / 51, bi = (b + 25) / 51;
    int cube = ri * 36 + gi * 6 + bi;
    int cr = ri * 51, cg = gi * 51, cb = bi * 51;
    int ec = (r - cr) * (r - cr) + (g - cg) * (g - cg) + (b - cb) * (b - cb);
    int grey = (r + g + b) / 3;
    int gi2 = (grey * 39 + 127) / 255;
    int gv = gi2 * 255 / 39;
    int eg = (r - gv) * (r - gv) + (g - gv) * (g - gv) + (b - gv) * (b - gv);
    return eg < ec ? (uint8_t)(216 + gi2) : (uint8_t)cube;
  }

  // ---- LZW with variable code size, written in 255-byte sub-blocks
  std::vector<uint8_t> block_;
  uint32_t bitBuf_ = 0;
  int bitCount_ = 0;

  void emitByte(uint8_t b) {
    block_.push_back(b);
    if (block_.size() == 255) flushBlock();
  }
  void flushBlock() {
    if (block_.empty()) return;
    put((uint8_t)block_.size());
    fwrite(block_.data(), 1, block_.size(), f_);
    block_.clear();
  }
  void emitCode(int code, int size) {
    bitBuf_ |= (uint32_t)code << bitCount_;
    bitCount_ += size;
    while (bitCount_ >= 8) { emitByte(bitBuf_ & 0xFF); bitBuf_ >>= 8; bitCount_ -= 8; }
  }

  void lzw(const std::vector<uint8_t> &data) {
    const int clear = 256, eoi = 257;
    std::vector<int16_t> dict(4096 * 256);
    auto reset = [&]() { std::fill(dict.begin(), dict.end(), (int16_t)-1); };
    reset();
    int size = 9, next = 258;
    bitBuf_ = 0; bitCount_ = 0;
    emitCode(clear, size);
    int prefix = data[0];
    for (size_t i = 1; i < data.size(); i++) {
      uint8_t c = data[i];
      int16_t &slot = dict[prefix * 256 + c];
      if (slot >= 0) { prefix = slot; continue; }
      emitCode(prefix, size);
      if (next < 4096) {
        slot = (int16_t)next++;
        if (next > (1 << size) && size < 12) size++;
      } else {
        emitCode(clear, size);
        reset();
        size = 9;
        next = 258;
      }
      prefix = c;
    }
    emitCode(prefix, size);
    emitCode(eoi, size);
    if (bitCount_ > 0) emitByte(bitBuf_ & 0xFF);
    bitBuf_ = 0; bitCount_ = 0;
    flushBlock();
  }
};
