// Tiberium Beats - Oboe audio output that drives the engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio_stream.h"

#include <android/log.h>
#include <algorithm>

#define LOG_TAG "TiberiumAudio"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
constexpr int kMaxBlock = 4096;
}

AudioHost::AudioHost() {
    engine_ = std::make_shared<tb::Engine>(48000.0f, kMaxBlock);
    audioEngine_ = engine_.get();
    left_.assign(kMaxBlock, 0.0f);
    right_.assign(kMaxBlock, 0.0f);
}

AudioHost::~AudioHost() {
    std::lock_guard<std::mutex> lock(mutex_);
    wantRunning_ = false;
    closeLocked();
}

std::shared_ptr<tb::Engine> AudioHost::engine() {
    std::lock_guard<std::mutex> lock(mutex_);
    return engine_;
}

bool AudioHost::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    wantRunning_ = true;
    if (stream_) return true;
    return openLocked();
}

void AudioHost::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    wantRunning_ = false;
    closeLocked();
}

void AudioHost::replaceEngineLocked(float sampleRate) {
    // Only called while no stream is running, so the callback can't see this.
    auto fresh = std::make_shared<tb::Engine>(sampleRate, kMaxBlock);
    fresh->setPattern(engine_->pattern());
    fresh->setMaster(engine_->master());
    for (int i = 0; i < tb::kMaxSamples; ++i)
        if (auto s = engine_->sample(i)) fresh->setSample(i, s);
    if (engine_->isPlaying()) fresh->play();
    engine_ = fresh;
    audioEngine_ = engine_.get();
}

bool AudioHost::openLocked() {
    oboe::AudioStreamBuilder b;
    b.setDirection(oboe::Direction::Output)
        ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
        ->setSharingMode(oboe::SharingMode::Exclusive)
        ->setFormat(oboe::AudioFormat::Float)
        ->setChannelCount(oboe::ChannelCount::Stereo)
        ->setUsage(oboe::Usage::Media)
        ->setContentType(oboe::ContentType::Music)
        ->setDataCallback(this)
        ->setErrorCallback(this);
    oboe::Result r = b.openStream(stream_);
    if (r != oboe::Result::OK || !stream_) {
        LOGE("openStream failed: %s", oboe::convertToText(r));
        stream_.reset();
        return false;
    }
    const float sr = static_cast<float>(stream_->getSampleRate());
    if (sr != engine_->sampleRate()) replaceEngineLocked(sr);
    // Two bursts of buffer: low latency but safe against small hiccups.
    stream_->setBufferSizeInFrames(stream_->getFramesPerBurst() * 2);
    r = stream_->requestStart();
    if (r != oboe::Result::OK) {
        LOGE("requestStart failed: %s", oboe::convertToText(r));
        stream_->close();
        stream_.reset();
        return false;
    }
    LOGI("stream started: %d Hz, burst %d, %s", stream_->getSampleRate(), stream_->getFramesPerBurst(),
         stream_->getSharingMode() == oboe::SharingMode::Exclusive ? "exclusive" : "shared");
    return true;
}

void AudioHost::closeLocked() {
    if (!stream_) return;
    stream_->requestStop();
    stream_->close();
    stream_.reset();
}

oboe::DataCallbackResult AudioHost::onAudioReady(oboe::AudioStream* stream, void* audioData,
                                                 int32_t numFrames) {
    float* out = static_cast<float*>(audioData);
    const int channels = stream->getChannelCount();
    tb::Engine* e = audioEngine_;
    int done = 0;
    while (done < numFrames) {
        const int n = std::min(kMaxBlock, numFrames - done);
        e->render(left_.data(), right_.data(), n);
        float* o = out + static_cast<size_t>(done) * channels;
        if (channels == 2) {
            for (int i = 0; i < n; ++i) {
                o[2 * i] = left_[i];
                o[2 * i + 1] = right_[i];
            }
        } else {
            for (int i = 0; i < n; ++i) {
                const float m = 0.5f * (left_[i] + right_[i]);
                for (int c = 0; c < channels; ++c) o[i * channels + c] = m;
            }
        }
        done += n;
    }
    return oboe::DataCallbackResult::Continue;
}

void AudioHost::onErrorAfterClose(oboe::AudioStream*, oboe::Result error) {
    // Headphones plugged or unplugged, or the device changed: open again.
    LOGI("stream closed (%s), reopening", oboe::convertToText(error));
    std::lock_guard<std::mutex> lock(mutex_);
    stream_.reset();
    if (wantRunning_) openLocked();
}
