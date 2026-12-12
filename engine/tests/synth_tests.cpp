// Tiberium Beats - tests for the wavetables and the sound designer synth.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include "tb/synth.h"
#include "tb/wavetable.h"

namespace {
int failures = 0, checks = 0;
void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}

// Magnitude of one frequency in a signal (Goertzel).
double tone(const std::vector<float>& x, double hz, double sr) {
    double w = 2 * 3.14159265358979 * hz / sr, c = 2 * std::cos(w), s1 = 0, s2 = 0;
    for (float v : x) { double s = v + c * s1 - s2; s2 = s1; s1 = s; }
    return std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / (x.size() / 2.0);
}

double harmonic(const float* cyc, int h) {
    double re = 0, im = 0;
    for (int i = 0; i < tb::kTableSize; ++i) {
        double a = 2 * 3.14159265358979 * h * i / tb::kTableSize;
        re += cyc[i] * std::cos(a);
        im += cyc[i] * std::sin(a);
    }
    return std::sqrt(re * re + im * im) * 2 / tb::kTableSize;
}

struct Out { std::vector<float> l, r; };
Out render(tb::Synth& s, int frames, int block = 256) {
    Out o; o.l.assign(frames, 0); o.r.assign(frames, 0);
    for (int p = 0; p < frames; p += block) {
        int n = std::min(block, frames - p);
        s.render(o.l.data() + p, o.r.data() + p, n);
    }
    return o;
}
}  // namespace

int main() {
    const float sr = 48000;
    const auto& tables = tb::builtinTables();
    check(tables.size() == tb::kNumBuiltinTables, "all built-in tables exist");

    // Band limits: a saw frame at mip level L has nothing above 1024 >> L.
    {
        const tb::Wavetable& basic = *tables[0];
        for (int level : {3, 6, 8}) {
            int maxH = tb::kMaxHarmonic >> level;
            const float* cyc = basic.frame(level, 2);
            check(harmonic(cyc, 1) > 0.3, "saw fundamental present");
            check(harmonic(cyc, maxH + 1) < 1e-4, "no harmonics above the mip limit");
        }
        check(tb::Wavetable::mipFor(20.0 / sr) == 0, "very low note uses the full table");
        int lv = tb::Wavetable::mipFor(4186.0 / sr);
        check((tb::kMaxHarmonic >> lv) * 4186.0 <= sr / 2, "high note mip stays under Nyquist");
        for (const auto& t : tables) {
            bool ok = true;
            for (int f = 0; f < t->frames(); ++f) {
                const float* c = t->frame(0, f);
                float peak = 0;
                for (int i = 0; i <= tb::kTableSize; ++i) {
                    if (!std::isfinite(c[i])) ok = false;
                    peak = std::max(peak, std::fabs(c[i]));
                }
                if (peak < 0.5f || peak > 1.01f) ok = false;
            }
            check(ok, t->name().c_str());
        }
    }

    // Params and patch codec.
    {
        for (int p = 0; p < tb::kNumSynthParams; ++p) {
            const auto& i = tb::paramInfo(p);
            float n = tb::paramToNorm(p, i.def);
            check(std::fabs(tb::paramFromNorm(p, n) - i.def) < 1e-3f * (i.max - i.min + 1), i.id);
        }
        auto pats = tb::factoryPatches();
        check(pats.size() >= 8, "factory sounds exist");
        for (const auto& p : pats) {
            auto enc = p.encode();
            tb::SynthPatch d;
            check(tb::SynthPatch::decode(enc.data(), static_cast<int>(enc.size()), d), "patch decodes");
            bool same = d.v == p.v;
            for (int s = 0; s < tb::kModSlots; ++s)
                same = same && d.mods[s].source == p.mods[s].source && d.mods[s].dest == p.mods[s].dest &&
                       d.mods[s].amount == p.mods[s].amount;
            check(same, "patch round trip");
        }
        auto enc = pats[1].encode();
        enc[5] = NAN;
        tb::SynthPatch d;
        check(!tb::SynthPatch::decode(enc.data(), static_cast<int>(enc.size()), d), "rejects NaN");
        // An older, shorter patch keeps defaults for knobs it does not have.
        std::vector<float> old = {1, 3, 1, 4, 0.5f, 0};
        check(tb::SynthPatch::decode(old.data(), static_cast<int>(old.size()), d), "short patch decodes");
        check(d[tb::kATable] == 4 && d[tb::kCutoff] == tb::paramInfo(tb::kCutoff).def, "short patch defaults");
    }

    // Every factory sound plays, stays sane and ends after release.
    for (const auto& p : tb::factoryPatches()) {
        tb::Synth s;
        s.prepare(sr);
        s.setPatch(&p);
        s.noteOn(48, 0.9f); s.noteOn(55, 0.8f); s.noteOn(60, 0.7f);
        Out a = render(s, 48000);
        s.allNotesOff();
        Out b = render(s, 48000 * 6);
        float peak = 0; bool finite = true;
        for (auto* v : {&a.l, &a.r, &b.l, &b.r})
            for (float x : *v) { finite = finite && std::isfinite(x); peak = std::max(peak, std::fabs(x)); }
        char msg[96];
        std::snprintf(msg, sizeof msg, "%s: finite", p.name.c_str()); check(finite, msg);
        std::snprintf(msg, sizeof msg, "%s: audible (peak %.3f)", p.name.c_str(), peak);
        check(peak > 0.01f, msg);
        std::snprintf(msg, sizeof msg, "%s: not too loud (peak %.3f)", p.name.c_str(), peak);
        check(peak < 3.0f, msg);
        std::snprintf(msg, sizeof msg, "%s: voices end after release", p.name.c_str());
        check(s.activeVoices() == 0, msg);
    }

    // No aliasing: a plain saw at C8, filter off.
    {
        tb::SynthPatch p;
        p[tb::kFiltOn] = 0;
        tb::Synth s; s.prepare(sr); s.setPatch(&p);
        s.noteOn(108, 1.0f);
        render(s, 4800);
        Out o = render(s, 48000);
        double f0 = 440.0 * std::pow(2.0, (108 - 69) / 12.0);
        double fund = tone(o.l, f0, sr);
        double alias = tone(o.l, sr - 7 * f0, sr);   // where harmonic 7 would fold back
        check(fund > 0.05, "high saw is audible");
        check(alias < fund * 0.001, "no aliasing at C8 (below -60 dB)");
    }

    // Voice limits and play modes.
    {
        tb::SynthPatch p; p[tb::kVoices] = 4;
        tb::Synth s; s.prepare(sr); s.setPatch(&p);
        for (int n = 0; n < 6; ++n) s.noteOn(48 + n * 2, 0.8f);
        render(s, 2048);
        check(s.activeVoices() <= 4, "polyphony limit holds");
        p[tb::kMode] = 1;
        tb::Synth m; m.prepare(sr); m.setPatch(&p);
        m.noteOn(48, 0.8f); m.noteOn(55, 0.8f);
        render(m, 2048);
        check(m.activeVoices() == 1, "mono uses one voice");
        m.noteOff(55);
        render(m, 2048);
        check(m.activeVoices() == 1, "mono falls back to the held key");
        m.noteOff(48);
        render(m, 48000 * 3);
        check(m.activeVoices() == 0, "mono voice ends");
    }

    // Same input, same output (exports are repeatable), any block size.
    {
        auto pats = tb::factoryPatches();
        auto run = [&](int block) {
            tb::Synth s; s.prepare(sr); s.setPatch(&pats[1]);
            s.noteOn(57, 0.8f);
            Out o = render(s, 24000, block);
            return o.l;
        };
        check(run(256) == run(256), "deterministic");
        auto a = run(256), b = run(97);
        double diff = 0;
        for (size_t i = 0; i < a.size(); ++i) diff = std::max(diff, double(std::fabs(a[i] - b[i])));
        check(diff < 0.05, "block size barely changes the sound");
    }

    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
