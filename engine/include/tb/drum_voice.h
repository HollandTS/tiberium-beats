// Tiberium Beats - synthesized drum voices and sample playback.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include "tb/dsp.h"

namespace tb {

enum class SoundType : int {
    Kick = 0,
    Snare = 1,
    Clap = 2,
    ClosedHat = 3,
    OpenHat = 4,
    LowTom = 5,
    HighTom = 6,
    Perc = 7,    // metallic FM hit ("FM Metal")
    Sample = 8,  // plays a loaded sample
    // From Riffinery:
    Boom = 9,     // 808 boom
    Ride = 10,
    Crash = 11,
    Rim = 12,     // rimshot
    Cowbell = 13,
    Anvil = 14,   // struck steel bar
    Zap = 15,     // laser zap
    Slam = 16,    // industrial slam
    Shaker = 17,
    Count = 18
};

// Sound settings for one row. All values are "friendly" 0..1 or musical units.
struct VoiceParams {
    SoundType type = SoundType::Kick;
    float tune = 0.0f;    // semitones, -24..+24
    float decay = 0.5f;   // 0..1 (short..long)
    float tone = 0.5f;    // 0..1 (dark..bright)
    float drive = 0.0f;   // 0..1 saturation
    float snap = 0.5f;    // 0..1: the attack's character (click, body, metal ratio...)
};

// A loaded mono or stereo sample. Owned by the engine; voices only read it.
struct SampleData {
    const float* left = nullptr;
    const float* right = nullptr;  // same as left for mono
    int64_t frames = 0;
    float sampleRate = 48000.0f;
};

// One sounding drum hit. Real-time safe: no allocation after construction.
class DrumVoice {
public:
    void setSampleRate(float sr) { sr_ = sr; }
    void trigger(const VoiceParams& p, float velocity, const SampleData* sample, uint32_t seed);
    // Starts a short fade-out (used when the same row hits again, or for choke).
    void release(float seconds = 0.005f);
    // Stops at once, with no fade (used when a sample is unloaded).
    void kill() { active_ = false; }
    bool active() const { return active_; }
    // Adds this voice into out (mono).
    void render(float* out, int frames);

private:
    float renderKick();
    float renderSnare();
    float renderClap();
    float renderHat();
    float renderTom();
    float renderPerc();
    float renderSample();
    float renderBoom();
    float renderRide();
    float renderCrash();
    float renderRim();
    float renderCowbell();
    float renderAnvil();
    float renderZap();
    float renderSlam();
    float renderShaker();

    float sr_ = 48000.0f;
    bool active_ = false;
    VoiceParams p_;
    float vel_ = 1.0f;
    Rng rng_;

    // generic state
    float t_ = 0;            // seconds since trigger
    float phase_ = 0, phase2_ = 0, phase3_ = 0;
    DecayEnv amp_, pitchEnv_, noiseEnv_, clickEnv_;
    Biquad f1_, f2_;
    BlepSquare sq_[6];
    float fade_ = 1.0f, fadeStep_ = 0.0f;
    bool fading_ = false;

    // kick / tom
    float baseFreq_ = 50, pitchDepth_ = 0;
    // clap
    int clapBurst_ = 0;
    float clapTimer_ = 0;
    // Riffinery voices
    DecayEnv env2_;
    float ratio_ = 1.414f, gap_ = 0.011f;
    float phaseB1_ = 0, phaseB2_ = 0;
    int attack_ = 1, count_ = 0;
    float partPhase_[5] = {}, partFreq_[5] = {}, partAmp_[5] = {};
    DecayEnv partEnv_[5];
    // sample
    const SampleData* sample_ = nullptr;
    double samplePos_ = 0, sampleInc_ = 1;
};

const char* soundTypeName(SoundType t);

}  // namespace tb
