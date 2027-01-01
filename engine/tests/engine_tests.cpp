// Tiberium Beats - engine tests. Run: ./tb_tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

#include "tb/engine.h"
#include "tb/song.h"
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

// Rewrites a current encoding in an older version's layout (rows as in version 4,
// and without the parts that version did not have).
static std::vector<float> olderEncoding(const Pattern& p, int version) {
    std::vector<float> e = p.encode();
    std::vector<float> out(e.begin(), e.begin() + Pattern::kHeaderSize);
    out[0] = static_cast<float>(version);
    const int nRows = static_cast<int>(p.rows.size());
    for (int r = 0; r < nRows; ++r) {
        const float* row = e.data() + Pattern::kHeaderSize + r * Pattern::kRowSize;
        if (version >= 5) { out.insert(out.end(), row, row + Pattern::kRowSize); continue; }
        out.insert(out.end(), row, row + 10);
        for (int s = 0; s < kMaxSteps; ++s) { out.push_back(row[12 + s * 4]); out.push_back(row[13 + s * 4]); }
    }
    std::vector<float> rest(e.begin() + Pattern::kHeaderSize + nRows * Pattern::kRowSize, e.end());
    // rest = [keys..., audio..., lanes..., mixer...]; drop what the old version lacks (only empty parts are supported here)
    if (version <= 6) for (size_t i = 0; i < p.keys.size(); ++i) rest.pop_back();   // instruments
    if (version <= 5) for (size_t i = 0; i < 3 + p.keys.size() + p.audio.size(); ++i) rest.pop_back();
    if (version <= 3) rest.pop_back();   // lane count
    if (version <= 2) rest.pop_back();   // audio count
    if (version <= 1) rest.pop_back();   // keys count
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

static void testPatternCodec() {
    std::printf("pattern encode/decode\n");
    Pattern p = makeStarterPattern(1);
    p.rows[2].pan = -0.5f;
    p.rows[1].steps[3].probability = 0.25f;
    std::vector<float> enc = p.encode();
    CHECK(static_cast<int>(enc.size()) == Pattern::kHeaderSize + 4 * Pattern::kRowSize + 6, "size %zu", enc.size());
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

// A take of `seconds` that is silent except for a burst starting at `at` seconds.
static std::shared_ptr<const SampleBuffer> burstTake(double seconds, double at, float sr) {
    auto b = std::make_shared<SampleBuffer>();
    b->sampleRate = sr;
    b->left.assign(static_cast<size_t>(seconds * sr), 0.0f);
    const size_t s0 = static_cast<size_t>(at * sr);
    for (size_t i = s0; i < s0 + 2000 && i < b->left.size(); ++i)
        b->left[i] = 0.5f * std::sin(static_cast<float>(i - s0) * 0.13f + 0.5f);
    b->right = b->left;
    return b;
}

static void testAudioParts() {
    std::printf("audio parts, click and marker\n");
    const float sr = 48000.0f;
    const int lat = [&] { MasterChain mc; mc.prepare(sr); return mc.latencyFrames(); }();
    // Codec round trip, and version 2 data still loads.
    {
        Pattern p = makeStarterPattern(0);
        AudioPart a; a.sampleId = kAudioSampleBase + 1; a.lengthSteps = 32; a.volume = 0.6f;
        a.pan = -0.3f; a.solo = true; a.trimStart = 0.25f; a.trimEnd = 3.5f; a.nudge = -0.012f;
        p.audio.push_back(a);
        std::vector<float> enc = p.encode();
        Pattern d;
        CHECK(Pattern::decode(enc.data(), static_cast<int>(enc.size()), d), "decode with audio");
        CHECK(d.audio.size() == 1, "audio parts %zu", d.audio.size());
        if (d.audio.size() == 1) {
            const AudioPart& b = d.audio[0];
            CHECK(b.sampleId == a.sampleId && b.lengthSteps == 32 && b.solo && !b.mute, "audio settings kept");
            CHECK(b.trimStart == 0.25f && b.trimEnd == 3.5f && b.nudge == -0.012f, "trim kept");
        }
        CHECK(!Pattern::decode(enc.data(), static_cast<int>(enc.size()) - 2, d), "truncated audio refused");
        std::vector<float> bad = enc;
        bad[bad.size() - 14] = 999.0f;  // sample id out of range
        CHECK(Pattern::decode(bad.data(), static_cast<int>(bad.size()), d) && d.audio[0].sampleId == -1,
              "bad sample id made safe");
        std::vector<float> v2 = olderEncoding(makeStarterPattern(0), 2);
        CHECK(Pattern::decode(v2.data(), static_cast<int>(v2.size()), d) && d.audio.empty(), "v2 loads");
    }
    // A take plays in time with the loop, at any block size, and loops with its part.
    for (int block : {64, 333, 1024}) {
        Engine e(sr, 1024);
        MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
        e.setMaster(m);
        e.setSample(kAudioSampleBase, burstTake(2.0, 0.25, 44100.0f));
        Pattern p; p.tempo = 120.0f;   // a step is 6000 frames, 16 steps = 2 s
        AudioPart a; a.sampleId = kAudioSampleBase; a.volume = 1.0f;
        p.audio.push_back(a);
        e.setPattern(p);
        e.play();
        std::vector<float> x = renderMono(e, static_cast<long>(sr * 4.2), block);
        auto on = onsets(x, 0.002f, 3000);
        CHECK(on.size() == 2, "block %d found %zu take onsets", block, on.size());
        if (on.size() == 2) {
            CHECK(std::labs(on[0] - (12000 + lat)) <= 2, "block %d take at %ld", block, on[0]);
            CHECK(std::labs(on[1] - (96000 + 12000 + lat)) <= 2, "block %d loop at %ld", block, on[1]);
        }
    }
    // Nudge moves it, trim cuts it, mute silences it.
    {
        auto run = [&](AudioPart a) {
            Engine e(sr, 512);
            MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
            e.setMaster(m);
            e.setSample(kAudioSampleBase, burstTake(2.0, 0.25, sr));
            Pattern p; p.tempo = 120.0f;
            a.sampleId = kAudioSampleBase;
            p.audio.push_back(a);
            e.setPattern(p);
            e.play();
            return onsets(renderMono(e, 90000, 256), 0.002f, 3000);
        };
        AudioPart a;
        a.nudge = 0.01f;
        auto on = run(a);
        CHECK(on.size() == 1 && std::labs(on[0] - (12000 + 480 + lat)) <= 2, "nudged take at %ld", on.empty() ? -1L : on[0]);
        a = AudioPart{}; a.trimEnd = 0.2f;
        CHECK(run(a).empty(), "trimmed burst is gone");
        a = AudioPart{}; a.mute = true;
        CHECK(run(a).empty(), "muted take is silent");
        a = AudioPart{}; a.sampleId = 40;   // run() sets the id back, so test a missing slot directly
        Engine e(sr, 512);
        Pattern p; p.audio.push_back(a);
        e.setPattern(p);
        e.play();
        auto x = renderMono(e, 24000, 256);
        float peak = 0; for (float v : x) peak = std::max(peak, std::abs(v));
        CHECK(peak < 1e-4f, "missing take is silent (%.5f)", peak);
    }
    // Count-in clicks on each beat below the limit, then stops.
    {
        Engine e(sr, 512);
        MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
        e.setMaster(m);
        Pattern p; p.tempo = 120.0f;
        e.setPattern(p);
        e.setClick(16.0);
        e.play();
        auto x = renderMono(e, static_cast<long>(sr * 3.0), 256);
        auto on = onsets(x, 0.002f, 3000);
        CHECK(on.size() == 4, "count-in clicks %zu", on.size());
        for (size_t i = 0; i < on.size() && i < 4; ++i)
            CHECK(std::labs(on[i] - static_cast<long>(i * 24000 + lat)) <= 2, "click %zu at %ld", i, on[i]);
    }
    // The marker gives the exact output frame of a step.
    for (int block : {64, 500}) {
        Engine e(sr, 1024);
        Pattern p; p.tempo = 120.0f;
        e.setPattern(p);
        renderMono(e, 1234, block);       // some frames before play
        e.armMarker(16.0);
        e.play();
        CHECK(e.markerFrame() < 0, "marker not set yet");
        renderMono(e, static_cast<long>(sr * 2.5), block);
        CHECK(e.markerFrame() == 1234 + 96000 + lat, "block %d marker %lld", block,
              static_cast<long long>(e.markerFrame()));
    }
}

static void testSong() {
    std::printf("song timeline\n");
    const float sr = 48000.0f;
    // Loop A: kick on every beat. Loop B: kick only on step 1. Both have a keys part and a mic part.
    Pattern a = singleHit(SoundType::Kick, 4, 120.0f);
    Pattern b = a;
    for (int s = 1; s < 16; ++s) b.rows[0].steps[s].velocity = 0.0f;
    KeysPart ka; ka.notes = {{0, 2, 60, 1.0f}, {8, 2, 64, 1.0f}};
    KeysPart kb; kb.lengthSteps = 32; kb.notes = {{4, 20, 55, 1.0f}};
    a.keys.push_back(ka); b.keys.push_back(kb);
    AudioPart mic; mic.sampleId = kAudioSampleBase; mic.volume = 1.0f;
    a.audio.push_back(mic); b.audio.push_back(mic);
    Song song;
    song.patterns = {a, b};
    song.drums = {{0, 32, 0}, {32, 16, 1}, {64, 16, 0}};   // A A B (gap) A
    song.keys = {{{0, 16, 0}, {16, 24, 1}}};
    song.audio = {{{32, 16, 0}}};
    CHECK(song.lengthSteps() == 80, "song length %d", song.lengthSteps());
    Pattern f = song.flatten();
    CHECK(f.song && f.numSteps == 80, "flattened %d steps", f.numSteps);
    int hits = 0;
    for (int s = 0; s < 80; ++s) hits += f.rows[0].steps[s].velocity > 0;
    CHECK(hits == 8 + 1 + 0 + 4, "drum hits %d", hits);
    CHECK(f.rows[0].steps[36].velocity == 0 && f.rows[0].steps[32].velocity > 0 && f.rows[0].steps[52].velocity == 0, "loop B on bar 3");
    // Keys: A's two notes, then B's note at 16+4, cut at the block end (16 + 24 = 40).
    CHECK(f.keys[0].notes.size() == 3, "keys notes %zu", f.keys[0].notes.size());
    if (f.keys[0].notes.size() == 3) {
        CHECK(f.keys[0].notes[2].start == 20.0f && f.keys[0].notes[2].length == 20.0f, "note cut at block end (%.1f, %.1f)",
              f.keys[0].notes[2].start, f.keys[0].notes[2].length);
    }
    CHECK(f.audio[0].regions.size() == 1 && f.audio[0].regions[0].start == 32, "mic region");
    // Codec round trip.
    std::vector<float> enc = song.encode();
    Song d;
    CHECK(Song::decode(enc.data(), static_cast<int>(enc.size()), d), "song decodes");
    CHECK(d.patterns.size() == 2 && d.drums.size() == 3 && d.keys.size() == 1 && d.audio.size() == 1 &&
          d.keys[0].size() == 2 && d.drums[1].pattern == 1, "song layout kept");
    CHECK(!Song::decode(enc.data(), static_cast<int>(enc.size()) - 4, d), "truncated song refused");
    std::vector<float> bad = enc;
    bad[1] = 0;
    CHECK(!Song::decode(bad.data(), static_cast<int>(bad.size()), d), "song without loops refused");

    // The engine plays the flattened song: kicks where the blocks say, then the song loops.
    Engine e(sr, 1024);
    MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
    e.setMaster(m);
    Pattern drumsOnly = f;
    drumsOnly.keys.clear();
    drumsOnly.audio.clear();
    e.setPattern(drumsOnly);
    e.play();
    std::vector<float> x = renderMono(e, static_cast<long>(sr * 11.0), 256);   // 80 steps = 10 s
    auto on = onsets(x, 0.002f, 3000);
    const int lat = [&] { MasterChain mc; mc.prepare(sr); return mc.latencyFrames(); }();
    CHECK(on.size() == 15, "song kicks %zu", on.size());
    if (on.size() == 15) {
        CHECK(std::labs(on[8] - (32 * 6000 + lat)) <= 2, "loop B kick at %ld", on[8]);
        CHECK(std::labs(on[9] - (64 * 6000 + lat)) <= 2, "after the gap at %ld", on[9]);
        CHECK(std::labs(on[13] - (80 * 6000 + lat)) <= 2, "song loops at %ld", on[13]);
    }
    // A mic take only sounds inside its block.
    Engine e2(sr, 1024);
    e2.setMaster(m);
    e2.setSample(kAudioSampleBase, burstTake(2.0, 0.25, sr));
    Pattern micOnly = f;
    micOnly.rows.clear();
    micOnly.keys.clear();
    e2.setPattern(micOnly);
    e2.play();
    x = renderMono(e2, static_cast<long>(sr * 10.0), 256);
    on = onsets(x, 0.002f, 3000);
    CHECK(on.size() == 1 && std::labs(on[0] - ((32 + 2) * 6000 + lat)) <= 2, "mic only in its block (%zu, %ld)", on.size(),
          on.empty() ? -1L : on[0]);
    // The keys part plays its notes in the song too.
    Engine e3(sr, 1024);
    e3.setMaster(m);
    Pattern keysOnly = f;
    keysOnly.rows.clear();
    keysOnly.audio.clear();
    keysOnly.keys[0].patch[kE1A] = 0.0f;
    e3.setPattern(keysOnly);
    e3.play();
    x = renderMono(e3, static_cast<long>(sr * 6.0), 256);
    on = onsets(x, 0.002f, 1500);
    CHECK(on.size() >= 3, "song notes %zu", on.size());
}

static void testFxLanes() {
    std::printf("fx lanes in the engine\n");
    const float sr = 48000.0f;
    // Codec round trip, and version 3 data still loads.
    Pattern p = singleHit(SoundType::Kick, 16, 120.0f);   // one kick on step 1
    p.rows[0].volume = 0.2f;   // quiet, so the limiter stays out of the way
    FxLane l;
    l.type = FxType::Stutter;
    fxDefaults(l.type, l.p);
    l.p[0] = 4;
    l.steps.assign(kMaxSteps, 0.0f);
    l.steps[0] = 1.0f;
    p.fxLanes.push_back(l);
    std::vector<float> enc = p.encode();
    Pattern d;
    CHECK(Pattern::decode(enc.data(), static_cast<int>(enc.size()), d), "decode with lanes");
    CHECK(d.fxLanes.size() == 1 && d.fxLanes[0].type == FxType::Stutter && d.fxLanes[0].p[0] == 4.0f &&
          d.fxLanes[0].steps[0] == 1.0f && d.fxLanes[0].steps[1] == 0.0f, "lane kept");
    std::vector<float> bad = enc;
    bad[bad.size() - 3 - Pattern::kLaneSize] = 99.0f;
    CHECK(!Pattern::decode(bad.data(), static_cast<int>(bad.size()), d), "unknown lane type refused");
    std::vector<float> v3 = olderEncoding(makeStarterPattern(0), 3);
    CHECK(Pattern::decode(v3.data(), static_cast<int>(v3.size()), d) && d.fxLanes.empty(), "v3 loads");
    Pattern withFm = makeStarterPattern(0);
    withFm.rows[0].voice.type = SoundType::Perc;
    std::vector<float> v4 = olderEncoding(withFm, 4);
    CHECK(Pattern::decode(v4.data(), static_cast<int>(v4.size()), d) && d.rows[0].voice.snap == 0.0f &&
          d.rows[1].voice.snap == 0.5f, "v4 loads with the old FM sound");
    // The kick on step 1 repeats 4 times inside the step.
    Engine e(sr, 1024);
    MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
    e.setMaster(m);
    e.setPattern(p);
    e.play();
    std::vector<float> x = renderMono(e, 6000, 256);
    // Each quarter of the step replays the first quarter (the master's filters make
    // the first repeat differ a little from the original, so compare two repeats).
    float diff = 0, level = 0;
    for (int i = 200; i < 1300; ++i) {
        diff = std::max(diff, std::abs(x[4500 + i] - x[3000 + i]));
        level = std::max(level, std::abs(x[i]));
    }
    CHECK(level > 0.05f && diff < 0.05f * level + 1e-3f, "stutter repeat differs (%.4f of %.4f)", diff, level);
    // In a song, the lane follows its loop's drum blocks.
    Pattern plain = singleHit(SoundType::Kick, 16, 120.0f);
    Song song;
    song.patterns = {plain, p};
    song.drums = {{0, 16, 0}, {16, 16, 1}};
    Pattern f = song.flatten();
    CHECK(f.fxLanes.size() == 1 && f.fxLanes[0].steps.size() == 32 && f.fxLanes[0].steps[0] == 0.0f &&
          f.fxLanes[0].steps[16] == 1.0f, "song lane placed");
}

static void testRollsAndNudge() {
    std::printf("rolls, nudge, choke and new sounds\n");
    const float sr = 48000.0f;
    const int lat = [&] { MasterChain mc; mc.prepare(sr); return mc.latencyFrames(); }();
    auto render = [&](Pattern p, long frames) {
        Engine e(sr, 1024);
        MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
        e.setMaster(m);
        e.setPattern(p);
        e.play();
        return renderMono(e, frames, 333);
    };
    // A roll of 4 on step 1: four hits a quarter step apart.
    Pattern p = singleHit(SoundType::Rim, 16, 120.0f);
    p.rows[0].steps[0].ratchet = 4;
    auto on = onsets(render(p, 6000), 0.01f, 600);
    CHECK(on.size() == 4, "roll hits %zu", on.size());
    for (size_t i = 0; i < on.size() && i < 4; ++i)
        CHECK(std::labs(on[i] - static_cast<long>(i * 1500 + lat)) <= 8, "roll hit %zu at %ld", i, on[i]);
    // Nudge: step 5 early by a quarter, step 9 late by a quarter.
    Pattern q = singleHit(SoundType::Rim, 4, 120.0f);
    q.rows[0].steps[4].nudge = -0.25f;
    q.rows[0].steps[8].nudge = 0.25f;
    on = onsets(render(q, 80000), 0.01f, 600);
    CHECK(on.size() >= 4, "nudged hits %zu", on.size());
    if (on.size() >= 4) {
        CHECK(std::labs(on[1] - (4 * 6000 - 1500 + lat)) <= 8, "early hit at %ld", on[1]);
        CHECK(std::labs(on[2] - (8 * 6000 + 1500 + lat)) <= 8, "late hit at %ld", on[2]);
        CHECK(std::labs(on[3] - (12 * 6000 + lat)) <= 8, "normal hit at %ld", on[3]);
    }
    // Step 1 nudged early still plays when play starts.
    Pattern r = singleHit(SoundType::Rim, 16, 120.0f);
    r.rows[0].steps[0].nudge = -0.3f;
    on = onsets(render(r, 6000), 0.01f, 600);
    CHECK(on.size() == 1 && on[0] >= lat && on[0] - lat <= 8, "early first step at %ld", on.empty() ? -1L : on[0]);
    // Choke group: a second row in the group cuts the first.
    Pattern c;
    c.tempo = 120.0f;
    Row ride; ride.voice.type = SoundType::Crash; ride.voice.decay = 1.0f; ride.choke = 2; ride.steps[0].velocity = 1.0f;
    Row stop; stop.voice.type = SoundType::Rim; stop.volume = 0.0001f; stop.choke = 2; stop.steps[4].velocity = 1.0f;
    c.rows = {ride, stop};
    auto x = render(c, 48000);
    float late = 0;
    for (size_t i = 4 * 6000 + 2000; i < x.size(); ++i) late = std::max(late, std::abs(x[i]));
    CHECK(late < 1e-3f, "choke left the crash ringing (%.4f)", late);
    // Every sound makes a finite, audible hit that ends.
    for (int t = 0; t < static_cast<int>(SoundType::Count); ++t) {
        if (static_cast<SoundType>(t) == SoundType::Sample) continue;
        Pattern one;
        one.tempo = 120.0f;
        Row row; row.voice.type = static_cast<SoundType>(t); row.voice.decay = 0.3f; row.steps[0].velocity = 1.0f;
        one.rows = {row};
        one.numSteps = 32;
        auto y = render(one, 150000);
        float peak = 0, tail = 0;
        bool finite = true;
        for (size_t i = 0; i < y.size(); ++i) {
            finite = finite && std::isfinite(y[i]);
            peak = std::max(peak, std::abs(y[i]));
            if (i > 144000) tail = std::max(tail, std::abs(y[i]));
        }
        CHECK(finite && peak > 0.02f && tail < 1e-3f, "%s: peak %.3f tail %.4f", soundTypeName(static_cast<SoundType>(t)), peak, tail);
    }
}

static void testTrackEffects() {
    std::printf("track effects and mixer\n");
    const float sr = 48000.0f;
    // Codec round trip.
    Pattern p = makeStarterPattern(0);
    p.drumVolume = 0.5f;
    p.drumPan = -0.25f;
    InsertSlot eq; eq.type = InsertType::EQ; insertDefaults(eq.type, eq.p); eq.p[0] = 200.0f;
    InsertSlot verb; verb.type = InsertType::Reverb; insertDefaults(verb.type, verb.p); verb.enabled = false;
    p.drumInserts = {eq, verb};
    KeysPart k; k.inserts = {verb};
    p.keys.push_back(k);
    AudioPart a; a.inserts = {eq};
    p.audio.push_back(a);
    std::vector<float> enc = p.encode();
    Pattern d;
    CHECK(Pattern::decode(enc.data(), static_cast<int>(enc.size()), d), "decode with inserts");
    CHECK(d.drumVolume == 0.5f && d.drumPan == -0.25f, "drum mix kept");
    CHECK(d.drumInserts.size() == 2 && d.drumInserts[0].type == InsertType::EQ && d.drumInserts[0].p[0] == 200.0f &&
          !d.drumInserts[1].enabled, "drum inserts kept");
    CHECK(d.keys.size() == 1 && d.keys[0].inserts.size() == 1 && d.keys[0].inserts[0].type == InsertType::Reverb, "keys insert kept");
    CHECK(d.audio.size() == 1 && d.audio[0].inserts.size() == 1, "audio insert kept");
    CHECK(!Pattern::decode(enc.data(), static_cast<int>(enc.size()) - 2, d), "truncated inserts refused");
    std::vector<float> v5 = olderEncoding(makeStarterPattern(0), 5);
    CHECK(Pattern::decode(v5.data(), static_cast<int>(v5.size()), d) && d.drumVolume == 1.0f && d.drumInserts.empty(), "v5 loads");
    // The drum volume and a drum effect change the sound, and the track meter sees it.
    auto level = [&](Pattern q) {
        Engine e(sr, 1024);
        e.setPattern(q);
        e.play();
        auto x = renderMono(e, 24000, 256);
        float pk = 0;
        for (float v : x) pk = std::max(pk, std::abs(v));
        return std::make_pair(pk, e.takeTrackPeak(0));
    };
    Pattern beat = makeStarterPattern(0);
    auto loud = level(beat);
    CHECK(loud.first > 0.05f && loud.second > 0.05f, "beat level %.3f meter %.3f", loud.first, loud.second);
    Pattern off = beat; off.drumVolume = 0.0f;
    auto quiet = level(off);
    CHECK(quiet.first < 1e-4f, "drum volume 0 left %.5f", quiet.first);
    Pattern cut = beat;
    InsertSlot down; down.type = InsertType::Util; insertDefaults(down.type, down.p); down.p[0] = -24.0f;
    cut.drumInserts = {down};
    auto softer = level(cut);
    CHECK(softer.first < loud.first * 0.2f, "drum effect did not turn it down (%.3f vs %.3f)", softer.first, loud.first);
    // A song keeps the first loop's mixer.
    Song song;
    song.patterns = {cut, beat};
    song.drums = {Clip{0, 16, 0}, Clip{16, 16, 1}};
    Pattern flat = song.flatten();
    CHECK(flat.drumInserts.size() == 1 && flat.drumInserts[0].p[0] == -24.0f, "song keeps drum effects");
    std::vector<float> se = song.encode();
    Song back;
    CHECK(Song::decode(se.data(), static_cast<int>(se.size()), back) && back.patterns[0].drumInserts.size() == 1, "song codec keeps effects");
    // Changing an effect's type on the fly is safe.
    Engine e(sr, 512);
    Pattern q = beat;
    for (int t = 0; t < static_cast<int>(InsertType::Count); ++t) {
        InsertSlot x; x.type = static_cast<InsertType>(t); insertDefaults(x.type, x.p);
        q.drumInserts = {x, x};
        e.setPattern(q);
        e.play();
        auto out = renderMono(e, 4096, 256);
        bool ok = true;
        for (float v : out) ok = ok && std::isfinite(v) && std::abs(v) < 8.0f;
        CHECK(ok, "effect type %d plays cleanly on the drums", t);
        e.collectGarbage();
    }
}

// A test instrument: a sine per zone at the zone's own pitch.
static std::shared_ptr<Instrument> makeSineInstrument(int id, std::vector<int> keys, float seconds = 1.0f) {
    auto inst = std::make_shared<Instrument>();
    inst->id = id;
    inst->release = 0.1f;
    for (int k : keys) {
        InstrumentZone z;
        z.key = k;
        z.sampleRate = 44100.0f;
        const int n = static_cast<int>(seconds * z.sampleRate);
        const double hz = 440.0 * std::pow(2.0, (k - 69) / 12.0);
        z.left.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) z.left[static_cast<size_t>(i)] = static_cast<int16_t>(20000.0 * std::sin(2 * kPi * hz * i / z.sampleRate));
        inst->zones.push_back(std::move(z));
    }
    return inst;
}

// Zero crossings per second / 2 = the pitch.
static double pitchOf(const std::vector<float>& x, float sr, int from, int to) {
    int c = 0;
    for (int i = from + 1; i < to; ++i) if ((x[static_cast<size_t>(i - 1)] < 0) != (x[static_cast<size_t>(i)] < 0)) ++c;
    return c / 2.0 / ((to - from) / static_cast<double>(sr));
}

static void testInstruments() {
    std::printf("recorded instruments\n");
    const float sr = 48000.0f;
    auto inst = makeSineInstrument(7, {48, 60, 72});
    CHECK(inst->nearest(61)->key == 60 && inst->nearest(66)->key == 72 && inst->nearest(54)->key == 60 && inst->nearest(10)->key == 48,
          "nearest zone");
    // Codec keeps the instrument number.
    Pattern p;
    p.numSteps = 16;
    KeysPart k;
    k.instrument = 7;
    k.lengthSteps = 16;
    k.notes.push_back(Note{0, 8, 62, 1.0f});
    p.keys.push_back(k);
    std::vector<float> enc = p.encode();
    Pattern d;
    CHECK(Pattern::decode(enc.data(), static_cast<int>(enc.size()), d) && d.keys.size() == 1 && d.keys[0].instrument == 7, "instrument kept");
    std::vector<float> v6 = olderEncoding(p, 6);
    CHECK(Pattern::decode(v6.data(), static_cast<int>(v6.size()), d) && d.keys[0].instrument == -1, "v6 loads with the synth");
    // It plays the note at the right pitch (D4, from the C4 zone).
    Engine e(sr, 512);
    e.setInstrument(0, inst);
    e.setPattern(p);
    e.play();
    auto out = renderMono(e, 24000, 256);
    const double hz = pitchOf(out, sr, 2000, 20000);
    const double want = 440.0 * std::pow(2.0, (62 - 69) / 12.0);
    CHECK(std::abs(hz - want) < 3.0, "pitch %.1f Hz, want %.1f", hz, want);
    float pk = 0;
    for (float x : out) pk = std::max(pk, std::abs(x));
    CHECK(pk > 0.05f && pk < 2.0f, "level %.3f", pk);
    // Note off (step 8 = 0.5 s at 120 BPM... 8 steps = 1 s) then it dies away.
    auto tail = renderMono(e, 24000, 256);   // 0.5..1.0 s, note still on
    auto after = renderMono(e, 24000, 256);  // 1.0..1.5 s: released after step 8
    float late = 0;
    for (size_t i = 12000; i < after.size(); ++i) late = std::max(late, std::abs(after[i]));
    CHECK(late < 0.01f, "released note died away (%.4f)", late);
    // A part asking for an instrument that is not loaded is silent, not the synth.
    Engine e2(sr, 512);
    Pattern q = p;
    q.keys[0].instrument = 99;
    e2.setPattern(q);
    e2.play();
    auto silent = renderMono(e2, 12000, 256);
    float s2 = 0;
    for (float x : silent) s2 = std::max(s2, std::abs(x));
    CHECK(s2 < 1e-5f, "missing instrument is silent (%.5f)", s2);
    // Swapping the instrument while notes play is safe.
    e.setInstrument(0, makeSineInstrument(7, {60}));
    auto swapped = renderMono(e, 4096, 256);
    bool ok = true;
    for (float x : swapped) ok = ok && std::isfinite(x);
    CHECK(ok, "swap stays clean");
    e.setInstrument(0, nullptr);
    renderMono(e, 2048, 256);
    e.collectGarbage();
    // Export gets the instrument too.
    ExportOptions opt;
    opt.sampleRate = 44100.0f;
    opt.bars = 1;
    opt.normalize = false;
    InstrumentSet set{};
    set[0] = inst;
    std::array<std::shared_ptr<const SampleBuffer>, kMaxSamples> none{};
    ExportResult r = renderSong(p, none, opt, {}, set);
    float ep = 0;
    for (float x : r.left) ep = std::max(ep, std::abs(x));
    CHECK(ep > 0.02f, "export plays the instrument (%.3f)", ep);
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

static KeysPart bassPart(const std::vector<Note>& notes, int patchIndex = 0) {
    KeysPart k;
    k.patch = factoryPatches()[patchIndex];
    k.notes = notes;
    k.lengthSteps = 16;
    return k;
}

static void testKeys() {
    std::printf("keyboard parts\n");
    const float sr = 48000.0f;
    // Codec round trip with notes and a sound.
    {
        Pattern p = makeStarterPattern(2);
        p.keys.push_back(bassPart({{0, 2, 36, 0.9f}, {4, 1.5f, 43, 0.7f}, {8, 4, 39, 0.8f}}, 2));
        p.keys[0].patch[kCutoff] = 0.41f;
        p.keys[0].patch.mods[5] = {ModSource::Lfo3, kAPos, -0.25f};
        p.keys.push_back(bassPart({{2, 1, 72, 0.5f}}, 4));
        p.keys[1].lengthSteps = 32;
        p.keys[1].mute = true;
        std::vector<float> enc = p.encode();
        Pattern d;
        CHECK(Pattern::decode(enc.data(), static_cast<int>(enc.size()), d), "decode with keys");
        CHECK(d.keys.size() == 2, "parts %zu", d.keys.size());
        if (d.keys.size() == 2) {
            CHECK(d.keys[0].notes.size() == 3 && d.keys[0].notes[1].pitch == 43, "notes kept");
            CHECK(d.keys[0].patch[kCutoff] == 0.41f, "patch kept");
            CHECK(d.keys[0].patch.mods[5].source == ModSource::Lfo3, "mod slot kept");
            CHECK(d.keys[1].lengthSteps == 32 && d.keys[1].mute, "part settings kept");
            CHECK(d.keys[0].events.size() == 6, "events built %zu", d.keys[0].events.size());
        }
        // A cut-off encoding is refused, not read past its end.
        CHECK(!Pattern::decode(enc.data(), static_cast<int>(enc.size()) - 3, d), "truncated refused");
        // Old version 1 data still loads.
        Pattern starter = makeStarterPattern(0);
        std::vector<float> v1 = olderEncoding(starter, 1);
        CHECK(Pattern::decode(v1.data(), static_cast<int>(v1.size()), d) && d.keys.empty() && d.rows.size() == starter.rows.size() &&
              d.rows[0].steps[0].velocity == starter.rows[0].steps[0].velocity, "v1 loads");
    }
    // A note starts exactly on its step, at any block size.
    for (int block : {64, 333, 1024}) {
        Engine e(sr, 1024);
        MasterSettings m; m.glueAmount = 0.0f; m.airDb = 0.0f;
        e.setMaster(m);
        Pattern p; p.tempo = 120.0f;
        SynthPatch init;               // plain saw, 5 ms attack
        init[kE1A] = 0.0f;
        KeysPart k; k.patch = init; k.notes = {{0, 1, 55, 1.0f}, {4, 2, 60, 1.0f}, {12, 1, 64, 1.0f}};
        p.keys.push_back(k);
        e.setPattern(p);
        e.play();
        std::vector<float> x = renderMono(e, static_cast<long>(sr * 2.0), block);
        auto on = onsets(x, 0.002f, 3000);
        const int lat = [&] { MasterChain mc; mc.prepare(sr); return mc.latencyFrames(); }();
        CHECK(on.size() >= 3, "found %zu note onsets", on.size());
        // The note on step 1 plays the moment play starts.
        if (!on.empty()) {
            CHECK(on[0] >= lat && on[0] - lat <= 8, "block %d note on step 1 at %ld", block, on[0]);
            on.erase(on.begin());
        }
        // A synth note fades in over 0.5 ms and goes through the filter, so the
        // level crosses the threshold a few samples after the note starts.
        if (on.size() >= 2) {
            CHECK(on[0] >= 4 * 6000 + lat && on[0] - (4 * 6000 + lat) <= 8, "block %d first note at %ld (lat %d)", block, on[0], lat);
            CHECK(on[1] >= 12 * 6000 + lat && on[1] - (12 * 6000 + lat) <= 8, "block %d second note at %ld", block, on[1]);
        }
    }
    // Removing a note while it plays stops it; stop releases everything.
    {
        Engine e(sr, 512);
        Pattern p; p.tempo = 120.0f;
        SynthPatch pad; pad[kE1R] = 0.05f;
        KeysPart k; k.patch = pad; k.notes = {{0, 16, 48, 1.0f}};
        p.keys.push_back(k);
        e.setPattern(p);
        e.play();
        renderMono(e, 12000, 256);
        p.keys[0].notes.clear();
        e.setPattern(p);
        std::vector<float> x = renderMono(e, 24000, 256);
        float tail = 0;
        for (size_t i = 12000; i < x.size(); ++i) tail = std::max(tail, std::abs(x[i]));
        CHECK(tail < 1e-3f, "removed note fades out (%.5f)", tail);

        p.keys[0].notes = {{0, 16, 48, 1.0f}};
        e.setPattern(p);
        e.play();
        renderMono(e, 12000, 256);
        e.stop();
        x = renderMono(e, 24000, 256);
        tail = 0;
        for (size_t i = 12000; i < x.size(); ++i) tail = std::max(tail, std::abs(x[i]));
        CHECK(tail < 1e-3f, "stop releases notes (%.5f)", tail);
    }
    // The on-screen keys play even when stopped.
    {
        Engine e(sr, 512);
        Pattern p;
        p.keys.push_back(KeysPart{});
        e.setPattern(p);
        e.noteOn(0, 60, 0.9f);
        std::vector<float> x = renderMono(e, 9600, 256);
        float peak = 0;
        for (float v : x) peak = std::max(peak, std::abs(v));
        CHECK(peak > 0.01f, "live note sounds (%.4f)", peak);
        e.noteOff(0, 60);
        x = renderMono(e, 48000, 256);
        peak = 0;
        for (size_t i = 24000; i < x.size(); ++i) peak = std::max(peak, std::abs(x[i]));
        CHECK(peak < 1e-3f, "live note ends (%.5f)", peak);
    }
    // Export with drums and keys hits the loudness target.
    {
        Pattern p = makeStarterPattern(2);
        p.keys.push_back(bassPart({{0, 3, 36, 0.9f}, {6, 2, 36, 0.8f}, {10, 3, 39, 0.9f}}, 2));
        p.keys.push_back(bassPart({{0, 16, 60, 0.6f}, {0, 16, 63, 0.6f}, {0, 16, 67, 0.6f}}, 1));
        ExportOptions opt; opt.bars = 4;
        ExportResult r = renderSong(p, noSamples(), opt);
        CHECK(allFinite(r.left) && allFinite(r.right), "export finite");
        CHECK(std::abs(r.loudness.integratedLufs + 14.0) < 0.5, "keys export %.2f LUFS", r.loudness.integratedLufs);
        CHECK(r.loudness.truePeakDb <= -0.95, "keys export true peak %.2f", r.loudness.truePeakDb);
    }
}

int main() {
    testPatternCodec();
    testKeys();
    testAudioParts();
    testSong();
    testFxLanes();
    testRollsAndNudge();
    testTrackEffects();
    testInstruments();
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
