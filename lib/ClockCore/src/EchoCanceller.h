// EchoCanceller.h -- removes the clock's own music from the microphone.
//
// The speaker and microphones are a few centimetres apart, so while the
// ambient alarm plays, the mics mostly hear the music. This subtracts it:
//
//  1. Bulk delay: every second, the music sent to the speaker is
//     cross-correlated with what the mics heard (both decimated to 2 kHz) to
//     find how long the trip through the I2S buffers, codecs, speaker and air
//     takes. It uses GCC-PHAT (a "whitened" correlation done with FFTs), which
//     gives one sharp peak even for slow, tonal music where a plain
//     correlation has many look-alike peaks. The work is spread over a few
//     calls so no single audio block gets slow, and a new delay is only
//     accepted after it is measured the same way several times.
//  2. Fine echo shape: an NLMS adaptive filter (256 taps = 32 ms at 8 kHz)
//     starting at that delay learns the speaker-to-mic response and
//     subtracts its prediction from the mic signal. It is all integer math:
//     the prediction is a 16-bit dot product (on the ESP32-S3, Espressif's
//     esp-dsp routine using the MAC16 multiply-accumulate unit in a
//     zero-overhead loop), and the weights are updated in 32-bit integers so
//     small corrections aren't rounded away. The simulator does the same
//     integer arithmetic in plain C.
//
// Adaptation should be paused while someone talks (setAdapt(false)), or the
// filter starts cancelling the voice too. The ambient music is also kept
// below ~1 kHz, so whatever echo is left over is mostly outside the speech
// band the voice detector listens to.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cc {

class EchoCanceller {
 public:
  // Big buffers come from `alloc` (PSRAM on the clock); false if out of memory.
  bool begin(int sampleRate, void *(*alloc)(size_t), int taps = 256, int maxDelayMs = 250);
  void reset();
  // ref: the samples sent to the speaker in the same sample slots as `mic`.
  // out may equal mic.
  void process(const int16_t *ref, const int16_t *mic, int16_t *out, int n);
  // Split version: refS/micS (full band) time the delay; ref/mic (e.g. just
  // the speech band) are what the filter cancels. Cancelling only the speech
  // band puts all of the filter's effort where the voice detector listens,
  // instead of on the much louder bass of the music.
  void process(const int16_t *refS, const int16_t *micS, const int16_t *ref, const int16_t *mic, int16_t *out, int n);
  void setAdapt(bool on) { adapt_ = on; }

  int delaySamples() const { return found_; }      // measured speaker-to-mic delay, -1 until found
  int bestLagSamples() const { return bestLag_; }  // the latest search's best guess, accepted or not
  float correlation() const { return peakCorr_; }  // strength of the last delay match, 0..1
  float erleDb() const;                            // how much echo is being removed
  // Time since the filter was last cleared (start, a new delay, or the
  // divergence guard). Right after a clear the "cleaned" signal is the raw
  // mic, echo and all, so nothing should listen to it until it has settled.
  float msSinceClear() const { return sinceClear_ * 1000.0f / sr_; }
  // Ready to listen through: the delay is known, the filter has run for
  // settleMs since its last clear and got to removing readyErleDb of echo.
  // Once ready it stays ready until the filter is cleared again - a voice
  // in the room makes the echo-removed figure dip, and that must not switch
  // the listening off just as someone talks.
  bool ready() const { return ready_; }
  float settleMs = 1500, readyErleDb = 10;

  float mu = 0.5f;  // NLMS step size (taps must be a multiple of 8)

 private:
  int sr_ = 16000, taps_ = 256;
  bool adapt_ = true;
  // reference history
  int16_t *ring_ = nullptr;
  int ringMask_ = 0;
  uint32_t n_ = 0;
  int bulk_ = 0;
  // filter, fixed point: weights in Q14 (16384 = 1.0) for the dot product
  int16_t *w_ = nullptr, *x_ = nullptr;  // x_ holds each sample twice so a window is contiguous
  int32_t *w32_ = nullptr;               // the same weights in Q30, for precise updates
  int xPos_ = 0;
  int64_t xPow_ = 0;
  uint32_t dither_ = 12345;                                       // sum of x^2 over the window
  float pMic_ = 0, pErr_ = 0;
  // delay search (decimated by 4: 2 kHz at the clock's 8 kHz; FFT size 2 * kWin)
  static const int kDec = 4, kWin = 2048, kFft = 4096;
  float *dRef_ = nullptr, *dMic_ = nullptr;   // filling (kWin each)
  float *fa_ = nullptr, *fb_ = nullptr;        // FFT work, complex interleaved (2 * kFft each)
  float *acc_ = nullptr;                       // running average of the whitened cross-spectrum
  int bestLag_ = -1;
  uint32_t windowsSince_ = 0;
  float *tw_ = nullptr;                        // twiddles (kFft)
  int dFill_ = 0, decCount_ = 0, stage_ = -1;
  float accRef_ = 0, accMic_ = 0;
  int maxLag_ = 500;
  int candidate_ = -1, agree_ = 0, found_ = -1;
  int warm_ = 0;                               // samples since the filter was cleared
  uint32_t sinceClear_ = 0;                     // same, but not capped (see msSinceClear)
  bool ready_ = false;
  float peakCorr_ = 0;
  void fft(float *a, bool inverse);
  void searchStep();
};

// Halves the sample rate (16 kHz -> 8 kHz) with a 4th-order low-pass at
// 3.4 kHz first. The echo canceller and voice detector run at 8 kHz on the
// clock: everything they need (music below 1 kHz, speech band 1.2-3.5 kHz)
// fits, and it is four times less work than at 16 kHz.
class HalfRate {
 public:
  HalfRate();
  // n input samples -> n/2 output samples (n even)
  void process(const int16_t *in, int16_t *out, int n);
 private:
  float b0_[2], b1_[2], b2_[2], a1_[2], a2_[2], z1_[2] = {0, 0}, z2_[2] = {0, 0};
};

// 4th-order Butterworth high-pass for int16 blocks.
class HighPass4 {
 public:
  HighPass4(float sampleRate, float hz);
  void process(const int16_t *in, int16_t *out, int n);
 private:
  float b0_[2], b1_[2], b2_[2], a1_[2], a2_[2], z1_[2] = {0, 0}, z2_[2] = {0, 0};
};

}  // namespace cc
