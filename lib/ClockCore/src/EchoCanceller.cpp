#include "EchoCanceller.h"
#include <math.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "dsps_dotprod.h"
#endif
#ifndef PHAT_TH
#define PHAT_TH 1e-4f
#endif

namespace cc {

// ---- the three vector operations of the fixed-point NLMS filter
namespace {
// y = sum(a[i] * b[i]) >> 14   (b in Q14)
inline int16_t dot16(const int16_t *a, const int16_t *b, int n) {
#ifdef ESP_PLATFORM
  int16_t y = 0;
  dsps_dotprod_s16_ae32(a, b, &y, n, 1);
  return y;
#else
  int64_t acc = 0;
  for (int i = 0; i < n; i++) acc += (int32_t)a[i] * b[i];
  acc >>= 14;
  return (int16_t)(acc > 32767 ? 32767 : (acc < -32768 ? -32768 : acc));
#endif
}
// 16-byte aligned allocation from a plain allocator (never freed)
int16_t *alignedI16(void *(*alloc)(size_t), int n) {
  uint8_t *p = (uint8_t *)alloc(sizeof(int16_t) * n + 16);
  if (!p) return nullptr;
  return (int16_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
}
}  // namespace

bool EchoCanceller::begin(int sampleRate, void *(*alloc)(size_t), int taps, int maxDelayMs) {
  sr_ = sampleRate;
  taps_ = taps;
  maxLag_ = sampleRate * maxDelayMs / 1000 / kDec;
  if (maxLag_ > kWin - 1) maxLag_ = kWin - 1;
  int need = maxLag_ * kDec + taps + 64, size = 1;
  while (size < need) size <<= 1;
  ringMask_ = size - 1;
  if (!ring_) ring_ = (int16_t *)alloc(sizeof(int16_t) * size);
  if (!w_) w_ = alignedI16(alloc, taps);
  if (!w32_) w32_ = (int32_t *)alloc(sizeof(int32_t) * taps);
  if (!x_) x_ = alignedI16(alloc, 2 * taps);
  if (!dRef_) dRef_ = (float *)alloc(sizeof(float) * kWin);
  if (!dMic_) dMic_ = (float *)alloc(sizeof(float) * kWin);
  if (!fa_) fa_ = (float *)alloc(sizeof(float) * 2 * kFft);
  if (!fb_) fb_ = (float *)alloc(sizeof(float) * 2 * kFft);
  if (!acc_) acc_ = (float *)alloc(sizeof(float) * 2 * kFft);
  if (!tw_) {
    tw_ = (float *)alloc(sizeof(float) * kFft);
    if (tw_)
      for (int k = 0; k < kFft / 2; k++) {
        tw_[2 * k] = cosf(6.2831853f * k / kFft);
        tw_[2 * k + 1] = -sinf(6.2831853f * k / kFft);
      }
  }
  if (!acc_ || !ring_ || !w_ || !w32_ || !x_ || !dRef_ || !dMic_ || !fa_ || !fb_ || !tw_) return false;
  reset();
  return true;
}

void EchoCanceller::reset() {
  memset(ring_, 0, sizeof(int16_t) * (ringMask_ + 1));
  memset(w_, 0, sizeof(int16_t) * taps_);
  memset(w32_, 0, sizeof(int32_t) * taps_);
  memset(x_, 0, sizeof(int16_t) * 2 * taps_);
  n_ = 0;
  bulk_ = 0;
  xPos_ = 0;
  xPow_ = 0;
  warm_ = 0;
  sinceClear_ = 0;
  ready_ = false;
  pMic_ = pErr_ = 0;
  dFill_ = decCount_ = 0;
  accRef_ = accMic_ = 0;
  stage_ = -1;
  memset(acc_, 0, sizeof(float) * 2 * kFft);
  bestLag_ = -1;
  windowsSince_ = 0;
  candidate_ = found_ = -1;
  agree_ = 0;
  peakCorr_ = 0;
}

float EchoCanceller::erleDb() const {
  if (pErr_ <= 1e-12f || pMic_ <= 1e-12f) return 0;
  return 10.0f * log10f(pMic_ / pErr_);
}

// In-place radix-2 complex FFT (interleaved re, im), size kFft.
void EchoCanceller::fft(float *a, bool inverse) {
  const int n = kFft;
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = a[2 * i]; a[2 * i] = a[2 * j]; a[2 * j] = t;
      t = a[2 * i + 1]; a[2 * i + 1] = a[2 * j + 1]; a[2 * j + 1] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    int step = n / len;
    for (int i = 0; i < n; i += len)
      for (int k = 0; k < len / 2; k++) {
        float wr = tw_[2 * k * step], wi = tw_[2 * k * step + 1];
        if (inverse) wi = -wi;
        float *u = &a[2 * (i + k)], *v = &a[2 * (i + k + len / 2)];
        float vr = v[0] * wr - v[1] * wi, vi = v[0] * wi + v[1] * wr;
        v[0] = u[0] - vr; v[1] = u[1] - vi;
        u[0] += vr; u[1] += vi;
      }
  }
}

// One stage of the GCC-PHAT delay search per call.
void EchoCanceller::searchStep() {
  if (stage_ < 0) return;
  if (stage_ == 0) {
    fft(fa_, false);  // reference
    stage_ = 1;
    return;
  }
  if (stage_ == 1) {
    fft(fb_, false);  // mic
    // cross-spectrum mic * conj(ref), whitened (PHAT) where the music has energy
    float maxMag = 0;
    for (int k = 0; k < kFft; k++) {
      float m = fa_[2 * k] * fa_[2 * k] + fa_[2 * k + 1] * fa_[2 * k + 1];
      if (m > maxMag) maxMag = m;
    }
    for (int k = 0; k < kFft; k++) {
      float ar = fa_[2 * k], ai = fa_[2 * k + 1], br = fb_[2 * k], bi = fb_[2 * k + 1];
      float rr = br * ar + bi * ai, ri = bi * ar - br * ai;
      float refMag = ar * ar + ai * ai;
      float mag2 = rr * rr + ri * ri;
      // PHAT weighting: keep only the phase, where the music has energy
      float g = (refMag > maxMag * PHAT_TH && mag2 > 0) ? 1.0f / sqrtf(mag2) : 0.0f;
      fb_[2 * k] = rr * g;
      fb_[2 * k + 1] = ri * g;
    }
    // average the whitened cross-spectrum over the last few seconds: one
    // second of slow music gives a weak peak, several agree on the true one
    for (int k = 0; k < 2 * kFft; k++) {
      acc_[k] = 0.7f * acc_[k] + fb_[k];
      fb_[k] = acc_[k];
    }
    stage_ = 2;
    return;
  }
  // stage 2: back to the time domain, find the peak
  stage_ = -1;
  fft(fb_, true);
  int best = 0;
  float bv = 0, sum = 0;
  for (int L = 0; L <= maxLag_; L++) {
    float v = fb_[2 * L];
    sum += fabsf(v);
    if (v > bv) { bv = v; best = L; }
  }
  float mean = sum / (maxLag_ + 1);
  peakCorr_ = bv > 0 ? 1.0f - mean / bv : 0;  // 1 = one clear peak
  bestLag_ = best * kDec;
  if (bv <= 0 || bv < 6.0f * mean) return;      // no clear peak (silence, or nothing playing)
  int d = best * kDec;
  if (candidate_ >= 0 && abs(d - candidate_) <= kDec) agree_++;
  else agree_ = 1;
  candidate_ = d;
  // accept a first delay after 2 matching measurements; change it only if
  // the filter is not cancelling well (slow tonal music can fool the search
  // now and then) and the new value has been measured 4 times running
  bool working = erleDb() > 12.0f;
  if (found_ < 0 ? agree_ >= 2 : (!working && abs(d - found_) > 2 * kDec && agree_ >= 4)) {
    found_ = d;
    int nb = d - 24;  // leave a little room before the main echo
    if (nb < 0) nb = 0;
    if (nb != bulk_) {
      bulk_ = nb;
      memset(w_, 0, sizeof(int16_t) * taps_);
      memset(w32_, 0, sizeof(int32_t) * taps_);
      memset(x_, 0, sizeof(int16_t) * 2 * taps_);
      xPow_ = 0;
      warm_ = 0;
      sinceClear_ = 0;
      ready_ = false;
      pErr_ = pMic_;  // nothing is being removed yet: the echo estimate starts again from 0 dB
    }
  }
}

void EchoCanceller::process(const int16_t *ref, const int16_t *mic, int16_t *out, int n) {
  process(ref, mic, ref, mic, out, n);
}

void EchoCanceller::process(const int16_t *refS, const int16_t *micS, const int16_t *ref, const int16_t *mic,
                            int16_t *out, int n) {
  const float inv = 1.0f / 32768.0f;
  for (int i = 0; i < n; i++) {
    ring_[n_ & ringMask_] = ref[i];
    float d = mic[i] * inv;

    // ---- delay search input (full band): average 4 samples -> 2 kHz (from 8 kHz)
    accRef_ += refS[i] * inv;
    accMic_ += micS[i] * inv;
    if (++decCount_ == kDec) {
      decCount_ = 0;
      dRef_[dFill_] = accRef_;
      dMic_[dFill_] = accMic_;
      accRef_ = accMic_ = 0;
      if (++dFill_ == kWin) {
        dFill_ = 0;
        // search every second until the delay is found, then only every
        // 8 s to confirm it (it's fixed by the hardware; saves CPU)
        bool due = found_ < 0 || (++windowsSince_ & 7) == 0;
        if (stage_ < 0 && due) {  // start a new search on this second of audio, zero-padded
          for (int k = 0; k < kFft; k++) {
            float hann = k < kWin ? 0.5f - 0.5f * cosf(6.2831853f * k / kWin) : 0;
            fa_[2 * k] = k < kWin ? dRef_[k] * hann : 0;
            fb_[2 * k] = k < kWin ? dMic_[k] * hann : 0;
            fa_[2 * k + 1] = fb_[2 * k + 1] = 0;
          }
          stage_ = 0;
        }
      }
    }

    // ---- NLMS echo filter, fixed point
    int16_t xin = ring_[(n_ - bulk_) & ringMask_];
    int16_t xold = x_[xPos_];
    xPow_ += (int32_t)xin * xin - (int32_t)xold * xold;
    if (xPow_ < 0) xPow_ = 0;
    x_[xPos_] = x_[xPos_ + taps_] = xin;
    const int16_t *xv = &x_[xPos_];  // xv[0] newest ... xv[taps-1] oldest
    int16_t y = dot16(xv, w_, taps_);
    int32_t e = (int32_t)mic[i] - y;
    if (e > 32767) e = 32767;
    if (e < -32768) e = -32768;
    if (warm_ < taps_) warm_++;     // wait for a full window after clearing
    else if (adapt_ && xPow_ > (int64_t)taps_ * 64) {
      // w += mu * e * x / |x|^2. The weights are kept in Q30 (32-bit) so
      // small corrections aren't lost to rounding; their top 16 bits (Q14)
      // are what the fast 16-bit dot product above uses.
      float cf = mu * (float)e * 1073741824.0f / (float)xPow_;
      if (cf > 65536.0f) cf = 65536.0f;
      if (cf < -65536.0f) cf = -65536.0f;
      int32_t c = (int32_t)lrintf(cf);
      if (c) {
        for (int k = 0; k < taps_; k++) {
          int32_t v = w32_[k] + xv[k] * c;
          w32_[k] = v;
          w_[k] = (int16_t)(v >> 16);
        }
      }
    }
    xPos_ = (xPos_ == 0) ? taps_ - 1 : xPos_ - 1;

    float ef = e * inv;
    pMic_ += 0.0005f * (d * d - pMic_);
    pErr_ += 0.0005f * (ef * ef - pErr_);
    out[i] = (int16_t)e;
    n_++;
    sinceClear_++;
  }
  // divergence guard: if the "cleaned" signal is much louder than the mic, start over
  if (pErr_ > 4 * pMic_ && pMic_ > 1e-8f) {
    memset(w_, 0, sizeof(int16_t) * taps_);
    memset(w32_, 0, sizeof(int32_t) * taps_);
    pErr_ = pMic_;
    sinceClear_ = 0;
    ready_ = false;
  }
  if (!ready_ && found_ >= 0 && msSinceClear() >= settleMs && erleDb() > readyErleDb) ready_ = true;
  searchStep();
}

HalfRate::HalfRate() {
  const float Q[2] = {0.5412f, 1.3066f};
  for (int k = 0; k < 2; k++) {
    float w = 6.2831853f * 3400.0f / 16000.0f, c = cosf(w), al = sinf(w) / (2 * Q[k]), a0 = 1 + al;
    b0_[k] = (1 - c) / 2 / a0; b1_[k] = (1 - c) / a0; b2_[k] = b0_[k];
    a1_[k] = -2 * c / a0; a2_[k] = (1 - al) / a0;
  }
}

void HalfRate::process(const int16_t *in, int16_t *out, int n) {
  for (int i = 0; i < n; i++) {
    float y = in[i];
    for (int k = 0; k < 2; k++) {
      float o = b0_[k] * y + z1_[k];
      z1_[k] = b1_[k] * y - a1_[k] * o + z2_[k];
      z2_[k] = b2_[k] * y - a2_[k] * o;
      y = o;
    }
    if (i & 1) out[i >> 1] = (int16_t)(y > 32767 ? 32767 : (y < -32768 ? -32768 : y));
  }
}

HighPass4::HighPass4(float sampleRate, float hz) {
  const float Q[2] = {0.5412f, 1.3066f};
  for (int k = 0; k < 2; k++) {
    float w = 6.2831853f * hz / sampleRate, c = cosf(w), al = sinf(w) / (2 * Q[k]), a0 = 1 + al;
    b0_[k] = (1 + c) / 2 / a0; b1_[k] = -(1 + c) / a0; b2_[k] = b0_[k];
    a1_[k] = -2 * c / a0; a2_[k] = (1 - al) / a0;
  }
}

void HighPass4::process(const int16_t *in, int16_t *out, int n) {
  for (int i = 0; i < n; i++) {
    float y = in[i];
    for (int k = 0; k < 2; k++) {
      float o = b0_[k] * y + z1_[k];
      z1_[k] = b1_[k] * y - a1_[k] * o + z2_[k];
      z2_[k] = b2_[k] * y - a2_[k] * o;
      y = o;
    }
    out[i] = (int16_t)(y > 32767 ? 32767 : (y < -32768 ? -32768 : y));
  }
}

}  // namespace cc
