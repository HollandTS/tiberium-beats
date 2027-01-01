// Tiberium Beats - the drum loop engine: sequencer, voices, master chain,
// and offline export of the whole song.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "tb/drum_voice.h"
#include "tb/master.h"
#include "tb/pattern.h"
#include "tb/sampler.h"
#include "tb/synth.h"

namespace tb {

constexpr int kMaxSamples = 64;

// A loaded sound file, decoded to float. Shared and never changed after loading.
struct SampleBuffer {
    std::vector<float> left, right;
    SampleData view() const {
        SampleData d;
        d.left = left.data();
        d.right = right.empty() ? left.data() : right.data();
        d.frames = static_cast<int64_t>(left.size());
        d.sampleRate = sampleRate;
        return d;
    }
    float sampleRate = 48000.0f;
};

// Threading rules:
//  - render() is called from the audio thread only. It never allocates,
//    locks or frees memory.
//  - Every other method is a "control" method. They may be called from any
//    other thread; they lock a mutex the audio thread never touches.
class Engine {
public:
    explicit Engine(float sampleRate = 48000.0f, int maxBlockFrames = 4096);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    float sampleRate() const { return sr_; }

    // ---- control methods
    void setPattern(const Pattern& p);
    Pattern pattern() const;
    void setSample(int id, std::shared_ptr<const SampleBuffer> sample);
    // Loads a recorded instrument into slot 0..kMaxInstruments-1 (null clears it). Keyboard
    // parts whose instrument number matches inst->id play it.
    void setInstrument(int slot, std::shared_ptr<const Instrument> inst);
    std::shared_ptr<const Instrument> instrument(int slot) const;
    std::shared_ptr<const SampleBuffer> sample(int id) const;
    void setMaster(const MasterSettings& m);
    MasterSettings master() const;
    void play();
    void stop();
    bool isPlaying() const { return playing_.load(std::memory_order_relaxed); }
    // Preview one row's sound right now (tapping a pad).
    void preview(int row, float velocity = 0.8f);
    // Play a keyboard part live (the on-screen keys). Safe from any thread.
    void noteOn(int part, int pitch, float velocity);
    void noteOff(int part, int pitch);
    // Frees old patterns and samples the audio thread no longer uses.
    void collectGarbage();
    // Metronome clicks on every beat while the play position is below untilStep
    // (steps since play started). Negative = off. Used for the count-in.
    void setClick(double untilStep) { clickUntil_.store(untilStep, std::memory_order_relaxed); }
    // Asks the engine to note the exact output frame at which the play position
    // reaches `step`. markerFrame() then returns it (counted like framesRendered(),
    // with the master chain's delay included), or -1 until it is reached.
    void armMarker(double step);
    int64_t markerFrame() const { return markerFrame_.load(std::memory_order_acquire); }
    // Frames rendered since the engine was made.
    int64_t framesRendered() const { return framesRendered_.load(std::memory_order_acquire); }

    // ---- read by the UI for display (lock-free)
    int currentStep() const { return currentStep_.load(std::memory_order_relaxed); }
    // Play position in steps since play started (for the piano roll playhead).
    float positionSteps() const { return position_.load(std::memory_order_relaxed); }
    float peakLeft() const { return peakL_.load(std::memory_order_relaxed); }
    // Track numbers for effects and meters: 0 = drums, 1..8 = keyboard parts, 9..16 = audio parts.
    static constexpr int kTracks = 1 + kMaxKeysParts + kMaxAudioParts;
    static int keysTrack(int part) { return 1 + part; }
    static int audioTrack(int part) { return 1 + kMaxKeysParts + part; }
    // The loudest level on a track since the last call (after its effects, volume and pan).
    float takeTrackPeak(int track) {
        return track >= 0 && track < kTracks ? trackPeak_[track].exchange(0.0f, std::memory_order_acq_rel) : 0.0f;
    }
    // A compressor's gain reduction in dB on a track's effect slot, for its meter.
    float insertReduction(int track, int slot) const;
    float peakRight() const { return peakR_.load(std::memory_order_relaxed); }
    float gainReductionDb() const { return grDb_.load(std::memory_order_relaxed); }

    // ---- audio thread
    void render(float* left, float* right, int frames);

private:
    struct VoiceSlot {
        DrumVoice voice;
        int row = -1;
        SoundType type = SoundType::Kick;
        int sampleId = -1;
        const SampleBuffer* sample = nullptr;
        SampleData sampleView;
        float gainL = 0, gainR = 0;
    };
    static constexpr int kVoicesPerRow = 2;
    static constexpr int kNumVoices = kMaxRows * kVoicesPerRow;

    void triggerRow(const Pattern& p, int row, float velocity);
    void renderVoices(float* left, float* right, int frames);
    void renderAll(const Pattern* p, float* left, float* right, int frames);
    void syncParts(const Pattern* p, bool playing);
    void fireKeys(const Pattern& p, double now, bool anySolo);
    // Adds audio part `idx` at unity gain (the caller applies its effects, volume and pan).
    void renderAudioPart(const Pattern* p, int idx, double ph0, float* left, float* right, int frames);
    void runInserts(int track, const std::vector<InsertSlot>& slots, double ph0, float tempo, float* l, float* r, int n);
    void syncInserts(const Pattern& p);
    void meterTrack(int track, const float* l, const float* r, int n);
    void renderClick(float* left, float* right, int frames);
    void retire(std::function<void()> deleter);

    const float sr_;
    const int maxBlock_;

    // RCU-style handoff: the control side publishes a new pointer, keeps the
    // old object alive until the audio thread has finished two more blocks.
    std::atomic<const Pattern*> pattern_{nullptr};
    std::array<std::atomic<const SampleBuffer*>, kMaxSamples> samplePtrs_{};
    std::atomic<uint64_t> blockCounter_{0};

    mutable std::mutex controlMutex_;
    std::unique_ptr<Pattern> ownedPattern_;
    std::array<std::shared_ptr<const SampleBuffer>, kMaxSamples> ownedSamples_{};
    std::array<std::atomic<const Instrument*>, kMaxInstruments> instPtrs_{};
    std::array<std::shared_ptr<const Instrument>, kMaxInstruments> ownedInst_{};
    struct Garbage { uint64_t stamp; std::function<void()> free; };
    std::vector<Garbage> garbage_;
    MasterSettings masterSettings_;

    // transport (control -> audio)
    std::atomic<bool> playing_{false};
    std::atomic<bool> restart_{false};
    std::atomic<const MasterSettings*> masterPtr_{nullptr};
    std::unique_ptr<MasterSettings> ownedMaster_;
    const MasterSettings* appliedMaster_ = nullptr;  // audio thread
    std::atomic<int> previewRow_{-1};
    std::atomic<float> previewVel_{0.8f};

    // audio thread state
    double stepPhase_ = 0.0;   // steps since play started
    int64_t nextStep_ = 0;     // global index of the next step to trigger
    int64_t nextSched_ = 0;    // next step whose hits get queued (half a step early, for nudges)
    struct Hit { double time; int row; float velocity; };
    static constexpr int kMaxHits = 256;
    Hit hits_[kMaxHits];
    int numHits_ = 0;
    void scheduleStep(const Pattern& p, int64_t step, bool anySolo);
    Rng rng_;
    std::array<VoiceSlot, kNumVoices> voices_{};
    std::array<int, kMaxRows> nextSlot_{};
    std::vector<float> scratch_, scratchR_;
    std::vector<float> busL_, busR_;   // the drums, before their FX lanes; then each audio part
    std::array<std::atomic<InsertFx*>, kTracks * kMaxInserts> insertFx_{};   // owned; swapped by syncInserts
    std::array<std::atomic<float>, kTracks> trackPeak_{};
    FxRack drumFx_;
    MasterChain master_;

    // keyboard parts (audio thread)
    struct PartState {
        uint64_t seenGen = ~0ull;
        size_t idx = 0;
        int64_t cycle = 0;
        std::array<bool, 128> held{};
        bool used = false;
    };
    std::array<Synth, kMaxKeysParts> synths_{};
    std::array<PartState, kMaxKeysParts> parts_{};
    bool wasPlaying_ = false;

    // live notes from the on-screen keys (control -> audio), single ring
    struct LiveNote { int part, pitch; float velocity; bool on; };
    static constexpr uint32_t kLiveSize = 256;
    std::array<LiveNote, kLiveSize> live_{};
    std::atomic<uint32_t> liveHead_{0}, liveTail_{0};
    uint64_t generation_ = 0;   // control side
    std::atomic<float> position_{0};

    // audio parts, metronome and the recording marker
    double curInc_ = 0.0;        // steps per frame in this block (0 when stopped)
    bool anySolo_ = false;
    size_t regionCache_[kMaxAudioParts] = {};   // last song region each audio part was in
    std::atomic<double> clickUntil_{-1.0};
    struct Click { int left = 0; float phase = 0, inc = 0, amp = 0; } click_;
    std::atomic<double> markerStep_{-1.0};
    std::atomic<int64_t> markerFrame_{-1};
    std::atomic<int64_t> framesRendered_{0};

    // audio -> UI
    std::atomic<int> currentStep_{-1};
    std::atomic<float> peakL_{0}, peakR_{0}, grDb_{0};
};

// ------------------------------------------------------------------ export

struct ExportOptions {
    float sampleRate = 48000.0f;
    int bars = 8;                 // length of the song (Phase 1: the loop repeated)
    float targetLufs = -14.0f;    // streaming level; -9 for "loud"
    bool normalize = true;
    float tailSeconds = 1.5f;     // lets the last hits ring out
    MasterSettings master;
};

struct ExportResult {
    std::vector<float> left, right;
    LoudnessResult loudness;
    float appliedGainDb = 0.0f;
    bool cancelled = false;
};

// Renders the whole song offline, with the same engine used for playback,
// then matches loudness to the target. progress() gets 0..1 and may return
// false to cancel.
using InstrumentSet = std::array<std::shared_ptr<const Instrument>, kMaxInstruments>;
ExportResult renderSong(const Pattern& pattern,
                        const std::array<std::shared_ptr<const SampleBuffer>, kMaxSamples>& samples,
                        const ExportOptions& opt,
                        const std::function<bool(float)>& progress = {},
                        const InstrumentSet& instruments = {});

}  // namespace tb
