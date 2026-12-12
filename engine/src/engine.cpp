// Tiberium Beats - the drum loop engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/engine.h"

#include <algorithm>
#include <cmath>

namespace tb {

namespace {
constexpr uint32_t kSongSeed = 0x7B5EED01u;  // same seed = same export every time

inline double swingOffset(int64_t globalStep, float swing) {
    return (globalStep & 1) ? 0.5 * swing : 0.0;
}
}  // namespace

Engine::Engine(float sampleRate, int maxBlockFrames)
    : sr_(sampleRate), maxBlock_(std::max(64, maxBlockFrames)) {
    for (auto& p : samplePtrs_) p.store(nullptr, std::memory_order_relaxed);
    for (auto& v : voices_) v.voice.setSampleRate(sr_);
    nextSlot_.fill(0);
    scratch_.assign(static_cast<size_t>(maxBlock_), 0.0f);
    master_.prepare(sr_);
    ownedPattern_ = std::make_unique<Pattern>();
    pattern_.store(ownedPattern_.get(), std::memory_order_release);
    ownedMaster_ = std::make_unique<MasterSettings>();
    masterSettings_ = *ownedMaster_;
    masterPtr_.store(ownedMaster_.get(), std::memory_order_release);
    rng_.seed(kSongSeed);
}

Engine::~Engine() {
    // The audio stream must be stopped before the engine is destroyed.
    for (auto& g : garbage_) g.free();
}

void Engine::retire(std::function<void()> deleter) {
    garbage_.push_back({blockCounter_.load(std::memory_order_acquire), std::move(deleter)});
}

void Engine::collectGarbage() {
    std::lock_guard<std::mutex> lock(controlMutex_);
    const uint64_t now = blockCounter_.load(std::memory_order_acquire);
    auto it = std::remove_if(garbage_.begin(), garbage_.end(), [&](Garbage& g) {
        if (now >= g.stamp + 2) { g.free(); return true; }
        return false;
    });
    garbage_.erase(it, garbage_.end());
}

void Engine::setPattern(const Pattern& p) {
    auto next = std::make_unique<Pattern>(p);
    if (next->rows.size() > static_cast<size_t>(kMaxRows)) next->rows.resize(kMaxRows);
    next->numSteps = std::clamp(next->numSteps, 1, kMaxSteps);
    next->tempo = clampf(next->tempo, 40.0f, 300.0f);
    next->swing = clampf(next->swing, 0.0f, 0.75f);
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        Pattern* old = ownedPattern_.release();
        ownedPattern_ = std::move(next);
        pattern_.store(ownedPattern_.get(), std::memory_order_release);
        retire([old] { delete old; });
    }
    collectGarbage();
}

Pattern Engine::pattern() const {
    std::lock_guard<std::mutex> lock(controlMutex_);
    return *ownedPattern_;
}

void Engine::setSample(int id, std::shared_ptr<const SampleBuffer> sample) {
    if (id < 0 || id >= kMaxSamples) return;
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        auto old = ownedSamples_[id];
        ownedSamples_[id] = std::move(sample);
        samplePtrs_[id].store(ownedSamples_[id].get(), std::memory_order_release);
        if (old) retire([old]() mutable { old.reset(); });
    }
    collectGarbage();
}

std::shared_ptr<const SampleBuffer> Engine::sample(int id) const {
    if (id < 0 || id >= kMaxSamples) return nullptr;
    std::lock_guard<std::mutex> lock(controlMutex_);
    return ownedSamples_[id];
}

void Engine::setMaster(const MasterSettings& m) {
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        MasterSettings* old = ownedMaster_.release();
        ownedMaster_ = std::make_unique<MasterSettings>(m);
        masterSettings_ = m;
        masterPtr_.store(ownedMaster_.get(), std::memory_order_release);
        retire([old] { delete old; });
    }
    collectGarbage();
}

MasterSettings Engine::master() const {
    std::lock_guard<std::mutex> lock(controlMutex_);
    return masterSettings_;
}

void Engine::play() {
    restart_.store(true, std::memory_order_release);
    playing_.store(true, std::memory_order_release);
}

void Engine::stop() {
    playing_.store(false, std::memory_order_release);
    currentStep_.store(-1, std::memory_order_relaxed);
}

void Engine::preview(int row, float velocity) {
    previewVel_.store(velocity, std::memory_order_relaxed);
    previewRow_.store(row, std::memory_order_release);
}

// ------------------------------------------------------------------ audio

void Engine::triggerRow(const Pattern& p, int row, float velocity) {
    if (row < 0 || row >= static_cast<int>(p.rows.size())) return;
    const Row& r = p.rows[row];
    const SampleBuffer* buf = nullptr;
    if (r.voice.type == SoundType::Sample) {
        if (r.sampleId < 0 || r.sampleId >= kMaxSamples) return;
        buf = samplePtrs_[r.sampleId].load(std::memory_order_acquire);
        if (!buf || buf->left.empty()) return;
    }

    // Choke: a closed hat cuts a ringing open hat, like on a real kit.
    if (r.voice.type == SoundType::ClosedHat) {
        for (auto& v : voices_)
            if (v.voice.active() && v.type == SoundType::OpenHat) v.voice.release(0.012f);
    }

    const int base = row * kVoicesPerRow;
    for (int k = 0; k < kVoicesPerRow; ++k) voices_[base + k].voice.release(0.005f);
    VoiceSlot& slot = voices_[base + nextSlot_[row]];
    nextSlot_[row] = (nextSlot_[row] + 1) % kVoicesPerRow;

    slot.row = row;
    slot.type = r.voice.type;
    slot.sampleId = r.sampleId;
    slot.sample = buf;
    const float angle = (clampf(r.pan, -1.0f, 1.0f) + 1.0f) * (kPi / 4.0f);
    const float vol = r.volume;
    slot.gainL = std::cos(angle) * vol * 1.41421356f;
    slot.gainR = std::sin(angle) * vol * 1.41421356f;
    // Keep the center at unity, and stop hard-panned sounds getting louder.
    if (slot.gainL > vol) slot.gainL = vol;
    if (slot.gainR > vol) slot.gainR = vol;

    if (buf) slot.sampleView = buf->view();
    slot.voice.trigger(r.voice, velocity, buf ? &slot.sampleView : nullptr, rng_.next());
}

void Engine::renderVoices(float* left, float* right, int frames) {
    while (frames > 0) {
        const int n = std::min(frames, maxBlock_);
        for (auto& v : voices_) {
            if (!v.voice.active()) continue;
            std::fill(scratch_.begin(), scratch_.begin() + n, 0.0f);
            v.voice.render(scratch_.data(), n);
            for (int i = 0; i < n; ++i) {
                left[i] += scratch_[i] * v.gainL;
                right[i] += scratch_[i] * v.gainR;
            }
        }
        left += n;
        right += n;
        frames -= n;
    }
}

void Engine::render(float* left, float* right, int frames) {
    std::fill(left, left + frames, 0.0f);
    std::fill(right, right + frames, 0.0f);

    const Pattern* p = pattern_.load(std::memory_order_acquire);

    const MasterSettings* ms = masterPtr_.load(std::memory_order_acquire);
    if (ms != appliedMaster_) {
        master_.setSettings(*ms);
        appliedMaster_ = ms;
    }

    // A sample that was replaced or unloaded must not be read any more.
    for (auto& v : voices_) {
        if (v.voice.active() && v.sample &&
            samplePtrs_[v.sampleId].load(std::memory_order_acquire) != v.sample)
            v.voice.kill();
    }

    if (restart_.exchange(false, std::memory_order_acq_rel)) {
        stepPhase_ = 0.0;
        nextStep_ = 0;
        rng_.seed(kSongSeed);
    }

    const int pv = previewRow_.exchange(-1, std::memory_order_acq_rel);
    if (pv >= 0 && p) triggerRow(*p, pv, previewVel_.load(std::memory_order_relaxed));

    const bool playing = playing_.load(std::memory_order_acquire) && p && p->numSteps > 0;
    const double inc = playing ? (p->tempo / 60.0 * 4.0) / sr_ : 0.0;  // steps per frame

    int pos = 0;
    while (pos < frames) {
        int n = frames - pos;
        if (playing) {
            const double event = static_cast<double>(nextStep_) + swingOffset(nextStep_, p->swing);
            const double until = (event - stepPhase_) / inc;
            const int k = until <= 0.0 ? 0 : (until < n ? static_cast<int>(std::ceil(until)) : n);
            if (k < n) {
                if (k > 0) {
                    renderVoices(left + pos, right + pos, k);
                    stepPhase_ += k * inc;
                    pos += k;
                }
                const int step = static_cast<int>(nextStep_ % p->numSteps);
                bool anySolo = false;
                for (const Row& r : p->rows) anySolo = anySolo || r.solo;
                for (int row = 0; row < static_cast<int>(p->rows.size()); ++row) {
                    const Row& r = p->rows[row];
                    const Step& s = r.steps[step];
                    if (s.velocity <= 0.0f || r.mute || (anySolo && !r.solo)) continue;
                    if (s.probability < 1.0f && rng_.unipolar() >= s.probability) continue;
                    triggerRow(*p, row, s.velocity);
                }
                currentStep_.store(step, std::memory_order_relaxed);
                ++nextStep_;
                continue;
            }
        }
        renderVoices(left + pos, right + pos, n);
        if (playing) stepPhase_ += n * inc;
        pos += n;
    }

    master_.process(left, right, frames);

    const float mv = p ? clampf(p->masterVolume, 0.0f, 1.0f) : 1.0f;
    float pl = 0.0f, pr = 0.0f;
    for (int i = 0; i < frames; ++i) {
        left[i] *= mv;
        right[i] *= mv;
        pl = std::max(pl, std::abs(left[i]));
        pr = std::max(pr, std::abs(right[i]));
    }
    peakL_.store(pl, std::memory_order_relaxed);
    peakR_.store(pr, std::memory_order_relaxed);
    grDb_.store(master_.lastGainReductionDb(), std::memory_order_relaxed);
    blockCounter_.fetch_add(1, std::memory_order_acq_rel);
}

// ------------------------------------------------------------------ export

ExportResult renderSong(const Pattern& pattern,
                        const std::array<std::shared_ptr<const SampleBuffer>, kMaxSamples>& samples,
                        const ExportOptions& opt,
                        const std::function<bool(float)>& progress) {
    ExportResult out;
    const float sr = opt.sampleRate;
    const double stepsPerSecond = clampf(pattern.tempo, 40.0f, 300.0f) / 60.0 * 4.0;
    const int bars = std::max(1, opt.bars);
    const long songFrames = static_cast<long>(std::ceil(bars * 16 / stepsPerSecond * sr));
    const long tailFrames = static_cast<long>(std::max(0.0f, opt.tailSeconds) * sr);
    const long totalFrames = songFrames + tailFrames;
    const int block = 512;

    float gainDb = opt.master.inputGainDb;
    const int maxPasses = opt.normalize ? 6 : 1;
    float prevGain = 0.0f;
    double prevLufs = 0.0;
    for (int pass = 0; pass < maxPasses; ++pass) {
        Engine e(sr, block);
        Pattern p = pattern;
        e.setPattern(p);
        for (int i = 0; i < kMaxSamples; ++i)
            if (samples[i]) e.setSample(i, samples[i]);
        MasterSettings m = opt.master;
        m.inputGainDb = gainDb;
        e.setMaster(m);
        e.play();

        // The master chain delays audio a little (lookahead); drop that.
        const int latency = [&] { MasterChain mc; mc.prepare(sr); return mc.latencyFrames(); }();
        out.left.assign(totalFrames, 0.0f);
        out.right.assign(totalFrames, 0.0f);
        std::vector<float> bl(block), br(block);
        long written = -latency;
        long rendered = 0;
        const long needed = totalFrames + latency;
        while (rendered < needed) {
            // Stop triggering new steps once the song is over; let tails ring.
            if (rendered >= songFrames && e.isPlaying()) e.stop();
            int n = static_cast<int>(std::min<long>(block, needed - rendered));
            if (e.isPlaying() && rendered < songFrames)
                n = static_cast<int>(std::min<long>(n, songFrames - rendered));
            e.render(bl.data(), br.data(), n);
            for (int i = 0; i < n; ++i, ++written) {
                if (written >= 0 && written < totalFrames) {
                    out.left[written] = bl[i];
                    out.right[written] = br[i];
                }
            }
            rendered += n;
            if (progress && (rendered % (block * 64) < block)) {
                float f = (pass + static_cast<float>(rendered) / needed) / maxPasses;
                if (!progress(f)) { out.cancelled = true; return out; }
            }
        }

        // Short fade at the very end so the file never ends with a click.
        const long fade = std::min<long>(totalFrames, static_cast<long>(0.05f * sr));
        for (long i = 0; i < fade; ++i) {
            float g = static_cast<float>(i) / fade;
            out.left[totalFrames - 1 - i] *= g;
            out.right[totalFrames - 1 - i] *= g;
        }

        out.loudness = measureLoudness(out.left.data(), out.right.data(), totalFrames, sr);
        out.appliedGainDb = gainDb;
        if (!opt.normalize || out.loudness.integratedLufs < -60.0) break;
        const float diff = static_cast<float>(opt.targetLufs - out.loudness.integratedLufs);
        if (std::abs(diff) < 0.2f) break;
        // The limiter makes loudness grow slower than the gain, so use the
        // slope seen between passes to aim better.
        float slope = 1.0f;
        if (pass > 0 && std::abs(gainDb - prevGain) > 0.05f)
            slope = clampf(static_cast<float>((out.loudness.integratedLufs - prevLufs) / (gainDb - prevGain)), 0.25f, 1.0f);
        prevGain = gainDb;
        prevLufs = out.loudness.integratedLufs;
        const float nextGain = clampf(gainDb + diff / slope, -24.0f, 30.0f);
        if (std::abs(nextGain - gainDb) < 0.05f) break;  // limiter can't go louder
        gainDb = nextGain;
    }
    if (progress) progress(1.0f);
    return out;
}

}  // namespace tb
