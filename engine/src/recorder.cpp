// Tiberium Beats - mic recording helpers.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/recorder.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tb {

double alignInputFrame(int64_t outFrame, ClockPoint out, ClockPoint in, double sr) {
    // When did outFrame reach the speaker?
    const double t = static_cast<double>(out.timeNs) +
                     static_cast<double>(outFrame - out.frame) * 1e9 / sr;
    // Which mic frame was captured at that time?
    return static_cast<double>(in.frame) + (t - static_cast<double>(in.timeNs)) * sr / 1e9;
}

InputRing::InputRing(int capacityFrames) : buf_(static_cast<size_t>(std::max(1, capacityFrames)), 0.0f) {}

void InputRing::write(const float* mono, int frames) {
    const int64_t w = written_.load(std::memory_order_relaxed);
    const int64_t cap = static_cast<int64_t>(buf_.size());
    float peak = 0.0f;
    for (int i = 0; i < frames; ++i) {
        const float v = std::isfinite(mono[i]) ? mono[i] : 0.0f;
        buf_[static_cast<size_t>((w + i) % cap)] = v;
        peak = std::max(peak, std::abs(v));
    }
    written_.store(w + frames, std::memory_order_release);
    float old = peak_.load(std::memory_order_relaxed);
    while (peak > old && !peak_.compare_exchange_weak(old, peak, std::memory_order_acq_rel)) {}
}

bool InputRing::read(int64_t from, int count, float* out) const {
    const int64_t w = written();
    const int64_t cap = static_cast<int64_t>(buf_.size());
    if (count < 0 || from < 0 || from + count > w || from < w - cap) return false;
    for (int i = 0; i < count; ++i) out[i] = buf_[static_cast<size_t>((from + i) % cap)];
    // The writer may have overwritten the start while we copied.
    return from >= written() - cap;
}

int64_t findOnset(const float* x, int64_t n, float thresh, int64_t from) {
    for (int64_t i = std::max<int64_t>(0, from); i < n; ++i)
        if (std::abs(x[i]) > thresh) return i;
    return -1;
}

LatencyResult evaluateLatencyTest(const float* rec, int64_t n, int64_t recStart,
                                  const std::vector<double>& predicted, double sr) {
    LatencyResult r;
    const int64_t win = static_cast<int64_t>(0.15 * sr);  // look 150 ms each way
    std::vector<double> diffs;
    for (double p : predicted) {
        const int64_t c = static_cast<int64_t>(std::llround(p)) - recStart;
        const int64_t a = std::max<int64_t>(0, c - win);
        const int64_t b = std::min<int64_t>(n, c + win);
        if (b - a < 16) continue;
        float mx = 0.0f;
        for (int64_t i = a; i < b; ++i) mx = std::max(mx, std::abs(rec[i]));
        if (mx < 0.01f) continue;  // too quiet to trust
        const int64_t on = findOnset(rec + a, b - a, 0.3f * mx);
        if (on < 0) continue;
        diffs.push_back(static_cast<double>(a + on + recStart) - p);
    }
    r.found = static_cast<int>(diffs.size());
    if (diffs.empty()) return r;
    std::sort(diffs.begin(), diffs.end());
    const double median = diffs[diffs.size() / 2];
    // Spread of the middle clicks, ignoring the worst one on each side.
    const size_t lo = diffs.size() >= 5 ? 1 : 0;
    const size_t hi = diffs.size() >= 5 ? diffs.size() - 2 : diffs.size() - 1;
    r.correctionMs = median * 1000.0 / sr;
    r.spreadMs = (diffs[hi] - diffs[lo]) * 1000.0 / sr;
    r.ok = r.found >= 4 && r.spreadMs < 3.0;
    return r;
}

std::vector<float> makeTake(const std::vector<float>& raw, int64_t startStep, int lengthSteps) {
    std::vector<float> t = raw;
    const int64_t n = static_cast<int64_t>(t.size());
    if (n == 0 || lengthSteps <= 0) return t;
    // 2 ms fades at the edges so the loop point does not click.
    const int64_t fade = std::min<int64_t>(n / 4, 96);
    for (int64_t i = 0; i < fade; ++i) {
        const float g = static_cast<float>(i) / static_cast<float>(fade);
        t[static_cast<size_t>(i)] *= g;
        t[static_cast<size_t>(n - 1 - i)] *= g;
    }
    // Frame 0 of raw is step `startStep`. Part step 0 sits this far into raw:
    const int64_t s = startStep % lengthSteps;
    const int64_t steps0 = (lengthSteps - s) % lengthSteps;
    const int64_t shift = static_cast<int64_t>(std::llround(static_cast<double>(steps0) * n / lengthSteps)) % n;
    std::rotate(t.begin(), t.begin() + shift, t.end());
    return t;
}

std::vector<float> overview(const float* x, int64_t n, int points) {
    std::vector<float> o(static_cast<size_t>(std::max(0, points)), 0.0f);
    if (n <= 0 || points <= 0) return o;
    for (int p = 0; p < points; ++p) {
        const int64_t a = n * p / points;
        const int64_t b = std::max(a + 1, n * (p + 1) / points);
        float mx = 0.0f;
        for (int64_t i = a; i < b && i < n; ++i) mx = std::max(mx, std::abs(x[i]));
        o[static_cast<size_t>(p)] = mx;
    }
    return o;
}

}  // namespace tb
