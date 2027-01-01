// Tiberium Beats - FX lanes: paint steps where an effect happens (Looperator style).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ported from Riffinery's lanes. Three kinds:
//  - slice: plays the recent audio back in another order (stutter, loop roll,
//    reverse, tape stop, shuffle, pitch). It reads a short history of the
//    bus, so it never needs audio from the future.
//  - mod: changes the sound while a step is on (filter, gate, crush, volume, pan).
//  - send: throws the sound into an echo or reverb that rings on.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "tb/dsp.h"

namespace tb {

enum class FxType : int {
    Stutter = 0, Loop, Reverse, Tape, Shuffle, Pitch,   // slice
    Filter, Gate, Crush, Volume, Pan,                  // mod
    Echo, Verb,                                        // send
    Count
};

constexpr int kFxParams = 6;
constexpr int kMaxFxLanes = 8;        // per loop
constexpr int kMaxSongFxLanes = 32;   // in a whole song (lanes of every loop)

// Settings per type (p[0] .. p[5]):
//  Stutter: repeats per step (1,2,3,4,6,8), capture (0 run, 1 each step), pitch drift (st), fade, repeat length (0.1..1)
//  Loop:    loop length in steps (0.25..8), gate (0.1..1), fade
//  Reverse: mode (0 whole run, 1 each step)
//  Tape:    direction (0 stop, 1 start), curve (0.3..4), end speed (0.02..0.8)
//  Shuffle: jump range in steps (1..16), seed, new every loop (0/1)
//  Pitch:   semitones (-24..24), glide (0 off, 1 up, 2 down)
//  Filter:  type (0 low, 1 high, 2 band), resonance (0.5..20), motion (0 static, 1 up, 2 down), low Hz, high Hz
//  Gate:    chops per step, open time (0.05..0.95), depth
//  Crush:   mode (0 bits, 1 drive, 2 fold), amount
//  Volume:  shape (0 set, 1 fade in, 2 fade out, 3 duck)
//  Pan:     mode (0 alternate, 1 by intensity, 2 sweep)
//  Echo:    time in steps, feedback (0..0.92), tone Hz, stereo spread
//  Verb:    size in seconds (0.3..6), brightness, return level (0..1.5)
struct FxLane {
    FxType type = FxType::Stutter;
    bool enabled = true;
    float p[kFxParams] = {};
    std::vector<float> steps;   // intensity per step, 0 = off
};

bool isSliceFx(FxType t);
bool isSendFx(FxType t);
// Fills p[] with the type's defaults.
void fxDefaults(FxType t, float* p);

// Runs the lanes on one stereo bus. One rack per bus; it keeps the history,
// the filters and the echo and reverb tails.
class FxRack {
public:
    void prepare(float sampleRate, float historySeconds = 12.0f);
    void reset();
    // Processes frames in place. ph0 = play position in steps at the first frame,
    // inc = steps per frame (0 when stopped), laneLen = length of the lanes' step lists.
    void process(const std::vector<FxLane>& lanes, int laneLen, double ph0, double inc,
                 float* left, float* right, int frames);
    // True while an echo or reverb is still ringing.
    bool ringing() const { return tail_ > 1e-5f; }

private:
    struct LaneState {
        int64_t step = INT64_MIN;   // step the cached values are for
        bool on = false;
        float v = 0;
        double runStart = 0;        // play position where the run of on-steps started
        double runLen = 1;          // steps in the run
        double tapePos = 0;         // tape stop read position (steps)
        uint32_t jump = 1;          // shuffle: steps back
        OnePole wet;                // 0..1, smoothed
        OnePole gainL, gainR;       // gate, volume, pan
        Biquad fl, fr;
        int filterCount = 0;
        float holdL = 0, holdR = 0;
        int holdCount = 0;
    };
    float readHistory(const std::vector<float>& h, double delaySamples) const;
    void updateLane(const FxLane& lane, LaneState& st, int64_t step, int laneLen);

    float sr_ = 48000.0f;
    std::vector<float> histL_, histR_;
    int64_t written_ = 0;
    std::array<LaneState, kMaxSongFxLanes> lanes_{};
    OnePole sliceMix_;
    double slicePtrDelay_ = 0;

    // echo
    std::vector<float> echoL_, echoR_;
    int echoPos_ = 0;
    float echoToneL_ = 0, echoToneR_ = 0;
    OnePole echoTime_;
    // reverb: 4 combs and 2 all-passes per side
    struct Comb { std::vector<float> buf; int pos = 0; float store = 0; };
    struct Allpass { std::vector<float> buf; int pos = 0; };
    std::array<Comb, 8> combs_;
    std::array<Allpass, 4> allpass_;
    float tail_ = 0;
};

}  // namespace tb
