#include "VoiceDetector.h"
#include <math.h>

namespace cc {

void VoiceDetector::begin(int sampleRate) {
  sr_ = sampleRate;
  frameLen_ = sampleRate / 50;  // 20 ms frames
  floor_ = 0;
  startWindow();
}

void VoiceDetector::startWindow() {
  frameFill_ = 0;
  sumSq_ = 0;
  zc_ = 0;
  voicedMs_ = 0;
  elapsedMs_ = 0;
  level_ = 0;
  triggered_ = false;
  // the noise floor is kept between windows: it describes the room
}

bool VoiceDetector::feed(const int16_t *s, int n) {
  const float frameMs = 1000.0f * frameLen_ / sr_;
  for (int i = 0; i < n; i++) {
    float x = s[i];
    // band-limit to roughly 100 Hz - 3.5 kHz (one-pole high-pass and low-pass)
    hp_ = 0.96f * (hp_ + x - prev_);
    prev_ = x;
    lpState_ += 0.6f * (hp_ - lpState_);
    float y = lpState_;
    sumSq_ += (double)y * y;
    if ((y >= 0) != (lastY_ >= 0)) zc_++;
    lastY_ = y;

    if (++frameFill_ < frameLen_) continue;

    float rms = sqrtf((float)(sumSq_ / frameLen_));
    float zcr = zc_ / (float)frameLen_;
    frameFill_ = 0;
    sumSq_ = 0;
    zc_ = 0;
    elapsedMs_ += frameMs;

    if (floor_ <= 0) floor_ = rms;
    if (elapsedMs_ <= ignoreMs) continue;

    float thresh = fmaxf(floor_ * snrRatio, minRms);
    bool voiced = rms > thresh && zcr > 0.01f && zcr < 0.30f;  // speech, not hiss/clicks

    // Noise floor: follows quiet frames quickly, loud frames only very slowly.
    if (!voiced) floor_ = rms < floor_ ? 0.8f * floor_ + 0.2f * rms : floor_ * 1.01f + 0.5f;

    if (voiced) voicedMs_ += frameMs;
    else voicedMs_ = fmaxf(0.0f, voicedMs_ - frameMs * 0.25f);  // short pauses between words are fine

    float lv = rms / (thresh * 2.0f);
    level_ = 0.7f * level_ + 0.3f * (lv > 1 ? 1 : lv);
    if (voicedMs_ >= voiceMsToTrigger) triggered_ = true;
  }
  return triggered_;
}

}  // namespace cc
