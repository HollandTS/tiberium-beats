// Tiberium Beats - renders demo files of the sound designer's factory sounds,
// and one short jam with drums, bass, pad, bells and a lead.
// Usage: tb_render_synth_demo <output-folder>
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <string>
#include <vector>

#include "tb/engine.h"
#include "tb/wav_writer.h"

using namespace tb;

namespace {
KeysPart part(int patch, int length, std::vector<Note> notes, float volume = 0.8f, float pan = 0.0f) {
    KeysPart k;
    k.patch = factoryPatches()[patch];
    k.lengthSteps = length;
    k.notes = std::move(notes);
    k.volume = volume;
    k.pan = pan;
    return k;
}

std::vector<Note> padChords() {
    std::vector<Note> n;
    const int chords[4][3] = {{50, 53, 57}, {46, 50, 53}, {43, 46, 50}, {45, 49, 52}};
    for (int c = 0; c < 4; ++c)
        for (int p : chords[c]) n.push_back({c * 16.0f, 16.0f, p, 0.7f});
    return n;
}
std::vector<Note> bassLine() {
    return {{0, 2, 38, 0.95f}, {3, 1, 38, 0.7f}, {6, 2, 38, 0.85f}, {8, 2, 41, 0.9f}, {11, 1, 38, 0.7f},
            {14, 2, 36, 0.85f}, {16, 3, 34, 0.95f}, {19, 1, 34, 0.7f}, {22, 2, 36, 0.85f},
            {24, 3, 38, 0.95f}, {28, 1, 41, 0.75f}, {30, 2, 40, 0.85f}};
}
std::vector<Note> bellArp() {
    const int seq[8] = {74, 69, 77, 74, 76, 69, 72, 74};
    std::vector<Note> n;
    for (int i = 0; i < 8; ++i) n.push_back({i * 4.0f, 2.0f, seq[i], i % 2 ? 0.55f : 0.8f});
    return n;
}
std::vector<Note> leadLine() {
    return {{32, 6, 74, 0.9f}, {38, 2, 77, 0.8f}, {40, 4, 76, 0.85f}, {44, 4, 72, 0.8f}, {48, 14, 74, 0.9f}};
}

bool write(const std::string& path, const Pattern& p, int bars) {
    ExportOptions opt;
    opt.bars = bars;
    opt.tailSeconds = 2.5f;
    ExportResult r = renderSong(p, {}, opt);
    bool ok = writeWav(path, r.left.data(), r.right.data(), static_cast<long>(r.left.size()), 48000,
                       WavFormat::Pcm24);
    std::printf("%s: %.2f LUFS, %.2f dBTP, %.1f s\n", path.c_str(), r.loudness.integratedLufs,
                r.loudness.truePeakDb, r.left.size() / 48000.0);
    return ok;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <output-folder>\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1];
    bool ok = true;

    // 1. The jam: industrial drums with all the parts.
    {
        Pattern p = makeStarterPattern(2);
        p.keys.push_back(part(2, 32, bassLine(), 0.85f));
        p.keys.push_back(part(1, 64, padChords(), 0.55f));
        p.keys.push_back(part(4, 32, bellArp(), 0.4f, 0.3f));
        p.keys.push_back(part(3, 64, leadLine(), 0.5f, -0.15f));
        ok &= write(dir + "/jam-tiberian.wav", p, 8);
    }

    // 2. Each factory sound alone, playing something that suits it.
    auto solo = [&](int patch, const char* file, int length, std::vector<Note> notes, int bars) {
        Pattern p;
        p.tempo = 112.0f;
        p.keys.push_back(part(patch, length, std::move(notes)));
        ok &= write(dir + "/" + file, p, bars);
    };
    solo(1, "sound-tiberium-pad.wav", 64, padChords(), 4);
    solo(2, "sound-nod-bass.wav", 32, bassLine(), 4);
    {
        auto lead = leadLine();
        for (auto& n : lead) n.start -= 32;
        solo(3, "sound-gdi-lead.wav", 32, lead, 2);
    }
    solo(4, "sound-ion-bell.wav", 32, bellArp(), 4);
    solo(5, "sound-industrial-stab.wav", 16,
         {{0, 1, 50, 0.9f}, {3, 1, 50, 0.7f}, {6, 1, 53, 0.9f}, {10, 1, 48, 0.8f}, {12, 2, 50, 0.9f}}, 4);
    solo(6, "sound-dark-choir.wav", 64, padChords(), 4);
    solo(7, "sound-sync-scream.wav", 32,
         {{0, 6, 50, 0.9f}, {8, 2, 53, 0.8f}, {12, 4, 57, 0.9f}, {16, 8, 55, 0.9f}, {26, 4, 53, 0.8f}}, 4);
    return ok ? 0 : 1;
}
