// Tiberium Beats - FX lane tests. Run: ./tb_fx_tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include "tb/fx_lanes.h"

using namespace tb;

static int g_failures = 0;
static int g_checks = 0;
#define CHECK(cond, ...)                                                     \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_failures;                                                    \
            std::printf("  FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond);    \
            std::printf(__VA_ARGS__);                                        \
            std::printf("\n");                                               \
        }                                                                    \
    } while (0)

static const float kSr = 48000.0f;
static const int kStep = 6000;                 // 120 BPM
static const double kInc = 1.0 / kStep;

static FxLane lane(FxType t, std::initializer_list<int> onSteps, float v = 1.0f) {
    FxLane l;
    l.type = t;
    fxDefaults(t, l.p);
    l.steps.assign(16, 0.0f);
    for (int s : onSteps) l.steps[s] = v;
    return l;
}

// Runs a mono signal through a rack (same on both sides), in blocks.
static std::vector<float> run(const std::vector<FxLane>& lanes, const std::vector<float>& in, double inc = kInc, int block = 256) {
    FxRack rack;
    rack.prepare(kSr);
    std::vector<float> out(in.size()), l(block), r(block);
    for (size_t off = 0; off < in.size(); off += block) {
        const int n = static_cast<int>(std::min<size_t>(block, in.size() - off));
        for (int i = 0; i < n; ++i) l[i] = r[i] = in[off + i];
        rack.process(lanes, 16, off * inc, inc, l.data(), r.data(), n);
        for (int i = 0; i < n; ++i) out[off + i] = l[i];
    }
    return out;
}

// A short click at the start of every step.
static std::vector<float> clicks(int steps) {
    std::vector<float> x(static_cast<size_t>(steps) * kStep, 0.0f);
    for (int s = 0; s < steps; ++s)
        for (int i = 0; i < 200; ++i) x[static_cast<size_t>(s) * kStep + i] = 0.5f * std::sin(i * 0.2f);
    return x;
}

static float peakIn(const std::vector<float>& x, size_t a, size_t b) {
    float p = 0;
    for (size_t i = a; i < b && i < x.size(); ++i) p = std::max(p, std::fabs(x[i]));
    return p;
}

int main() {
    std::printf("fx lanes\n");
    // No lanes: nothing changes.
    {
        auto in = clicks(8);
        auto out = run({}, in);
        bool same = true;
        for (size_t i = 0; i < in.size(); ++i) same = same && out[i] == in[i];
        CHECK(same, "dry signal changed");
    }
    // Stutter 1/32 on step 4: the click repeats half way through the step.
    {
        auto in = clicks(8);
        for (int s = 0; s < 8; ++s) if (s != 4) for (int i = 0; i < 200; ++i) in[s * kStep + i] = 0;   // only step 4 clicks
        auto out = run({lane(FxType::Stutter, {4})}, in);
        CHECK(peakIn(out, 4 * kStep + kStep / 2 + 60, 4 * kStep + kStep / 2 + 200) > 0.3f, "no repeat at half step");
        CHECK(peakIn(out, 4 * kStep + 300, 4 * kStep + kStep / 2 - 100) < 1e-3f, "noise between repeats");
    }
    // Loop roll 1/8 over steps 8..11: the first 2 steps repeat.
    {
        auto in = clicks(16);
        for (int s = 0; s < 16; ++s) if (s != 8) for (int i = 0; i < 200; ++i) in[s * kStep + i] = 0;
        auto out = run({lane(FxType::Loop, {8, 9, 10, 11})}, in);
        CHECK(peakIn(out, 10 * kStep + 60, 10 * kStep + 200) > 0.3f, "loop roll did not repeat");
        CHECK(peakIn(out, 12 * kStep + 300, 13 * kStep) < 1e-3f, "loop roll went on after the run");
    }
    // Reverse plays the audio backwards: a rising ramp falls.
    {
        std::vector<float> in(16 * kStep);
        for (size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float>(i % (4 * kStep)) / (4.0f * kStep) * 0.5f;
        auto out = run({lane(FxType::Reverse, {4, 5})}, in);
        const size_t a = 4 * kStep + 1000, b = 4 * kStep + 4000;
        CHECK(out[b] < out[a], "not reversed (%.3f then %.3f)", out[a], out[b]);
    }
    // Shuffle replays an earlier step.
    {
        std::vector<float> in(16 * kStep);
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.01f * static_cast<float>(i / kStep);   // level = step number
        FxLane l = lane(FxType::Shuffle, {9});
        auto out = run({l}, in);
        const float got = out[9 * kStep + 3000] / 0.01f;
        CHECK(got < 8.9f && got > 0.5f && std::fabs(got - std::round(got)) < 0.01f, "shuffle played step %.2f", got);
    }
    // Pitch an octave up reads twice as fast and stays in the past.
    {
        auto in = clicks(8);
        auto out = run({lane(FxType::Pitch, {3})}, in);
        bool finite = true;
        for (float v : out) finite = finite && std::isfinite(v);
        CHECK(finite, "pitch not finite");
    }
    // Gate on a steady tone: half the time open, half the time shut.
    {
        std::vector<float> in(8 * kStep, 0.5f);
        auto out = run({lane(FxType::Gate, {2})}, in);
        CHECK(std::fabs(out[2 * kStep + 1000] - 0.5f) < 0.01f, "gate shut when open (%.3f)", out[2 * kStep + 1000]);
        CHECK(out[2 * kStep + 2000] < 0.01f, "gate open when shut (%.3f)", out[2 * kStep + 2000]);
        CHECK(std::fabs(out[4 * kStep + 100] - 0.5f) < 0.01f, "gate stayed on");
    }
    // Volume set by intensity.
    {
        std::vector<float> in(8 * kStep, 0.5f);
        auto out = run({lane(FxType::Volume, {1}, 0.5f)}, in);
        CHECK(std::fabs(out[kStep + 3000] - 0.25f) < 0.01f, "volume %.3f", out[kStep + 3000]);
    }
    // Filter: a low pass takes the fizz out of noise.
    {
        std::vector<float> in(8 * kStep);
        uint32_t s = 1;
        for (auto& v : in) { s = s * 1664525u + 1013904223u; v = ((s >> 8) / 8388608.0f - 1.0f) * 0.3f; }
        FxLane l = lane(FxType::Filter, {2, 3});
        l.p[4] = 2000; l.p[3] = 100;
        auto out = run({l}, in);
        double eIn = 0, eOut = 0;
        for (int i = 2 * kStep + 500; i < 4 * kStep; ++i) { eIn += in[i] * in[i]; eOut += out[i] * out[i]; }
        CHECK(eOut < eIn * 0.3, "filter energy %.2f of %.2f", eOut, eIn);
    }
    // Echo throw: the click on step 0 comes back 3 steps later, then fades.
    {
        auto in = clicks(12);
        for (int s = 1; s < 12; ++s) for (int i = 0; i < 200; ++i) in[s * kStep + i] = 0;
        auto out = run({lane(FxType::Echo, {0})}, in);
        const float e1 = peakIn(out, 3 * kStep - 100, 3 * kStep + 400);
        const float e2 = peakIn(out, 6 * kStep - 100, 6 * kStep + 400);
        CHECK(e1 > 0.05f && e2 > 0.01f && e2 < e1, "echoes %.3f then %.3f", e1, e2);
    }
    // Reverb throw rings after the step ends.
    {
        auto in = clicks(12);
        for (int s = 1; s < 12; ++s) for (int i = 0; i < 200; ++i) in[s * kStep + i] = 0;
        auto out = run({lane(FxType::Verb, {0})}, in);
        CHECK(peakIn(out, 2 * kStep, 3 * kStep) > 1e-3f, "no reverb tail");
        bool finite = true;
        for (float v : out) finite = finite && std::isfinite(v) && std::fabs(v) < 4.0f;
        CHECK(finite, "reverb blew up");
    }
    // Tape stop slows down without reading the future, and the sound comes back after.
    {
        auto in = clicks(16);
        auto out = run({lane(FxType::Tape, {4, 5, 6, 7})}, in);
        bool finite = true;
        for (float v : out) finite = finite && std::isfinite(v);
        CHECK(finite, "tape not finite");
        CHECK(peakIn(out, 8 * kStep, 8 * kStep + 300) > 0.3f, "sound did not come back after the tape stop");
    }
    // Stopped: lanes do nothing.
    {
        std::vector<float> in(4 * kStep, 0.5f);
        auto out = run({lane(FxType::Volume, {0, 1, 2, 3}, 0.1f)}, in, 0.0);
        CHECK(std::fabs(out[1000] - 0.5f) < 1e-4f, "lane worked while stopped");
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
