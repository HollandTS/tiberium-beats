// Tiberium Beats - WAV file writer (16-bit with dither, 24-bit, 32-bit float).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

namespace tb {

enum class WavFormat { Pcm16, Pcm24, Float32 };

// Encodes a stereo WAV file into memory.
std::vector<unsigned char> encodeWav(const float* left, const float* right, long frames,
                                     int sampleRate, WavFormat format);
// Writes it to disk. Returns false on error.
bool writeWav(const std::string& path, const float* left, const float* right, long frames,
              int sampleRate, WavFormat format);

}  // namespace tb
