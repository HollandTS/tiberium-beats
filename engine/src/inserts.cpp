// Tiberium Beats - effects on a whole track (inserts), ported from Riffinery's track effects.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/inserts.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tb {

namespace {
const int kCombLen[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
const int kApLen[4] = {556, 441, 341, 225};

enum Shape { Warm = 0, Soft, Hard, Fuzz, Tape };

inline float shapeRaw(int kind, float g, float x) {
    switch (kind) {
        case Warm: return std::tanh(g * (x + 0.08f)) - std::tanh(g * 0.08f);
        case Soft: return std::tanh(g * x);
        case Hard: { const float y = g * x; return (y >= 0 ? 1.0f : -1.0f) * (1.0f - std::exp(-std::fabs(y))); }
        case Fuzz: return x > 0 ? 1.0f - std::exp(-g * x) : -0.75f * (1.0f - std::exp(g * 1.6f * x));
        case Tape: return std::tanh(g * x) * (1.0f - 0.06f * x * x);
        default: return x;
    }
}
// The curve's peak over -1..1, so the shaper output stays within -1..1 like Riffinery's normalized curves.
float shapePeak(int kind, float g) {
    float pk = 0;
    for (int i = 0; i <= 64; ++i) pk = std::max(pk, std::fabs(shapeRaw(kind, g, -1.0f + i / 32.0f)));
    return pk > 1e-6f ? 1.0f / pk : 1.0f;
}
inline float shape(int kind, float g, float norm, float x) { return shapeRaw(kind, g, clampf(x, -1.0f, 1.0f)) * norm; }
inline float dbToLin(float db) { return std::pow(10.0f, db * 0.05f); }
inline void mixGains(float m, float& dry, float& wet) {
    const float a = clampf(m, 0.0f, 1.0f) * 1.5707963f;
    dry = std::cos(a);
    wet = std::sin(a);
}
}  // namespace

void insertDefaults(InsertType t, float* p) {
    std::fill(p, p + kInsertParams, 0.0f);
    switch (t) {
        case InsertType::EQ: p[0] = 20; p[1] = 0; p[2] = 1000; p[3] = 0; p[4] = 1; p[5] = 0; p[6] = 20000; break;
        case InsertType::Comp: p[0] = -18; p[1] = 4; p[2] = 10; p[3] = 150; p[4] = 6; p[5] = 4; p[6] = 1; break;
        case InsertType::Amp: p[0] = 1; p[1] = 0.5f; p[5] = 0; p[6] = 0; break;
        case InsertType::Drive: p[0] = 0; p[1] = 0.4f; p[2] = 6000; p[3] = 0; p[4] = 1; break;
        case InsertType::Chorus: p[0] = 0; p[1] = 0.8f; p[2] = 0.5f; p[3] = 0; p[4] = 0.5f; break;
        case InsertType::Phaser: p[0] = 0.4f; p[1] = 0.7f; p[2] = 4; p[3] = 0.4f; p[4] = 800; p[5] = 0.5f; break;
        case InsertType::Trem: p[0] = 0; p[1] = 2; p[2] = 0; p[3] = 0.6f; break;
        case InsertType::Delay: p[0] = 3; p[1] = 0; p[2] = 0.4f; p[3] = 5000; p[4] = 150; p[5] = 0.3f; break;
        case InsertType::Reverb: p[0] = 2; p[1] = 0.5f; p[2] = 20; p[3] = 180; p[4] = 0.25f; break;
        case InsertType::Filter: p[0] = 0; p[1] = 0; p[2] = 2000; p[3] = 1; p[4] = 0; p[5] = 4; break;
        case InsertType::LoFi: p[0] = 6; p[1] = 4000; p[2] = 150; p[3] = 1; break;
        case InsertType::Util: p[0] = 0; p[1] = 1; p[2] = 0; p[3] = 0; break;
        default: break;
    }
}

InsertFx::InsertFx(InsertType type, float sampleRate) : type_(type), sr_(sampleRate) {
    const float scale = sampleRate / 44100.0f;
    switch (type) {
        case InsertType::Chorus:
            dl_.assign(static_cast<size_t>(0.12f * sampleRate) + 8, 0.0f);
            dr_.assign(dl_.size(), 0.0f);
            break;
        case InsertType::Delay:
            dl_.assign(static_cast<size_t>(4.0f * sampleRate) + 8, 0.0f);
            dr_.assign(dl_.size(), 0.0f);
            delaySm_ = 0.25f * sampleRate;
            break;
        case InsertType::Reverb:
            dl_.assign(static_cast<size_t>(0.21f * sampleRate) + 8, 0.0f);   // pre-delay
            for (int i = 0; i < 16; ++i)
                combs_[static_cast<size_t>(i)].buf.assign(static_cast<size_t>((kCombLen[i % 8] + (i >= 8 ? 23 : 0)) * scale) + 1, 0.0f);
            for (int i = 0; i < 8; ++i)
                ap_[static_cast<size_t>(i)].buf.assign(static_cast<size_t>((kApLen[i % 4] + (i >= 4 ? 23 : 0)) * scale) + 1, 0.0f);
            break;
        default: break;
    }
}

float InsertFx::lfoValue(double ph, int shp) const {
    const double f = ph - std::floor(ph);
    switch (shp) {
        case 1: return static_cast<float>(f < 0.5 ? 1.0 - 4.0 * f : -3.0 + 4.0 * f);   // triangle, starts at 1
        case 2: return f < 0.5 ? 1.0f : -1.0f;                                         // square
        default: return static_cast<float>(std::cos(6.283185307179586 * f));           // smooth
    }
}

void InsertFx::update(const InsertSlot& s, float tempo) {
    (void)tempo;
    if (!first_ && std::memcmp(key_, s.p, sizeof(key_)) == 0) return;
    first_ = false;
    std::memcpy(key_, s.p, sizeof(key_));
    const float* p = s.p;
    auto both = [&](int i, auto&& fn) { fn(bq_[i][0]); fn(bq_[i][1]); };
    switch (type_) {
        case InsertType::EQ:
            both(0, [&](Biquad& b) { b.setHighpass(sr_, std::max(10.0f, p[0]), 0.71f); });
            both(1, [&](Biquad& b) { b.setLowShelf(sr_, 100.0f, clampf(p[1], -15.0f, 15.0f)); });
            both(2, [&](Biquad& b) { b.setPeaking(sr_, clampf(p[2], 100.0f, 10000.0f), clampf(p[4], 0.3f, 6.0f), clampf(p[3], -15.0f, 15.0f)); });
            both(3, [&](Biquad& b) { b.setHighShelf(sr_, 8000.0f, 0.71f, clampf(p[5], -15.0f, 15.0f)); });
            both(4, [&](Biquad& b) { b.setLowpass(sr_, std::min(sr_ * 0.49f, clampf(p[6], 500.0f, 20000.0f)), 0.71f); });
            break;
        case InsertType::Amp: {
            char_ = static_cast<int>(p[0] + 0.5f);
            const float g = clampf(p[1], 0.0f, 1.0f);
            float hp = 90, mid = 20, smooth = 9000, post = -4 - 4 * g;
            shape1_ = Warm; shaperG1_ = 2 + 14 * g; shape2_ = -1;
            if (char_ == 0) { hp = 80; shaperG1_ = 1 + 3 * g; smooth = 11000; post = -1; }
            else if (char_ == 2) { hp = 100; shaperG1_ = 3 + 10 * g; mid = 250; shape2_ = Soft; shaperG2_ = 2 + 10 * g; smooth = 8000; post = -8 - 4 * g; }
            else if (char_ == 3) { hp = 140; shape1_ = Hard; shaperG1_ = 4 + 20 * g; mid = 420; shape2_ = Soft; shaperG2_ = 3 + 14 * g; smooth = 7000; post = -10 - 4 * g; }
            shaperN1_ = shapePeak(shape1_, shaperG1_);
            if (shape2_ >= 0) shaperN2_ = shapePeak(shape2_, shaperG2_);
            both(0, [&](Biquad& b) { b.setHighpass(sr_, hp, 0.7f); });
            both(1, [&](Biquad& b) { b.setHighpass(sr_, mid, 0.6f); });
            both(2, [&](Biquad& b) { b.setLowpass(sr_, smooth, 0.5f); });
            both(3, [&](Biquad& b) { b.setLowShelf(sr_, 120.0f, clampf(p[2], -12.0f, 12.0f)); });
            both(4, [&](Biquad& b) { b.setPeaking(sr_, 700.0f, 0.8f, clampf(p[3], -12.0f, 12.0f)); });
            both(5, [&](Biquad& b) { b.setHighShelf(sr_, 2800.0f, 0.71f, clampf(p[4], -12.0f, 12.0f)); });
            const int cab = static_cast<int>(p[5] + 0.5f);
            static const float T[3][5] = {{85, 2, 2500, 3, 5600}, {70, 4, 1700, 2.5f, 4300}, {380, 0, 1500, 5, 3400}};
            bqCount_ = cab >= 3 ? 6 : 11;
            if (cab < 3) {
                const float* t = T[cab];
                both(6, [&](Biquad& b) { b.setHighpass(sr_, t[0], 0.7f); });
                both(7, [&](Biquad& b) { b.setPeaking(sr_, 110.0f, 1.2f, t[1]); });
                both(8, [&](Biquad& b) { b.setPeaking(sr_, t[2], 1.4f, t[3]); });
                both(9, [&](Biquad& b) { b.setLowpass(sr_, t[4], 0.7f); });
                both(10, [&](Biquad& b) { b.setLowpass(sr_, t[4], 0.7f); });
            }
            level_ = dbToLin(post + clampf(p[6], -24.0f, 12.0f));
            break;
        }
        case InsertType::Drive: {
            const int mode = static_cast<int>(p[0] + 0.5f);
            const float d = clampf(p[1], 0.0f, 1.0f);
            if (mode == 1) { shape1_ = Hard; shaperG1_ = 1 + 60 * d; }
            else if (mode == 2) { shape1_ = Fuzz; shaperG1_ = 4 + 80 * d; }
            else if (mode == 3) { shape1_ = Tape; shaperG1_ = 0.6f + 3 * d; }
            else { shape1_ = Warm; shaperG1_ = 1 + 24 * d; }
            shaperN1_ = shapePeak(shape1_, shaperG1_);
            both(0, [&](Biquad& b) { b.setHighpass(sr_, 60.0f, 0.7f); });
            both(1, [&](Biquad& b) { b.setLowpass(sr_, clampf(p[2], 500.0f, 16000.0f), 0.7f); });
            level_ = dbToLin(clampf(p[3], -24.0f, 12.0f) - (mode == 3 ? 1.0f : 3.0f + 6.0f * d));
            break;
        }
        case InsertType::Delay:
            both(0, [&](Biquad& b) { b.setHighpass(sr_, clampf(p[4], 20.0f, 1000.0f), 0.5f); });
            both(1, [&](Biquad& b) { b.setLowpass(sr_, clampf(p[3], 500.0f, 16000.0f), 0.5f); });
            break;
        case InsertType::Reverb: {
            const float size = clampf(p[0], 0.3f, 8.0f);
            const float avg = static_cast<float>(combs_[3].buf.size());
            combFb_ = std::pow(10.0f, -3.0f * avg / (sr_ * size));
            damp_ = 0.05f + 0.85f * (1.0f - clampf(p[1], 0.0f, 1.0f));
            both(0, [&](Biquad& b) { b.setHighpass(sr_, clampf(p[3], 20.0f, 1000.0f), 0.6f); });
            break;
        }
        case InsertType::LoFi:
            both(0, [&](Biquad& b) { b.setHighpass(sr_, clampf(p[2], 20.0f, 1000.0f), 0.7f); });
            both(1, [&](Biquad& b) { b.setLowpass(sr_, std::min(sr_ * 0.49f, clampf(p[1], 500.0f, 16000.0f)), 0.7f); });
            break;
        case InsertType::Phaser:
            stages_ = std::clamp(static_cast<int>(p[2] + 0.5f), 2, 12);
            break;
        default: break;
    }
}

void InsertFx::process(const InsertSlot& s, double ph0, double inc, float tempo, float* L, float* R, int n) {
    if (!s.enabled || s.type != type_) return;
    update(s, tempo);
    const float* p = s.p;
    const double stepSec = 15.0 / std::max(1.0f, tempo);
    const bool playing = inc > 0.0;
    switch (type_) {
        case InsertType::EQ:
            for (int i = 0; i < n; ++i) {
                float l = L[i], r = R[i];
                const bool cut = p[0] > 20.5f, top = p[6] < 19999.0f;
                if (cut) { l = bq_[0][0].process(l); r = bq_[0][1].process(r); }
                l = bq_[3][0].process(bq_[2][0].process(bq_[1][0].process(l)));
                r = bq_[3][1].process(bq_[2][1].process(bq_[1][1].process(r)));
                if (top) { l = bq_[4][0].process(l); r = bq_[4][1].process(r); }
                L[i] = l; R[i] = r;
            }
            break;
        case InsertType::Comp: {
            const float thr = clampf(p[0], -60.0f, 0.0f), ratio = clampf(p[1], 1.0f, 20.0f), knee = clampf(p[4], 0.0f, 30.0f);
            const float att = std::exp(-1.0f / (clampf(p[2], 0.1f, 100.0f) * 0.001f * sr_));
            const float rel = std::exp(-1.0f / (clampf(p[3], 10.0f, 1000.0f) * 0.001f * sr_));
            const float makeup = clampf(p[5], 0.0f, 24.0f);
            float dry, wet;
            mixGains(p[6], dry, wet);
            float maxRed = 0;
            for (int i = 0; i < n; ++i) {
                const float x = std::max(std::fabs(L[i]), std::fabs(R[i]));
                const float xdb = 20.0f * std::log10(x + 1e-9f);
                const float over = xdb - thr;
                float gr = 0;
                if (knee > 0 && std::fabs(over) < knee * 0.5f) gr = (1.0f / ratio - 1.0f) * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
                else if (over > 0) gr = (1.0f / ratio - 1.0f) * over;
                envDb_ = gr < envDb_ ? att * envDb_ + (1 - att) * gr : rel * envDb_ + (1 - rel) * gr;
                if (envDb_ > 0) envDb_ = 0;
                const float g = dbToLin(envDb_ + makeup) * wet;
                maxRed = std::max(maxRed, -envDb_);
                L[i] = L[i] * (dry + g);
                R[i] = R[i] * (dry + g);
            }
            reduction_ = maxRed;
            break;
        }
        case InsertType::Amp:
            for (int i = 0; i < n; ++i) {
                for (int c = 0; c < 2; ++c) {
                    float x = c == 0 ? L[i] : R[i];
                    x = bq_[0][c].process(x);
                    x = shape(shape1_, shaperG1_, shaperN1_, x);
                    x = bq_[1][c].process(x);
                    if (shape2_ >= 0) x = shape(shape2_, shaperG2_, shaperN2_, x);
                    x = bq_[2][c].process(x);
                    x = bq_[5][c].process(bq_[4][c].process(bq_[3][c].process(x)));
                    for (int k = 6; k < bqCount_; ++k) x = bq_[k][c].process(x);
                    x *= level_;
                    (c == 0 ? L[i] : R[i]) = x;
                }
            }
            break;
        case InsertType::Drive: {
            float dry, wet;
            mixGains(p[4], dry, wet);
            for (int i = 0; i < n; ++i) {
                const float l = bq_[1][0].process(shape(shape1_, shaperG1_, shaperN1_, bq_[0][0].process(L[i]))) * level_;
                const float r = bq_[1][1].process(shape(shape1_, shaperG1_, shaperN1_, bq_[0][1].process(R[i]))) * level_;
                L[i] = L[i] * dry + l * wet;
                R[i] = R[i] * dry + r * wet;
            }
            break;
        }
        case InsertType::Chorus: {
            const int mode = static_cast<int>(p[0] + 0.5f);
            static const float M[3][2] = {{0.018f, 0.006f}, {0.0035f, 0.0025f}, {0.006f, 0.004f}};
            const float* m = M[std::clamp(mode, 0, 2)];
            const float depth = clampf(p[2], 0.0f, 1.0f);
            const float fb = mode == 1 ? clampf(p[3], 0.0f, 0.9f) : clampf(p[3], 0.0f, 0.9f) * 0.5f;
            float dry, wet;
            mixGains(mode == 2 ? 1.0f : p[4], dry, wet);
            const double step = clampf(p[1], 0.05f, 8.0f) / sr_;
            const int len = static_cast<int>(dl_.size());
            for (int i = 0; i < n; ++i) {
                lfoPhase_ += step;
                if (lfoPhase_ >= 1.0) lfoPhase_ -= 1.0;
                const float lfo = static_cast<float>(std::cos(6.283185307179586 * lfoPhase_));
                const float dsL = (m[0] + depth * m[1] * lfo) * sr_, dsR = (m[0] - depth * m[1] * lfo) * sr_;
                auto read = [&](const std::vector<float>& b, float d) {
                    const float rp = static_cast<float>(pos_) - d;
                    const float fl = std::floor(rp);
                    const int i0 = (static_cast<int>(fl) % len + len) % len;
                    const float fr = rp - fl;
                    return b[static_cast<size_t>(i0)] + (b[static_cast<size_t>((i0 + 1) % len)] - b[static_cast<size_t>(i0)]) * fr;
                };
                const float yl = read(dl_, dsL), yr = read(dr_, dsR);
                dl_[static_cast<size_t>(pos_)] = L[i] + yl * fb;
                dr_[static_cast<size_t>(pos_)] = R[i] + yr * fb;
                pos_ = (pos_ + 1) % len;
                L[i] = L[i] * dry + yl * wet;
                R[i] = R[i] * dry + yr * wet;
            }
            break;
        }
        case InsertType::Phaser: {
            const float depth = clampf(p[1], 0.0f, 1.0f), fb = clampf(p[3], 0.0f, 0.85f), center = clampf(p[4], 200.0f, 3000.0f);
            float dry, wet;
            mixGains(p[5], dry, wet);
            const double step = clampf(p[0], 0.05f, 6.0f) / sr_;
            for (int i = 0; i < n; ++i) {
                lfoPhase_ += step;
                if (lfoPhase_ >= 1.0) lfoPhase_ -= 1.0;
                if (filterTick_-- <= 0) {
                    filterTick_ = 16;
                    const float lfo = static_cast<float>(std::cos(6.283185307179586 * lfoPhase_));
                    const float f = std::max(30.0f, center + center * 0.85f * depth * lfo);
                    for (int k = 0; k < stages_; ++k) { bq_[k][0].setAllpass(sr_, f, 0.6f); bq_[k][1].setAllpass(sr_, f, 0.6f); }
                }
                float yl = L[i] + fbL_ * fb, yr = R[i] + fbR_ * fb;
                for (int k = 0; k < stages_; ++k) { yl = bq_[k][0].process(yl); yr = bq_[k][1].process(yr); }
                fbL_ = yl; fbR_ = yr;
                L[i] = L[i] * dry + yl * wet;
                R[i] = R[i] * dry + yr * wet;
            }
            break;
        }
        case InsertType::Trem: {
            const bool pan = p[0] > 0.5f;
            const double rate = std::clamp(static_cast<double>(p[1]), 0.5, 32.0);   // steps per cycle
            const int shp = static_cast<int>(p[2] + 0.5f);
            const float depth = clampf(p[3], 0.0f, 1.0f);
            for (int i = 0; i < n; ++i) {
                double ph;
                if (playing) ph = (ph0 + i * inc) / rate;
                else { lfoPhase_ += 1.0 / (rate * stepSec * sr_); ph = lfoPhase_; }
                if (playing) lfoPhase_ = ph - std::floor(ph);
                const float lfo = lfoValue(ph, shp);
                if (pan) {
                    const float pv = depth * lfo;
                    L[i] *= std::min(1.0f, 1.0f - pv);
                    R[i] *= std::min(1.0f, 1.0f + pv);
                } else {
                    const float g = 1.0f - depth * 0.5f + depth * 0.5f * lfo;
                    L[i] *= g;
                    R[i] *= g;
                }
            }
            break;
        }
        case InsertType::Delay: {
            const int mode = static_cast<int>(p[1] + 0.5f);
            const float fb = clampf(p[2], 0.0f, 0.95f);
            float dry, wet;
            mixGains(p[5], dry, wet);
            const int len = static_cast<int>(dl_.size());
            const float target = std::min(3.9f, static_cast<float>(clampf(p[0], 0.5f, 32.0f) * stepSec)) * sr_;
            const float k = std::exp(-1.0f / (0.03f * sr_));
            for (int i = 0; i < n; ++i) {
                delaySm_ = target + k * (delaySm_ - target);
                const float rp = static_cast<float>(pos_) - delaySm_;
                const float fl = std::floor(rp);
                const int i0 = (static_cast<int>(fl) % len + len) % len;
                const int i1 = (i0 + 1) % len;
                const float fr = rp - fl;
                const float rl = dl_[static_cast<size_t>(i0)] + (dl_[static_cast<size_t>(i1)] - dl_[static_cast<size_t>(i0)]) * fr;
                const float rr = dr_[static_cast<size_t>(i0)] + (dr_[static_cast<size_t>(i1)] - dr_[static_cast<size_t>(i0)]) * fr;
                const float fL = bq_[1][0].process(bq_[0][0].process(rl)) * fb;
                const float fR = bq_[1][1].process(bq_[0][1].process(rr)) * fb;
                const float inM = 0.5f * (L[i] + R[i]);
                float outL, outR;
                if (mode == 1) {
                    dl_[static_cast<size_t>(pos_)] = L[i] + fL;
                    dr_[static_cast<size_t>(pos_)] = R[i] + fR;
                    outL = rl; outR = rr;
                } else if (mode == 2) {
                    dl_[static_cast<size_t>(pos_)] = inM + fL;
                    dr_[static_cast<size_t>(pos_)] = 0;
                    outL = outR = rl;
                } else {
                    dl_[static_cast<size_t>(pos_)] = inM + fR;
                    dr_[static_cast<size_t>(pos_)] = fL;
                    outL = rl; outR = rr;
                }
                pos_ = (pos_ + 1) % len;
                L[i] = L[i] * dry + outL * wet;
                R[i] = R[i] * dry + outR * wet;
            }
            break;
        }
        case InsertType::Reverb: {
            float dry, wet;
            mixGains(p[4], dry, wet);
            const int len = static_cast<int>(dl_.size());
            const int pre = std::clamp(static_cast<int>(clampf(p[2], 0.0f, 200.0f) * 0.001f * sr_), 0, len - 2);
            for (int i = 0; i < n; ++i) {
                dl_[static_cast<size_t>(pos_)] = bq_[0][0].process(0.5f * (L[i] + R[i]));
                const float in = dl_[static_cast<size_t>(((pos_ - pre) % len + len) % len)] * 0.02f;
                pos_ = (pos_ + 1) % len;
                float out[2] = {0, 0};
                for (int c = 0; c < 16; ++c) {
                    Comb& cb = combs_[static_cast<size_t>(c)];
                    const float y = cb.buf[static_cast<size_t>(cb.pos)];
                    cb.store = y * (1.0f - damp_) + cb.store * damp_;
                    cb.buf[static_cast<size_t>(cb.pos)] = in + cb.store * combFb_;
                    cb.pos = (cb.pos + 1) % static_cast<int>(cb.buf.size());
                    out[c / 8] += y;
                }
                for (int a = 0; a < 8; ++a) {
                    Allpass& ap = ap_[static_cast<size_t>(a)];
                    float& x = out[a / 4];
                    const float b = ap.buf[static_cast<size_t>(ap.pos)];
                    ap.buf[static_cast<size_t>(ap.pos)] = x + b * 0.5f;
                    x = b - x;
                    ap.pos = (ap.pos + 1) % static_cast<int>(ap.buf.size());
                }
                L[i] = L[i] * dry + out[0] * wet;
                R[i] = R[i] * dry + out[1] * wet;
            }
            break;
        }
        case InsertType::Filter: {
            const int ft = static_cast<int>(p[0] + 0.5f);
            const bool steep = p[1] > 0.5f;
            const float freq = clampf(p[2], 20.0f, 20000.0f), res = clampf(p[3], 0.3f, 20.0f), depth = clampf(p[4], 0.0f, 1.0f);
            const double rate = std::clamp(static_cast<double>(p[5]), 0.5, 32.0);
            for (int i = 0; i < n; ++i) {
                if (filterTick_-- <= 0) {
                    filterTick_ = 16;
                    double ph;
                    if (playing) { ph = (ph0 + i * inc) / rate; lfoPhase_ = ph - std::floor(ph); }
                    else { lfoPhase_ += 16.0 / (rate * stepSec * sr_); ph = lfoPhase_; }
                    const float f = std::min(sr_ * 0.45f, freq * std::pow(2.0f, 2.0f * depth * lfoValue(ph, 0)));
                    for (int k = 0; k < 2; ++k)
                        for (int c = 0; c < 2; ++c) {
                            Biquad& b = bq_[k][c];
                            if (ft == 1) b.setHighpass(sr_, f, res); else if (ft == 2) b.setBandpass(sr_, f, res);
                            else if (ft == 3) b.setNotch(sr_, f, res); else b.setLowpass(sr_, f, res);
                        }
                }
                float l = bq_[0][0].process(L[i]), r = bq_[0][1].process(R[i]);
                if (steep) { l = bq_[1][0].process(l); r = bq_[1][1].process(r); }
                L[i] = l; R[i] = r;
            }
            break;
        }
        case InsertType::LoFi: {
            float dry, wet;
            mixGains(p[3], dry, wet);
            const float q = std::pow(2.0f, clampf(p[0], 2.0f, 12.0f) - 1.0f);
            for (int i = 0; i < n; ++i) {
                const float l = bq_[1][0].process(std::round(clampf(bq_[0][0].process(L[i]), -1.0f, 1.0f) * q) / q);
                const float r = bq_[1][1].process(std::round(clampf(bq_[0][1].process(R[i]), -1.0f, 1.0f) * q) / q);
                L[i] = L[i] * dry + l * wet;
                R[i] = R[i] * dry + r * wet;
            }
            break;
        }
        case InsertType::Util: {
            const float w = p[2] > 0.5f ? 0.0f : clampf(p[1], 0.0f, 2.0f);
            const float a = (1 + w) * 0.5f, b = (1 - w) * 0.5f;
            const float g = dbToLin(clampf(p[0], -24.0f, 24.0f)) * (p[3] > 0.5f ? -1.0f : 1.0f);
            for (int i = 0; i < n; ++i) {
                const float l = L[i], r = R[i];
                L[i] = (a * l + b * r) * g;
                R[i] = (b * l + a * r) * g;
            }
            break;
        }
        default: break;
    }
}

}  // namespace tb
