// Tiberium Beats - band-limited wavetables.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/wavetable.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tb {
namespace {

constexpr double kPiD = 3.14159265358979323846;
using cd = std::complex<double>;

// In-place radix-2 FFT. inverse = true gives the unscaled inverse.
void fft(std::vector<cd>& a, bool inverse) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = 2 * kPiD / static_cast<double>(len) * (inverse ? 1 : -1);
        cd wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            cd w(1);
            for (size_t k = 0; k < len / 2; ++k) {
                cd u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

}  // namespace

int Wavetable::mipFor(double inc) {
    if (inc <= 0) return 0;
    // Highest harmonic that stays under Nyquist is 0.5 / inc.
    double allowed = 0.5 / inc;
    int level = 0;
    while (level < kMipLevels - 1 && (kMaxHarmonic >> level) > allowed) ++level;
    return level;
}

float Wavetable::sample(int level, float pos, double phase) const {
    double p = phase - std::floor(phase);
    double idx = p * kTableSize;
    int i0 = static_cast<int>(idx);
    if (i0 >= kTableSize) i0 = kTableSize - 1;
    float fr = static_cast<float>(idx - i0);
    float fp = std::clamp(pos, 0.0f, 1.0f) * static_cast<float>(frames_ - 1);
    int f0 = static_cast<int>(fp);
    if (f0 >= frames_ - 1) f0 = frames_ > 1 ? frames_ - 2 : 0;
    float ff = frames_ > 1 ? fp - static_cast<float>(f0) : 0.0f;
    const float* a = frame(level, f0);
    float va = a[i0] + (a[i0 + 1] - a[i0]) * fr;
    if (frames_ == 1 || ff <= 0.0f) return va;
    const float* b = frame(level, f0 + 1);
    float vb = b[i0] + (b[i0 + 1] - b[i0]) * fr;
    return va + (vb - va) * ff;
}

void Wavetable::buildFromSpectra(const std::vector<std::vector<cd>>& spectra) {
    frames_ = static_cast<int>(spectra.size());
    data_.assign(static_cast<size_t>(kMipLevels) * frames_ * (kTableSize + 1), 0.0f);
    std::vector<cd> buf(kTableSize);
    for (int f = 0; f < frames_; ++f) {
        float norm = 1.0f;
        for (int level = 0; level < kMipLevels; ++level) {
            int maxH = kMaxHarmonic >> level;
            std::fill(buf.begin(), buf.end(), cd(0));
            for (int h = 1; h < kMaxHarmonic && h <= maxH; ++h) {
                cd c = spectra[f][h];
                buf[h] = c;
                buf[kTableSize - h] = std::conj(c);
            }
            fft(buf, true);
            float* out = data_.data() + (static_cast<size_t>(level) * frames_ + f) * (kTableSize + 1);
            if (level == 0) {
                double peak = 0;
                for (int i = 0; i < kTableSize; ++i) peak = std::max(peak, std::abs(buf[i].real()));
                norm = peak > 1e-9 ? static_cast<float>(1.0 / peak) : 0.0f;
            }
            for (int i = 0; i < kTableSize; ++i) out[i] = static_cast<float>(buf[i].real()) * norm;
            out[kTableSize] = out[0];
        }
    }
}

std::shared_ptr<Wavetable> Wavetable::fromHarmonics(const std::string& name, int frames,
                                                    const HarmonicFn& fn) {
    auto t = std::make_shared<Wavetable>();
    t->name_ = name;
    std::vector<std::vector<cd>> spectra(std::max(1, frames), std::vector<cd>(kMaxHarmonic, cd(0)));
    for (int f = 0; f < static_cast<int>(spectra.size()); ++f)
        for (int h = 1; h < kMaxHarmonic; ++h) spectra[f][h] = fn(f, h);
    t->buildFromSpectra(spectra);
    return t;
}

std::shared_ptr<Wavetable> Wavetable::fromCycles(const std::string& name,
                                                 const std::vector<std::vector<float>>& cycles) {
    auto t = std::make_shared<Wavetable>();
    t->name_ = name;
    std::vector<std::vector<cd>> spectra;
    std::vector<cd> buf(kTableSize);
    for (const auto& c : cycles) {
        if (c.empty()) continue;
        for (int i = 0; i < kTableSize; ++i) {
            double x = static_cast<double>(i) * c.size() / kTableSize;
            size_t i0 = static_cast<size_t>(x) % c.size();
            size_t i1 = (i0 + 1) % c.size();
            double fr = x - std::floor(x);
            buf[i] = cd(c[i0] + (c[i1] - c[i0]) * fr, 0);
        }
        fft(buf, false);
        std::vector<cd> s(kMaxHarmonic, cd(0));
        for (int h = 1; h < kMaxHarmonic; ++h) s[h] = buf[h] / static_cast<double>(kTableSize);
        spectra.push_back(std::move(s));
    }
    if (spectra.empty()) spectra.push_back(std::vector<cd>(kMaxHarmonic, cd(0)));
    t->buildFromSpectra(spectra);
    return t;
}

// ------------------------------------------------------------ built-in tables

namespace {

// Sine-phase harmonic (matches the usual Fourier series of saw and square).
cd sinH(double amp) { return cd(0, -amp * 0.5); }

std::vector<std::shared_ptr<const Wavetable>> makeBuiltins() {
    std::vector<std::shared_ptr<const Wavetable>> t;

    // 0 Basic: sine -> triangle -> saw -> square.
    t.push_back(Wavetable::fromHarmonics("Basic", 4, [](int f, int h) -> cd {
        switch (f) {
            case 0: return h == 1 ? sinH(1) : cd(0);
            case 1: return (h % 2) ? sinH(((h / 2) % 2 ? -1.0 : 1.0) / (double(h) * h)) : cd(0);
            case 2: return sinH(1.0 / h);
            default: return (h % 2) ? sinH(1.0 / h) : cd(0);
        }
    }));

    // 1 Pulse: pulse width from 50% down to 3%.
    t.push_back(Wavetable::fromHarmonics("Pulse", 16, [](int f, int h) -> cd {
        double w = 0.5 - 0.47 * f / 15.0;
        double a = std::sin(kPiD * h * w) / (kPiD * h);
        return std::polar(a, -kPiD * h * w);
    }));

    // 2 Bright: from a soft, almost-sine tone to a very bright buzz.
    t.push_back(Wavetable::fromHarmonics("Bright", 16, [](int f, int h) -> cd {
        double p = 3.0 - 2.4 * f / 15.0;
        return sinH(1.0 / std::pow(double(h), p));
    }));

    // 3 Vocal: a, e, i, o, u formants on a 110 Hz voice.
    static const double F[5][3] = {{800, 1150, 2900}, {400, 1700, 2600}, {300, 2250, 3200},
                                   {450, 800, 2830}, {325, 700, 2530}};
    t.push_back(Wavetable::fromHarmonics("Vocal", 5, [](int f, int h) -> cd {
        double hz = 110.0 * h;
        if (hz > 6000) return cd(0);
        double a = 0;
        const double bw[3] = {80, 90, 120};
        const double g[3] = {1.0, 0.5, 0.25};
        for (int k = 0; k < 3; ++k) {
            double d = (hz - F[f][k]) / (bw[k] * 1.5);
            a += g[k] * std::exp(-d * d);
        }
        return sinH(a / std::sqrt(double(h)));
    }));

    // 4 Metal: sparse, clangy upper partials that thicken through the table.
    t.push_back(Wavetable::fromHarmonics("Metal", 12, [](int f, int h) -> cd {
        if (h == 1) return sinH(0.6);
        uint32_t x = static_cast<uint32_t>(h) * 2654435761u;
        x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15;
        double r = (x & 0xffff) / 65535.0;
        double keep = 0.04 + 0.22 * f / 11.0;
        if (h > 200 || r > keep) return cd(0);
        double ph = ((x >> 16) & 0xff) / 255.0 * 2 * kPiD;
        return std::polar(0.9 / std::pow(double(h), 0.55), ph);
    }));

    // 5 Digital: stepped sines with fewer and fewer levels (lo-fi, 8-bit).
    {
        std::vector<std::vector<float>> cycles;
        const int steps[8] = {64, 24, 12, 8, 6, 5, 4, 3};
        for (int s : steps) {
            std::vector<float> c(256);
            for (int i = 0; i < 256; ++i) {
                double v = std::sin(2 * kPiD * i / 256.0);
                c[i] = static_cast<float>(std::round(v * (s / 2.0)) / (s / 2.0));
            }
            cycles.push_back(std::move(c));
        }
        t.push_back(Wavetable::fromCycles("Digital", cycles));
    }

    // 6 Sync: a saw hard-synced at rising ratios (the classic sync sweep).
    {
        std::vector<std::vector<float>> cycles;
        for (int f = 0; f < 16; ++f) {
            double ratio = 1.0 + 5.0 * f / 15.0;
            std::vector<float> c(1024);
            for (int i = 0; i < 1024; ++i) {
                double ph = std::fmod(i / 1024.0 * ratio, 1.0);
                double fade = 1.0 - i / 1024.0;   // soften the reset
                c[i] = static_cast<float>((2 * ph - 1) * (0.35 + 0.65 * fade));
            }
            cycles.push_back(std::move(c));
        }
        t.push_back(Wavetable::fromCycles("Sync", cycles));
    }
    return t;
}

}  // namespace

const std::vector<std::shared_ptr<const Wavetable>>& builtinTables() {
    static const std::vector<std::shared_ptr<const Wavetable>> tables = makeBuiltins();
    return tables;
}

const char* builtinTableName(int index) {
    static const char* names[kNumBuiltinTables] = {"Basic", "Pulse", "Bright", "Vocal",
                                                   "Metal", "Digital", "Sync"};
    return (index >= 0 && index < kNumBuiltinTables) ? names[index] : "Basic";
}

}  // namespace tb
