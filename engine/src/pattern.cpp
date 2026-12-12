// Tiberium Beats - drum pattern data and quick fills.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/pattern.h"

#include <cmath>

namespace tb {

std::vector<float> Pattern::encode() const {
    std::vector<float> d;
    const int nRows = static_cast<int>(rows.size());
    d.reserve(kHeaderSize + nRows * kRowSize);
    d.push_back(static_cast<float>(kVersion));
    d.push_back(static_cast<float>(numSteps));
    d.push_back(static_cast<float>(nRows));
    d.push_back(tempo);
    d.push_back(swing);
    d.push_back(masterVolume);
    for (const Row& r : rows) {
        d.push_back(static_cast<float>(static_cast<int>(r.voice.type)));
        d.push_back(static_cast<float>(r.sampleId));
        d.push_back(r.volume);
        d.push_back(r.pan);
        d.push_back(r.voice.tune);
        d.push_back(r.voice.decay);
        d.push_back(r.voice.tone);
        d.push_back(r.voice.drive);
        d.push_back(r.mute ? 1.0f : 0.0f);
        d.push_back(r.solo ? 1.0f : 0.0f);
        for (const Step& s : r.steps) {
            d.push_back(s.velocity);
            d.push_back(s.probability);
        }
    }
    return d;
}

bool Pattern::decode(const float* data, int size, Pattern& out) {
    if (!data || size < kHeaderSize) return false;
    if (static_cast<int>(data[0]) != kVersion) return false;
    const int steps = static_cast<int>(data[1]);
    const int nRows = static_cast<int>(data[2]);
    if (steps < 1 || steps > kMaxSteps || nRows < 0 || nRows > kMaxRows) return false;
    if (size < kHeaderSize + nRows * kRowSize) return false;
    for (int i = 0; i < kHeaderSize + nRows * kRowSize; ++i)
        if (!std::isfinite(data[i])) return false;

    out.numSteps = steps;
    out.tempo = clampf(data[3], 40.0f, 300.0f);
    out.swing = clampf(data[4], 0.0f, 0.75f);
    out.masterVolume = clampf(data[5], 0.0f, 2.0f);
    out.rows.assign(nRows, Row{});
    const float* p = data + kHeaderSize;
    for (int r = 0; r < nRows; ++r, p += kRowSize) {
        Row& row = out.rows[r];
        int type = static_cast<int>(p[0]);
        if (type < 0 || type >= static_cast<int>(SoundType::Count)) type = 0;
        row.voice.type = static_cast<SoundType>(type);
        row.sampleId = static_cast<int>(p[1]);
        row.volume = clampf(p[2], 0.0f, 1.5f);
        row.pan = clampf(p[3], -1.0f, 1.0f);
        row.voice.tune = clampf(p[4], -24.0f, 24.0f);
        row.voice.decay = clampf(p[5], 0.0f, 1.0f);
        row.voice.tone = clampf(p[6], 0.0f, 1.0f);
        row.voice.drive = clampf(p[7], 0.0f, 1.0f);
        row.mute = p[8] > 0.5f;
        row.solo = p[9] > 0.5f;
        for (int s = 0; s < kMaxSteps; ++s) {
            row.steps[s].velocity = clampf(p[10 + s * 2], 0.0f, 1.0f);
            row.steps[s].probability = clampf(p[11 + s * 2], 0.0f, 1.0f);
        }
    }
    return true;
}

void applyFill(Row& row, int numSteps, Fill fill, float velocity) {
    for (int s = 0; s < numSteps && s < kMaxSteps; ++s) {
        Step& st = row.steps[s];
        switch (fill) {
            case Fill::Every1: st.velocity = velocity; break;
            case Fill::Every2: st.velocity = (s % 2 == 0) ? velocity : 0.0f; break;
            case Fill::Every4: st.velocity = (s % 4 == 0) ? velocity : 0.0f; break;
            case Fill::Every8: st.velocity = (s % 8 == 0) ? velocity : 0.0f; break;
            case Fill::Offbeats: st.velocity = (s % 4 == 2) ? velocity : 0.0f; break;
            case Fill::Clear: st.velocity = 0.0f; break;
            case Fill::Invert: st.velocity = st.velocity > 0.0f ? 0.0f : velocity; break;
        }
        if (fill != Fill::Invert || st.velocity > 0.0f) st.probability = 1.0f;
    }
}

namespace {
Row makeRow(SoundType t, float vol, float pan = 0.0f, float tune = 0.0f, float decay = 0.5f,
            float tone = 0.5f, float drive = 0.0f) {
    Row r;
    r.voice.type = t;
    r.voice.tune = tune;
    r.voice.decay = decay;
    r.voice.tone = tone;
    r.voice.drive = drive;
    r.volume = vol;
    r.pan = pan;
    return r;
}
void hits(Row& r, std::initializer_list<int> steps, float vel = 0.85f) {
    for (int s : steps) r.steps[s].velocity = vel;
}
}  // namespace

Pattern makeStarterPattern(int which) {
    Pattern p;
    p.numSteps = 16;
    switch (which) {
        default:
        case 0: {  // Four on the floor, dark and steady
            p.tempo = 128.0f;
            p.rows.push_back(makeRow(SoundType::Kick, 0.9f, 0.0f, 0.0f, 0.45f, 0.5f, 0.15f));
            p.rows.push_back(makeRow(SoundType::Clap, 0.7f));
            p.rows.push_back(makeRow(SoundType::ClosedHat, 0.45f, 0.2f));
            p.rows.push_back(makeRow(SoundType::OpenHat, 0.4f, -0.2f));
            applyFill(p.rows[0], 16, Fill::Every4, 0.95f);
            hits(p.rows[1], {4, 12}, 0.85f);
            applyFill(p.rows[2], 16, Fill::Every2, 0.6f);
            applyFill(p.rows[3], 16, Fill::Offbeats, 0.7f);
            for (int s : {2, 6, 10, 14}) p.rows[2].steps[s].velocity = 0.0f;  // open hat takes these
            break;
        }
        case 1: {  // Breakbeat
            p.tempo = 140.0f;
            p.swing = 0.15f;
            p.rows.push_back(makeRow(SoundType::Kick, 0.9f, 0.0f, -1.0f, 0.4f, 0.6f, 0.1f));
            p.rows.push_back(makeRow(SoundType::Snare, 0.8f, 0.0f, 0.0f, 0.5f, 0.6f));
            p.rows.push_back(makeRow(SoundType::ClosedHat, 0.4f, 0.25f));
            p.rows.push_back(makeRow(SoundType::Perc, 0.35f, -0.4f, 0.0f, 0.3f));
            hits(p.rows[0], {0, 10}, 0.95f);
            hits(p.rows[0], {7}, 0.6f);
            hits(p.rows[1], {4, 12}, 0.9f);
            hits(p.rows[1], {15}, 0.45f);
            applyFill(p.rows[2], 16, Fill::Every2, 0.55f);
            hits(p.rows[3], {3, 11}, 0.6f);
            p.rows[3].steps[11].probability = 0.5f;
            break;
        }
        case 2: {  // Industrial
            p.tempo = 112.0f;
            p.rows.push_back(makeRow(SoundType::Kick, 0.9f, 0.0f, -3.0f, 0.6f, 0.3f, 0.6f));
            p.rows.push_back(makeRow(SoundType::Snare, 0.75f, 0.0f, -2.0f, 0.6f, 0.3f, 0.4f));
            p.rows.push_back(makeRow(SoundType::Perc, 0.4f, 0.3f, -5.0f, 0.5f, 0.7f, 0.3f));
            p.rows.push_back(makeRow(SoundType::ClosedHat, 0.35f, -0.25f, -3.0f, 0.3f, 0.3f));
            p.rows.push_back(makeRow(SoundType::LowTom, 0.55f, -0.3f, -2.0f, 0.5f, 0.4f, 0.3f));
            hits(p.rows[0], {0, 3, 8, 11}, 0.9f);
            hits(p.rows[1], {4, 12}, 0.9f);
            hits(p.rows[2], {2, 7, 14}, 0.65f);
            applyFill(p.rows[3], 16, Fill::Every2, 0.5f);
            hits(p.rows[4], {13, 15}, 0.7f);
            break;
        }
    }
    return p;
}

}  // namespace tb
