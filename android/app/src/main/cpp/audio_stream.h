// Tiberium Beats - Oboe audio output that drives the engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#include <oboe/Oboe.h>

#include "tb/engine.h"

class AudioHost : public oboe::AudioStreamDataCallback, public oboe::AudioStreamErrorCallback {
public:
    AudioHost();
    ~AudioHost() override;

    bool start();   // opens and starts the output stream
    void stop();    // stops and closes it (e.g. when the app goes to the background)

    // The engine for control calls. Never null.
    std::shared_ptr<tb::Engine> engine();

    oboe::DataCallbackResult onAudioReady(oboe::AudioStream* stream, void* audioData,
                                          int32_t numFrames) override;
    void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;

private:
    bool openLocked();
    void closeLocked();
    void replaceEngineLocked(float sampleRate);

    std::mutex mutex_;
    std::shared_ptr<oboe::AudioStream> stream_;
    std::shared_ptr<tb::Engine> engine_;
    tb::Engine* audioEngine_ = nullptr;  // used by the callback; only changed while the stream is closed
    bool wantRunning_ = false;
    std::vector<float> left_, right_;
};
