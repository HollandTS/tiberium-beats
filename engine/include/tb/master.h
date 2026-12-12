// Tiberium Beats - master chain: low cut, air EQ, glue compressor,
// mono bass, true-peak limiter.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <vector>
#include "tb/dsp.h"

namespace tb {

// 4x oversampling interpolator, used to find peaks between samples
// ("true peak", as in ITU-R BS.1770).
class TruePeakDetector {
public:
    static constexpr int kTaps = 12;   // taps per phase
    static constexpr int kLatency = kTaps / 2;
    TruePeakDetector();
    void reset();
    // Feed one sample; returns the largest absolute value of the original
    // sample kLatency frames ago and the 3 points between it and the next one.
    float process(float x);

private:
    std::array<std::array<float, kTaps>, 4> coef_{};
    std::array<float, kTaps * 2> hist_{};
    int pos_ = 0;
};

struct MasterSettings {
    float inputGainDb = 4.0f;   // gain into the chain (export adjusts it to hit the loudness target)
    float lowCutHz = 25.0f;
    float airDb = 1.0f;          // gentle high shelf at 10 kHz
    float glueAmount = 0.5f;     // 0 = off, 1 = strong
    float monoBassHz = 120.0f;   // 0 = off
    float clipAmount = 0.5f;     // soft clipper before the limiter, 0 = off
    float ceilingDb = -1.0f;     // true-peak ceiling
};

class MasterChain {
public:
    void prepare(float sampleRate);
    void setSettings(const MasterSettings& s);
    const MasterSettings& settings() const { return s_; }
    void reset();
    // Processes in place. Latency is latencyFrames().
    void process(float* left, float* right, int frames);
    int latencyFrames() const { return delay_; }
    float lastGainReductionDb() const { return lastGrDb_; }

private:
    float limiterGain(float peak);

    float sr_ = 48000.0f;
    MasterSettings s_;
    float inGain_ = 1.0f, ceiling_ = 0.891f, detectCeiling_ = 0.88f;

    Biquad lowCutL_[2], lowCutR_[2];
    Biquad airL_, airR_;
    Biquad sideHp_[2];

    // compressor
    float compEnv_ = 0.0f, compAtt_ = 0.0f, compRel_ = 0.0f;
    float compThreshDb_ = -16.0f, compRatio_ = 2.0f, compMakeup_ = 1.0f;

    // soft clipper
    float clipKnee_ = 0.6f, clipTop_ = 1.0f;
    float clip(float x) const;

    // limiter
    TruePeakDetector tpL_, tpR_;
    int look_ = 96;   // hold / average length
    int delay_ = 0;   // audio delay = look_ + detector latency
    std::vector<float> dl_, dr_;  // audio delay lines
    std::vector<float> reqRing_;  // required gain history (look_+1)
    std::vector<float> holdRing_; // hold history for moving average (look_)
    int dPos_ = 0, reqPos_ = 0, holdPos_ = 0;
    double holdSum_ = 0.0;
    float release_ = 0.0f, relState_ = 1.0f;
    float lastGrDb_ = 0.0f;
};

// Integrated loudness (LUFS, BS.1770-4 gating) and true peak of a
// finished stereo buffer. Not real-time; used for export and tests.
struct LoudnessResult {
    double integratedLufs = -70.0;
    double truePeakDb = -100.0;
    double samplePeakDb = -100.0;
};
LoudnessResult measureLoudness(const float* left, const float* right, long frames, float sampleRate);

}  // namespace tb
