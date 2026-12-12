// Tiberium Beats - master chain and loudness measurement.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/master.h"

#include <algorithm>
#include <cmath>

namespace tb {

// ---------------------------------------------------------------- true peak

TruePeakDetector::TruePeakDetector() {
    // Windowed-sinc 4x interpolation filter, split into 4 phases.
    const int total = kTaps * 4;
    const double center = (total - 1) / 2.0;
    std::array<double, kTaps * 4> h{};
    for (int i = 0; i < total; ++i) {
        double x = (i - center) / 4.0;
        double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x);
        double w = 0.5 * (1.0 - std::cos(2.0 * M_PI * (i + 0.5) / total));  // Hann
        h[i] = sinc * w;
    }
    for (int ph = 0; ph < 4; ++ph) {
        double sum = 0.0;
        for (int k = 0; k < kTaps; ++k) sum += h[k * 4 + ph];
        for (int k = 0; k < kTaps; ++k) coef_[ph][k] = static_cast<float>(h[k * 4 + ph] / sum);
    }
    reset();
}

void TruePeakDetector::reset() {
    hist_.fill(0.0f);
    pos_ = 0;
}

float TruePeakDetector::process(float x) {
    // Double-length ring buffer so the newest kTaps samples are contiguous.
    hist_[pos_] = x;
    hist_[pos_ + kTaps] = x;
    pos_ = (pos_ + 1) % kTaps;
    const float* h = &hist_[pos_];  // oldest .. newest
    float peak = 0.0f;
    for (int ph = 0; ph < 4; ++ph) {
        float acc = 0.0f;
        for (int k = 0; k < kTaps; ++k) acc += coef_[ph][k] * h[kTaps - 1 - k];
        peak = std::max(peak, std::abs(acc));
    }
    return std::max(peak, std::abs(h[kTaps - 1 - kLatency]));
}

// ---------------------------------------------------------------- master

void MasterChain::prepare(float sampleRate) {
    sr_ = sampleRate;
    look_ = static_cast<int>(std::lround(0.002 * sr_));  // 2 ms lookahead
    if (look_ < 8) look_ = 8;
    delay_ = look_ + TruePeakDetector::kLatency;
    dl_.assign(delay_, 0.0f);
    dr_.assign(delay_, 0.0f);
    reqRing_.assign(look_ + 1, 1.0f);
    holdRing_.assign(look_, 1.0f);
    compAtt_ = std::exp(-1.0f / (0.010f * sr_));
    compRel_ = std::exp(-1.0f / (0.150f * sr_));
    release_ = 1.0f - std::exp(-1.0f / (0.050f * sr_));
    setSettings(s_);
    reset();
}

void MasterChain::setSettings(const MasterSettings& s) {
    s_ = s;
    inGain_ = dbToGain(s.inputGainDb);
    ceiling_ = dbToGain(s.ceilingDb);
    detectCeiling_ = dbToGain(s.ceilingDb - 0.15f);  // small safety margin
    for (int i = 0; i < 2; ++i) {
        lowCutL_[i].setHighpass(sr_, s.lowCutHz, i == 0 ? 0.541f : 1.307f);  // 4th-order Butterworth
        lowCutR_[i].setHighpass(sr_, s.lowCutHz, i == 0 ? 0.541f : 1.307f);
        sideHp_[i].setHighpass(sr_, s.monoBassHz > 0 ? s.monoBassHz : 20.0f, 0.707f);
    }
    airL_.setHighShelf(sr_, 10000.0f, 0.707f, s.airDb);
    airR_.setHighShelf(sr_, 10000.0f, 0.707f, s.airDb);
    const float g = clampf(s.glueAmount, 0.0f, 1.0f);
    compThreshDb_ = -10.0f - 12.0f * g;
    compRatio_ = 1.0f + 2.0f * g;  // up to 3:1
    // Light makeup gain so turning glue up doesn't just make it quieter.
    compMakeup_ = dbToGain(3.0f * g);
    // Clipper: linear up to clipKnee_, then rounds off towards clipTop_.
    // More amount = the round-off starts lower.
    const float c = clampf(s.clipAmount, 0.0f, 1.0f);
    clipTop_ = ceiling_ * 1.12f;
    clipKnee_ = clipTop_ * (0.95f - 0.45f * c);
}

float MasterChain::clip(float x) const {
    const float a = std::abs(x);
    if (a <= clipKnee_) return x;
    const float room = clipTop_ - clipKnee_;
    const float y = clipKnee_ + room * std::tanh((a - clipKnee_) / room);
    return x < 0.0f ? -y : y;
}

void MasterChain::reset() {
    for (auto& b : lowCutL_) b.reset();
    for (auto& b : lowCutR_) b.reset();
    for (auto& b : sideHp_) b.reset();
    airL_.reset();
    airR_.reset();
    compEnv_ = 0.0f;
    tpL_.reset();
    tpR_.reset();
    std::fill(dl_.begin(), dl_.end(), 0.0f);
    std::fill(dr_.begin(), dr_.end(), 0.0f);
    std::fill(reqRing_.begin(), reqRing_.end(), 1.0f);
    std::fill(holdRing_.begin(), holdRing_.end(), 1.0f);
    holdSum_ = static_cast<double>(look_);
    dPos_ = reqPos_ = holdPos_ = 0;
    relState_ = 1.0f;
    lastGrDb_ = 0.0f;
}

void MasterChain::process(float* left, float* right, int frames) {
    float minGain = 1.0f;
    for (int i = 0; i < frames; ++i) {
        float l = left[i] * inGain_;
        float r = right[i] * inGain_;

        // 1. Low cut (removes rumble that eats headroom).
        for (int k = 0; k < 2; ++k) { l = lowCutL_[k].process(l); r = lowCutR_[k].process(r); }

        // 2. Mono bass: keep the low end in the center for clubs and phones.
        if (s_.monoBassHz > 0.0f) {
            float m = 0.5f * (l + r), sd = 0.5f * (l - r);
            for (auto& b : sideHp_) sd = b.process(sd);
            l = m + sd;
            r = m - sd;
        }

        // 3. Air shelf.
        l = airL_.process(l);
        r = airR_.process(r);

        // 4. Glue compressor (stereo linked, soft knee).
        if (s_.glueAmount > 0.001f) {
            float lvl = std::max(std::abs(l), std::abs(r));
            float coef = lvl > compEnv_ ? compAtt_ : compRel_;
            compEnv_ = lvl + coef * (compEnv_ - lvl);
            float envDb = gainToDb(compEnv_);
            float over = envDb - compThreshDb_;
            const float knee = 6.0f;
            float grDb;
            if (over <= -knee * 0.5f) grDb = 0.0f;
            else if (over >= knee * 0.5f) grDb = over * (1.0f - 1.0f / compRatio_);
            else {
                float x = over + knee * 0.5f;
                grDb = (1.0f - 1.0f / compRatio_) * x * x / (2.0f * knee);
            }
            float g = dbToGain(-grDb) * compMakeup_;
            l *= g;
            r *= g;
        }

        // 5. Soft clipper: rounds off drum transients so the limiter has
        //    less to do (louder without pumping).
        if (s_.clipAmount > 0.001f) {
            l = clip(l);
            r = clip(r);
        }

        // 6. True-peak limiter with lookahead.
        float peak = std::max(tpL_.process(l), tpR_.process(r));
        float req = peak > detectCeiling_ ? detectCeiling_ / peak : 1.0f;

        // hold: minimum of the last look_+1 required gains
        reqRing_[reqPos_] = req;
        reqPos_ = (reqPos_ + 1) % static_cast<int>(reqRing_.size());
        float hold = 1.0f;
        for (float v : reqRing_) hold = std::min(hold, v);

        // release: may drop at once, rises slowly
        if (hold < relState_) relState_ = hold;
        else relState_ += (hold - relState_) * release_;

        // moving average over look_ samples gives a smooth gain that still
        // reaches the needed value before the peak leaves the delay line
        holdSum_ += relState_ - holdRing_[holdPos_];
        holdRing_[holdPos_] = relState_;
        holdPos_ = (holdPos_ + 1) % look_;
        float gain = static_cast<float>(holdSum_ / look_);
        if (gain > 1.0f) gain = 1.0f;

        // delayed audio
        float dlOut = dl_[dPos_], drOut = dr_[dPos_];
        dl_[dPos_] = l;
        dr_[dPos_] = r;
        dPos_ = (dPos_ + 1) % delay_;

        float ol = dlOut * gain, orr = drOut * gain;
        // Final safety clamp (should almost never act).
        left[i] = clampf(ol, -ceiling_, ceiling_);
        right[i] = clampf(orr, -ceiling_, ceiling_);
        minGain = std::min(minGain, gain);
    }
    lastGrDb_ = -gainToDb(minGain);
}

// ---------------------------------------------------------------- loudness

LoudnessResult measureLoudness(const float* left, const float* right, long frames, float sr) {
    LoudnessResult res;
    if (frames <= 0) return res;

    // K-weighting: high shelf then high pass (BS.1770 pre-filter + RLB).
    Biquad shL, shR, hpL, hpR;
    shL.setHighShelf(sr, 1681.97f, 0.7071f, 3.99984f);
    shR = shL;
    hpL.setHighpass(sr, 38.13f, 0.5003f);
    hpR = hpL;

    const long sub = static_cast<long>(std::lround(0.1 * sr));  // 100 ms
    std::vector<double> subEnergy;
    subEnergy.reserve(frames / sub + 1);
    double acc = 0.0;
    long n = 0;
    TruePeakDetector tpL, tpR;
    float tp = 0.0f, sp = 0.0f;
    for (long i = 0; i < frames; ++i) {
        float l = hpL.process(shL.process(left[i]));
        float r = hpR.process(shR.process(right[i]));
        acc += static_cast<double>(l) * l + static_cast<double>(r) * r;
        if (++n == sub) {
            subEnergy.push_back(acc / sub);
            acc = 0.0;
            n = 0;
        }
        tp = std::max(tp, std::max(tpL.process(left[i]), tpR.process(right[i])));
        sp = std::max(sp, std::max(std::abs(left[i]), std::abs(right[i])));
    }
    for (int i = 0; i < TruePeakDetector::kTaps; ++i)
        tp = std::max(tp, std::max(tpL.process(0.0f), tpR.process(0.0f)));
    res.truePeakDb = 20.0 * std::log10(std::max(1e-10f, tp));
    res.samplePeakDb = 20.0 * std::log10(std::max(1e-10f, sp));

    // 400 ms blocks with 75% overlap = 4 consecutive sub-blocks.
    std::vector<double> blocks;
    for (size_t i = 0; i + 4 <= subEnergy.size(); ++i)
        blocks.push_back((subEnergy[i] + subEnergy[i + 1] + subEnergy[i + 2] + subEnergy[i + 3]) / 4.0);
    auto lufs = [](double e) { return -0.691 + 10.0 * std::log10(std::max(e, 1e-20)); };

    double sum = 0.0;
    int cnt = 0;
    for (double b : blocks)
        if (lufs(b) > -70.0) { sum += b; ++cnt; }
    if (cnt == 0) return res;
    const double relGate = lufs(sum / cnt) - 10.0;
    sum = 0.0;
    cnt = 0;
    for (double b : blocks)
        if (lufs(b) > -70.0 && lufs(b) > relGate) { sum += b; ++cnt; }
    if (cnt > 0) res.integratedLufs = lufs(sum / cnt);
    return res;
}

}  // namespace tb
