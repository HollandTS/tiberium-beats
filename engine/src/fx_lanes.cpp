// Tiberium Beats - FX lanes: paint steps where an effect happens (Looperator style).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/fx_lanes.h"

#include <algorithm>
#include <cmath>

namespace tb {

namespace {
constexpr float kEchoMaxSeconds = 3.0f;
const int kCombLen[4] = {1116, 1188, 1277, 1356};
const int kAllpassLen[2] = {556, 441};

int64_t floorDiv(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
int wrap(int64_t a, int n) { int64_t m = a % n; return static_cast<int>(m < 0 ? m + n : m); }

uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
}  // namespace

bool isSliceFx(FxType t) { return static_cast<int>(t) <= static_cast<int>(FxType::Pitch); }
bool isSendFx(FxType t) { return t == FxType::Echo || t == FxType::Verb; }

void fxDefaults(FxType t, float* p) {
    std::fill(p, p + kFxParams, 0.0f);
    switch (t) {
        case FxType::Stutter: p[0] = 2; p[1] = 0; p[2] = 0; p[3] = 0; p[4] = 1; break;
        case FxType::Loop: p[0] = 2; p[1] = 1; p[2] = 0; break;
        case FxType::Reverse: p[0] = 0; break;
        case FxType::Tape: p[0] = 0; p[1] = 1.5f; p[2] = 0.05f; break;
        case FxType::Shuffle: p[0] = 8; p[1] = 7; p[2] = 0; break;
        case FxType::Pitch: p[0] = -12; p[1] = 0; break;
        case FxType::Filter: p[0] = 0; p[1] = 6; p[2] = 0; p[3] = 150; p[4] = 9000; break;
        case FxType::Gate: p[0] = 2; p[1] = 0.5f; p[2] = 1; break;
        case FxType::Crush: p[0] = 0; p[1] = 0.7f; break;
        case FxType::Volume: p[0] = 0; break;
        case FxType::Pan: p[0] = 0; break;
        case FxType::Echo: p[0] = 3; p[1] = 0.55f; p[2] = 4000; p[3] = 0.6f; break;
        case FxType::Verb: p[0] = 2.2f; p[1] = 0.5f; p[2] = 0.8f; break;
        default: break;
    }
}

void FxRack::prepare(float sampleRate, float historySeconds) {
    sr_ = sampleRate;
    const size_t n = static_cast<size_t>(std::max(1.0f, historySeconds) * sampleRate);
    histL_.assign(n, 0.0f);
    histR_.assign(n, 0.0f);
    const size_t e = static_cast<size_t>(kEchoMaxSeconds * sampleRate) + 8;
    echoL_.assign(e, 0.0f);
    echoR_.assign(e, 0.0f);
    const float scale = sampleRate / 44100.0f;
    for (int i = 0; i < 8; ++i) {
        const int len = static_cast<int>((kCombLen[i % 4] + (i >= 4 ? 23 : 0)) * scale);
        combs_[i].buf.assign(static_cast<size_t>(std::max(8, len)), 0.0f);
    }
    for (int i = 0; i < 4; ++i) {
        const int len = static_cast<int>((kAllpassLen[i % 2] + (i >= 2 ? 23 : 0)) * scale);
        allpass_[i].buf.assign(static_cast<size_t>(std::max(8, len)), 0.0f);
    }
    reset();
}

void FxRack::reset() {
    std::fill(histL_.begin(), histL_.end(), 0.0f);
    std::fill(histR_.begin(), histR_.end(), 0.0f);
    written_ = 0;
    for (LaneState& s : lanes_) {
        s = LaneState{};
        s.wet.setTime(sr_, 0.002f);
        s.gainL.setTime(sr_, 0.0015f);
        s.gainR.setTime(sr_, 0.0015f);
        s.gainL.y = s.gainR.y = 1.0f;
    }
    sliceMix_.setTime(sr_, 0.002f);
    sliceMix_.y = 0;
    slicePtrDelay_ = 0;
    std::fill(echoL_.begin(), echoL_.end(), 0.0f);
    std::fill(echoR_.begin(), echoR_.end(), 0.0f);
    echoPos_ = 0;
    echoToneL_ = echoToneR_ = 0;
    echoTime_.setTime(sr_, 0.05f);
    echoTime_.y = 0.25f * sr_;
    for (Comb& c : combs_) { std::fill(c.buf.begin(), c.buf.end(), 0.0f); c.pos = 0; c.store = 0; }
    for (Allpass& a : allpass_) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    tail_ = 0;
}

float FxRack::readHistory(const std::vector<float>& h, double delaySamples) const {
    const int64_t n = static_cast<int64_t>(h.size());
    if (delaySamples < 0) delaySamples = 0;
    if (delaySamples > static_cast<double>(std::min<int64_t>(n - 4, written_ - 2))) return 0.0f;
    const double pos = static_cast<double>(written_ - 1) - delaySamples;
    const int64_t i0 = static_cast<int64_t>(std::floor(pos));
    const float fr = static_cast<float>(pos - static_cast<double>(i0));
    const float a = h[static_cast<size_t>(wrap(i0, static_cast<int>(n)))];
    const float b = h[static_cast<size_t>(wrap(i0 + 1, static_cast<int>(n)))];
    return a + (b - a) * fr;
}

void FxRack::updateLane(const FxLane& lane, LaneState& st, int64_t step, int laneLen) {
    const int64_t prev = st.step;
    st.step = step;
    const int n = std::max(1, laneLen);
    const int ls = wrap(step, n);
    auto at = [&](int i) {
        const int k = wrap(i, n);
        return k < static_cast<int>(lane.steps.size()) ? lane.steps[static_cast<size_t>(k)] : 0.0f;
    };
    st.v = at(ls);
    st.on = st.v > 0.0f;
    if (!st.on) return;
    int back = 0;
    while (back < n - 1 && at(ls - back - 1) > 0.0f) ++back;
    int fwd = 1;
    while (fwd < n && back + fwd < n && at(ls + fwd) > 0.0f) ++fwd;
    st.runStart = static_cast<double>(step - back);
    st.runLen = static_cast<double>(back + fwd);
    if (lane.type == FxType::Tape && (back == 0 || prev != step - 1)) st.tapePos = static_cast<double>(step);
    if (lane.type == FxType::Shuffle) {
        const uint32_t range = static_cast<uint32_t>(std::clamp(lane.p[0], 1.0f, 16.0f));
        const uint32_t seed = static_cast<uint32_t>(std::max(0.0f, lane.p[1]));
        const uint32_t loop = lane.p[2] > 0.5f ? static_cast<uint32_t>(floorDiv(step, n)) : 0u;
        st.jump = 1 + hash32(seed * 7919u + static_cast<uint32_t>(ls) * 104729u + loop * 15485863u) % range;
    }
}

void FxRack::process(const std::vector<FxLane>& lanes, int laneLen, double ph0, double inc,
                     float* left, float* right, int frames) {
    if (histL_.empty()) return;
    const int nl = std::min<int>(static_cast<int>(lanes.size()), kMaxSongFxLanes);
    const bool playing = inc > 0.0;
    const double fadeS = 0.001 * sr_;   // 1 ms edge fades inside a slice
    const int hn = static_cast<int>(histL_.size());

    // The first echo and reverb lane decide the tail settings.
    const FxLane* echo = nullptr;
    const FxLane* verb = nullptr;
    for (int k = 0; k < nl; ++k) {
        if (!echo && lanes[k].type == FxType::Echo) echo = &lanes[k];
        if (!verb && lanes[k].type == FxType::Verb) verb = &lanes[k];
    }
    float verbLevel = verb ? clampf(verb->p[2], 0.0f, 1.5f) : 0.8f;
    float combFb = 0.8f, damp = 0.5f;
    if (verb) {
        const float size = clampf(verb->p[0], 0.3f, 6.0f);
        const float avg = static_cast<float>(combs_[0].buf.size());
        combFb = std::pow(10.0f, -3.0f * avg / (sr_ * size));
        damp = 0.05f + 0.85f * (1.0f - clampf(verb->p[1], 0.0f, 1.0f));
    }
    float echoFb = 0.5f, echoTone = 0.5f, echoSpread = 0.5f, echoTarget = echoTime_.y;
    if (echo) {
        echoFb = clampf(echo->p[1], 0.0f, 0.92f);
        const float hz = clampf(echo->p[2], 200.0f, 18000.0f);
        echoTone = 1.0f - std::exp(-kTwoPi * hz / sr_);
        echoSpread = clampf(echo->p[3], 0.0f, 1.0f);
        if (playing) echoTarget = static_cast<float>(clampf(echo->p[0], 0.25f, 8.0f) / inc);   // steps to samples
        echoTarget = std::min(echoTarget, kEchoMaxSeconds * sr_ - 4.0f);
    }
    const int en = static_cast<int>(echoL_.size());
    float peak = 0.0f;

    for (int i = 0; i < frames; ++i) {
        const float dryL = left[i], dryR = right[i];
        histL_[static_cast<size_t>(wrap(written_, hn))] = dryL;
        histR_[static_cast<size_t>(wrap(written_, hn))] = dryR;
        ++written_;
        const double ph = ph0 + i * inc;
        const int64_t step = static_cast<int64_t>(std::floor(ph));
        const double within = ph - static_cast<double>(step);

        int slice = -1;
        if (playing) {
            for (int k = 0; k < nl; ++k) {
                if (!lanes[k].enabled) { lanes_[k].on = false; continue; }
                if (lanes_[k].step != step) updateLane(lanes[k], lanes_[k], step, laneLen);
                if (lanes_[k].on && isSliceFx(lanes[k].type)) slice = k;
            }
        }

        // ---- slice: read the history somewhere else
        float outL = dryL, outR = dryR;
        double delay = 0.0;
        float g = 1.0f;
        if (slice >= 0) {
            const FxLane& lane = lanes[slice];
            LaneState& st = lanes_[slice];
            const double u = ph - st.runStart;
            const double prog = std::clamp(u / std::max(1.0, st.runLen), 0.0, 1.0);
            double pointer = ph;
            auto edge = [&](double pos, double len) {   // fades at the ends of a repeated piece
                const double a = pos / inc, b = (len - pos) / inc;
                g *= static_cast<float>(std::clamp(std::min(a, b) / fadeS, 0.0, 1.0));
            };
            switch (lane.type) {
                case FxType::Stutter: {
                    const double seg = 1.0 / std::clamp(static_cast<double>(lane.p[0]), 1.0, 16.0);
                    const double c = lane.p[1] > 0.5f ? static_cast<double>(step) : st.runStart;
                    const double uu = ph - c;
                    const double nSeg = std::floor(uu / seg);
                    const double w = uu - nSeg * seg;
                    if (nSeg >= 1.0) {
                        const double speed = std::pow(2.0, lane.p[2] * prog / 12.0);
                        pointer = c + std::fmod(w * speed, seg);
                        if (w / seg > clampf(lane.p[4], 0.1f, 1.0f)) g = 0.0f;
                        g *= 1.0f - clampf(lane.p[3], 0.0f, 1.0f) * static_cast<float>(prog);
                        edge(w, seg);
                    }
                    break;
                }
                case FxType::Loop: {
                    const double len = std::clamp(static_cast<double>(lane.p[0]), 0.25, 8.0);
                    const double nSeg = std::floor(u / len);
                    const double w = u - nSeg * len;
                    if (nSeg >= 1.0) {
                        pointer = st.runStart + w;
                        if (w / len > clampf(lane.p[1], 0.1f, 1.0f)) g = 0.0f;
                        g *= 1.0f - clampf(lane.p[2], 0.0f, 1.0f) * static_cast<float>(prog);
                        edge(w, len);
                    }
                    break;
                }
                case FxType::Reverse: {
                    const bool each = lane.p[0] > 0.5f;
                    const double c = each ? static_cast<double>(step) : st.runStart;
                    const double uu = ph - c;
                    pointer = c - uu;
                    edge(uu, each ? 1.0 : st.runLen);
                    break;
                }
                case FxType::Tape: {
                    const float curve = clampf(lane.p[1], 0.3f, 4.0f);
                    const float end = clampf(lane.p[2], 0.02f, 0.8f);
                    const float pr = static_cast<float>(prog);
                    const float speed = lane.p[0] < 0.5f ? end + (1.0f - end) * std::pow(1.0f - pr, curve)
                                                         : end + (1.0f - end) * std::pow(pr, curve);
                    st.tapePos += speed * inc;
                    pointer = std::min(st.tapePos, ph);
                    break;
                }
                case FxType::Shuffle:
                    pointer = ph - static_cast<double>(st.jump);
                    edge(within, 1.0);
                    break;
                case FxType::Pitch: {
                    const float semis = lane.p[0];
                    const int glide = static_cast<int>(lane.p[1] + 0.5f);
                    const double s = glide == 0 ? semis : glide == 1 ? std::fabs(semis) * within : -std::fabs(semis) * within;
                    const double r = std::pow(2.0, s / 12.0);
                    pointer = r <= 1.0 ? step + within * r : step + within * r - (r - 1.0);
                    edge(within, 1.0);
                    break;
                }
                default: break;
            }
            g *= 0.5f + 0.5f * clampf(st.v, 0.0f, 1.0f);
            delay = (ph - pointer) / inc;
            slicePtrDelay_ = delay;
        }
        const float mix = sliceMix_.process(slice >= 0 ? 1.0f : 0.0f);
        if (mix > 1e-4f) {
            const double d = slice >= 0 ? delay : slicePtrDelay_;
            const float sl = readHistory(histL_, d) * g;
            const float sr = readHistory(histR_, d) * g;
            outL = dryL + (sl - dryL) * mix;
            outR = dryR + (sr - dryR) * mix;
        }

        // ---- mod and send lanes, in order
        float echoInL = 0, echoInR = 0, verbIn = 0;
        for (int k = 0; k < nl; ++k) {
            const FxLane& lane = lanes[k];
            if (isSliceFx(lane.type)) continue;
            LaneState& st = lanes_[k];
            const bool on = playing && lane.enabled && st.on;
            const float v = clampf(st.v, 0.0f, 1.0f);
            const float w = st.wet.process(on ? 1.0f : 0.0f);
            switch (lane.type) {
                case FxType::Filter: {
                    if (w < 1e-4f && !on) { st.filterCount = 0; break; }
                    if (st.filterCount-- <= 0) {
                        st.filterCount = 16;
                        const float lo = clampf(lane.p[3], 20.0f, 20000.0f), hi = std::max(lo + 1.0f, clampf(lane.p[4], 20.0f, 20000.0f));
                        const int motion = static_cast<int>(lane.p[2] + 0.5f);
                        const int type = static_cast<int>(lane.p[0] + 0.5f);
                        const float pr = static_cast<float>(within);
                        float f;
                        if (motion == 1) f = lo * std::pow(hi / lo, pr);
                        else if (motion == 2) f = hi * std::pow(lo / hi, pr);
                        else if (type == 0) f = hi * std::pow(lo / hi, v);
                        else if (type == 1) f = lo * std::pow(hi / lo, v);
                        else f = std::sqrt(lo * hi);
                        const float q = clampf(lane.p[1] * 0.7f, 0.5f, 14.0f);
                        if (type == 1) { st.fl.setHighpass(sr_, f, q); st.fr.setHighpass(sr_, f, q); }
                        else if (type == 2) { st.fl.setBandpass(sr_, f, q); st.fr.setBandpass(sr_, f, q); }
                        else { st.fl.setLowpass(sr_, f, q); st.fr.setLowpass(sr_, f, q); }
                    }
                    const float yl = st.fl.process(outL), yr = st.fr.process(outR);
                    outL += (yl - outL) * w;
                    outR += (yr - outR) * w;
                    break;
                }
                case FxType::Gate: {
                    const double div = std::clamp(static_cast<double>(lane.p[0]), 1.0, 16.0);
                    const double chop = std::fmod(within * div, 1.0);
                    const bool open = chop < clampf(lane.p[1], 0.05f, 0.95f);
                    const float target = on ? (open ? 1.0f : 1.0f - clampf(lane.p[2], 0.0f, 1.0f) * v) : 1.0f;
                    const float gg = st.gainL.process(target);
                    outL *= gg; outR *= gg;
                    break;
                }
                case FxType::Crush: {
                    if (w < 1e-4f) break;
                    const float a = clampf(lane.p[1], 0.0f, 1.0f) * v;
                    const int mode = static_cast<int>(lane.p[0] + 0.5f);
                    float cl = outL, cr = outR;
                    if (mode == 0) {
                        const int hold = 1 + static_cast<int>(a * 15.0f);
                        if (st.holdCount-- <= 0) { st.holdCount = hold - 1; st.holdL = outL; st.holdR = outR; }
                        const float levels = std::pow(2.0f, 16.0f - 13.0f * a);
                        cl = std::round(st.holdL * levels) / levels;
                        cr = std::round(st.holdR * levels) / levels;
                    } else if (mode == 1) {
                        const float k = 1.0f + 15.0f * a, norm = 1.0f / std::tanh(k);
                        cl = std::tanh(outL * k) * norm * 0.7f;
                        cr = std::tanh(outR * k) * norm * 0.7f;
                    } else {
                        const float k = 1.0f + 6.0f * a;
                        cl = std::sin(outL * k * 1.5707963f);
                        cr = std::sin(outR * k * 1.5707963f);
                    }
                    outL += (cl - outL) * w;
                    outR += (cr - outR) * w;
                    break;
                }
                case FxType::Volume: {
                    const int shape = static_cast<int>(lane.p[0] + 0.5f);
                    const float prog = static_cast<float>(std::clamp((ph - st.runStart) / std::max(1.0, st.runLen), 0.0, 1.0));
                    float target = 1.0f;
                    if (on) {
                        if (shape == 0) target = v;
                        else if (shape == 1) target = prog;
                        else if (shape == 2) target = 1.0f - prog;
                        else { const float x = 1.0f - static_cast<float>(within); target = 1.0f - v * x * x; }
                    }
                    const float gg = st.gainL.process(target);
                    outL *= gg; outR *= gg;
                    break;
                }
                case FxType::Pan: {
                    const int mode = static_cast<int>(lane.p[0] + 0.5f);
                    float pan = 0.0f;
                    if (on) {
                        if (mode == 0) pan = (step & 1) ? v : -v;
                        else if (mode == 1) pan = 2.0f * v - 1.0f;
                        else pan = v * (2.0f * static_cast<float>(within) - 1.0f);
                    }
                    const float gl = st.gainL.process(std::min(1.0f, 1.0f - pan));
                    const float gr = st.gainR.process(std::min(1.0f, 1.0f + pan));
                    outL *= gl; outR *= gr;
                    break;
                }
                case FxType::Echo:
                    echoInL += outL * w * v;
                    echoInR += outR * w * v;
                    break;
                case FxType::Verb:
                    verbIn += 0.5f * (outL + outR) * w * v;
                    break;
                default: break;
            }
        }

        // ---- echo line (runs while it rings)
        if (echo || tail_ > 1e-5f) {
            const float dly = echoTime_.process(echoTarget);
            const double rp = static_cast<double>(echoPos_) - dly;
            const int i0 = wrap(static_cast<int64_t>(std::floor(rp)), en);
            const float fr = static_cast<float>(rp - std::floor(rp));
            const int i1 = (i0 + 1) % en;
            const float dl = echoL_[static_cast<size_t>(i0)] + (echoL_[static_cast<size_t>(i1)] - echoL_[static_cast<size_t>(i0)]) * fr;
            const float dr = echoR_[static_cast<size_t>(i0)] + (echoR_[static_cast<size_t>(i1)] - echoR_[static_cast<size_t>(i0)]) * fr;
            echoToneL_ += (dl - echoToneL_) * echoTone;
            echoToneR_ += (dr - echoToneR_) * echoTone;
            const float fbL = (1.0f - echoSpread) * echoToneL_ + echoSpread * echoToneR_;
            const float fbR = (1.0f - echoSpread) * echoToneR_ + echoSpread * echoToneL_;
            echoL_[static_cast<size_t>(echoPos_)] = echoInL + echoFb * fbL;
            echoR_[static_cast<size_t>(echoPos_)] = echoInR + echoFb * fbR;
            echoPos_ = (echoPos_ + 1) % en;
            outL += dl;
            outR += dr;
            peak = std::max(peak, std::max(std::fabs(dl), std::fabs(dr)));
        }
        // ---- reverb
        if (verb || tail_ > 1e-5f) {
            const float in = verbIn * 0.3f;
            float wet[2] = {0, 0};
            for (int c = 0; c < 8; ++c) {
                Comb& cb = combs_[static_cast<size_t>(c)];
                const float y = cb.buf[static_cast<size_t>(cb.pos)];
                cb.store = y * (1.0f - damp) + cb.store * damp;
                cb.buf[static_cast<size_t>(cb.pos)] = in + cb.store * combFb;
                cb.pos = (cb.pos + 1) % static_cast<int>(cb.buf.size());
                wet[c / 4] += y;
            }
            for (int a = 0; a < 4; ++a) {
                Allpass& ap = allpass_[static_cast<size_t>(a)];
                float& x = wet[a / 2];
                const float b = ap.buf[static_cast<size_t>(ap.pos)];
                ap.buf[static_cast<size_t>(ap.pos)] = x + b * 0.5f;
                x = b - x;
                ap.pos = (ap.pos + 1) % static_cast<int>(ap.buf.size());
            }
            outL += wet[0] * verbLevel * 0.5f;
            outR += wet[1] * verbLevel * 0.5f;
            peak = std::max(peak, std::max(std::fabs(wet[0]), std::fabs(wet[1])));
        }
        left[i] = outL;
        right[i] = outR;
    }
    tail_ = std::max(peak, tail_ * 0.5f);
}

}  // namespace tb
