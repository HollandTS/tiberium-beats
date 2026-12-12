// Tiberium Beats - WAV file writer.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/wav_writer.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "tb/dsp.h"

namespace tb {

namespace {
void put16(std::vector<unsigned char>& b, uint16_t v) { b.push_back(v & 0xFF); b.push_back(v >> 8); }
void put32(std::vector<unsigned char>& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back((v >> (8 * i)) & 0xFF);
}
void putTag(std::vector<unsigned char>& b, const char* t) { b.insert(b.end(), t, t + 4); }
}  // namespace

std::vector<unsigned char> encodeWav(const float* left, const float* right, long frames,
                                     int sampleRate, WavFormat format) {
    const int bytesPerSample = format == WavFormat::Pcm16 ? 2 : (format == WavFormat::Pcm24 ? 3 : 4);
    const uint16_t audioFormat = format == WavFormat::Float32 ? 3 : 1;
    const uint32_t dataBytes = static_cast<uint32_t>(frames) * 2u * bytesPerSample;
    std::vector<unsigned char> b;
    b.reserve(44 + dataBytes);
    putTag(b, "RIFF");
    put32(b, 36 + dataBytes);
    putTag(b, "WAVE");
    putTag(b, "fmt ");
    put32(b, 16);
    put16(b, audioFormat);
    put16(b, 2);
    put32(b, static_cast<uint32_t>(sampleRate));
    put32(b, static_cast<uint32_t>(sampleRate) * 2u * bytesPerSample);
    put16(b, static_cast<uint16_t>(2 * bytesPerSample));
    put16(b, static_cast<uint16_t>(8 * bytesPerSample));
    putTag(b, "data");
    put32(b, dataBytes);

    Rng rng;
    rng.seed(0xD1A7u);
    for (long i = 0; i < frames; ++i) {
        const float ch[2] = {left[i], right[i]};
        for (float x : ch) {
            if (!std::isfinite(x)) x = 0.0f;
            if (format == WavFormat::Float32) {
                uint32_t u;
                std::memcpy(&u, &x, 4);
                put32(b, u);
            } else if (format == WavFormat::Pcm16) {
                // TPDF dither: two uniform randoms, 1 LSB peak-to-peak each.
                float d = (rng.unipolar() - rng.unipolar());
                float v = std::round(clampf(x, -1.0f, 1.0f) * 32767.0f + d);
                int32_t s = static_cast<int32_t>(clampf(v, -32768.0f, 32767.0f));
                put16(b, static_cast<uint16_t>(static_cast<int16_t>(s)));
            } else {
                double v = std::round(static_cast<double>(clampf(x, -1.0f, 1.0f)) * 8388607.0);
                int32_t s = static_cast<int32_t>(v);
                b.push_back(s & 0xFF);
                b.push_back((s >> 8) & 0xFF);
                b.push_back((s >> 16) & 0xFF);
            }
        }
    }
    return b;
}

bool writeWav(const std::string& path, const float* left, const float* right, long frames,
              int sampleRate, WavFormat format) {
    std::vector<unsigned char> b = encodeWav(left, right, frames, sampleRate, format);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(b.data(), 1, b.size(), f) == b.size();
    ok = (std::fclose(f) == 0) && ok;
    return ok;
}

}  // namespace tb
