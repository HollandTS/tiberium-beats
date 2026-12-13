// Tiberium Beats - Oboe audio output that drives the engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio_stream.h"

#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <ctime>

#define LOG_TAG "TiberiumAudio"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
constexpr int kMaxBlock = 4096;

int64_t nowNs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

// One latency test click: a short, sharp 2 kHz blip.
constexpr int kClickFrames = 144;  // 3 ms at 48 kHz
float clickSample(int i, float sr) {
    const float t = static_cast<float>(i) / sr;
    return 0.8f * std::exp(-t * 1500.0f) * std::sin(6.2831853f * 2000.0f * t + 0.6f);
}
}  // namespace

void AudioHost::SeqClock::store(int64_t f, int64_t t) {
    const uint32_t s = seq.load(std::memory_order_relaxed);
    seq.store(s + 1, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    frame.store(f, std::memory_order_relaxed);
    timeNs.store(t, std::memory_order_relaxed);
    seq.store(s + 2, std::memory_order_release);
}

tb::ClockPoint AudioHost::SeqClock::load() const {
    for (int tries = 0; tries < 1000; ++tries) {
        const uint32_t a = seq.load(std::memory_order_acquire);
        if (a & 1u) continue;
        tb::ClockPoint c{frame.load(std::memory_order_relaxed), timeNs.load(std::memory_order_relaxed)};
        std::atomic_thread_fence(std::memory_order_acquire);
        if (seq.load(std::memory_order_relaxed) == a) return c;
    }
    return {};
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
    wantInput_ = false;
    testActive_ = false;
    takeArmed_ = false;
    closeInputLocked();
    closeLocked();
}

// ---------------- mic input ----------------

bool AudioHost::startInput() {
    std::lock_guard<std::mutex> lock(mutex_);
    wantInput_ = true;
    if (input_) return true;
    return openInputLocked();
}

void AudioHost::stopInput() {
    std::lock_guard<std::mutex> lock(mutex_);
    wantInput_ = false;
    testActive_ = false;
    takeArmed_ = false;
    closeInputLocked();
}

bool AudioHost::inputRunning() {
    std::lock_guard<std::mutex> lock(mutex_);
    return input_ != nullptr;
}

float AudioHost::inputLevel() { return ring_.takePeak(); }

bool AudioHost::openInputLocked() {
    if (!stream_) return false;  // the output decides the sample rate
    const int sr = stream_->getSampleRate();
    oboe::AudioStreamBuilder b;
    b.setDirection(oboe::Direction::Input)
        ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
        ->setSharingMode(oboe::SharingMode::Exclusive)
        ->setFormat(oboe::AudioFormat::Float)
        ->setChannelCount(oboe::ChannelCount::Mono)
        ->setSampleRate(sr)
        ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium)
        ->setInputPreset(oboe::InputPreset::VoicePerformance)
        ->setDataCallback(this)
        ->setErrorCallback(this);
    oboe::Result r = b.openStream(input_);
    if (r != oboe::Result::OK || !input_) {
        LOGE("open mic failed: %s", oboe::convertToText(r));
        input_.reset();
        return false;
    }
    mono_.assign(kMaxBlock, 0.0f);
    r = input_->requestStart();
    if (r != oboe::Result::OK) {
        LOGE("start mic failed: %s", oboe::convertToText(r));
        input_->close();
        input_.reset();
        return false;
    }
    LOGI("mic started: %d Hz, %d ch", input_->getSampleRate(), input_->getChannelCount());
    return true;
}

void AudioHost::closeInputLocked() {
    if (!input_) return;
    input_->requestStop();
    input_->close();
    input_.reset();
}

void AudioHost::onInput(oboe::AudioStream* stream, const float* in, int32_t numFrames) {
    const int ch = std::max(1, stream->getChannelCount());
    int done = 0;
    while (done < numFrames) {
        const int n = std::min(kMaxBlock, numFrames - done);
        if (ch == 1) {
            ring_.write(in + done, n);
        } else {
            for (int i = 0; i < n; ++i) {
                float m = 0.0f;
                for (int c = 0; c < ch; ++c) m += in[(done + i) * ch + c];
                mono_[i] = m / static_cast<float>(ch);
            }
            ring_.write(mono_.data(), n);
        }
        done += n;
    }
    const int64_t w = ring_.written();
    inOffset_.store(stream->getFramesRead() - w, std::memory_order_release);
    inCb_.store(w, nowNs());
}

bool AudioHost::clocks(tb::ClockPoint& out, tb::ClockPoint& in) {
    // Best: the streams' own timestamps, which include the hardware delay.
    bool haveOut = false, haveIn = false;
    if (stream_) {
        auto t = stream_->getTimestamp(CLOCK_MONOTONIC);
        if (t) {
            out = {t.value().position + outOffset_.load(std::memory_order_acquire), t.value().timestamp};
            haveOut = true;
        }
    }
    if (input_) {
        auto t = input_->getTimestamp(CLOCK_MONOTONIC);
        if (t) {
            in = {t.value().position - inOffset_.load(std::memory_order_acquire), t.value().timestamp};
            haveIn = true;
        }
    }
    // Fallback: callback times plus the delay Oboe estimates.
    if (!haveOut) {
        out = outCb_.load();
        if (!out.valid() || !stream_) return false;
        auto lat = stream_->calculateLatencyMillis();
        const double ms = lat ? lat.value()
                              : 1000.0 * stream_->getBufferSizeInFrames() / stream_->getSampleRate();
        out.timeNs += static_cast<int64_t>(ms * 1e6);
    }
    if (!haveIn) {
        in = inCb_.load();
        if (!in.valid() || !input_) return false;
        auto lat = input_->calculateLatencyMillis();
        const double ms = lat ? lat.value() : 1000.0 * input_->getFramesPerBurst() / input_->getSampleRate();
        in.timeNs -= static_cast<int64_t>(ms * 1e6);
    }
    return true;
}

// ---------------- latency test ----------------

bool AudioHost::startLatencyTest() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!stream_ || !input_) return false;
    testActive_ = false;
    testRate_ = engine_->sampleRate();
    const int64_t base = engine_->framesRendered() + static_cast<int64_t>(0.4 * testRate_);
    for (int k = 0; k < kTestClicks; ++k)
        testFrames_[k] = base + static_cast<int64_t>(k * 0.4 * testRate_);
    testActive_.store(true, std::memory_order_release);
    return true;
}

int AudioHost::pollLatencyTest(tb::LatencyResult& result) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!testActive_.load(std::memory_order_acquire)) return -1;
    if (!stream_ || !input_) { testActive_ = false; return -1; }
    const double sr = testRate_;
    if (engine_->framesRendered() < testFrames_[kTestClicks - 1] + static_cast<int64_t>(0.1 * sr)) return 0;
    tb::ClockPoint out, in;
    if (!clocks(out, in)) return 0;
    std::vector<double> predicted;
    for (int k = 0; k < kTestClicks; ++k) predicted.push_back(tb::alignInputFrame(testFrames_[k], out, in, sr));
    const int64_t from = static_cast<int64_t>(predicted.front() - 0.3 * sr);
    const int64_t to = static_cast<int64_t>(predicted.back() + 0.3 * sr);
    const int64_t w = ring_.written();
    if (to > w) {
        // Still waiting for the mic, unless it has stopped delivering.
        if (engine_->framesRendered() > testFrames_[kTestClicks - 1] + static_cast<int64_t>(3.0 * sr)) {
            testActive_ = false;
            return -1;
        }
        return 0;
    }
    testActive_ = false;
    const int64_t start = std::max<int64_t>(from, std::max<int64_t>(0, w - ring_.capacity()));
    std::vector<float> rec(static_cast<size_t>(std::max<int64_t>(0, to - start)));
    if (rec.empty() || !ring_.read(start, static_cast<int>(rec.size()), rec.data())) return -1;
    result = tb::evaluateLatencyTest(rec.data(), static_cast<int64_t>(rec.size()), start, predicted, sr);
    LOGI("latency test: found %d, correction %.2f ms, spread %.2f ms", result.found, result.correctionMs,
         result.spreadMs);
    return 1;
}

// ---------------- takes ----------------

void AudioHost::armTake(int64_t startStep, int lengthSteps) {
    std::lock_guard<std::mutex> lock(mutex_);
    take_.clear();
    takeStartStep_ = startStep;
    takeSteps_ = std::max(1, lengthSteps);
    takeInputFrame_ = -1.0;
    takeArmed_ = true;
    engine_->armMarker(static_cast<double>(startStep));
}

void AudioHost::cancelTake() {
    std::lock_guard<std::mutex> lock(mutex_);
    takeArmed_ = false;
    engine_->armMarker(-1.0);
}

int AudioHost::pollTake(double offsetMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!takeArmed_) return take_.empty() ? -1 : 1;
    if (!input_) { takeArmed_ = false; return -1; }
    const double sr = engine_->sampleRate();
    if (takeInputFrame_ < 0.0) {
        const int64_t m = engine_->markerFrame();
        if (m < 0) return 0;
        tb::ClockPoint out, in;
        if (!clocks(out, in)) return 0;
        const double tempo = std::max(1.0f, engine_->pattern().tempo);
        takeFrames_ = static_cast<int64_t>(std::llround(takeSteps_ * sr * 15.0 / tempo));
        takeInputFrame_ = tb::alignInputFrame(m, out, in, sr) + offsetMs * sr / 1000.0;
    }
    const int64_t from = static_cast<int64_t>(std::llround(takeInputFrame_));
    const int64_t w = ring_.written();
    if (from < 0 || from < w - ring_.capacity()) { takeArmed_ = false; return -1; }
    if (from + takeFrames_ > w) return 0;
    std::vector<float> raw(static_cast<size_t>(takeFrames_));
    if (!ring_.read(from, static_cast<int>(raw.size()), raw.data())) { takeArmed_ = false; return -1; }
    take_ = tb::makeTake(raw, takeStartStep_, takeSteps_);
    takeRate_ = static_cast<float>(sr);
    takeArmed_ = false;
    return 1;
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
    if (sr != engine_->sampleRate()) {
        replaceEngineLocked(sr);
        // The mic must run at the same rate, so open it again.
        if (input_) {
            closeInputLocked();
            if (wantInput_) openInputLocked();
        }
    }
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
    if (stream->getDirection() == oboe::Direction::Input) {
        onInput(stream, static_cast<const float*>(audioData), numFrames);
        return oboe::DataCallbackResult::Continue;
    }
    float* out = static_cast<float*>(audioData);
    const int channels = stream->getChannelCount();
    tb::Engine* e = audioEngine_;
    const int64_t first = e->framesRendered();
    outOffset_.store(first - stream->getFramesWritten(), std::memory_order_release);
    outCb_.store(first, nowNs());
    const bool test = testActive_.load(std::memory_order_acquire);
    int done = 0;
    while (done < numFrames) {
        const int n = std::min(kMaxBlock, numFrames - done);
        e->render(left_.data(), right_.data(), n);
        if (test) {
            // Latency test clicks go straight to the speaker, after the master chain.
            const int64_t f0 = first + done;
            for (int k = 0; k < kTestClicks; ++k) {
                const int64_t c = testFrames_[k];
                const int64_t a = std::max<int64_t>(c, f0), b = std::min<int64_t>(c + kClickFrames, f0 + n);
                for (int64_t f = a; f < b; ++f) {
                    const float v = clickSample(static_cast<int>(f - c), testRate_);
                    left_[f - f0] += v;
                    right_[f - f0] += v;
                }
            }
        }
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

void AudioHost::onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) {
    // Headphones plugged or unplugged, or the device changed: open again.
    LOGI("stream closed (%s), reopening", oboe::convertToText(error));
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream->getDirection() == oboe::Direction::Input) {
        input_.reset();
        takeArmed_ = false;
        testActive_ = false;
        if (wantInput_ && stream_) openInputLocked();
        return;
    }
    stream_.reset();
    if (wantRunning_) openLocked();
    if (wantInput_ && stream_ && !input_) openInputLocked();
}
