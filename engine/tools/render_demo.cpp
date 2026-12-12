// Tiberium Beats - renders the starter beats to WAV files.
// Usage: tb_render_demo <output-folder> [bars]
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cstdlib>
#include <string>

#include "tb/engine.h"
#include "tb/wav_writer.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <output-folder> [bars]\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1];
    const int bars = argc > 2 ? std::atoi(argv[2]) : 8;
    const char* names[3] = {"starter-four-on-the-floor", "starter-breakbeat", "starter-industrial"};
    std::array<std::shared_ptr<const tb::SampleBuffer>, tb::kMaxSamples> samples{};
    for (int i = 0; i < 3; ++i) {
        tb::ExportOptions opt;
        opt.bars = bars;
        tb::ExportResult r = tb::renderSong(tb::makeStarterPattern(i), samples, opt);
        std::string path = dir + "/" + names[i] + ".wav";
        if (!tb::writeWav(path, r.left.data(), r.right.data(), static_cast<long>(r.left.size()), 48000,
                          tb::WavFormat::Pcm24)) {
            std::fprintf(stderr, "could not write %s\n", path.c_str());
            return 1;
        }
        std::printf("%s: %.2f LUFS, %.2f dBTP, %.1f s\n", path.c_str(), r.loudness.integratedLufs,
                    r.loudness.truePeakDb, r.left.size() / 48000.0);
    }
    return 0;
}
