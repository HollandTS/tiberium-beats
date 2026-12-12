// Tiberium Beats - engine tests. Run: ./tb_tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

#include "tb/engine.h"
#include "tb/wav_writer.h"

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

static std::array<std::shared_ptr<const SampleBuffer>, kMaxSamples> noSamples() { return {}; }

static bool allFinite(const std::vector<float>& v) {
    for (float x : v) if (!std::isfinite(x)) return false;
    return true;
}

// Finds the frames where sound starts after at least `gap` frames of near-silence.
static std::vector<long> onsets(const std::vector<float>& x, float thresh, long gap) {
    std::vector<long> out;
    long quiet = gap;
    for (long i = 0; i < static_cast<long>(x.size()); ++i) {
        if (std::abs(x[i]) > thresh) {
            if (quiet >= gap) out.push_back(i);
            quiet = 0;
        } else {
            ++quiet;
        }
    }
    return out;
}

static Pattern singleHit(SoundType t, int every, float tempo, float swing = 0.0f) {
    Pattern p;
    p.tempo = tempo;
    p.swing = swing;
    p.numSteps = 16;
    Row r;
    r.voice.type = t;
    r.voice.decay = 0.0f;  // short, so onsets are easy to find
    applyFill(r, 16, every == 1 ? Fill::Every1 : every == 2 ? Fill::Every2 : Fill::Every4, 1.0f);
    p.rows.push_back(r);
    return p;
}

static std::vector<float> renderMono(Engine& e, long frames, int block) {
    std::vector<float> out;
    std::vector<float> l(block), r(block);
    long done = 0;
    while (done < frames) {
        int n = static_cast<int>(std::min<long>(block, frames - done));
        e.render(l.data(), r.data(), n);
        for (int i = 0; i < n; ++i) out.push_back(0.5f * (l[i] + r[i]));
        done += n;
    }
    return out;
}

static void testPatternCodec() {
    std::printf("pattern encode/decode\n");
    Pattern p = makeStarterPattern(1);
    p.rows[2].pan = -0.5f;
    p.rows[1].steps[3].probability = 0.25f;
    std::vector<float> enc = p.encode();
    CHECK(static_cast<int>(enc.size()) == Pattern::kHeaderSize + 4 * Pattern::kRowSize, "size %zu", enc.size());
    Pattern q;
    CHECK(Pattern::decode(enc.data(), static_cast<int>(enc.size()), q), "decode failed");
    CHECK(q.rows.size() == p.rows.size(), "rows");
    CHECK(std::abs(q.tempo - p.tempo) < 1e-6f, "tempo");
    CHECK(std::abs(q.rows[2].pan + 0.5f) < 1e-6f, "pan");
    CHECK(std::abs(q.rows[1].steps[3].probability - 0.25f) < 1e-6f, "probability");
    CHECK(q.rows[1].voice.type == SoundType::Snare, "type");
    // Bad input must be rejected, not crash.
    enc[1] = 999.0f;
    CHECK(!Pattern::decode(enc.data(), static_cast<int>(enc.size()), q), "accepted bad steps");
    CHECK(!Pattern::decode(enc.data(), 3, q), "accepted short data");
    std::vector<float> nanData = p.encode();
    nanData[10] = std::nanf("");
    CHECK(!Pattern::decode(nanData.data(), static_cast<int>(nanData.size()), q), "accepted NaN");
}

static void testFills() {
    std::printf("quick fills\n");
    Row r;
    auto count = [&](int n) { int c = 0; for (int i = 0; i < n; ++i) c += r.steps[i].velocity > 0; return c; };
    applyFill(r, 16, Fill::Every4); CHECK(count(16) == 4, "every4 %d", count(16));
    applyFill(r, 16, Fill::Every2); CHECK(count(16) == 8, "every2");
    applyFill(r, 32, Fill::Every1); CHECK(count(32) == 32, "every1");
    applyFill(r, 16, Fill::Clear); CHECK(count(16) == 0, "clear");
    applyFill(r, 16, Fill::Offbeats); CHECK(count(16) == 4 && r.steps[2].velocity > 0, "offbeats");
    applyFill(r, 16, Fill::Invert); CHECK(count(16) == 12 && r.steps[2].velocity == 0, "invert");
    applyFill(r, 8, Fill::Every8); CHECK(count(8) == 1, "every8");
}

static void testTiming() {
    std::printf("step timing (sample accurate)\n");
    const float sr = 48000.0f;
    for (int block : {64, 192, 480, 1024}) {
        Engine e(sr, 1024);
        MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
        e.setMaster(m);
        e.setPattern(singleHit(SoundType::Perc, 4, 120.0f));
        e.play();
        std::vector<float> x = renderMono(e, static_cast<long>(sr * 2.1), block);
        auto on = onsets(x, 0.01f, 2000);
        const int lat = [&] { MasterChain mc; mc.prepare(sr); return mc.latencyFrames(); }();
        const long sps = 6000;  // 120 BPM, 1/16 steps -> 6000 frames at 48 kHz
        CHECK(on.size() >= 4, "found %zu onsets", on.size());
        for (size_t i = 0; i < on.size() && i < 5; ++i) {
            long expect = static_cast<long>(i) * 4 * sps + lat;
            CHECK(std::labs(on[i] - expect) <= 3, "block %d hit %zu at %ld, expected %ld", block, i, on[i], expect);
        }
    }
}

static void testSwing() {
    std::printf("swing\n");
    const float sr = 48000.0f;
    Engine e(sr, 512);
    MasterSettings m; m.glueAmount = 0.0f;
    e.setMaster(m);
    e.setPattern(singleHit(SoundType::Perc, 1, 120.0f, 0.5f));
    e.play();
    std::vector<float> x = renderMono(e, static_cast<long>(sr * 0.6), 256);
    auto on = onsets(x, 0.01f, 1000);
    CHECK(on.size() >= 3, "found %zu onsets", on.size());
    if (on.size() >= 3) {
        long d1 = on[1] - on[0], d2 = on[2] - on[1];
        // swing 0.5 delays odd steps by 0.25 step: 7500 then 4500 frames.
        CHECK(std::labs(d1 - 7500) <= 3, "first gap %ld", d1);
        CHECK(std::labs(d2 - 4500) <= 3, "second gap %ld", d2);
    }
}

static void testExportLoudness() {
    std::printf("export: loudness and true peak\n");
    for (int which = 0; which < 3; ++which) {
        for (float target : {-14.0f, -9.0f}) {
            ExportOptions opt;
            opt.bars = 8;
            opt.targetLufs = target;
            ExportResult r = renderSong(makeStarterPattern(which), noSamples(), opt);
            CHECK(allFinite(r.left) && allFinite(r.right), "NaN in export");
            double tol = target <= -10.0f ? 0.5 : 1.0;
            std::printf("  starter %d target %.0f: %.2f LUFS, %.2f dBTP, gain %+.1f dB\n", which, target,
                        r.loudness.integratedLufs, r.loudness.truePeakDb, r.appliedGainDb);
            CHECK(std::abs(r.loudness.integratedLufs - target) <= tol, "loudness %.2f", r.loudness.integratedLufs);
            CHECK(r.loudness.truePeakDb <= -0.95, "true peak %.2f", r.loudness.truePeakDb);
            const double songSec = 8 * 16 / (makeStarterPattern(which).tempo / 60.0 * 4.0);
            CHECK(std::abs(r.left.size() / 48000.0 - (songSec + 1.5)) < 0.01, "length %zu", r.left.size());
        }
    }
}

static void testDeterministic() {
    std::printf("export is repeatable\n");
    ExportOptions opt;
    opt.bars = 4;
    Pattern p = makeStarterPattern(1);  // has a 50% probability step
    ExportResult a = renderSong(p, noSamples(), opt);
    ExportResult b = renderSong(p, noSamples(), opt);
    CHECK(a.left == b.left && a.right == b.right, "two exports differ");
}

static void testSilentAndEmpty() {
    std::printf("silent and empty patterns\n");
    Pattern p;
    p.rows.push_back(Row{});
    ExportOptions opt;
    opt.bars = 2;
    ExportResult r = renderSong(p, noSamples(), opt);
    CHECK(allFinite(r.left), "NaN");
    CHECK(r.loudness.integratedLufs <= -69.0, "silence measured %.1f", r.loudness.integratedLufs);
    Pattern empty;
    ExportResult r2 = renderSong(empty, noSamples(), opt);
    CHECK(!r2.left.empty(), "empty render");
}

static std::shared_ptr<SampleBuffer> sineSample(float freq, float seconds, float sr) {
    auto s = std::make_shared<SampleBuffer>();
    s->sampleRate = sr;
    const long n = static_cast<long>(seconds * sr);
    s->left.resize(n);
    for (long i = 0; i < n; ++i) s->left[i] = 0.5f * std::sin(2.0f * kPi * freq * i / sr) * (1.0f - float(i) / n);
    return s;
}

static void testSamples() {
    std::printf("sample rows\n");
    const float sr = 48000.0f;
    Engine e(sr, 512);
    e.setSample(3, sineSample(440.0f, 0.3f, 44100.0f));
    Pattern p;
    Row r;
    r.voice.type = SoundType::Sample;
    r.voice.decay = 1.0f;
    r.voice.tone = 1.0f;
    r.sampleId = 3;
    applyFill(r, 16, Fill::Every4, 1.0f);
    p.rows.push_back(r);
    e.setPattern(p);
    e.play();
    std::vector<float> x = renderMono(e, 24000, 512);
    float peak = 0; for (float v : x) peak = std::max(peak, std::abs(v));
    CHECK(peak > 0.1f, "sample row silent (peak %.3f)", peak);
    // Missing sample id must be silent, not crash.
    p.rows[0].sampleId = 9;
    e.setPattern(p);
    e.play();
    std::vector<float> y = renderMono(e, 4800, 512);
    std::vector<float> tail(y.begin() + 2400, y.end());
    float peak2 = 0; for (float v : tail) peak2 = std::max(peak2, std::abs(v));
    CHECK(peak2 < 1e-3f, "missing sample made sound %.4f", peak2);
}

static void testChoke() {
    std::printf("closed hat chokes open hat\n");
    auto energyAfter = [](bool withClosed) {
        Pattern p;
        Row open; open.voice.type = SoundType::OpenHat; open.voice.decay = 1.0f;
        open.steps[0].velocity = 1.0f;
        p.rows.push_back(open);
        if (withClosed) {
            Row closed; closed.voice.type = SoundType::ClosedHat; closed.voice.decay = 0.0f;
            closed.steps[2].velocity = 0.0001f;  // nearly silent, only to choke
            p.rows.push_back(closed);
        }
        Engine e(48000.0f, 512);
        MasterSettings m; m.glueAmount = 0;
        e.setMaster(m);
        e.setPattern(p);
        e.play();
        std::vector<float> x = renderMono(e, 24000, 512);
        double en = 0; for (size_t i = 15000; i < x.size(); ++i) en += x[i] * x[i];
        return en;
    };
    double free = energyAfter(false), choked = energyAfter(true);
    CHECK(choked < free * 0.01, "free %.4g choked %.4g", free, choked);
}

static void testThreadSafety() {
    std::printf("pattern and sample swaps while playing\n");
    Engine e(48000.0f, 256);
    e.setPattern(makeStarterPattern(0));
    e.play();
    std::atomic<bool> run{true};
    std::atomic<bool> bad{false};
    std::thread audio([&] {
        std::vector<float> l(256), r(256);
        while (run.load()) {
            e.render(l.data(), r.data(), 256);
            for (float v : l) if (!std::isfinite(v) || std::abs(v) > 1.0f) bad = true;
        }
    });
    for (int i = 0; i < 2000; ++i) {
        Pattern p = makeStarterPattern(i % 3);
        Row s; s.voice.type = SoundType::Sample; s.sampleId = i % 4; applyFill(s, 16, Fill::Every1);
        p.rows.push_back(s);
        p.tempo = 60.0f + (i % 200);
        e.setPattern(p);
        e.setSample(i % 4, (i % 7 == 0) ? nullptr : sineSample(200.0f + i, 0.05f, 48000.0f));
        if (i % 50 == 0) { MasterSettings m; m.glueAmount = (i % 100) / 100.0f; e.setMaster(m); }
        if (i % 100 == 0) e.preview(i % 4);
    }
    run = false;
    audio.join();
    e.collectGarbage();
    CHECK(!bad.load(), "bad sample value during swaps");
}

static void testWav() {
    std::printf("wav encoding\n");
    std::vector<float> l = {0.0f, 0.5f, -1.0f, 1.5f}, r = {0.0f, -0.5f, 1.0f, -2.0f};
    auto w24 = encodeWav(l.data(), r.data(), 4, 48000, WavFormat::Pcm24);
    CHECK(w24.size() == 44 + 4 * 2 * 3, "24-bit size %zu", w24.size());
    CHECK(w24[0] == 'R' && w24[8] == 'W' && w24[36] == 'd', "header tags");
    auto w16 = encodeWav(l.data(), r.data(), 4, 44100, WavFormat::Pcm16);
    CHECK(w16.size() == 44 + 16, "16-bit size");
    auto wf = encodeWav(l.data(), r.data(), 4, 48000, WavFormat::Float32);
    CHECK(wf.size() == 44 + 32 && wf[20] == 3, "float format tag");
    // clipped full scale 24-bit value = 0x7FFFFF
    const unsigned char* s = &w24[44 + 3 * 2 * 3];  // frame 3, left
    CHECK(s[0] == 0xFF && s[1] == 0xFF && s[2] == 0x7F, "24-bit clip");
}

int main() {
    testPatternCodec();
    testFills();
    testWav();
    testTiming();
    testSwing();
    testChoke();
    testSamples();
    testSilentAndEmpty();
    testDeterministic();
    testExportLoudness();
    testThreadSafety();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
