// Tiberium Beats - small DSP building blocks.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

namespace tb {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float gainToDb(float g) { return 20.0f * std::log10(g > 1e-12f ? g : 1e-12f); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Fast, deterministic random numbers (xorshift32). Same seed = same sound,
// which keeps offline exports repeatable.
struct Rng {
    uint32_t state = 0x12345678u;
    void seed(uint32_t s) { state = s ? s : 0x12345678u; }
    uint32_t next() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    // White noise in [-1, 1).
    float bipolar() { return (next() >> 8) * (2.0f / 16777216.0f) - 1.0f; }
    // Uniform in [0, 1).
    float unipolar() { return (next() >> 8) * (1.0f / 16777216.0f); }
};

// Biquad filter (RBJ cookbook), transposed direct form II.
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    float process(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setLowpass(float sr, float freq, float q) { design(sr, freq, q, 0); }
    void setHighpass(float sr, float freq, float q) { design(sr, freq, q, 1); }
    void setBandpass(float sr, float freq, float q) { design(sr, freq, q, 2); }
    void setNotch(float sr, float freq, float q) { design(sr, freq, q, 3); }
    void setAllpass(float sr, float freq, float q) { design(sr, freq, q, 4); }

    // Low shelf and peaking EQ (RBJ cookbook), for the track EQ.
    void setLowShelf(float sr, float freq, float gainDb) {
        float A = std::pow(10.0f, gainDb / 40.0f);
        float w0 = kTwoPi * clampf(freq, 10.0f, sr * 0.49f) / sr;
        float cw = std::cos(w0), sw = std::sin(w0);
        float alpha = sw / 2.0f * 1.41421356f;   // shelf slope 1
        float sa = 2.0f * std::sqrt(A) * alpha;
        float a0 = (A + 1) + (A - 1) * cw + sa;
        b0 = A * ((A + 1) - (A - 1) * cw + sa) / a0;
        b1 = 2 * A * ((A - 1) - (A + 1) * cw) / a0;
        b2 = A * ((A + 1) - (A - 1) * cw - sa) / a0;
        a1 = -2 * ((A - 1) + (A + 1) * cw) / a0;
        a2 = ((A + 1) + (A - 1) * cw - sa) / a0;
    }
    void setPeaking(float sr, float freq, float q, float gainDb) {
        float A = std::pow(10.0f, gainDb / 40.0f);
        float w0 = kTwoPi * clampf(freq, 10.0f, sr * 0.49f) / sr;
        float alpha = std::sin(w0) / (2.0f * (q > 0.05f ? q : 0.05f));
        float cw = std::cos(w0);
        float a0 = 1 + alpha / A;
        b0 = (1 + alpha * A) / a0;
        b1 = -2 * cw / a0;
        b2 = (1 - alpha * A) / a0;
        a1 = -2 * cw / a0;
        a2 = (1 - alpha / A) / a0;
    }

    // High shelf, used for K-weighting in the loudness meter.
    void setHighShelf(float sr, float freq, float q, float gainDb) {
        float A = std::pow(10.0f, gainDb / 40.0f);
        float w0 = kTwoPi * clampf(freq, 10.0f, sr * 0.49f) / sr;
        float cw = std::cos(w0), sw = std::sin(w0);
        float alpha = sw / (2.0f * q);
        float sa = 2.0f * std::sqrt(A) * alpha;
        float a0 = (A + 1) - (A - 1) * cw + sa;
        b0 = A * ((A + 1) + (A - 1) * cw + sa) / a0;
        b1 = -2 * A * ((A - 1) + (A + 1) * cw) / a0;
        b2 = A * ((A + 1) + (A - 1) * cw - sa) / a0;
        a1 = 2 * ((A - 1) - (A + 1) * cw) / a0;
        a2 = ((A + 1) - (A - 1) * cw - sa) / a0;
    }

private:
    void design(float sr, float freq, float q, int type) {
        float w0 = kTwoPi * clampf(freq, 10.0f, sr * 0.49f) / sr;
        float cw = std::cos(w0), sw = std::sin(w0);
        float alpha = sw / (2.0f * (q > 0.05f ? q : 0.05f));
        float a0 = 1.0f + alpha;
        float nb0, nb1, nb2;
        if (type == 0) {
            nb0 = (1 - cw) * 0.5f; nb1 = 1 - cw; nb2 = (1 - cw) * 0.5f;
        } else if (type == 1) {
            nb0 = (1 + cw) * 0.5f; nb1 = -(1 + cw); nb2 = (1 + cw) * 0.5f;
        } else if (type == 2) {
            nb0 = alpha; nb1 = 0; nb2 = -alpha;
        } else if (type == 3) {
            nb0 = 1; nb1 = -2 * cw; nb2 = 1;
        } else {
            nb0 = 1 - alpha; nb1 = -2 * cw; nb2 = 1 + alpha;
        }
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0;
        a1 = -2 * cw / a0; a2 = (1 - alpha) / a0;
    }
};

// One-pole smoother for parameters and envelopes.
struct OnePole {
    float a = 0, y = 0;
    void setTime(float sr, float seconds) {
        a = seconds <= 0.0f ? 0.0f : std::exp(-1.0f / (seconds * sr));
    }
    float process(float x) { y = x + a * (y - x); return y; }
};

// Exponential decay envelope: starts at 1, falls by 60 dB over `seconds`.
struct DecayEnv {
    float value = 0, mult = 0;
    void trigger(float sr, float seconds) {
        value = 1.0f;
        float s = seconds < 0.001f ? 0.001f : seconds;
        mult = std::exp(std::log(0.001f) / (s * sr));
    }
    float next() { float v = value; value *= mult; return v; }
    bool done() const { return value < 1e-5f; }
};

// Soft saturation, smooth and cheap.
inline float softClip(float x) {
    // Pade approximation of tanh, accurate enough and stays bounded.
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// PolyBLEP band-limited square oscillator (for metallic hi-hats).
struct BlepSquare {
    float phase = 0, inc = 0;
    void setFreq(float sr, float f) { inc = f / sr; }
    static float blep(float t, float dt) {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }
    float next() {
        float v = phase < 0.5f ? 1.0f : -1.0f;
        v += blep(phase, inc);
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        v -= blep(p2, inc);
        phase += inc; if (phase >= 1.0f) phase -= 1.0f;
        return v;
    }
};

}  // namespace tb
