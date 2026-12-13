// Tiberium Beats - mic recording helpers.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plain code with no Android parts, so it can be tested on a computer.
// The Android audio host feeds the mic into an InputRing, then uses the
// stream clocks and these functions to cut a take that lines up with the beat.
#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace tb {

// One reading of a stream clock: frame `frame` passed the speaker or mic
// at time `timeNs` (monotonic clock). frame < 0 means no reading yet.
struct ClockPoint {
    int64_t frame = -1;
    int64_t timeNs = 0;
    bool valid() const { return frame >= 0; }
};

// The input frame that the mic captured at the moment output frame `outFrame`
// came out of the speaker. Both clocks must use the same sample rate `sr`.
double alignInputFrame(int64_t outFrame, ClockPoint out, ClockPoint in, double sr);

// A lock-free ring of mono mic audio. One thread writes, others read.
class InputRing {
public:
    explicit InputRing(int capacityFrames);
    // Audio input thread only.
    void write(const float* mono, int frames);
    // Frames written since the start (never wraps).
    int64_t written() const { return written_.load(std::memory_order_acquire); }
    int capacity() const { return static_cast<int>(buf_.size()); }
    // Copies frames [from, from + count) into out. Returns false if part of the
    // range was not written yet or was already overwritten.
    bool read(int64_t from, int count, float* out) const;
    // The loudest level since the last call (0..1+).
    float takePeak() { return peak_.exchange(0.0f, std::memory_order_acq_rel); }

private:
    std::vector<float> buf_;
    std::atomic<int64_t> written_{0};
    std::atomic<float> peak_{0.0f};
};

// First frame at or after `from` where |x| rises above `thresh`, or -1.
int64_t findOnset(const float* x, int64_t n, float thresh, int64_t from = 0);

struct LatencyResult {
    bool ok = false;          // enough clicks found and they agree
    int found = 0;            // clicks heard
    double correctionMs = 0;  // add this to the predicted mic position
    double spreadMs = 0;      // how much the clicks disagree
};

// Checks a latency test recording. `rec` holds mic frames starting at input
// frame `recStart`. `predicted` holds the input frames where each test click
// should land by the clocks alone. Finds each click near its prediction.
LatencyResult evaluateLatencyTest(const float* rec, int64_t n, int64_t recStart,
                                  const std::vector<double>& predicted, double sr);

// Turns raw mic audio into a loop take. `raw` covers part steps from
// `startStep` (steps since play) for `lengthSteps` steps. The edges get a
// short fade, then the audio is turned around so frame 0 is the part's step 0.
std::vector<float> makeTake(const std::vector<float>& raw, int64_t startStep, int lengthSteps);

// A small picture of a take for the screen: the peak of each of `points` slices.
std::vector<float> overview(const float* x, int64_t n, int points);

}  // namespace tb
