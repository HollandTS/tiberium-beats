// Tiberium Beats - Oboe audio output that drives the engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#include <oboe/Oboe.h>

#include "tb/engine.h"
#include "tb/recorder.h"

class AudioHost : public oboe::AudioStreamDataCallback, public oboe::AudioStreamErrorCallback {
public:
    AudioHost();
    ~AudioHost() override;

    bool start();   // opens and starts the output stream
    void stop();    // stops and closes it (e.g. when the app goes to the background)

    // The engine for control calls. Never null.
    std::shared_ptr<tb::Engine> engine();

    // --- Mic input (needs the RECORD_AUDIO permission) ---
    bool startInput();   // opens the mic at the output's sample rate
    void stopInput();
    bool inputRunning();
    float inputLevel();  // loudest mic level since the last call

    // --- Latency test: plays 8 clicks and listens for them with the mic ---
    bool startLatencyTest();
    // -1 failed to run, 0 still running, 1 done (result filled in).
    int pollLatencyTest(tb::LatencyResult& result);

    // --- Takes ---
    // Records `lengthSteps` steps starting at play position `startStep`.
    void armTake(int64_t startStep, int lengthSteps);
    // -1 failed, 0 still recording, 1 ready. offsetMs moves the take earlier
    // (+) or later (-) to make up for the phone's delay.
    int pollTake(double offsetMs);
    void cancelTake();
    // The finished take (mono) and its sample rate.
    const std::vector<float>& take() const { return take_; }
    float takeSampleRate() const { return takeRate_; }

    oboe::DataCallbackResult onAudioReady(oboe::AudioStream* stream, void* audioData,
                                          int32_t numFrames) override;
    void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;

private:
    bool openInputLocked();
    void closeInputLocked();
    void onInput(oboe::AudioStream* stream, const float* in, int32_t numFrames);
    // Clock readings for the output (engine frames) and the mic (ring frames).
    bool clocks(tb::ClockPoint& out, tb::ClockPoint& in);
    bool openLocked();
    void closeLocked();
    void replaceEngineLocked(float sampleRate);

    std::mutex mutex_;
    std::shared_ptr<oboe::AudioStream> stream_;
    std::shared_ptr<tb::Engine> engine_;
    tb::Engine* audioEngine_ = nullptr;  // used by the callback; only changed while the stream is closed
    bool wantRunning_ = false;
    std::vector<float> left_, right_;

    // A frame number and a time, written by one audio thread and read by
    // others. The counter makes sure readers never see half an update.
    struct SeqClock {
        std::atomic<uint32_t> seq{0};
        std::atomic<int64_t> frame{-1}, timeNs{0};
        void store(int64_t f, int64_t t);
        tb::ClockPoint load() const;
    };

    // mic
    std::shared_ptr<oboe::AudioStream> input_;
    bool wantInput_ = false;
    tb::InputRing ring_{48000 * 60};
    std::vector<float> mono_;
    std::atomic<int64_t> outOffset_{0};  // engine frame minus output stream frame
    std::atomic<int64_t> inOffset_{0};   // input stream frame minus ring frame
    SeqClock outCb_, inCb_;               // fallback clocks from the callbacks

    // latency test clicks, in engine frames (set before testActive_ turns on)
    static constexpr int kTestClicks = 8;
    int64_t testFrames_[kTestClicks] = {};
    std::atomic<bool> testActive_{false};
    float testRate_ = 48000.0f;

    // take
    int64_t takeStartStep_ = 0;
    int takeSteps_ = 0;
    bool takeArmed_ = false;
    double takeInputFrame_ = -1.0;
    int64_t takeFrames_ = 0;
    std::vector<float> take_;
    float takeRate_ = 48000.0f;
};
