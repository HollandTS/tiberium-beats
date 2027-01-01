// Tiberium Beats - effects on a whole track (inserts), ported from Riffinery's track effects.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <vector>

#include "tb/dsp.h"

namespace tb {

enum class InsertType : int {
    EQ = 0, Comp, Amp, Drive, Chorus, Phaser, Trem, Delay, Reverb, Filter, LoFi, Util,
    Count
};

constexpr int kInsertParams = 8;
constexpr int kMaxInserts = 4;   // per track

// Settings per type (p[0] ..):
//  EQ:     low cut Hz, low dB, mid Hz, mid dB, mid Q, high dB, high cut Hz
//  Comp:   threshold dB, ratio, attack ms, release ms, knee dB, makeup dB, mix
//  Amp:    character (0 clean, 1 crunch, 2 lead, 3 high gain), gain, bass dB, mid dB, treble dB,
//          speaker (0 combo, 1 stack, 2 radio, 3 none), output dB
//  Drive:  type (0 overdrive, 1 distortion, 2 fuzz, 3 tape), drive, tone Hz, output dB, mix
//  Chorus: type (0 chorus, 1 flanger, 2 vibrato), speed Hz, depth, feedback, mix
//  Phaser: speed Hz, depth, stages (2..12), feedback, center Hz, mix
//  Trem:   type (0 tremolo, 1 auto-pan), speed in steps, shape (0 smooth, 1 triangle, 2 chop), depth
//  Delay:  time in steps, type (0 ping-pong, 1 stereo, 2 mono), feedback, tone Hz, low cut Hz, mix
//  Reverb: size s, brightness, pre-delay ms, low cut Hz, mix
//  Filter: type (0 low, 1 high, 2 band, 3 notch), slope (0 = 12 dB, 1 = 24 dB), cutoff Hz,
//          resonance, wobble depth, wobble speed in steps
//  LoFi:   bits, tone Hz, low cut Hz, mix
//  Util:   gain dB, width (0..2), mono (0/1), polarity inverted (0/1)
struct InsertSlot {
    InsertType type = InsertType::EQ;
    bool enabled = true;
    float p[kInsertParams] = {};
};

void insertDefaults(InsertType t, float* p);

// One running effect. Made on the control thread (it allocates); process() is real-time safe.
class InsertFx {
public:
    InsertFx(InsertType type, float sampleRate);
    InsertType type() const { return type_; }
    // In place. ph0 = play position in steps at the first frame (for synced LFOs),
    // inc = steps per frame (0 when stopped), tempo in BPM.
    void process(const InsertSlot& slot, double ph0, double inc, float tempo, float* left, float* right, int frames);
    float reductionDb() const { return reduction_; }

private:
    void update(const InsertSlot& s, float tempo);
    float lfoValue(double ph, int shape) const;

    InsertType type_;
    float sr_;
    float key_[kInsertParams] = {};
    bool first_ = true;
    Biquad bq_[12][2];     // filters, [index][channel]
    int bqCount_ = 0;      // how many bq_ the effect uses
    int filterTick_ = 0;
    float shaperG1_ = 1, shaperN1_ = 1, shaperG2_ = 0, shaperN2_ = 1, level_ = 1, delaySm_ = 0;
    int shape1_ = 0, shape2_ = -1, stages_ = 4;
    int char_ = 0;
    // compressor
    float envDb_ = -120, reduction_ = 0;
    // modulation
    double lfoPhase_ = 0;
    std::vector<float> dl_, dr_;   // delay lines
    int pos_ = 0;
    float fbL_ = 0, fbR_ = 0;
    // reverb
    struct Comb { std::vector<float> buf; int pos = 0; float store = 0; };
    struct Allpass { std::vector<float> buf; int pos = 0; };
    std::array<Comb, 16> combs_;
    std::array<Allpass, 8> ap_;
    float combFb_ = 0.8f, damp_ = 0.3f;
    // lo-fi
    float holdL_ = 0, holdR_ = 0;
};

}  // namespace tb
