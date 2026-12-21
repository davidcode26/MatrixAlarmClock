#include "VoiceDetector.h"
#include <math.h>
#include <stdio.h>

namespace cc {

void VoiceDetector::begin(int sampleRate) {
  sr_ = sampleRate;
  frameLen_ = sampleRate / 50;  // 20 ms frames
  floor_ = 0;
  startWindow();
}

void VoiceDetector::setBand(float lowHz, float highHz) {
  band_ = lowHz > 0 && highHz > lowHz;
  if (!band_) return;
  auto design = [&](Bq &q, bool high, float f0, float Q) {
    float w = 6.2831853f * f0 / sr_, c = cosf(w), al = sinf(w) / (2 * Q), a0 = 1 + al;
    if (high) { q.b0 = (1 + c) / 2 / a0; q.b1 = -(1 + c) / a0; }
    else { q.b0 = (1 - c) / 2 / a0; q.b1 = (1 - c) / a0; }
    q.b2 = q.b0; q.a1 = -2 * c / a0; q.a2 = (1 - al) / a0; q.z1 = q.z2 = 0;
  };
  // 8th-order high-pass: the music sits just below this band
  design(bq_[0], true, lowHz, 0.5098f);
  design(bq_[1], true, lowHz, 0.6013f);
  design(bq_[2], true, lowHz, 0.8999f);
  design(bq_[3], true, lowHz, 2.5629f);
  design(bq_[4], false, highHz, 0.7071f);
  for (int k = 0; k < 5; k++) {
    mq_[k] = {bq_[k].b0, bq_[k].b1, bq_[k].b2, bq_[k].a1, bq_[k].a2, 0, 0};
  }
}

void VoiceDetector::startWindow() {
  frameFill_ = 0;
  sumSq_ = 0;
  zc_ = 0;
  voicedMs_ = 0;
  hist_ = 0;
  elapsedMs_ = 0;
  level_ = 0;
  triggered_ = false;
  voicedNow_ = false;
  // the noise floor is kept between windows: it describes the room
}

bool VoiceDetector::feed(const int16_t *s, int n) { return feed(s, nullptr, nullptr, n); }
bool VoiceDetector::feed(const int16_t *s, const int16_t *mic, int n) { return feed(s, mic, nullptr, n); }

bool VoiceDetector::feed(const int16_t *s, const int16_t *mic, const int16_t *ref, int n) {
  for (int i = 0; i < n; i++) {
    float x = s[i];
    float y;
    if (band_) {
      y = x;
      for (Bq &q : bq_) {
        float o = q.b0 * y + q.z1;
        q.z1 = q.b1 * y - q.a1 * o + q.z2;
        q.z2 = q.b2 * y - q.a2 * o;
        y = o;
      }
      if (mic) {
        float m = mic[i];
        for (Bq2 &q : mq_) {
          float o = q.b0 * m + q.z1;
          q.z1 = q.b1 * m - q.a1 * o + q.z2;
          q.z2 = q.b2 * m - q.a2 * o;
          m = o;
        }
        micSq_ += m * m;
      }
      if (ref) refSq_ += (float)ref[i] * ref[i];
    } else {
      // band-limit to roughly 100 Hz - 3.5 kHz (one-pole high-pass and low-pass)
      hp_ = 0.96f * (hp_ + x - prev_);
      prev_ = x;
      lpState_ += 0.6f * (hp_ - lpState_);
      y = lpState_;
    }
    sumSq_ += y * y;
    if ((y >= 0) != (lastY_ >= 0)) zc_++;
    lastY_ = y;

    if (++frameFill_ < frameLen_) continue;
    float rms = sqrtf(sumSq_ / frameLen_);
    float micRms = sqrtf(micSq_ / frameLen_);
    refRms_ = ref ? sqrtf(refSq_ / frameLen_) : -1;
    micSq_ = refSq_ = 0;
    frameDone(rms, micRms, mic != nullptr && band_);
  }
  return triggered_;
}

bool VoiceDetector::frameDone(float rms, float micRms, bool echoMode) {
  const float frameMs = 1000.0f * frameLen_ / sr_;
  float zcr = zc_ / (float)frameLen_;
  frameFill_ = 0;
  sumSq_ = 0;
  zc_ = 0;
  elapsedMs_ += frameMs;

  if (floor_ <= 0) floor_ = rms;
  // During the first ignoreMs nothing can count as a voice, but the floors and
  // the music baselines keep learning, so they are settled when listening
  // starts. (They used to start learning only then, from a single frame: a
  // quiet moment at that instant gave a tiny baseline, and ordinary leftover
  // echo looked like a voice for the next second or two - the false stop
  // early in slow songs like Auld Lang Syne.)
  const bool learning = elapsedMs_ <= ignoreMs;

  // A voice must always stand out from the cleaned signal's own quiet floor.
  float thresh = fmaxf(floor_ * snrRatio, minRms);
  bool shape = zcr > minZcr && zcr < maxZcr;  // speech, not hiss/clicks
  bool loud = rms > thresh;
  bool voiced;
  float lv;  // meter: 0.5 = at the trigger point

  if (!echoMode) {
    voiced = loud && shape && !learning;
    lv = 0.5f * (rms - floor_) / (thresh - floor_ + 1e-3f);  // 0 at the room's floor, 0.5 at the trigger point
  } else {
    // Is the music putting sound into the speech band right now? If not - a rest, the end of
    // a phrase, the room just ringing down - there is nothing to compare
    // against the music, and the plain "stands out from the floor" test is
    // the right one. Ratios against a near-silent music signal blow up and
    // were what made the meter climb in silence.
    // The echo that was cancelled is roughly what the mic heard minus what is
    // left (a voice shows up in both, so it doesn't count as music).
    float echoSq = micRms * micRms - rms * rms;
    float echoRms = echoSq > 0 ? sqrtf(echoSq) : 0;
    bool musicInBand = echoRms > 2.0f * floor_ + minRms;
    float refNow = refRms_ > 0 ? refRms_ : 0;
    refEnv_ = refNow > refEnv_ * 0.93f ? refNow : refEnv_ * 0.93f;
    bool ringing = refNow < 0.35f * refEnv_ && refEnv_ > 20 * minRms;  // music just dropped away
    if (!musicInBand && !ringing) {
      voiced = loud && shape && !learning;
      lv = 0.5f * (rms - floor_) / (thresh - floor_ + 1e-3f);  // 0 at the room's floor, 0.5 at the trigger point
    } else {
      // Over music: the cleaned signal must also jump relative to the raw mic
      // (leftover echo moves with the music, a voice doesn't) and relative to
      // the music being played.
      float r = rms / (micRms + 1.0f);
      float leak = rms / (refEnv_ + 20.0f * minRms);
      if (ratioBase_ < 0) ratioBase_ = r;
      if (leakBase_ < 0) leakBase_ = leak;
      lastRatioX_ = r / ratioBase_;
      lastLeakX_ = leak / leakBase_;
      bool ratioHit = r > ratioK * ratioBase_;
      bool refHit = refRms_ < 0 || leak > refK * leakBase_;
      voiced = loud && ratioHit && refHit && shape && !ringing && !learning;
      float a = (r / ratioBase_ - 1.0f) / (ratioK - 1.0f);
      if (refRms_ >= 0) {
        float b2 = (leak / leakBase_ - 1.0f) / (refK - 1.0f);
        a = a < b2 ? a : b2;
      }
      float c = rms / thresh;
      if (c < a) a = c;
      lv = (a < 0 ? 0 : a) * 0.5f;
      // learn the usual ratios while music plays and nobody talks
      // (each baseline settles near the 30th percentile of its recent values:
      // a step down of 5% when below it, up 2% when above)
      if (!voiced && !ringing) {
        ratioBase_ *= r < ratioBase_ ? 0.95f : 1.02f;
        leakBase_ *= leak < leakBase_ ? 0.95f : 1.02f;
      }
    }
  }
#ifdef VAD_DEBUG
  if (echoMode) printf("%.2f rms %.0f mic %.0f floor %.0f ref %.0f env %.0f rb %.3f lb %.4f r %.3f lk %.4f zcr %.2f %s\n", elapsedMs_ / 1000, rms, micRms, floor_, refRms_, refEnv_, ratioBase_, leakBase_, rms / (micRms + 1), rms / (refEnv_ + 20 * minRms), zcr, voiced ? "V" : "");
#endif
  voicedNow_ = voiced;
  if (learning) lv = 0;

  // Noise floors: follow quiet frames quickly, loud frames only very slowly.
  if (!voiced) {
    floor_ = rms < floor_ ? 0.8f * floor_ + 0.2f * rms : floor_ * 1.01f + 0.5f;
    if (echoMode) {
      if (micFloor_ <= 0) micFloor_ = micRms;
      micFloor_ = micRms < micFloor_ ? 0.8f * micFloor_ + 0.2f * micRms : micFloor_ * 1.002f + 0.1f;
    }
  }

  // Talking is bursty (syllables, gaps between words), so count the voiced
  // frames within the last second rather than needing them in a row.
  hist_ = (hist_ << 1) | (voiced ? 1ULL : 0ULL);
  voicedMs_ = __builtin_popcountll(hist_ & ((1ULL << 50) - 1)) * frameMs;

  if (lv < 0) lv = 0;
  level_ = 0.7f * level_ + 0.3f * (lv > 1 ? 1 : lv);
  if (voicedMs_ >= voiceMsToTrigger) triggered_ = true;
  return triggered_;
}

}  // namespace cc
