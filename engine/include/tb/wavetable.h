// Tiberium Beats - band-limited wavetables for the sound designer.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tb {

constexpr int kTableSize = 2048;      // samples in one cycle
constexpr int kMipLevels = 11;        // level L keeps harmonics up to 1024 >> L
constexpr int kMaxHarmonic = kTableSize / 2;

// A wavetable is a row of single-cycle "frames". The position knob moves
// through the frames. Each frame is stored at several "mip" levels with
// fewer harmonics, so high notes never alias.
class Wavetable {
public:
    using HarmonicFn = std::function<std::complex<double>(int frame, int harmonic)>;

    // Builds a table from a recipe: the complex amplitude of each harmonic.
    static std::shared_ptr<Wavetable> fromHarmonics(const std::string& name, int frames,
                                                    const HarmonicFn& fn);
    // Builds a table from drawn single cycles (any length, resampled).
    static std::shared_ptr<Wavetable> fromCycles(const std::string& name,
                                                 const std::vector<std::vector<float>>& cycles);

    const std::string& name() const { return name_; }
    int frames() const { return frames_; }
    // kTableSize + 1 samples (the last repeats the first, for interpolation).
    const float* frame(int level, int f) const {
        return data_.data() + (static_cast<size_t>(level) * frames_ + f) * (kTableSize + 1);
    }

    // Mip level for a phase increment in cycles per sample.
    static int mipFor(double inc);

    // One output sample. pos 0..1 moves through the frames, phase 0..1.
    float sample(int level, float pos, double phase) const;

private:
    void buildFromSpectra(const std::vector<std::vector<std::complex<double>>>& spectra);
    std::string name_;
    int frames_ = 0;
    std::vector<float> data_;
};

// Built-in tables, created once on first use (thread-safe).
// 0 Basic, 1 Pulse, 2 Bright, 3 Vocal, 4 Metal, 5 Digital, 6 Sync
const std::vector<std::shared_ptr<const Wavetable>>& builtinTables();
const char* builtinTableName(int index);
constexpr int kNumBuiltinTables = 7;

}  // namespace tb
