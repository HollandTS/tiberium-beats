// Tiberium Beats - mic recording helper tests. Run: ./tb_recorder_tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "tb/recorder.h"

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

static void testAlign() {
    std::printf("clock alignment\n");
    const double sr = 48000.0;
    const int64_t t0 = 5'000'000'000LL;
    ClockPoint out{1000, t0};
    ClockPoint in{500, t0 + 3'000'000};  // mic frame 500 was captured 3 ms later
    // Output frame 1000 + 4800 is heard 100 ms after t0, which is 97 ms after mic frame 500.
    const double i = alignInputFrame(1000 + 4800, out, in, sr);
    CHECK(std::abs(i - (500 + 0.097 * sr)) < 1e-6, "aligned to %.3f", i);
    // Clock readings taken at other moments give the same answer.
    ClockPoint out2{1000 + 960, t0 + 20'000'000};
    ClockPoint in2{500 + 4800, t0 + 103'000'000};
    CHECK(std::abs(alignInputFrame(1000 + 4800, out2, in2, sr) - i) < 1e-6, "same with later clocks");
}

static void testRing() {
    std::printf("input ring\n");
    InputRing ring(1000);
    std::vector<float> chunk(300);
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < 300; ++k) chunk[k] = static_cast<float>(c * 300 + k) * 1e-4f;
        ring.write(chunk.data(), 300);
    }
    CHECK(ring.written() == 900, "written %lld", static_cast<long long>(ring.written()));
    std::vector<float> out(200);
    CHECK(ring.read(250, 200, out.data()), "read inside");
    CHECK(std::abs(out[0] - 0.025f) < 1e-7f && std::abs(out[199] - 0.0449f) < 1e-6f, "values %.4f %.4f", out[0], out[199]);
    CHECK(!ring.read(800, 200, out.data()), "future refused");
    CHECK(std::abs(ring.takePeak() - 0.0899f) < 1e-6f, "peak");
    CHECK(ring.takePeak() == 0.0f, "peak resets");
    ring.write(chunk.data(), 300);   // 1200 written, frames below 200 are gone
    CHECK(!ring.read(100, 50, out.data()), "overwritten refused");
    CHECK(ring.read(200, 1000, std::vector<float>(1000).data()), "whole ring readable");
    float bad[2] = {std::nanf(""), 0.5f};
    ring.write(bad, 2);
    CHECK(ring.read(1200, 2, out.data()) && out[0] == 0.0f && out[1] == 0.5f, "NaN cleaned");

    // One writer thread, one reader: reads never see torn data.
    InputRing r2(48000);
    std::atomic<bool> done{false};
    std::thread w([&] {
        std::vector<float> c(192);
        int64_t n = 0;
        for (int b = 0; b < 4000; ++b) {
            for (auto& v : c) v = static_cast<float>((n++) % 1000) * 1e-3f;
            r2.write(c.data(), 192);
        }
        done = true;
    });
    int good = 0, badReads = 0;
    std::vector<float> buf(512);
    while (!done) {
        const int64_t from = r2.written() - 4000;
        if (from < 0) continue;
        if (r2.read(from, 512, buf.data())) {
            bool ok = true;
            for (int k = 0; k < 512; ++k)
                ok = ok && std::abs(buf[k] - static_cast<float>((from + k) % 1000) * 1e-3f) < 1e-6f;
            ok ? ++good : ++badReads;
        }
    }
    w.join();
    CHECK(badReads == 0, "%d torn reads of %d", badReads, good + badReads);
}

// Simulates phone streams: the output is heard 30 ms after its clock says,
// and the mic clock is off by `micError` seconds. A latency test finds that error.
static void testLatency() {
    std::printf("latency test\n");
    const double sr = 48000.0;
    const double micError = 0.0025;      // what the test must find
    const int64_t t0 = 1'000'000'000LL;
    // Output frame f is heard at t0 + f/sr + 30 ms (the clock reports this correctly).
    ClockPoint out{0, t0 + 30'000'000};
    // Mic frame j is truly captured at t0 + j/sr - 12 ms, but the clock says 12 ms - micError.
    const double trueMicOffset = -0.012;
    ClockPoint inReported{0, t0 + static_cast<int64_t>((trueMicOffset + micError) * 1e9)};
    // Record 4 s. Clicks are made at output frames 9600 + k*19200.
    const int64_t n = static_cast<int64_t>(4.0 * sr);
    std::vector<float> rec(static_cast<size_t>(n));
    srand(7);
    for (auto& v : rec) v = 0.003f * (static_cast<float>(rand()) / RAND_MAX - 0.5f);  // room noise
    std::vector<double> predicted;
    for (int k = 0; k < 8; ++k) {
        const int64_t f = 9600 + k * 19200;
        const double heard = static_cast<double>(t0) + f * 1e9 / sr + 30e6;
        const double trueJ = (heard - (t0 + trueMicOffset * 1e9)) * sr / 1e9;  // where the mic has it
        const int64_t j = static_cast<int64_t>(std::llround(trueJ)) + (k % 3) - 1;  // +-1 frame jitter
        for (int s = 0; s < 400 && j + s < n; ++s)
            rec[static_cast<size_t>(j + s)] += 0.4f * std::exp(-s / 80.0f) * std::sin(s * 0.7f + 0.3f);
        predicted.push_back(alignInputFrame(f, out, inReported, sr));
    }
    LatencyResult r = evaluateLatencyTest(rec.data(), n, 0, predicted, sr);
    CHECK(r.ok, "test ok (found %d, spread %.2f ms)", r.found, r.spreadMs);
    CHECK(std::abs(r.correctionMs - micError * 1000.0) < 0.15, "correction %.3f ms", r.correctionMs);
    // The recording may start later than input frame 0.
    std::vector<float> tail(rec.begin() + 4800, rec.end());
    LatencyResult r2 = evaluateLatencyTest(tail.data(), static_cast<int64_t>(tail.size()), 4800, predicted, sr);
    CHECK(std::abs(r2.correctionMs - r.correctionMs) < 1e-9, "offset start gives the same result");
    // Silence: nothing found, not ok.
    std::vector<float> quiet(static_cast<size_t>(n), 0.0f);
    LatencyResult r3 = evaluateLatencyTest(quiet.data(), n, 0, predicted, sr);
    CHECK(!r3.ok && r3.found == 0, "silence found %d", r3.found);
    // Clicks all over the place: not ok.
    std::vector<double> wrong = predicted;
    for (size_t k = 0; k < wrong.size(); ++k) wrong[k] += (k % 2 ? 1 : -1) * 0.01 * sr * (k % 4);
    LatencyResult r4 = evaluateLatencyTest(rec.data(), n, 0, wrong, sr);
    CHECK(!r4.ok, "messy clicks refused (spread %.2f ms)", r4.spreadMs);
}

static void testTake() {
    std::printf("making takes\n");
    const int len = 32, fps = 100;
    std::vector<float> raw(static_cast<size_t>(len * fps), 0.0f);
    // Recording started on step 16 of a 32-step part. Part step 1 is 17 steps in.
    raw[(32 - 16 + 1) * fps] = 1.0f;
    raw[5 * fps] = 0.5f;              // part step 21
    auto t = makeTake(raw, 16, len);
    CHECK(t.size() == raw.size(), "same length");
    CHECK(t[1 * fps] == 1.0f, "step 1 lands at step 1 (%.2f)", t[1 * fps]);
    CHECK(t[21 * fps] == 0.5f, "step 21 lands at step 21 (%.2f)", t[21 * fps]);
    // Started on a part boundary: nothing moves, edges fade.
    std::vector<float> ones(static_cast<size_t>(len * fps), 1.0f);
    auto u = makeTake(ones, 64, len);
    CHECK(u[0] == 0.0f && u[u.size() / 2] == 1.0f && u.back() < 0.02f, "edge fades");
    auto o = overview(raw.data(), static_cast<int64_t>(raw.size()), 32);
    CHECK(o.size() == 32 && o[17] == 1.0f && o[5] == 0.5f && o[0] == 0.0f, "overview");
}

int main() {
    testAlign();
    testRing();
    testLatency();
    testTake();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
