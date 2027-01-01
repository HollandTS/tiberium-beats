// Tiberium Beats - track effect tests. Run: ./tb_insert_tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include "tb/inserts.h"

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

struct Out { std::vector<float> l, r; };

static Out run(InsertType t, std::initializer_list<std::pair<int, float>> set, const std::vector<float>& inL,
               const std::vector<float>& inR, bool playing = true) {
    InsertFx fx(t, kSr);
    InsertSlot s;
    s.type = t;
    insertDefaults(t, s.p);
    for (auto [i, v] : set) s.p[i] = v;
    Out o{inL, inR};
    const double inc = playing ? 1.0 / 6000.0 : 0.0;
    for (size_t off = 0; off < o.l.size(); off += 256) {
        const int n = static_cast<int>(std::min<size_t>(256, o.l.size() - off));
        fx.process(s, off * inc, inc, 120.0f, o.l.data() + off, o.r.data() + off, n);
    }
    return o;
}

static std::vector<float> sine(float hz, float amp, int n) {
    std::vector<float> x(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) x[static_cast<size_t>(i)] = amp * std::sin(6.2831853f * hz * i / kSr);
    return x;
}
static float rms(const std::vector<float>& x, size_t a, size_t b) {
    double e = 0;
    for (size_t i = a; i < b; ++i) e += x[i] * x[i];
    return static_cast<float>(std::sqrt(e / static_cast<double>(b - a)));
}
static bool sane(const Out& o, float limit = 4.0f) {
    for (size_t i = 0; i < o.l.size(); ++i)
        if (!std::isfinite(o.l[i]) || !std::isfinite(o.r[i]) || std::fabs(o.l[i]) > limit || std::fabs(o.r[i]) > limit) return false;
    return true;
}

int main() {
    std::printf("track effects\n");
    const int n = 48000;
    // Every effect, with its defaults, on loud noise: finite and bounded.
    std::vector<float> noise(n);
    uint32_t s = 7;
    for (auto& v : noise) { s = s * 1664525u + 1013904223u; v = ((s >> 8) / 8388608.0f - 1.0f) * 0.8f; }
    for (int t = 0; t < static_cast<int>(InsertType::Count); ++t) {
        Out o = run(static_cast<InsertType>(t), {}, noise, noise);
        CHECK(sane(o), "effect %d blew up", t);
    }
    // EQ low cut takes out a 50 Hz hum.
    {
        auto hum = sine(50, 0.5f, n);
        Out o = run(InsertType::EQ, {{0, 400.0f}}, hum, hum);
        CHECK(rms(o.l, n / 2, n) < 0.1f * rms(hum, n / 2, n), "low cut left %.3f", rms(o.l, n / 2, n));
    }
    // Compressor turns a loud tone down (no makeup).
    {
        auto loud = sine(300, 0.9f, n);
        Out o = run(InsertType::Comp, {{0, -30.0f}, {1, 8.0f}, {5, 0.0f}}, loud, loud);
        CHECK(rms(o.l, n / 2, n) < 0.5f * rms(loud, n / 2, n), "compressor did not reduce (%.3f)", rms(o.l, n / 2, n));
    }
    // Delay: a click comes back after 3 steps (3/16 at 120 BPM = 0.375 s = 18000 samples).
    {
        std::vector<float> click(n, 0.0f);
        for (int i = 0; i < 100; ++i) click[static_cast<size_t>(i)] = 0.8f;
        Out o = run(InsertType::Delay, {{1, 1.0f}, {5, 0.5f}}, click, click);
        float echo = 0;
        for (int i = 17900; i < 18300; ++i) echo = std::max(echo, std::fabs(o.l[static_cast<size_t>(i)]));
        float gap = 0;
        for (int i = 2000; i < 17000; ++i) gap = std::max(gap, std::fabs(o.l[static_cast<size_t>(i)]));
        CHECK(echo > 0.2f && gap < 1e-3f, "delay echo %.3f gap %.4f", echo, gap);
    }
    // Reverb rings after the sound stops.
    {
        std::vector<float> click(n, 0.0f);
        for (int i = 0; i < 200; ++i) click[static_cast<size_t>(i)] = 0.8f * std::sin(i * 0.3f);
        Out o = run(InsertType::Reverb, {{4, 1.0f}}, click, click);
        CHECK(rms(o.l, 4800, 24000) > 1e-4f, "no reverb tail");
        CHECK(sane(o), "reverb blew up");
    }
    // Util mono makes both sides the same; polarity flips.
    {
        auto a = sine(200, 0.5f, 4800), b = sine(300, 0.5f, 4800);
        Out o = run(InsertType::Util, {{2, 1.0f}}, a, b);
        bool same = true;
        for (size_t i = 0; i < o.l.size(); ++i) same = same && std::fabs(o.l[i] - o.r[i]) < 1e-6f;
        CHECK(same, "mono differs");
        Out f = run(InsertType::Util, {{3, 1.0f}}, a, a);
        CHECK(std::fabs(f.l[100] + a[100]) < 1e-6f, "polarity not flipped");
    }
    // Tremolo on a steady tone: the level moves in time with the beat.
    {
        std::vector<float> one(n, 0.5f);
        Out o = run(InsertType::Trem, {{3, 1.0f}}, one, one);
        CHECK(std::fabs(o.l[0] - 0.5f) < 1e-3f, "tremolo starts open (%.3f)", o.l[0]);
        CHECK(o.l[6000] < 0.01f, "tremolo closes half way (%.3f)", o.l[6000]);   // 2-step cycle, half = 1 step
    }
    // Drive adds harmonics to a sine but keeps the level sane.
    {
        auto x = sine(220, 0.7f, n);
        Out o = run(InsertType::Drive, {{1, 0.9f}}, x, x);
        CHECK(sane(o, 1.5f), "drive too loud");
    }
    // Amp with every character and speaker.
    for (int c = 0; c < 4; ++c)
        for (int cab = 0; cab < 4; ++cab) {
            Out o = run(InsertType::Amp, {{0, static_cast<float>(c)}, {5, static_cast<float>(cab)}, {1, 1.0f}}, noise, noise);
            CHECK(sane(o), "amp %d cab %d blew up", c, cab);
        }
    // Filter wobble works while stopped too.
    {
        Out o = run(InsertType::Filter, {{4, 1.0f}, {3, 8.0f}}, noise, noise, false);
        CHECK(sane(o), "filter wobble blew up while stopped");
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
