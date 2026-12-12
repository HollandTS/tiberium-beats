// Tiberium Beats - synthesized drum voices and sample playback.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/drum_voice.h"

#include <cmath>

namespace tb {

namespace {
// Classic 808 hi-hat oscillator ratios (Hz at tune 0).
constexpr float kHatFreqs[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};

inline float semis(float s) { return std::pow(2.0f, s / 12.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
}  // namespace

const char* soundTypeName(SoundType t) {
    switch (t) {
        case SoundType::Kick: return "Kick";
        case SoundType::Snare: return "Snare";
        case SoundType::Clap: return "Clap";
        case SoundType::ClosedHat: return "Closed hat";
        case SoundType::OpenHat: return "Open hat";
        case SoundType::LowTom: return "Low tom";
        case SoundType::HighTom: return "High tom";
        case SoundType::Perc: return "Perc";
        case SoundType::Sample: return "Sample";
        default: return "?";
    }
}

void DrumVoice::trigger(const VoiceParams& p, float velocity, const SampleData* sample, uint32_t seed) {
    p_ = p;
    vel_ = clampf(velocity, 0.0f, 1.0f);
    rng_.seed(seed);
    active_ = true;
    fading_ = false;
    fade_ = 1.0f;
    t_ = 0;
    phase_ = phase2_ = phase3_ = 0;
    f1_.reset();
    f2_.reset();
    const float tuneMul = semis(clampf(p.tune, -24.0f, 24.0f));
    const float d = clampf(p.decay, 0.0f, 1.0f);
    const float tone = clampf(p.tone, 0.0f, 1.0f);

    switch (p.type) {
        case SoundType::Kick:
            baseFreq_ = 46.0f * tuneMul;
            pitchDepth_ = 3.5f;  // starts ~3.5 octaves higher... scaled below
            amp_.trigger(sr_, lerp(0.18f, 1.6f, d * d));
            pitchEnv_.trigger(sr_, lerp(0.03f, 0.12f, tone));
            clickEnv_.trigger(sr_, 0.006f);
            f1_.setLowpass(sr_, lerp(2500.0f, 9000.0f, tone), 0.7f);
            break;
        case SoundType::Snare:
            baseFreq_ = 185.0f * tuneMul;
            amp_.trigger(sr_, lerp(0.08f, 0.35f, d));
            noiseEnv_.trigger(sr_, lerp(0.12f, 0.6f, d));
            pitchEnv_.trigger(sr_, 0.02f);
            f1_.setHighpass(sr_, lerp(900.0f, 2200.0f, tone), 0.7f);
            f2_.setLowpass(sr_, lerp(5000.0f, 14000.0f, tone), 0.7f);
            break;
        case SoundType::Clap:
            clapBurst_ = 0;
            clapTimer_ = 0;
            noiseEnv_.trigger(sr_, 0.03f);
            amp_.trigger(sr_, lerp(0.2f, 0.9f, d));
            f1_.setBandpass(sr_, lerp(800.0f, 1800.0f, tone) * tuneMul, 1.4f);
            f2_.setHighpass(sr_, 350.0f, 0.7f);
            break;
        case SoundType::ClosedHat:
        case SoundType::OpenHat: {
            const bool open = p.type == SoundType::OpenHat;
            for (int i = 0; i < 6; ++i) {
                sq_[i].phase = rng_.unipolar();
                sq_[i].setFreq(sr_, kHatFreqs[i] * 1.6f * tuneMul);
            }
            amp_.trigger(sr_, open ? lerp(0.25f, 1.4f, d) : lerp(0.03f, 0.16f, d));
            f1_.setBandpass(sr_, lerp(7000.0f, 11000.0f, tone), 1.0f);
            f2_.setHighpass(sr_, lerp(5500.0f, 8500.0f, tone), 0.7f);
            break;
        }
        case SoundType::LowTom:
        case SoundType::HighTom:
            baseFreq_ = (p.type == SoundType::LowTom ? 95.0f : 165.0f) * tuneMul;
            amp_.trigger(sr_, lerp(0.15f, 0.9f, d));
            pitchEnv_.trigger(sr_, 0.08f);
            noiseEnv_.trigger(sr_, 0.02f);
            f1_.setLowpass(sr_, lerp(1500.0f, 6000.0f, tone), 0.7f);
            break;
        case SoundType::Perc:
            baseFreq_ = 540.0f * tuneMul;
            amp_.trigger(sr_, lerp(0.05f, 0.7f, d));
            pitchEnv_.trigger(sr_, lerp(0.02f, 0.2f, tone));
            f1_.setHighpass(sr_, 300.0f, 0.7f);
            break;
        case SoundType::Sample:
            sample_ = sample;
            samplePos_ = 0;
            if (!sample_ || sample_->frames <= 0 || !sample_->left) {
                active_ = false;
                break;
            }
            sampleInc_ = (sample_->sampleRate / sr_) * tuneMul;
            // decay 1.0 = play whole sample; lower values fade it out sooner.
            amp_.trigger(sr_, d >= 0.999f ? 1.0e6f : lerp(0.05f, 3.0f, d * d));
            f1_.setLowpass(sr_, tone >= 0.999f ? 20000.0f : lerp(400.0f, 20000.0f, tone * tone), 0.7f);
            break;
        default:
            active_ = false;
            break;
    }
}

void DrumVoice::release(float seconds) {
    if (!active_) return;
    fading_ = true;
    float n = seconds * sr_;
    fadeStep_ = n < 1.0f ? 1.0f : 1.0f / n;
}

float DrumVoice::renderKick() {
    const float pe = pitchEnv_.next();
    const float freq = baseFreq_ * (1.0f + pitchDepth_ * pe * pe * 2.0f);
    phase_ += freq / sr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    float body = std::sin(kTwoPi * phase_);
    float click = clickEnv_.next() * rng_.bipolar() * 0.35f * p_.tone;
    float s = (body + f1_.process(click)) * amp_.next();
    return s;
}

float DrumVoice::renderSnare() {
    const float pe = pitchEnv_.next();
    phase_ += baseFreq_ * (1.0f + 0.5f * pe) / sr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    phase2_ += baseFreq_ * 1.62f * (1.0f + 0.5f * pe) / sr_;
    if (phase2_ >= 1.0f) phase2_ -= 1.0f;
    float body = (std::sin(kTwoPi * phase_) + 0.6f * std::sin(kTwoPi * phase2_)) * 0.55f * amp_.next();
    float n = f2_.process(f1_.process(rng_.bipolar())) * noiseEnv_.next() * 0.8f;
    return body + n;
}

float DrumVoice::renderClap() {
    // Three fast bursts, then a longer diffuse tail.
    float env;
    clapTimer_ += 1.0f / sr_;
    if (clapBurst_ < 3) {
        env = noiseEnv_.next();
        if (clapTimer_ >= 0.011f) {
            ++clapBurst_;
            clapTimer_ = 0;
            noiseEnv_.trigger(sr_, clapBurst_ < 3 ? 0.03f : 0.001f);
        }
        env = env * 0.9f;
    } else {
        env = amp_.next() * 0.7f;
    }
    return f2_.process(f1_.process(rng_.bipolar())) * env * 4.0f;
}

float DrumVoice::renderHat() {
    float sum = 0;
    for (auto& o : sq_) sum += o.next();
    float s = f2_.process(f1_.process(sum * (1.0f / 6.0f)));
    return s * amp_.next() * 7.0f;
}

float DrumVoice::renderTom() {
    const float pe = pitchEnv_.next();
    phase_ += baseFreq_ * (1.0f + 0.6f * pe) / sr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    float body = std::sin(kTwoPi * phase_);
    float n = rng_.bipolar() * noiseEnv_.next() * 0.25f;
    return f1_.process(body + n) * amp_.next();
}

float DrumVoice::renderPerc() {
    // Two-operator FM with an inharmonic ratio for a metallic "clank".
    const float pe = pitchEnv_.next();
    phase2_ += baseFreq_ * 1.414f / sr_;
    if (phase2_ >= 1.0f) phase2_ -= 1.0f;
    float mod = std::sin(kTwoPi * phase2_) * (0.5f + 3.0f * pe);
    phase_ += baseFreq_ / sr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    float s = std::sin(kTwoPi * phase_ + mod);
    return f1_.process(s) * amp_.next() * 0.8f;
}

float DrumVoice::renderSample() {
    const SampleData* sd = sample_;
    const int64_t n = sd->frames;
    int64_t i = static_cast<int64_t>(samplePos_);
    if (i >= n - 1) {
        active_ = false;
        return 0.0f;
    }
    float frac = static_cast<float>(samplePos_ - static_cast<double>(i));
    // 4-point cubic (Catmull-Rom) interpolation, mixed to mono here;
    // the engine pans it.
    auto at = [&](int64_t k) -> float {
        if (k < 0) k = 0;
        if (k >= n) k = n - 1;
        return 0.5f * (sd->left[k] + sd->right[k]);
    };
    float y0 = at(i - 1), y1 = at(i), y2 = at(i + 1), y3 = at(i + 2);
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    float s = ((c3 * frac + c2) * frac + c1) * frac + y1;
    samplePos_ += sampleInc_;
    return f1_.process(s) * amp_.next();
}

void DrumVoice::render(float* out, int frames) {
    if (!active_) return;
    const float drive = clampf(p_.drive, 0.0f, 1.0f);
    const float pre = 1.0f + drive * 6.0f;
    const float post = 1.0f / softClip(pre);
    for (int f = 0; f < frames; ++f) {
        float s;
        switch (p_.type) {
            case SoundType::Kick: s = renderKick(); break;
            case SoundType::Snare: s = renderSnare(); break;
            case SoundType::Clap: s = renderClap(); break;
            case SoundType::ClosedHat:
            case SoundType::OpenHat: s = renderHat(); break;
            case SoundType::LowTom:
            case SoundType::HighTom: s = renderTom(); break;
            case SoundType::Perc: s = renderPerc(); break;
            case SoundType::Sample: s = renderSample(); break;
            default: s = 0; break;
        }
        if (!active_) return;
        if (drive > 0.0f) s = softClip(s * pre) * post;
        if (fading_) {
            fade_ -= fadeStep_;
            if (fade_ <= 0.0f) { active_ = false; return; }
            s *= fade_;
        }
        out[f] += s * vel_;
        t_ += 1.0f / sr_;
        bool done = amp_.done();
        if (p_.type == SoundType::Snare) done = done && noiseEnv_.done();
        if (p_.type == SoundType::Clap) done = done && clapBurst_ >= 3;
        if (done) {
            active_ = false;
            return;
        }
    }
}

}  // namespace tb
