// Tiberium Beats - multi-sampled instruments (piano, strings, choir...) for keyboard parts.
// Each note plays the nearest recorded note, re-pitched (as in Riffinery).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace tb {

constexpr int kMaxInstruments = 8;   // loaded at once, shared by the keyboard parts

struct InstrumentZone {
    int key = 60;                  // MIDI note that was recorded
    float sampleRate = 44100.0f;
    std::vector<int16_t> left, right;   // right empty = mono
    int frames() const { return static_cast<int>(left.size()); }
};

struct Instrument {
    int id = -1;                   // the app's instrument number
    float release = 0.25f;         // seconds after note off
    float gain = 1.0f;
    std::vector<InstrumentZone> zones;   // sorted by key
    // The zone nearest to key (the higher one on a tie). Null when there are none.
    const InstrumentZone* nearest(int key) const;
};

// Plays one instrument. Real-time safe: no allocation after prepare().
class Sampler {
public:
    void prepare(float sampleRate);
    // Changing the instrument stops every note at once (the old one may be freed soon).
    void setInstrument(const Instrument* inst);
    const Instrument* instrument() const { return inst_; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff();
    void kill();
    // Adds into left/right.
    void render(float* left, float* right, int frames);
    int activeVoices() const;

private:
    struct Voice {
        bool active = false;
        bool released = false;
        int note = -1;
        const InstrumentZone* zone = nullptr;
        double pos = 0, inc = 1;
        float gain = 0, env = 0, attack = 0, releaseMul = 0;
        uint32_t age = 0;
    };
    static constexpr int kVoices = 24;
    std::array<Voice, kVoices> voices_{};
    const Instrument* inst_ = nullptr;
    float sr_ = 48000.0f;
    uint32_t counter_ = 0;
};

}  // namespace tb
