// Tiberium Beats - drum pattern data and quick fills.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "tb/drum_voice.h"

namespace tb {

constexpr int kMaxSteps = 32;
constexpr int kMaxRows = 16;

struct Step {
    float velocity = 0.0f;     // 0 = off, else 0..1
    float probability = 1.0f;  // chance the step plays, 0..1
};

struct Row {
    VoiceParams voice;
    int sampleId = -1;     // which loaded sample, for SoundType::Sample
    float volume = 0.8f;   // 0..1
    float pan = 0.0f;      // -1 (left) .. +1 (right)
    bool mute = false;
    bool solo = false;
    std::array<Step, kMaxSteps> steps{};
};

// Every step is a 1/16 note. 16 steps = 1 bar of 4/4.
struct Pattern {
    int numSteps = 16;   // 8, 16 or 32
    float tempo = 120.0f;
    float swing = 0.0f;  // 0..0.75
    float masterVolume = 1.0f;
    std::vector<Row> rows;  // up to kMaxRows

    // Flat float encoding shared with the Kotlin side over JNI.
    // Header: [version, numSteps, numRows, tempo, swing, masterVolume]
    // Per row: [soundType, sampleId, volume, pan, tune, decay, tone, drive,
    //           mute, solo, then kMaxSteps x (velocity, probability)]
    static constexpr int kVersion = 1;
    static constexpr int kHeaderSize = 6;
    static constexpr int kRowSize = 10 + kMaxSteps * 2;
    std::vector<float> encode() const;
    static bool decode(const float* data, int size, Pattern& out);
};

// Quick fills ("put a hit every N steps"), like FL Studio's fill tools.
enum class Fill { Every1, Every2, Every4, Every8, Offbeats, Clear, Invert };
void applyFill(Row& row, int numSteps, Fill fill, float velocity = 0.8f);

// Starter beats, so a new user hears something right away.
Pattern makeStarterPattern(int which);  // 0 = four on the floor, 1 = breakbeat, 2 = industrial

}  // namespace tb
