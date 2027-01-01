// Tiberium Beats - a song: loops placed on a timeline, one track per part.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "tb/pattern.h"

namespace tb {

constexpr int kMaxSongPatterns = 64;
constexpr int kMaxClipsPerTrack = 256;

// One block on a track: from `start` for `length` steps it plays loop `pattern`.
// The loop repeats if the block is longer than the loop.
struct Clip {
    int start = 0;    // steps (16 = 1 bar)
    int length = 16;  // steps
    int pattern = 0;  // index into Song::patterns
};

// Every loop (pattern) has the same sounds and parts; only its steps and notes
// differ. The drums are one track, and each keyboard part and mic part has its own.
struct Song {
    std::vector<Pattern> patterns;
    std::vector<Clip> drums;
    std::vector<std::vector<Clip>> keys;   // one track per keyboard part
    std::vector<std::vector<Clip>> audio;  // one track per mic part (the loop choice does not matter)

    // Song length in steps: the end of the last block, rounded up to a bar. At least 1 bar.
    int lengthSteps() const;

    // Turns the song into one long Pattern the engine can play (Pattern::song = true).
    // Sounds, volumes and tempo come from the first loop.
    Pattern flatten() const;

    // Encoding: [version 1, numPatterns, per pattern: size, Pattern encoding...,
    //   numDrumClips, clips..., numKeysTracks, per track: numClips, clips...,
    //   numAudioTracks, per track: numClips, clips...] with a clip as (start, length, pattern).
    std::vector<float> encode() const;
    static bool decode(const float* data, int size, Song& out);
};

}  // namespace tb
