// Tiberium Beats - the sound designer synth (wavetable + FM, Serum-style).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "tb/dsp.h"
#include "tb/sampler.h"
#include "tb/wavetable.h"

namespace tb {

// Every knob of a synth sound. Values are stored in their natural units.
enum SynthParam : int {
    // Oscillator A
    kAOn, kATable, kAPos, kAOct, kASemi, kAFine, kALevel, kAPan, kAUnison, kADetune, kAWidth,
    // Oscillator B
    kBOn, kBTable, kBPos, kBOct, kBSemi, kBFine, kBLevel, kBPan, kBUnison, kBDetune, kBWidth,
    kFm,                      // osc B bends the phase of osc A (FM)
    kSubLevel, kSubOct, kSubShape,
    kNoiseLevel, kNoiseTone,
    // Filter
    kFiltOn, kFiltType, kCutoff, kReso, kDrive, kKeyTrack, kFiltEnv,
    // Envelopes: 1 = volume, 2 = filter (and free), 3 = free
    kE1A, kE1D, kE1S, kE1R,
    kE2A, kE2D, kE2S, kE2R,
    kE3A, kE3D, kE3S, kE3R,
    // LFOs
    kL1Shape, kL1Rate, kL1Sync, kL1Retrig,
    kL2Shape, kL2Rate, kL2Sync, kL2Retrig,
    kL3Shape, kL3Rate, kL3Sync, kL3Retrig,
    kL4Shape, kL4Rate, kL4Sync, kL4Retrig,
    // Voice
    kVoices, kMode, kGlide, kVelAmp, kVolume,
    // Macros (big friendly knobs on the Easy page)
    kMacro1, kMacro2, kMacro3, kMacro4,
    kNumSynthParams
};

enum class ParamKind : uint8_t { Continuous, Integer, Toggle, Choice };

struct ParamInfo {
    const char* id;      // stable key for saving
    const char* name;    // shown in the app
    float min, max, def;
    float skew;          // value = min + (max-min) * norm^skew
    ParamKind kind;
    bool modulatable;
};

const ParamInfo& paramInfo(int p);
float paramToNorm(int p, float value);
float paramFromNorm(int p, float norm);

enum class ModSource : uint8_t {
    None, Env2, Env3, Lfo1, Lfo2, Lfo3, Lfo4, Velocity, Note, Macro1, Macro2, Macro3, Macro4,
    ModWheel, Random, Count
};
const char* modSourceName(ModSource s);

struct ModSlot {
    ModSource source = ModSource::None;
    int dest = kCutoff;
    float amount = 0.0f;   // -1..1 of the knob's full range
};

constexpr int kModSlots = 16;
constexpr int kMaxVoices = 16;
constexpr int kMaxUnison = 8;

struct SynthPatch {
    std::string name = "Init";
    std::array<float, kNumSynthParams> v{};
    std::array<ModSlot, kModSlots> mods{};
    SynthPatch();                       // fills defaults

    float operator[](int p) const { return v[p]; }
    float& operator[](int p) { return v[p]; }

    // Flat float array for saving and for crossing into C++ from the app.
    // [version, numParams, values..., numSlots, (source, dest, amount)...]
    std::vector<float> encode() const;
    static bool decode(const float* data, int count, SynthPatch& out);
};

// Factory sounds, Tiberian Sun flavoured.
std::vector<SynthPatch> factoryPatches();

// The synth itself. All methods run on the audio thread (or offline).
// setPatch() only stores the pointer: the caller keeps the patch alive.
class Synth {
public:
    void prepare(float sampleRate);
    void setPatch(const SynthPatch* patch) { patch_ = patch; }
    void setTempo(float bpm) { tempo_ = bpm > 1 ? bpm : 120.0f; }
    void setModWheel(float v) { modWheel_ = clampf(v, 0, 1); }
    // sampled = the part plays a recorded instrument instead of the synth patch.
    // inst may be null while it loads (then the part is silent).
    void setInstrument(bool sampled, const Instrument* inst) {
        if (sampled != sampled_) { kill(); sampled_ = sampled; }
        sampler_.setInstrument(sampled ? inst : nullptr);
    }

    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff();    // release everything
    void kill();           // silence now (short fade)

    // Adds into left/right.
    void render(float* left, float* right, int frames);

    int activeVoices() const;

private:
    bool sampled_ = false;
    Sampler sampler_;
    struct Env {
        enum Stage : uint8_t { Off, Attack, Decay, Sustain, Release } stage = Off;
        float value = 0;
        void gate(bool on) { stage = on ? Attack : (stage == Off ? Off : Release); }
        struct Coefs { float attack, decay, sustain, release; };
        static Coefs coefs(float a, float d, float s, float r, float sr);
        inline float next(const Coefs& k) {
            switch (stage) {
                case Attack:
                    value += k.attack;
                    if (value >= 1.0f) { value = 1.0f; stage = Decay; }
                    break;
                case Decay:
                    value = k.sustain + (value - k.sustain) * k.decay;
                    if (value - k.sustain < 1e-4f && value - k.sustain > -1e-4f) stage = Sustain;
                    break;
                case Sustain: value = k.sustain; break;
                case Release:
                    value *= k.release;
                    if (value < 1e-4f) { value = 0.0f; stage = Off; }
                    break;
                case Off: value = 0.0f; break;
            }
            return value;
        }
    };
    struct Svf {
        float ic1 = 0, ic2 = 0;
        void reset() { ic1 = ic2 = 0; }
        // returns low, band, high via refs
        inline void tick(float x, float a1, float a2, float a3, float k,
                         float& lo, float& bp, float& hi) {
            float v3 = x - ic2;
            float v1 = a1 * ic1 + a2 * v3;
            float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1;
            ic2 = 2 * v2 - ic2;
            lo = v2; bp = v1; hi = x - k * v1 - v2;
        }
    };
    struct Voice {
        bool active = false, held = false, fading = false;
        int note = 60;
        float velocity = 0.8f, random = 0;
        uint64_t age = 0;
        float pitch = 60, target = 60;       // semitones (glide moves pitch to target)
        double phA[kMaxUnison] = {}, phB[kMaxUnison] = {};
        double phSub = 0;
        Env e1, e2, e3;
        double lfoPh[4] = {};
        float lfoHold[4] = {};
        float pink[3] = {};
        Svf f[2][2];                          // [stage][channel]
        float fade = 1.0f;
        float cutoffSmooth = -1;
    };

    void startVoice(Voice& v, int note, float velocity, bool glideFrom);
    void renderVoice(Voice& v, float* left, float* right, int frames);
    double lfoInc(int i) const;
    Voice* allocVoice();
    Voice* monoVoice();

    float sr_ = 48000.0f;
    const SynthPatch* patch_ = nullptr;
    float tempo_ = 120.0f;
    float modWheel_ = 0.0f;
    std::array<Voice, kMaxVoices + 8> voices_{};
    uint64_t counter_ = 0;
    double globalLfo_[4] = {};
    float lastNote_ = -1;
    int held_[16] = {};
    int numHeld_ = 0;
    Rng rng_;
};

}  // namespace tb
