// Tiberium Beats - the sound designer synth.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/synth.h"

#include <algorithm>
#include <cmath>

namespace tb {
namespace {

using K = ParamKind;
// Order must match enum SynthParam. New knobs are only ever added at the end
// of a group's saved data via the id, never by reordering saved indexes.
const ParamInfo kParams[kNumSynthParams] = {
    {"a_on", "Osc A", 0, 1, 1, 1, K::Toggle, false},
    {"a_table", "Table", 0, kNumBuiltinTables - 1, 0, 1, K::Choice, false},
    {"a_pos", "Position", 0, 1, 2.0f / 3.0f, 1, K::Continuous, true},
    {"a_oct", "Octave", -3, 3, 0, 1, K::Integer, true},
    {"a_semi", "Semitones", -12, 12, 0, 1, K::Integer, true},
    {"a_fine", "Fine", -100, 100, 0, 1, K::Continuous, true},
    {"a_level", "Level", 0, 1, 0.8f, 1, K::Continuous, true},
    {"a_pan", "Pan", -1, 1, 0, 1, K::Continuous, true},
    {"a_unison", "Unison", 1, kMaxUnison, 1, 1, K::Integer, false},
    {"a_detune", "Detune", 0, 1, 0.2f, 1, K::Continuous, true},
    {"a_width", "Width", 0, 1, 0.6f, 1, K::Continuous, true},
    {"b_on", "Osc B", 0, 1, 0, 1, K::Toggle, false},
    {"b_table", "Table", 0, kNumBuiltinTables - 1, 0, 1, K::Choice, false},
    {"b_pos", "Position", 0, 1, 1.0f / 3.0f, 1, K::Continuous, true},
    {"b_oct", "Octave", -3, 3, 0, 1, K::Integer, true},
    {"b_semi", "Semitones", -12, 12, 0, 1, K::Integer, true},
    {"b_fine", "Fine", -100, 100, 0, 1, K::Continuous, true},
    {"b_level", "Level", 0, 1, 0.8f, 1, K::Continuous, true},
    {"b_pan", "Pan", -1, 1, 0, 1, K::Continuous, true},
    {"b_unison", "Unison", 1, kMaxUnison, 1, 1, K::Integer, false},
    {"b_detune", "Detune", 0, 1, 0.2f, 1, K::Continuous, true},
    {"b_width", "Width", 0, 1, 0.6f, 1, K::Continuous, true},
    {"fm", "FM from B", 0, 1, 0, 1, K::Continuous, true},
    {"sub_level", "Sub", 0, 1, 0, 1, K::Continuous, true},
    {"sub_oct", "Sub octave", 1, 2, 1, 1, K::Choice, false},
    {"sub_shape", "Sub shape", 0, 1, 0, 1, K::Choice, false},
    {"noise_level", "Noise", 0, 1, 0, 1, K::Continuous, true},
    {"noise_tone", "Noise tone", 0, 1, 0.5f, 1, K::Continuous, true},
    {"filt_on", "Filter", 0, 1, 1, 1, K::Toggle, false},
    {"filt_type", "Type", 0, 6, 1, 1, K::Choice, false},
    {"cutoff", "Cutoff", 0, 1, 0.75f, 1, K::Continuous, true},
    {"reso", "Resonance", 0, 1, 0.15f, 1, K::Continuous, true},
    {"drive", "Drive", 0, 1, 0, 1, K::Continuous, true},
    {"keytrack", "Key follow", 0, 1, 0.3f, 1, K::Continuous, false},
    {"filt_env", "Env amount", -1, 1, 0, 1, K::Continuous, true},
    {"e1_a", "Attack", 0, 10, 0.005f, 3, K::Continuous, false},
    {"e1_d", "Decay", 0, 10, 0.3f, 3, K::Continuous, false},
    {"e1_s", "Sustain", 0, 1, 0.8f, 1, K::Continuous, false},
    {"e1_r", "Release", 0, 10, 0.25f, 3, K::Continuous, false},
    {"e2_a", "Attack", 0, 10, 0.005f, 3, K::Continuous, false},
    {"e2_d", "Decay", 0, 10, 0.4f, 3, K::Continuous, false},
    {"e2_s", "Sustain", 0, 1, 0.3f, 1, K::Continuous, false},
    {"e2_r", "Release", 0, 10, 0.3f, 3, K::Continuous, false},
    {"e3_a", "Attack", 0, 10, 0.005f, 3, K::Continuous, false},
    {"e3_d", "Decay", 0, 10, 0.4f, 3, K::Continuous, false},
    {"e3_s", "Sustain", 0, 1, 0.3f, 1, K::Continuous, false},
    {"e3_r", "Release", 0, 10, 0.3f, 3, K::Continuous, false},
    {"l1_shape", "Shape", 0, 5, 0, 1, K::Choice, false},
    {"l1_rate", "Rate", 0, 1, 0.4f, 1, K::Continuous, false},
    {"l1_sync", "Sync", 0, 1, 1, 1, K::Toggle, false},
    {"l1_retrig", "Restart", 0, 1, 0, 1, K::Toggle, false},
    {"l2_shape", "Shape", 0, 5, 0, 1, K::Choice, false},
    {"l2_rate", "Rate", 0, 1, 0.4f, 1, K::Continuous, false},
    {"l2_sync", "Sync", 0, 1, 1, 1, K::Toggle, false},
    {"l2_retrig", "Restart", 0, 1, 0, 1, K::Toggle, false},
    {"l3_shape", "Shape", 0, 5, 0, 1, K::Choice, false},
    {"l3_rate", "Rate", 0, 1, 0.4f, 1, K::Continuous, false},
    {"l3_sync", "Sync", 0, 1, 1, 1, K::Toggle, false},
    {"l3_retrig", "Restart", 0, 1, 0, 1, K::Toggle, false},
    {"l4_shape", "Shape", 0, 5, 0, 1, K::Choice, false},
    {"l4_rate", "Rate", 0, 1, 0.4f, 1, K::Continuous, false},
    {"l4_sync", "Sync", 0, 1, 1, 1, K::Toggle, false},
    {"l4_retrig", "Restart", 0, 1, 0, 1, K::Toggle, false},
    {"voices", "Voices", 1, kMaxVoices, 8, 1, K::Integer, false},
    {"mode", "Play mode", 0, 2, 0, 1, K::Choice, false},
    {"glide", "Glide", 0, 2, 0, 2, K::Continuous, false},
    {"vel_amp", "Velocity", 0, 1, 0.5f, 1, K::Continuous, false},
    {"volume", "Volume", -24, 6, -6, 1, K::Continuous, true},
    {"macro1", "Macro 1", 0, 1, 0, 1, K::Continuous, false},
    {"macro2", "Macro 2", 0, 1, 0, 1, K::Continuous, false},
    {"macro3", "Macro 3", 0, 1, 0, 1, K::Continuous, false},
    {"macro4", "Macro 4", 0, 1, 0, 1, K::Continuous, false},
};

// LFO tempo divisions, in beats per cycle.
const double kDivBeats[11] = {16, 8, 4, 2, 1, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};

inline double noteHz(double semis) { return 440.0 * std::exp2((semis - 69.0) / 12.0); }

}  // namespace

const ParamInfo& paramInfo(int p) { return kParams[std::clamp(p, 0, kNumSynthParams - 1)]; }

float paramToNorm(int p, float value) {
    const ParamInfo& i = paramInfo(p);
    if (i.max <= i.min) return 0;
    float n = clampf((value - i.min) / (i.max - i.min), 0, 1);
    return i.skew == 1.0f ? n : std::pow(n, 1.0f / i.skew);
}

float paramFromNorm(int p, float norm) {
    const ParamInfo& i = paramInfo(p);
    float n = clampf(norm, 0, 1);
    if (i.skew != 1.0f) n = std::pow(n, i.skew);
    return i.min + (i.max - i.min) * n;
}

const char* modSourceName(ModSource s) {
    static const char* names[] = {"None", "Envelope 2", "Envelope 3", "LFO 1", "LFO 2", "LFO 3",
                                  "LFO 4", "Velocity", "Note", "Macro 1", "Macro 2", "Macro 3",
                                  "Macro 4", "Mod wheel", "Random"};
    int i = static_cast<int>(s);
    return (i >= 0 && i < static_cast<int>(ModSource::Count)) ? names[i] : "None";
}

// ------------------------------------------------------------------ patch

SynthPatch::SynthPatch() {
    for (int p = 0; p < kNumSynthParams; ++p) v[p] = kParams[p].def;
}

std::vector<float> SynthPatch::encode() const {
    std::vector<float> out;
    out.reserve(4 + kNumSynthParams + kModSlots * 3);
    out.push_back(1.0f);
    out.push_back(static_cast<float>(kNumSynthParams));
    for (float x : v) out.push_back(x);
    out.push_back(static_cast<float>(kModSlots));
    for (const ModSlot& m : mods) {
        out.push_back(static_cast<float>(m.source));
        out.push_back(static_cast<float>(m.dest));
        out.push_back(m.amount);
    }
    return out;
}

bool SynthPatch::decode(const float* d, int count, SynthPatch& out) {
    if (!d || count < 3) return false;
    for (int i = 0; i < count; ++i)
        if (!std::isfinite(d[i])) return false;
    if (static_cast<int>(d[0]) != 1) return false;
    int n = static_cast<int>(d[1]);
    if (n < 0 || 2 + n + 1 > count) return false;
    SynthPatch p;
    p.name = out.name;
    for (int i = 0; i < n && i < kNumSynthParams; ++i)
        p.v[i] = std::clamp(d[2 + i], kParams[i].min, kParams[i].max);
    int pos = 2 + n;
    int slots = static_cast<int>(d[pos++]);
    if (slots < 0 || pos + slots * 3 > count) return false;
    for (int s = 0; s < slots && s < kModSlots; ++s) {
        int src = static_cast<int>(d[pos + s * 3]);
        int dst = static_cast<int>(d[pos + s * 3 + 1]);
        ModSlot m;
        if (src > 0 && src < static_cast<int>(ModSource::Count) && dst >= 0 &&
            dst < kNumSynthParams && kParams[dst].modulatable) {
            m.source = static_cast<ModSource>(src);
            m.dest = dst;
            m.amount = std::clamp(d[pos + s * 3 + 2], -1.0f, 1.0f);
        }
        p.mods[s] = m;
    }
    out = p;
    return true;
}

// ------------------------------------------------------------------ factory sounds

namespace {
void mod(SynthPatch& p, int slot, ModSource s, int dest, float amt) {
    p.mods[slot].source = s;
    p.mods[slot].dest = dest;
    p.mods[slot].amount = amt;
}
// Sync rate index i of the 11 divisions as a 0..1 knob value.
float div(int i) { return i / 10.0f; }
}  // namespace

std::vector<SynthPatch> factoryPatches() {
    std::vector<SynthPatch> out;
    {
        SynthPatch p; p.name = "Init"; out.push_back(p);
    }
    {
        SynthPatch p; p.name = "Tiberium Pad";
        p[kATable] = 2; p[kAPos] = 0.4f; p[kAUnison] = 6; p[kADetune] = 0.35f; p[kAWidth] = 0.9f;
        p[kBOn] = 1; p[kBTable] = 3; p[kBPos] = 0.2f; p[kBLevel] = 0.45f; p[kBUnison] = 4;
        p[kBDetune] = 0.25f; p[kBWidth] = 0.8f;
        p[kFiltType] = 1; p[kCutoff] = 0.58f; p[kReso] = 0.2f;
        p[kE1A] = 0.8f; p[kE1D] = 1.0f; p[kE1S] = 0.85f; p[kE1R] = 2.0f;
        p[kL1Rate] = div(2); p[kL2Shape] = 1; p[kL2Rate] = div(1);
        p[kVolume] = -9;
        mod(p, 0, ModSource::Lfo1, kAPos, 0.3f);
        mod(p, 1, ModSource::Lfo2, kCutoff, 0.1f);
        mod(p, 2, ModSource::Macro1, kCutoff, 0.35f);
        mod(p, 3, ModSource::Macro2, kADetune, 0.5f);
        out.push_back(p);
    }
    {
        SynthPatch p; p.name = "Nod Bass";
        p[kAUnison] = 2; p[kADetune] = 0.08f; p[kAWidth] = 0.2f;
        p[kSubLevel] = 0.6f; p[kSubShape] = 1;
        p[kFiltType] = 6; p[kCutoff] = 0.33f; p[kReso] = 0.35f; p[kDrive] = 0.4f; p[kFiltEnv] = 0.45f;
        p[kE1A] = 0.002f; p[kE1D] = 0.4f; p[kE1S] = 0.7f; p[kE1R] = 0.12f;
        p[kE2A] = 0.001f; p[kE2D] = 0.25f; p[kE2S] = 0.1f; p[kE2R] = 0.2f;
        p[kMode] = 1; p[kGlide] = 0.04f; p[kVoices] = 1; p[kVolume] = -6;
        mod(p, 0, ModSource::Macro1, kFiltEnv, 0.5f);
        mod(p, 1, ModSource::Macro2, kDrive, 0.6f);
        out.push_back(p);
    }
    {
        SynthPatch p; p.name = "GDI Lead";
        p[kATable] = 1; p[kAPos] = 0.3f; p[kAUnison] = 3; p[kADetune] = 0.15f;
        p[kBOn] = 1; p[kBPos] = 2.0f / 3.0f; p[kBOct] = 1; p[kBLevel] = 0.35f;
        p[kFiltType] = 0; p[kCutoff] = 0.7f; p[kReso] = 0.25f;
        p[kE1A] = 0.01f; p[kE1D] = 0.3f; p[kE1S] = 0.8f; p[kE1R] = 0.3f;
        p[kL1Rate] = div(6); p[kMode] = 2; p[kGlide] = 0.08f; p[kVolume] = -8;
        mod(p, 0, ModSource::ModWheel, kAFine, 0.12f);
        mod(p, 1, ModSource::Lfo1, kAFine, 0.04f);
        mod(p, 2, ModSource::Macro1, kAPos, 0.5f);
        out.push_back(p);
    }
    {
        SynthPatch p; p.name = "Ion Bell";
        p[kATable] = 4; p[kAPos] = 0.3f;
        p[kBPos] = 0; p[kBOct] = 2;      // osc B off: only bends osc A (FM)
        p[kFm] = 0.25f; p[kFiltOn] = 0;
        p[kE1A] = 0.001f; p[kE1D] = 2.5f; p[kE1S] = 0; p[kE1R] = 2.0f;
        p[kE2A] = 0.001f; p[kE2D] = 0.8f; p[kE2S] = 0; p[kE2R] = 0.5f;
        p[kVolume] = -10;
        mod(p, 0, ModSource::Env2, kFm, 0.4f);
        mod(p, 1, ModSource::Velocity, kFm, 0.2f);
        mod(p, 2, ModSource::Macro1, kAPos, 0.6f);
        out.push_back(p);
    }
    {
        SynthPatch p; p.name = "Industrial Stab";
        p[kATable] = 5; p[kAPos] = 0.6f; p[kAUnison] = 2; p[kADetune] = 0.1f;
        p[kNoiseLevel] = 0.15f; p[kNoiseTone] = 0.55f;
        p[kFiltType] = 4; p[kCutoff] = 0.58f; p[kReso] = 0.35f; p[kDrive] = 0.6f; p[kFiltEnv] = 0.3f;
        p[kE1A] = 0.001f; p[kE1D] = 0.35f; p[kE1S] = 0.15f; p[kE1R] = 0.15f;
        p[kE2A] = 0.001f; p[kE2D] = 0.12f; p[kE2S] = 0; p[kE2R] = 0.1f;
        p[kVolume] = -8;
        mod(p, 0, ModSource::Macro1, kCutoff, 0.4f);
        out.push_back(p);
    }
    {
        SynthPatch p; p.name = "Dark Choir";
        p[kATable] = 3; p[kAPos] = 0.0f; p[kAUnison] = 5; p[kADetune] = 0.25f; p[kAWidth] = 0.8f;
        p[kFiltType] = 0; p[kCutoff] = 0.62f;
        p[kE1A] = 1.2f; p[kE1D] = 1.0f; p[kE1S] = 0.9f; p[kE1R] = 2.5f;
        p[kL1Shape] = 1; p[kL1Rate] = div(2);
        p[kVolume] = -9;
        mod(p, 0, ModSource::Lfo1, kAPos, 0.5f);
        mod(p, 1, ModSource::Macro1, kAPos, 0.8f);
        out.push_back(p);
    }
    {
        SynthPatch p; p.name = "Sync Scream";
        p[kATable] = 6; p[kAPos] = 0.15f;
        p[kFiltType] = 1; p[kCutoff] = 0.8f; p[kReso] = 0.2f;
        p[kE1A] = 0.005f; p[kE1D] = 0.5f; p[kE1S] = 0.6f; p[kE1R] = 0.3f;
        p[kE2A] = 0.002f; p[kE2D] = 0.6f; p[kE2S] = 0.2f; p[kE2R] = 0.3f;
        p[kMode] = 1; p[kVoices] = 1; p[kGlide] = 0.03f; p[kVolume] = -10;
        mod(p, 0, ModSource::Env2, kAPos, 0.6f);
        mod(p, 1, ModSource::Macro1, kAPos, 0.7f);
        out.push_back(p);
    }
    return out;
}

// ------------------------------------------------------------------ synth

Synth::Env::Coefs Synth::Env::coefs(float a, float d, float s, float r, float sr) {
    Coefs k;
    k.attack = 1.0f / (std::max(a, 0.0005f) * sr);
    k.decay = std::exp(-4.6f / (std::max(d, 0.001f) * sr));
    k.sustain = clampf(s, 0, 1);
    k.release = std::exp(-6.9f / (std::max(r, 0.001f) * sr));
    return k;
}

void Synth::prepare(float sampleRate) {
    sr_ = sampleRate > 1000 ? sampleRate : 48000.0f;
    sampler_.prepare(sr_);
    builtinTables();   // make sure the tables exist before audio starts
    for (auto& v : voices_) v = Voice{};
    numHeld_ = 0;
    lastNote_ = -1;
    rng_.seed(0x5E7A11u);
    for (double& g : globalLfo_) g = 0;
}

int Synth::activeVoices() const {
    int n = sampler_.activeVoices();
    for (const auto& v : voices_)
        if (v.active && !v.fading) ++n;
    return n;
}

double Synth::lfoInc(int i) const {
    if (!patch_) return 0;
    const SynthPatch& P = *patch_;
    int base = kL1Shape + i * 4;
    float rate = P[base + 1];
    double hz;
    if (P[base + 2] > 0.5f) {
        int d = std::clamp(static_cast<int>(std::lround(rate * 10.0f)), 0, 10);
        hz = (tempo_ / 60.0) / kDivBeats[d];
    } else {
        hz = 0.02 * std::pow(1000.0, static_cast<double>(rate));
    }
    return hz / sr_;
}

Synth::Voice* Synth::allocVoice() {
    for (auto& v : voices_)
        if (!v.active) return &v;
    // No free slot: reuse the oldest fading one, then the oldest of all.
    Voice* best = nullptr;
    for (auto& v : voices_)
        if (v.fading && (!best || v.age < best->age)) best = &v;
    if (!best)
        for (auto& v : voices_)
            if (!best || v.age < best->age) best = &v;
    best->active = false;
    return best;
}

Synth::Voice* Synth::monoVoice() {
    for (auto& v : voices_)
        if (v.active && !v.fading) return &v;
    return nullptr;
}

void Synth::startVoice(Voice& v, int note, float velocity, bool glideFrom) {
    const SynthPatch& P = *patch_;
    if (!v.active) {
        Voice fresh;
        int ua = std::clamp(static_cast<int>(P[kAUnison]), 1, kMaxUnison);
        int ub = std::clamp(static_cast<int>(P[kBUnison]), 1, kMaxUnison);
        for (int u = 0; u < kMaxUnison; ++u) {
            fresh.phA[u] = ua > 1 ? rng_.unipolar() : 0.0;
            fresh.phB[u] = ub > 1 ? rng_.unipolar() : 0.0;
        }
        for (int i = 0; i < 4; ++i) fresh.lfoPh[i] = globalLfo_[i];
        v = fresh;
        v.active = true;
        v.pitch = (glideFrom && lastNote_ >= 0) ? lastNote_ : static_cast<float>(note);
    }
    for (int i = 0; i < 4; ++i)
        if (P[kL1Retrig + i * 4] > 0.5f) { v.lfoPh[i] = 0; v.lfoHold[i] = rng_.bipolar(); }
    v.note = note;
    v.target = static_cast<float>(note);
    v.velocity = clampf(velocity, 0, 1);
    v.random = rng_.bipolar();
    v.held = true;
    v.fading = false;
    v.fade = 1.0f;
    v.age = ++counter_;
    v.e1.gate(true);
    v.e2.gate(true);
    v.e3.gate(true);
}

void Synth::noteOn(int note, float velocity) {
    if (sampled_) { sampler_.noteOn(note, velocity); return; }
    if (!patch_) return;
    const SynthPatch& P = *patch_;
    // Remember held notes (newest last) for mono and legato.
    int k = 0;
    for (int i = 0; i < numHeld_; ++i)
        if (held_[i] != note) held_[k++] = held_[i];
    numHeld_ = k;
    if (numHeld_ < 16) held_[numHeld_++] = note;

    int mode = std::clamp(static_cast<int>(std::lround(P[kMode])), 0, 2);
    bool glide = P[kGlide] > 0.001f;
    if (mode == 0) {
        for (auto& v : voices_) {
            if (v.active && !v.fading && v.note == note) {   // same key again
                startVoice(v, note, velocity, false);
                lastNote_ = static_cast<float>(note);
                return;
            }
        }
        int poly = std::clamp(static_cast<int>(std::lround(P[kVoices])), 1, kMaxVoices);
        while (activeVoices() >= poly) {
            // Steal: the oldest released voice first, else the oldest.
            Voice* victim = nullptr;
            for (auto& v : voices_)
                if (v.active && !v.fading && !v.held && (!victim || v.age < victim->age)) victim = &v;
            if (!victim)
                for (auto& v : voices_)
                    if (v.active && !v.fading && (!victim || v.age < victim->age)) victim = &v;
            if (!victim) break;
            victim->fading = true;
        }
        Voice* v = allocVoice();
        startVoice(*v, note, velocity, glide);
    } else {
        Voice* v = monoVoice();
        if (!v) {
            v = allocVoice();
            startVoice(*v, note, velocity, glide);
        } else {
            bool retrigger = (mode == 1) || numHeld_ <= 1 || !v->held;
            v->note = note;
            v->target = static_cast<float>(note);
            if (!glide) v->pitch = v->target;
            v->velocity = clampf(velocity, 0, 1);
            v->held = true;
            if (retrigger) {
                v->e1.gate(true); v->e2.gate(true); v->e3.gate(true);
                for (int i = 0; i < 4; ++i)
                    if (P[kL1Retrig + i * 4] > 0.5f) v->lfoPh[i] = 0;
            }
        }
    }
    lastNote_ = static_cast<float>(note);
}

void Synth::noteOff(int note) {
    sampler_.noteOff(note);
    int k = 0;
    for (int i = 0; i < numHeld_; ++i)
        if (held_[i] != note) held_[k++] = held_[i];
    numHeld_ = k;
    if (!patch_) return;
    int mode = std::clamp(static_cast<int>(std::lround((*patch_)[kMode])), 0, 2);
    if (mode == 0) {
        for (auto& v : voices_) {
            if (v.active && !v.fading && v.held && v.note == note) {
                v.held = false;
                v.e1.gate(false); v.e2.gate(false); v.e3.gate(false);
            }
        }
    } else {
        Voice* v = monoVoice();
        if (v && v->note == note) {
            if (numHeld_ > 0) {             // fall back to the key still held
                v->note = held_[numHeld_ - 1];
                v->target = static_cast<float>(v->note);
                if ((*patch_)[kGlide] <= 0.001f) v->pitch = v->target;
            } else {
                v->held = false;
                v->e1.gate(false); v->e2.gate(false); v->e3.gate(false);
            }
        }
    }
}

void Synth::allNotesOff() {
    sampler_.allNotesOff();
    numHeld_ = 0;
    for (auto& v : voices_) {
        if (v.active && !v.fading) {
            v.held = false;
            v.e1.gate(false); v.e2.gate(false); v.e3.gate(false);
        }
    }
}

void Synth::kill() {
    sampler_.kill();
    numHeld_ = 0;
    for (auto& v : voices_)
        if (v.active) v.fading = true;
}

void Synth::render(float* left, float* right, int frames) {
    if (frames <= 0) return;
    sampler_.render(left, right, frames);   // also lets notes fade after switching back to the synth
    if (sampled_ || !patch_) return;
    for (auto& v : voices_)
        if (v.active) renderVoice(v, left, right, frames);
    for (int i = 0; i < 4; ++i) {
        globalLfo_[i] += lfoInc(i) * frames;
        globalLfo_[i] -= std::floor(globalLfo_[i]);
    }
}

void Synth::renderVoice(Voice& v, float* L, float* R, int frames) {
    const SynthPatch& P = *patch_;
    const auto& tables = builtinTables();
    constexpr int kCtl = 16;
    const float sr = sr_;

    const Env::Coefs k1 = Env::coefs(P[kE1A], P[kE1D], P[kE1S], P[kE1R], sr);
    const Env::Coefs k2 = Env::coefs(P[kE2A], P[kE2D], P[kE2S], P[kE2R], sr);
    const Env::Coefs k3 = Env::coefs(P[kE3A], P[kE3D], P[kE3S], P[kE3R], sr);

    const bool aOn = P[kAOn] > 0.5f, bOn = P[kBOn] > 0.5f, fOn = P[kFiltOn] > 0.5f;
    const Wavetable& ta = *tables[std::clamp(static_cast<int>(P[kATable]), 0, kNumBuiltinTables - 1)];
    const Wavetable& tbl = *tables[std::clamp(static_cast<int>(P[kBTable]), 0, kNumBuiltinTables - 1)];
    const int ua = std::clamp(static_cast<int>(P[kAUnison]), 1, kMaxUnison);
    const int ub = std::clamp(static_cast<int>(P[kBUnison]), 1, kMaxUnison);
    const int ftype = std::clamp(static_cast<int>(P[kFiltType]), 0, 6);
    const bool subSquare = P[kSubShape] > 0.5f;
    const int subOct = std::clamp(static_cast<int>(P[kSubOct]), 1, 2);
    const float velGain = 1.0f - P[kVelAmp] * (1.0f - v.velocity);
    const float fadeStep = 1.0f / (0.005f * sr);

    float src[static_cast<int>(ModSource::Count)] = {};
    float add[kNumSynthParams];
    auto eff = [&](int p) {
        return add[p] == 0.0f ? P[p] : paramFromNorm(p, paramToNorm(p, P[p]) + add[p]);
    };

    double incA[kMaxUnison], incB[kMaxUnison];
    float gLA[kMaxUnison], gRA[kMaxUnison], gLB[kMaxUnison], gRB[kMaxUnison];

    for (int start = 0; start < frames && v.active; start += kCtl) {
        const int n = std::min(kCtl, frames - start);

        // ---- glide
        float glide = P[kGlide];
        if (glide > 0.001f) v.pitch += (v.target - v.pitch) * (1.0f - std::exp(-n / (glide * sr * 0.4f)));
        else v.pitch = v.target;

        // ---- modulation sources
        src[static_cast<int>(ModSource::Env2)] = v.e2.value;
        src[static_cast<int>(ModSource::Env3)] = v.e3.value;
        for (int i = 0; i < 4; ++i) {
            int shape = std::clamp(static_cast<int>(P[kL1Shape + i * 4]), 0, 5);
            double ph = v.lfoPh[i];
            float x;
            switch (shape) {
                case 0: x = std::sin(kTwoPi * static_cast<float>(ph)); break;
                case 1: x = 1.0f - 4.0f * std::fabs(static_cast<float>(ph) - 0.5f); break;
                case 2: x = 1.0f - 2.0f * static_cast<float>(ph); break;
                case 3: x = 2.0f * static_cast<float>(ph) - 1.0f; break;
                case 4: x = ph < 0.5 ? 1.0f : -1.0f; break;
                default: x = v.lfoHold[i]; break;
            }
            src[static_cast<int>(ModSource::Lfo1) + i] = x;
            ph += lfoInc(i) * n;
            if (ph >= 1.0) { ph -= std::floor(ph); v.lfoHold[i] = rng_.bipolar(); }
            v.lfoPh[i] = ph;
        }
        src[static_cast<int>(ModSource::Velocity)] = v.velocity;
        src[static_cast<int>(ModSource::Note)] = (v.pitch - 60.0f) / 60.0f;
        for (int m = 0; m < 4; ++m) src[static_cast<int>(ModSource::Macro1) + m] = P[kMacro1 + m];
        src[static_cast<int>(ModSource::ModWheel)] = modWheel_;
        src[static_cast<int>(ModSource::Random)] = v.random;

        std::fill(add, add + kNumSynthParams, 0.0f);
        for (const ModSlot& m : P.mods) {
            if (m.source == ModSource::None || m.amount == 0.0f) continue;
            if (m.dest < 0 || m.dest >= kNumSynthParams || !kParams[m.dest].modulatable) continue;
            add[m.dest] += m.amount * src[static_cast<int>(m.source)];
        }

        // ---- oscillators
        const float fm = eff(kFm);
        const double pmDepth = static_cast<double>(fm) * fm * 1.5;
        const float aPitch = v.pitch + 12.0f * eff(kAOct) + eff(kASemi) + eff(kAFine) / 100.0f;
        const float bPitch = v.pitch + 12.0f * eff(kBOct) + eff(kBSemi) + eff(kBFine) / 100.0f;
        int mipA = 0, mipB = 0;
        float posA = 0, posB = 0;
        if (aOn) {
            float det = eff(kADetune), width = eff(kAWidth), pan = eff(kAPan);
            float lvl = eff(kALevel) / std::sqrt(static_cast<float>(ua));
            for (int u = 0; u < ua; ++u) {
                float off = ua > 1 ? (2.0f * u / (ua - 1) - 1.0f) : 0.0f;
                incA[u] = noteHz(aPitch + off * det * 0.5f) / sr;
                float pu = clampf(pan + off * width, -1, 1);
                float ang = (pu + 1.0f) * kPi * 0.25f;
                gLA[u] = std::cos(ang) * lvl * 1.4142f;
                gRA[u] = std::sin(ang) * lvl * 1.4142f;
            }
            mipA = Wavetable::mipFor(noteHz(aPitch + det * 0.5f) / sr);
            if (fm > 0.02f) mipA = std::min(kMipLevels - 1, mipA + (fm > 0.5f ? 2 : 1));
            posA = eff(kAPos);
        }
        const bool needB = bOn || fm > 0.0f;
        if (needB) {
            float det = eff(kBDetune), width = eff(kBWidth), pan = eff(kBPan);
            float lvl = eff(kBLevel) / std::sqrt(static_cast<float>(ub));
            for (int u = 0; u < ub; ++u) {
                float off = ub > 1 ? (2.0f * u / (ub - 1) - 1.0f) : 0.0f;
                incB[u] = noteHz(bPitch + off * det * 0.5f) / sr;
                float pu = clampf(pan + off * width, -1, 1);
                float ang = (pu + 1.0f) * kPi * 0.25f;
                gLB[u] = std::cos(ang) * lvl * 1.4142f;
                gRB[u] = std::sin(ang) * lvl * 1.4142f;
            }
            mipB = Wavetable::mipFor(noteHz(bPitch + det * 0.5f) / sr);
            posB = eff(kBPos);
        }
        const float subLvl = eff(kSubLevel);
        const double subInc = noteHz(aPitch - 12.0f * subOct) / sr;
        const float noiseLvl = eff(kNoiseLevel), tone = eff(kNoiseTone);

        // ---- filter
        float a1 = 0, a2 = 0, a3 = 0, kq = 2, b1 = 0, b2 = 0, b3 = 0;
        const float kq2 = 1.4142f;
        float pre = 1, comp = 1;
        const float drive = eff(kDrive);
        if (fOn) {
            float target = paramToNorm(kCutoff, P[kCutoff]) + add[kCutoff] + eff(kFiltEnv) * v.e2.value +
                           P[kKeyTrack] * (v.pitch - 60.0f) / 119.6f;
            target = clampf(target, 0, 1);
            if (v.cutoffSmooth < 0) v.cutoffSmooth = target;
            else v.cutoffSmooth += (target - v.cutoffSmooth) * 0.35f;
            float fc = clampf(20.0f * std::pow(1000.0f, v.cutoffSmooth), 20.0f, sr * 0.45f);
            float g = std::tan(kPi * fc / sr);
            kq = 2.0f - 1.95f * clampf(eff(kReso), 0, 1);
            a1 = 1.0f / (1.0f + g * (g + kq)); a2 = g * a1; a3 = g * a2;
            b1 = 1.0f / (1.0f + g * (g + kq2)); b2 = g * b1; b3 = g * b2;
            pre = 1.0f + drive * 7.0f;
            comp = 1.0f / (1.0f + drive * 2.5f);
        }
        const float outGain = dbToGain(eff(kVolume)) * velGain * 0.5f;

        // ---- per sample
        float* lp = &v.pink[0];
        for (int i = 0; i < n; ++i) {
            float e1 = v.e1.next(k1);
            v.e2.next(k2);
            v.e3.next(k3);
            float l = 0, r = 0, bMod = 0;
            if (bOn) {
                for (int u = 0; u < ub; ++u) {
                    float s = tbl.sample(mipB, posB, v.phB[u]);
                    if (u == 0) bMod = s;
                    l += s * gLB[u]; r += s * gRB[u];
                    v.phB[u] += incB[u];
                    if (v.phB[u] >= 1.0) v.phB[u] -= 1.0;
                }
            } else if (needB) {
                bMod = tbl.sample(mipB, posB, v.phB[0]);
                v.phB[0] += incB[0];
                if (v.phB[0] >= 1.0) v.phB[0] -= 1.0;
            }
            if (aOn) {
                double pm = pmDepth * bMod;
                for (int u = 0; u < ua; ++u) {
                    float s = ta.sample(mipA, posA, v.phA[u] + pm);
                    l += s * gLA[u]; r += s * gRA[u];
                    v.phA[u] += incA[u];
                    if (v.phA[u] >= 1.0) v.phA[u] -= 1.0;
                }
            }
            if (subLvl > 0) {
                float s = std::sin(kTwoPi * static_cast<float>(v.phSub));
                if (subSquare) s = softClip(s * 4.0f);
                s *= subLvl * 0.7f;
                l += s; r += s;
                v.phSub += subInc;
                if (v.phSub >= 1.0) v.phSub -= 1.0;
            }
            if (noiseLvl > 0) {
                float w = rng_.bipolar();
                *lp += (w - *lp) * 0.15f;
                float nz = tone < 0.5f ? *lp + (w - *lp) * (tone * 2.0f)
                                       : w - *lp * ((tone - 0.5f) * 2.0f);
                nz *= noiseLvl * 0.5f;
                l += nz; r += nz;
            }
            if (fOn) {
                float* ch[2] = {&l, &r};
                for (int c = 0; c < 2; ++c) {
                    float x = *ch[c];
                    if (drive > 0.0f) x = softClip(x * pre) * comp * (1.0f + drive);
                    float lo, bp, hi, y;
                    v.f[0][c].tick(x, a1, a2, a3, kq, lo, bp, hi);
                    switch (ftype) {
                        case 0: y = lo; break;
                        case 1: { float l2, b_, h2; v.f[1][c].tick(lo, b1, b2, b3, kq2, l2, b_, h2); y = l2; break; }
                        case 2: y = hi; break;
                        case 3: { float l2, b_, h2; v.f[1][c].tick(hi, b1, b2, b3, kq2, l2, b_, h2); y = h2; break; }
                        case 4: y = kq * bp; break;
                        case 5: y = lo + hi; break;
                        default: {
                            float l2, b_, h2;
                            v.f[1][c].tick(softClip(lo * 1.5f), b1, b2, b3, kq2, l2, b_, h2);
                            y = l2;
                            break;
                        }
                    }
                    *ch[c] = y;
                }
            }
            float amp = e1 * outGain;
            if (v.fading) {
                amp *= v.fade;
                v.fade -= fadeStep;
                if (v.fade <= 0.0f) { v.active = false; break; }
            }
            L[start + i] += l * amp;
            R[start + i] += r * amp;
        }
        if (v.e1.stage == Env::Off) v.active = false;
    }
}

}  // namespace tb
