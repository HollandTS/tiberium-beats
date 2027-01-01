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
    scratchR_.assign(static_cast<size_t>(maxBlock_), 0.0f);
    busL_.assign(static_cast<size_t>(maxBlock_), 0.0f);
    busR_.assign(static_cast<size_t>(maxBlock_), 0.0f);
    drumFx_.prepare(sr_);
    for (auto& sy : synths_) sy.prepare(sr_);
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
    for (auto& f : insertFx_) delete f.load(std::memory_order_acquire);
}

// Makes sure every track effect slot has a running effect of the right type.
// Control thread only (it allocates); the audio thread sees the new effect on its next block.
void Engine::syncInserts(const Pattern& p) {
    auto sync = [&](int track, const std::vector<InsertSlot>& slots) {
        for (int k = 0; k < static_cast<int>(slots.size()) && k < kMaxInserts; ++k) {
            std::atomic<InsertFx*>& a = insertFx_[static_cast<size_t>(track * kMaxInserts + k)];
            InsertFx* cur = a.load(std::memory_order_acquire);
            if (cur && cur->type() == slots[static_cast<size_t>(k)].type) continue;
            a.store(new InsertFx(slots[static_cast<size_t>(k)].type, sr_), std::memory_order_release);
            if (cur) retire([cur] { delete cur; });
        }
    };
    sync(0, p.drumInserts);
    for (int i = 0; i < static_cast<int>(p.keys.size()) && i < kMaxKeysParts; ++i) sync(keysTrack(i), p.keys[static_cast<size_t>(i)].inserts);
    for (int i = 0; i < static_cast<int>(p.audio.size()) && i < kMaxAudioParts; ++i) sync(audioTrack(i), p.audio[static_cast<size_t>(i)].inserts);
}

float Engine::insertReduction(int track, int slot) const {
    if (track < 0 || track >= kTracks || slot < 0 || slot >= kMaxInserts) return 0.0f;
    const InsertFx* f = insertFx_[static_cast<size_t>(track * kMaxInserts + slot)].load(std::memory_order_acquire);
    return f ? f->reductionDb() : 0.0f;
}

void Engine::runInserts(int track, const std::vector<InsertSlot>& slots, double ph0, float tempo, float* l, float* r, int n) {
    for (int k = 0; k < static_cast<int>(slots.size()) && k < kMaxInserts; ++k) {
        InsertFx* f = insertFx_[static_cast<size_t>(track * kMaxInserts + k)].load(std::memory_order_acquire);
        if (f && f->type() == slots[static_cast<size_t>(k)].type) f->process(slots[static_cast<size_t>(k)], ph0, curInc_, tempo, l, r, n);
    }
}

void Engine::meterTrack(int track, const float* l, const float* r, int n) {
    float pk = 0.0f;
    for (int i = 0; i < n; ++i) pk = std::max(pk, std::max(std::fabs(l[i]), std::fabs(r[i])));
    std::atomic<float>& a = trackPeak_[static_cast<size_t>(track)];
    float old = a.load(std::memory_order_relaxed);
    while (pk > old && !a.compare_exchange_weak(old, pk, std::memory_order_acq_rel)) {}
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
    next->numSteps = std::clamp(next->numSteps, 1, next->song ? kMaxSongSteps : kMaxSteps);
    for (Row& r : next->rows)
        if (r.steps.size() < static_cast<size_t>(next->numSteps)) r.steps.resize(next->numSteps);
    next->tempo = clampf(next->tempo, 40.0f, 300.0f);
    next->swing = clampf(next->swing, 0.0f, 0.75f);
    next->prepare();   // keyboard note events, built here and not on the audio thread
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        syncInserts(*next);
    }
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        next->generation = ++generation_;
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

void Engine::setInstrument(int slot, std::shared_ptr<const Instrument> inst) {
    if (slot < 0 || slot >= kMaxInstruments) return;
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        auto old = ownedInst_[static_cast<size_t>(slot)];
        ownedInst_[static_cast<size_t>(slot)] = std::move(inst);
        instPtrs_[static_cast<size_t>(slot)].store(ownedInst_[static_cast<size_t>(slot)].get(), std::memory_order_release);
        if (old) retire([old]() mutable { old.reset(); });
    }
    collectGarbage();
}

std::shared_ptr<const Instrument> Engine::instrument(int slot) const {
    if (slot < 0 || slot >= kMaxInstruments) return nullptr;
    std::lock_guard<std::mutex> lock(controlMutex_);
    return ownedInst_[static_cast<size_t>(slot)];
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

void Engine::noteOn(int part, int pitch, float velocity) {
    if (part < 0 || part >= kMaxKeysParts || pitch < 0 || pitch > 127) return;
    std::lock_guard<std::mutex> lock(controlMutex_);
    uint32_t h = liveHead_.load(std::memory_order_relaxed);
    if (h - liveTail_.load(std::memory_order_acquire) >= kLiveSize) return;  // full: drop
    live_[h % kLiveSize] = {part, pitch, clampf(velocity, 0.01f, 1.0f), true};
    liveHead_.store(h + 1, std::memory_order_release);
}

void Engine::noteOff(int part, int pitch) {
    if (part < 0 || part >= kMaxKeysParts || pitch < 0 || pitch > 127) return;
    std::lock_guard<std::mutex> lock(controlMutex_);
    uint32_t h = liveHead_.load(std::memory_order_relaxed);
    if (h - liveTail_.load(std::memory_order_acquire) >= kLiveSize) return;
    live_[h % kLiveSize] = {part, pitch, 0.0f, false};
    liveHead_.store(h + 1, std::memory_order_release);
}

// ------------------------------------------------------------------ audio

// Queues the hits of one step: its nudge and roll decide when each one plays.
void Engine::scheduleStep(const Pattern& p, int64_t globalStep, bool anySolo) {
    const int step = static_cast<int>(globalStep % p.numSteps);
    const double base = static_cast<double>(globalStep) + swingOffset(globalStep, p.swing);
    for (int row = 0; row < static_cast<int>(p.rows.size()); ++row) {
        const Row& r = p.rows[row];
        if (step >= static_cast<int>(r.steps.size())) continue;
        const Step& s = r.steps[static_cast<size_t>(step)];
        if (s.velocity <= 0.0f || r.mute || (anySolo && !r.solo)) continue;
        if (s.probability < 1.0f && rng_.unipolar() >= s.probability) continue;
        const int rolls = std::clamp(s.ratchet, 1, 4);
        const double start = base + clampf(s.nudge, -0.5f, 0.5f);
        for (int k = 0; k < rolls && numHits_ < kMaxHits; ++k) {
            // Later hits of a roll are a little softer, like a real drum roll.
            hits_[numHits_++] = {start + static_cast<double>(k) / rolls, row, s.velocity * (k == 0 ? 1.0f : 0.85f)};
        }
    }
}

void Engine::triggerRow(const Pattern& p, int row, float velocity) {
    if (row < 0 || row >= static_cast<int>(p.rows.size())) return;
    const Row& r = p.rows[row];
    const SampleBuffer* buf = nullptr;
    if (r.voice.type == SoundType::Sample) {
        if (r.sampleId < 0 || r.sampleId >= kMaxSamples) return;
        buf = samplePtrs_[r.sampleId].load(std::memory_order_acquire);
        if (!buf || buf->left.empty()) return;
    }

    // Choke: a closed hat cuts a ringing open hat, like on a real kit,
    // and rows in the same choke group cut each other.
    if (r.voice.type == SoundType::ClosedHat) {
        for (auto& v : voices_)
            if (v.voice.active() && v.type == SoundType::OpenHat) v.voice.release(0.012f);
    }
    if (r.choke > 0) {
        for (auto& v : voices_)
            if (v.voice.active() && v.row != row && v.row >= 0 && v.row < static_cast<int>(p.rows.size()) &&
                p.rows[static_cast<size_t>(v.row)].choke == r.choke)
                v.voice.release(0.012f);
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

void Engine::armMarker(double step) {
    markerFrame_.store(-1, std::memory_order_release);
    markerStep_.store(step, std::memory_order_release);
}

void Engine::renderClick(float* left, float* right, int frames) {
    for (int i = 0; i < frames && click_.left > 0; ++i, --click_.left) {
        // A short sine blip with a fast decay.
        const float env = click_.amp * (static_cast<float>(click_.left) / (0.03f * sr_));
        const float v = std::sin(click_.phase) * env;
        click_.phase += click_.inc;
        if (click_.phase > kTwoPi) click_.phase -= kTwoPi;
        left[i] += v;
        right[i] += v;
    }
}

void Engine::renderAudioPart(const Pattern* p, int idx, double ph0, float* left, float* right, int frames) {
    if (!p || curInc_ <= 0.0 || idx < 0 || idx >= static_cast<int>(p->audio.size())) return;
    const double stepsPerSec = curInc_ * sr_;
    {
        const AudioPart& a = p->audio[static_cast<size_t>(idx)];
        if (a.mute || (anySolo_ && !a.solo) || a.sampleId < 0 || a.sampleId >= kMaxSamples) return;
        const SampleBuffer* s = samplePtrs_[a.sampleId].load(std::memory_order_acquire);
        if (!s || s->left.size() < 2) return;
        const float* sl = s->left.data();
        const float* sr = s->right.size() == s->left.size() ? s->right.data() : sl;
        const double rate = s->sampleRate;
        const double last = static_cast<double>(s->left.size() - 1);
        const double t0 = std::max(0.0, static_cast<double>(a.trimStart) * rate);
        const double t1 = std::min(last, static_cast<double>(a.trimEnd) * rate);
        if (t1 <= t0) return;
        const double fade = 0.004 * rate;                 // 4 ms, in take frames
        const double partFade = 0.004 * stepsPerSec;      // 4 ms, in steps
        const double len = a.lengthSteps;
        const float gl = 1.0f, gr = 1.0f;   // volume and pan come after the track's effects
        const bool useRegions = !a.regions.empty();
        const double songLen = p->numSteps;
        size_t& cache = regionCache_[idx];
        for (int i = 0; i < frames; ++i) {
            const double ph = ph0 + i * curInc_;
            double inPart, untilEnd = 1e9;
            if (useRegions) {
                // In a song: find the region under the play position (usually the same as last time).
                const double s = ph - std::floor(ph / songLen) * songLen;
                if (cache >= a.regions.size() || s < a.regions[cache].start ||
                    s >= a.regions[cache].start + a.regions[cache].length) {
                    cache = a.regions.size();
                    for (size_t g = 0; g < a.regions.size(); ++g)
                        if (s >= a.regions[g].start && s < a.regions[g].start + a.regions[g].length) { cache = g; break; }
                    if (cache == a.regions.size()) continue;
                }
                const AudioPart::Region& g = a.regions[cache];
                const double inRegion = s - g.start;
                inPart = inRegion - std::floor(inRegion / len) * len;
                untilEnd = g.start + g.length - s;
            } else {
                inPart = ph - std::floor(ph / len) * len;
            }
            const double x = (inPart / stepsPerSec - a.nudge) * rate;
            if (x < t0 || x >= t1) continue;
            const int64_t xi = static_cast<int64_t>(x);
            const float fr = static_cast<float>(x - static_cast<double>(xi));
            double g = 1.0;
            if (x - t0 < fade) g = (x - t0) / fade;
            if (t1 - x < fade) g = std::min(g, (t1 - x) / fade);
            if (len - inPart < partFade) g = std::min(g, (len - inPart) / partFade);
            if (untilEnd < partFade) g = std::min(g, untilEnd / partFade);
            const float vl = sl[xi] + (sl[xi + 1] - sl[xi]) * fr;
            const float vr = sr[xi] + (sr[xi + 1] - sr[xi]) * fr;
            left[i] += vl * static_cast<float>(g) * gl;
            right[i] += vr * static_cast<float>(g) * gr;
        }
    }
}

// Equal-power pan gains that keep the center at the volume.
static void panGains(float vol, float pan, float& gl, float& gr) {
    const float angle = (clampf(pan, -1.0f, 1.0f) + 1.0f) * (kPi / 4.0f);
    gl = std::min(vol, std::cos(angle) * vol * 1.41421356f);
    gr = std::min(vol, std::sin(angle) * vol * 1.41421356f);
}

void Engine::renderAll(const Pattern* p, float* left, float* right, int frames) {
    const float tempo = p ? p->tempo : 120.0f;
    if (!p) {
        renderVoices(left, right, frames);
    } else {
        // The drums: their own bus, then the FX lanes, the track effects, volume and pan.
        float gl, gr;
        panGains(p->drumVolume, p->drumPan, gl, gr);
        const bool lanes = !p->fxLanes.empty() || drumFx_.ringing();
        for (int off = 0; off < frames; off += maxBlock_) {
            const int n = std::min(maxBlock_, frames - off);
            const double ph0 = stepPhase_ + off * curInc_;
            std::fill(busL_.begin(), busL_.begin() + n, 0.0f);
            std::fill(busR_.begin(), busR_.begin() + n, 0.0f);
            renderVoices(busL_.data(), busR_.data(), n);
            if (lanes) drumFx_.process(p->fxLanes, p->numSteps, ph0, curInc_, busL_.data(), busR_.data(), n);
            runInserts(0, p->drumInserts, ph0, tempo, busL_.data(), busR_.data(), n);
            for (int i = 0; i < n; ++i) {
                busL_[static_cast<size_t>(i)] *= gl;
                busR_[static_cast<size_t>(i)] *= gr;
                left[off + i] += busL_[static_cast<size_t>(i)];
                right[off + i] += busR_[static_cast<size_t>(i)];
            }
            meterTrack(0, busL_.data(), busR_.data(), n);
        }
        // Audio parts, each on its own bus.
        for (int a = 0; a < static_cast<int>(p->audio.size()) && a < kMaxAudioParts; ++a) {
            const AudioPart& ap = p->audio[static_cast<size_t>(a)];
            panGains(ap.volume, ap.pan, gl, gr);
            for (int off = 0; off < frames; off += maxBlock_) {
                const int n = std::min(maxBlock_, frames - off);
                const double ph0 = stepPhase_ + off * curInc_;
                std::fill(busL_.begin(), busL_.begin() + n, 0.0f);
                std::fill(busR_.begin(), busR_.begin() + n, 0.0f);
                renderAudioPart(p, a, ph0, busL_.data(), busR_.data(), n);
                runInserts(audioTrack(a), ap.inserts, ph0, tempo, busL_.data(), busR_.data(), n);
                for (int i = 0; i < n; ++i) {
                    busL_[static_cast<size_t>(i)] *= gl;
                    busR_[static_cast<size_t>(i)] *= gr;
                    left[off + i] += busL_[static_cast<size_t>(i)];
                    right[off + i] += busR_[static_cast<size_t>(i)];
                }
                meterTrack(audioTrack(a), busL_.data(), busR_.data(), n);
            }
        }
    }
    renderClick(left, right, frames);
    const int nk = p ? static_cast<int>(p->keys.size()) : 0;
    for (int i = 0; i < nk; ++i) {
        const KeysPart& kp = p->keys[i];
        const float angle = (clampf(kp.pan, -1.0f, 1.0f) + 1.0f) * (kPi / 4.0f);
        const float vol = kp.volume;
        const float gl = std::min(vol, std::cos(angle) * vol * 1.41421356f);
        const float gr = std::min(vol, std::sin(angle) * vol * 1.41421356f);
        for (int off = 0; off < frames; off += maxBlock_) {
            const int n = std::min(maxBlock_, frames - off);
            std::fill(scratch_.begin(), scratch_.begin() + n, 0.0f);
            std::fill(scratchR_.begin(), scratchR_.begin() + n, 0.0f);
            synths_[i].render(scratch_.data(), scratchR_.data(), n);
            runInserts(keysTrack(i), kp.inserts, stepPhase_ + off * curInc_, tempo, scratch_.data(), scratchR_.data(), n);
            for (int j = 0; j < n; ++j) {
                scratch_[j] *= gl;
                scratchR_[j] *= gr;
                left[off + j] += scratch_[j];
                right[off + j] += scratchR_[j];
            }
            meterTrack(keysTrack(i), scratch_.data(), scratchR_.data(), n);
        }
    }
}

// Keeps each synth pointed at its part, and keeps the note schedule right
// when the pattern was edited while playing.
void Engine::syncParts(const Pattern* p, bool playing) {
    const int nk = p ? static_cast<int>(p->keys.size()) : 0;
    for (int i = 0; i < kMaxKeysParts; ++i) {
        PartState& st = parts_[i];
        if (i >= nk) {
            if (st.used) { synths_[i].setInstrument(false, nullptr); synths_[i].setPatch(nullptr); synths_[i].prepare(sr_); st = PartState{}; }
            continue;
        }
        const KeysPart& kp = p->keys[i];
        const Instrument* inst = nullptr;
        if (kp.instrument >= 0)
            for (auto& a : instPtrs_) {
                const Instrument* x = a.load(std::memory_order_acquire);
                if (x && x->id == kp.instrument) { inst = x; break; }
            }
        synths_[i].setInstrument(kp.instrument >= 0, inst);
        synths_[i].setPatch(&kp.patch);
        synths_[i].setTempo(p->tempo);
        st.used = true;
        if (st.seenGen == p->generation) continue;
        st.seenGen = p->generation;
        const double len = kp.lengthSteps;
        const double now = playing ? stepPhase_ : 0.0;
        st.cycle = static_cast<int64_t>(std::floor(now / len));
        const double inPart = now - st.cycle * len;
        st.idx = 0;
        // Events before the play position are done; one right at it still plays
        // (that is every note on step 1 when play starts).
        while (st.idx < kp.events.size() && kp.events[st.idx].pos < inPart) ++st.idx;
        if (st.idx >= kp.events.size()) { st.idx = 0; ++st.cycle; }
        // A held note whose note was removed or moved must stop now.
        for (int pitch = 0; pitch < 128; ++pitch) {
            if (!st.held[pitch]) continue;
            bool covered = false;
            for (const Note& n : kp.notes)
                if (n.pitch == pitch && n.start <= inPart && inPart < n.start + n.length) { covered = true; break; }
            if (!covered) { synths_[i].noteOff(pitch); st.held[pitch] = false; }
        }
    }
}

void Engine::fireKeys(const Pattern& p, double now, bool anySolo) {
    for (int i = 0; i < static_cast<int>(p.keys.size()); ++i) {
        const KeysPart& kp = p.keys[i];
        PartState& st = parts_[i];
        if (kp.events.empty()) continue;
        const bool audible = !kp.mute && (!anySolo || kp.solo);
        while (st.cycle * static_cast<double>(kp.lengthSteps) + kp.events[st.idx].pos <= now) {
            const KeysPart::Event& e = kp.events[st.idx];
            if (e.on) {
                if (audible) { synths_[i].noteOn(e.pitch, e.velocity); st.held[e.pitch] = true; }
            } else if (st.held[e.pitch]) {
                synths_[i].noteOff(e.pitch);
                st.held[e.pitch] = false;
            }
            if (++st.idx >= kp.events.size()) { st.idx = 0; ++st.cycle; }
        }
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

    const bool playing = playing_.load(std::memory_order_acquire) && p && p->numSteps > 0;
    if (restart_.exchange(false, std::memory_order_acq_rel)) {
        stepPhase_ = 0.0;
        nextStep_ = 0;
        nextSched_ = 0;
        numHits_ = 0;
        rng_.seed(kSongSeed);
        for (int i = 0; i < kMaxKeysParts; ++i) {
            synths_[i].allNotesOff();
            parts_[i].seenGen = ~0ull;      // re-schedule from the start
            parts_[i].held.fill(false);
        }
    }
    if (wasPlaying_ && !playing) {
        for (int i = 0; i < kMaxKeysParts; ++i) {
            synths_[i].allNotesOff();
            parts_[i].held.fill(false);
            parts_[i].seenGen = ~0ull;
        }
    }
    wasPlaying_ = playing;
    syncParts(p, playing);

    // Live notes from the on-screen keys.
    {
        uint32_t t = liveTail_.load(std::memory_order_relaxed);
        const uint32_t h = liveHead_.load(std::memory_order_acquire);
        const int nk = p ? static_cast<int>(p->keys.size()) : 0;
        for (; t != h; ++t) {
            const LiveNote& ln = live_[t % kLiveSize];
            if (ln.part >= nk) continue;
            if (ln.on) synths_[ln.part].noteOn(ln.pitch, ln.velocity);
            else if (!parts_[ln.part].held[ln.pitch]) synths_[ln.part].noteOff(ln.pitch);
        }
        liveTail_.store(t, std::memory_order_release);
    }

    const int pv = previewRow_.exchange(-1, std::memory_order_acq_rel);
    if (pv >= 0 && p) triggerRow(*p, pv, previewVel_.load(std::memory_order_relaxed));

    const double inc = playing ? (p->tempo / 60.0 * 4.0) / sr_ : 0.0;  // steps per frame
    bool anySolo = false;
    if (p) {
        for (const Row& r : p->rows) anySolo = anySolo || r.solo;
        for (const KeysPart& k : p->keys) anySolo = anySolo || k.solo;
        for (const AudioPart& a : p->audio) anySolo = anySolo || a.solo;
    }
    curInc_ = inc;
    anySolo_ = anySolo;
    const double phaseStart = stepPhase_;

    int pos = 0;
    while (pos < frames) {
        int n = frames - pos;
        if (playing) {
            const double drumEvent = static_cast<double>(nextStep_) + swingOffset(nextStep_, p->swing);
            const double schedEvent = static_cast<double>(nextSched_) - 0.5;
            double hitEvent = 1e300;
            for (int h = 0; h < numHits_; ++h) hitEvent = std::min(hitEvent, hits_[h].time);
            double event = std::min(drumEvent, std::min(schedEvent, hitEvent));
            for (int i = 0; i < static_cast<int>(p->keys.size()); ++i) {
                const KeysPart& kp = p->keys[i];
                if (kp.events.empty()) continue;
                event = std::min(event, parts_[i].cycle * static_cast<double>(kp.lengthSteps) +
                                            kp.events[parts_[i].idx].pos);
            }
            const double until = (event - stepPhase_) / inc;
            const int k = until <= 0.0 ? 0 : (until < n ? static_cast<int>(std::ceil(until)) : n);
            if (k < n) {
                if (k > 0) {
                    renderAll(p, left + pos, right + pos, k);
                    stepPhase_ += k * inc;
                    pos += k;
                }
                const double now = stepPhase_ + 1e-6;
                while (schedEvent <= now && static_cast<double>(nextSched_) - 0.5 <= now) {
                    scheduleStep(*p, nextSched_, anySolo);
                    ++nextSched_;
                }
                // Fire every queued hit that is due, in time order.
                for (;;) {
                    int best = -1;
                    for (int h = 0; h < numHits_; ++h)
                        if (hits_[h].time <= now && (best < 0 || hits_[h].time < hits_[best].time)) best = h;
                    if (best < 0) break;
                    const Hit hit = hits_[best];
                    hits_[best] = hits_[--numHits_];
                    triggerRow(*p, hit.row, hit.velocity);
                }
                if (drumEvent <= now) {
                    const int step = static_cast<int>(nextStep_ % p->numSteps);
                    currentStep_.store(step, std::memory_order_relaxed);
                    if (nextStep_ % 4 == 0 &&
                        static_cast<double>(nextStep_) < clickUntil_.load(std::memory_order_relaxed)) {
                        const bool bar = nextStep_ % 16 == 0;
                        click_.left = static_cast<int>(0.03f * sr_);
                        click_.phase = 0;
                        click_.inc = kTwoPi * (bar ? 1760.0f : 1320.0f) / sr_;
                        click_.amp = bar ? 0.5f : 0.35f;
                    }
                    ++nextStep_;
                }
                fireKeys(*p, now, anySolo);
                continue;
            }
        }
        renderAll(p, left + pos, right + pos, n);
        if (playing) stepPhase_ += n * inc;
        pos += n;
    }

    position_.store(static_cast<float>(stepPhase_), std::memory_order_relaxed);
    const double marker = markerStep_.load(std::memory_order_acquire);
    if (marker >= 0.0 && playing && stepPhase_ >= marker && inc > 0.0) {
        const double offset = std::max(0.0, (marker - phaseStart) / inc);
        markerFrame_.store(framesRendered_.load(std::memory_order_relaxed) + static_cast<int64_t>(std::llround(offset)) +
                               master_.latencyFrames(), std::memory_order_release);
        markerStep_.store(-1.0, std::memory_order_release);
    }
    framesRendered_.store(framesRendered_.load(std::memory_order_relaxed) + frames, std::memory_order_release);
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
                        const std::function<bool(float)>& progress,
                        const InstrumentSet& instruments) {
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
        for (int i = 0; i < kMaxInstruments; ++i)
            if (instruments[static_cast<size_t>(i)]) e.setInstrument(i, instruments[static_cast<size_t>(i)]);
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
