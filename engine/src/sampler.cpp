// Tiberium Beats - multi-sampled instruments.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/sampler.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tb {

const InstrumentZone* Instrument::nearest(int key) const {
    const InstrumentZone* best = nullptr;
    for (const InstrumentZone& z : zones) {
        if (z.left.size() < 4) continue;
        if (!best || std::abs(z.key - key) < std::abs(best->key - key) ||
            (std::abs(z.key - key) == std::abs(best->key - key) && z.key > best->key))
            best = &z;
    }
    return best;
}

void Sampler::prepare(float sampleRate) {
    sr_ = sampleRate > 1000.0f ? sampleRate : 48000.0f;
    for (auto& v : voices_) v = Voice{};
}

void Sampler::setInstrument(const Instrument* inst) {
    if (inst == inst_) return;
    for (auto& v : voices_) v = Voice{};   // the old zones may go away
    inst_ = inst;
}

void Sampler::noteOn(int note, float velocity) {
    if (!inst_) return;
    const InstrumentZone* z = inst_->nearest(note);
    if (!z) return;
    // The same note again: let the old one fade quickly.
    for (auto& v : voices_)
        if (v.active && v.note == note && !v.released) {
            v.released = true;
            v.releaseMul = std::exp(-1.0f / (0.03f * sr_));
        }
    Voice* slot = nullptr;
    for (auto& v : voices_) if (!v.active) { slot = &v; break; }
    if (!slot) {   // steal the oldest, released ones first
        for (auto& v : voices_) {
            if (!slot) { slot = &v; continue; }
            const bool better = (v.released && !slot->released) ||
                                (v.released == slot->released && v.age < slot->age);
            if (better) slot = &v;
        }
    }
    const float vel = std::clamp(velocity, 0.0f, 1.0f);
    Voice& v = *slot;
    v = Voice{};
    v.active = true;
    v.note = note;
    v.zone = z;
    v.pos = 0;
    v.inc = std::pow(2.0, (note - z->key) / 12.0) * z->sampleRate / sr_;
    v.gain = vel * (0.5f + 0.5f * vel) * inst_->gain / 32768.0f;
    v.env = 0;
    v.attack = 1.0f / std::max(1.0f, 0.002f * sr_);
    v.releaseMul = std::exp(-1.0f / (std::max(0.02f, inst_->release) * 0.35f * sr_));
    v.age = ++counter_;
}

void Sampler::noteOff(int note) {
    for (auto& v : voices_)
        if (v.active && v.note == note && !v.released) v.released = true;
}

void Sampler::allNotesOff() {
    for (auto& v : voices_) if (v.active) v.released = true;
}

void Sampler::kill() {
    for (auto& v : voices_)
        if (v.active) {
            v.released = true;
            v.releaseMul = std::exp(-1.0f / (0.005f * sr_));
        }
}

int Sampler::activeVoices() const {
    int n = 0;
    for (const auto& v : voices_) n += v.active ? 1 : 0;
    return n;
}

void Sampler::render(float* left, float* right, int frames) {
    if (!inst_) return;
    for (auto& v : voices_) {
        if (!v.active) continue;
        const InstrumentZone& z = *v.zone;
        const int len = z.frames();
        const int16_t* L = z.left.data();
        const int16_t* R = z.right.empty() ? L : z.right.data();
        const double fadeStart = len - std::max(8.0, 0.005 * z.sampleRate);   // short fade at the end
        for (int i = 0; i < frames; ++i) {
            if (v.released) {
                v.env *= v.releaseMul;
                if (v.env < 1e-4f) { v.active = false; break; }
            } else if (v.env < 1.0f) {
                v.env = std::min(1.0f, v.env + v.attack);
            }
            const int i0 = static_cast<int>(v.pos);
            if (i0 >= len - 1) { v.active = false; break; }
            const float f = static_cast<float>(v.pos - i0);
            float end = 1.0f;
            if (v.pos > fadeStart) end = static_cast<float>((len - 1 - v.pos) / (len - 1 - fadeStart));
            const float g = v.gain * v.env * std::max(0.0f, end);
            left[i] += (L[i0] + (L[i0 + 1] - L[i0]) * f) * g;
            right[i] += (R[i0] + (R[i0 + 1] - R[i0]) * f) * g;
            v.pos += v.inc;
        }
    }
}

}  // namespace tb
