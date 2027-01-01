// Tiberium Beats - drum pattern data and quick fills.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "tb/drum_voice.h"
#include "tb/fx_lanes.h"
#include "tb/inserts.h"
#include "tb/synth.h"

namespace tb {

constexpr int kMaxSteps = 32;
constexpr int kMaxRows = 16;
constexpr int kMaxSongBars = 128;
constexpr int kMaxSongSteps = kMaxSongBars * 16;  // a whole song, when a Pattern holds one
constexpr int kMaxSongNotes = 16384;             // notes per part in a whole song

struct Step {
    float velocity = 0.0f;     // 0 = off, else 0..1
    float probability = 1.0f;  // chance the step plays, 0..1
    int ratchet = 1;           // 1 = one hit, 2..4 = a roll of that many hits in the step
    float nudge = 0.0f;        // -0.5..0.5 of a step: plays a little early (-) or late (+)
};

struct Row {
    VoiceParams voice;
    int sampleId = -1;     // which loaded sample, for SoundType::Sample
    float volume = 0.8f;   // 0..1
    float pan = 0.0f;      // -1 (left) .. +1 (right)
    bool mute = false;
    bool solo = false;
    int choke = 0;         // rows with the same group (1..8) cut each other off; 0 = none
    std::vector<Step> steps = std::vector<Step>(kMaxSteps);  // a song can hold more
};

// One note in a keyboard part. Times are in steps (1 step = a 1/16 note).
struct Note {
    float start = 0;      // 0 .. lengthSteps
    float length = 1;     // start + length <= lengthSteps
    int pitch = 60;       // MIDI note number, 60 = middle C
    float velocity = 0.8f;
};

constexpr int kMaxKeysParts = 8;
constexpr int kMaxNotesPerPart = 512;
constexpr int kMaxKeysSteps = 64;   // 4 bars

// A keyboard part: one synth sound and the notes it plays. It loops on its
// own length, next to the drums.
struct KeysPart {
    SynthPatch patch;
    int lengthSteps = 16;          // 16, 32, 48 or 64
    float volume = 0.8f;
    float pan = 0.0f;
    bool mute = false;
    bool solo = false;
    std::vector<Note> notes;
    std::vector<InsertSlot> inserts;   // track effects, up to kMaxInserts
    int instrument = -1;           // a recorded instrument (Engine::setInstrument) instead of the patch

    // Filled by Pattern::prepare(): note on/off events sorted by time.
    struct Event { float pos; int pitch; float velocity; bool on; };
    std::vector<Event> events;
};

constexpr int kMaxAudioParts = 8;
constexpr int kAudioSampleBase = 16;   // engine sample slot of audio part i = kAudioSampleBase + i

// A recorded take (mic) that plays from the start of its loop, next to the drums.
// The take is stored so that its first sample is step 0 of the part.
struct AudioPart {
    int sampleId = -1;             // engine sample slot holding the take
    int lengthSteps = 16;          // 16, 32, 48 or 64
    float volume = 0.8f;
    float pan = 0.0f;
    bool mute = false;
    bool solo = false;
    float trimStart = 0.0f;        // seconds into the take: silent before this
    float trimEnd = 1e6f;          // seconds into the take: silent after this
    float nudge = 0.0f;            // seconds: moves the take later (+) or earlier (-)

    // Only in a song: where the take plays. Each region starts the take from its
    // beginning and repeats it every lengthSteps. Empty = it loops all the time.
    struct Region { int start = 0; int length = 16; };
    std::vector<Region> regions;
    std::vector<InsertSlot> inserts;   // track effects, up to kMaxInserts
};

// Every step is a 1/16 note. 16 steps = 1 bar of 4/4.
struct Pattern {
    int numSteps = 16;   // 8, 16 or 32
    float tempo = 120.0f;
    float swing = 0.0f;  // 0..0.75
    float masterVolume = 1.0f;
    std::vector<Row> rows;  // up to kMaxRows
    std::vector<KeysPart> keys;  // up to kMaxKeysParts
    std::vector<AudioPart> audio;  // up to kMaxAudioParts
    std::vector<FxLane> fxLanes;   // on the drums, up to kMaxFxLanes (kMaxSongFxLanes in a song)
    float drumVolume = 1.0f;       // the drums as a whole, after their effects
    float drumPan = 0.0f;
    std::vector<InsertSlot> drumInserts;
    uint64_t generation = 0;     // set by the engine; changes with every edit
    // True when this holds a whole song (made by Song::flatten): numSteps can
    // then be up to kMaxSongSteps and parts can be as long as the song.
    bool song = false;

    // Checks the keyboard parts and builds their event lists (swing included).
    void prepare();

    // Flat float encoding shared with the Kotlin side over JNI.
    // Header: [version, numSteps, numRows, tempo, swing, masterVolume]
    // Per row: [soundType, sampleId, volume, pan, tune, decay, tone, drive,
    //           mute, solo, then kMaxSteps x (velocity, probability)]
    // Version 2 adds, after the rows: [numParts, then per part:
    //   lengthSteps, volume, pan, mute, solo, patchSize, patch..., numNotes,
    //   numNotes x (start, length, pitch, velocity)]
    // Version 3 adds, after the keyboard parts: [numAudio, then per part:
    //   sampleId, lengthSteps, volume, pan, mute, solo, trimStart, trimEnd, nudge]
    // Version 4 adds, after the audio parts: [numLanes, then per lane:
    //   type, enabled, kFxParams settings, kMaxSteps intensities]
    // Version 5 makes a row: [soundType, sampleId, volume, pan, tune, decay, tone,
    //   drive, mute, solo, snap, choke, then kMaxSteps x (velocity, probability,
    //   ratchet, nudge)]
    // Version 6 adds, after the lanes: [drumVolume, drumPan, numDrumInserts, inserts...,
    //   then for each keyboard part: numInserts, inserts..., then for each audio part:
    //   numInserts, inserts...], an insert being (type, enabled, kInsertParams settings).
    // Version 7 adds, at the end, each keyboard part's instrument (-1 = the synth).
    static constexpr int kVersion = 7;
    static constexpr int kInsertSize = 2 + kInsertParams;
    static constexpr int kRowSizeV4 = 10 + kMaxSteps * 2;
    static constexpr int kLaneSize = 2 + kFxParams + kMaxSteps;
    static constexpr int kAudioPartSize = 9;
    static constexpr int kHeaderSize = 6;
    static constexpr int kRowSize = 12 + kMaxSteps * 4;
    std::vector<float> encode() const;
    static bool decode(const float* data, int size, Pattern& out);
};

// Quick fills ("put a hit every N steps"), like FL Studio's fill tools.
enum class Fill { Every1, Every2, Every4, Every8, Offbeats, Clear, Invert };
void applyFill(Row& row, int numSteps, Fill fill, float velocity = 0.8f);

// Starter beats, so a new user hears something right away.
Pattern makeStarterPattern(int which);  // 0 = four on the floor, 1 = breakbeat, 2 = industrial

}  // namespace tb
