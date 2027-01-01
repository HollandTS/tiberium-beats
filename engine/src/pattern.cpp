// Tiberium Beats - drum pattern data and quick fills.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/pattern.h"

#include <algorithm>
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
        d.push_back(r.voice.snap);
        d.push_back(static_cast<float>(r.choke));
        for (int i = 0; i < kMaxSteps; ++i) {
            const Step s = i < static_cast<int>(r.steps.size()) ? r.steps[i] : Step{};
            d.push_back(s.velocity);
            d.push_back(s.probability);
            d.push_back(static_cast<float>(s.ratchet));
            d.push_back(s.nudge);
        }
    }
    d.push_back(static_cast<float>(keys.size()));
    for (const KeysPart& k : keys) {
        d.push_back(static_cast<float>(k.lengthSteps));
        d.push_back(k.volume);
        d.push_back(k.pan);
        d.push_back(k.mute ? 1.0f : 0.0f);
        d.push_back(k.solo ? 1.0f : 0.0f);
        std::vector<float> pe = k.patch.encode();
        d.push_back(static_cast<float>(pe.size()));
        d.insert(d.end(), pe.begin(), pe.end());
        d.push_back(static_cast<float>(k.notes.size()));
        for (const Note& n : k.notes) {
            d.push_back(n.start);
            d.push_back(n.length);
            d.push_back(static_cast<float>(n.pitch));
            d.push_back(n.velocity);
        }
    }
    d.push_back(static_cast<float>(audio.size()));
    for (const AudioPart& a : audio) {
        d.push_back(static_cast<float>(a.sampleId));
        d.push_back(static_cast<float>(a.lengthSteps));
        d.push_back(a.volume);
        d.push_back(a.pan);
        d.push_back(a.mute ? 1.0f : 0.0f);
        d.push_back(a.solo ? 1.0f : 0.0f);
        d.push_back(a.trimStart);
        d.push_back(a.trimEnd);
        d.push_back(a.nudge);
    }
    d.push_back(static_cast<float>(fxLanes.size()));
    for (const FxLane& l : fxLanes) {
        d.push_back(static_cast<float>(static_cast<int>(l.type)));
        d.push_back(l.enabled ? 1.0f : 0.0f);
        for (int i = 0; i < kFxParams; ++i) d.push_back(l.p[i]);
        for (int i = 0; i < kMaxSteps; ++i) d.push_back(i < static_cast<int>(l.steps.size()) ? l.steps[static_cast<size_t>(i)] : 0.0f);
    }
    auto inserts = [&](const std::vector<InsertSlot>& v) {
        d.push_back(static_cast<float>(v.size()));
        for (const InsertSlot& x : v) {
            d.push_back(static_cast<float>(static_cast<int>(x.type)));
            d.push_back(x.enabled ? 1.0f : 0.0f);
            for (int i = 0; i < kInsertParams; ++i) d.push_back(x.p[i]);
        }
    };
    d.push_back(drumVolume);
    d.push_back(drumPan);
    inserts(drumInserts);
    for (const KeysPart& k : keys) inserts(k.inserts);
    for (const AudioPart& a : audio) inserts(a.inserts);
    for (const KeysPart& k : keys) d.push_back(static_cast<float>(k.instrument));
    return d;
}

void Pattern::prepare() {
    drumVolume = clampf(drumVolume, 0.0f, 1.5f);
    drumPan = clampf(drumPan, -1.0f, 1.0f);
    if (drumInserts.size() > static_cast<size_t>(kMaxInserts)) drumInserts.resize(kMaxInserts);
    const int maxLen = song ? kMaxSongSteps : kMaxKeysSteps;
    const size_t maxLanes = static_cast<size_t>(song ? kMaxSongFxLanes : kMaxFxLanes);
    if (fxLanes.size() > maxLanes) fxLanes.resize(maxLanes);
    for (FxLane& l : fxLanes) {
        if (l.steps.size() < static_cast<size_t>(numSteps)) l.steps.resize(static_cast<size_t>(numSteps), 0.0f);
        for (float& v : l.steps) v = clampf(v, 0.0f, 1.0f);
    }
    const size_t maxNotes = static_cast<size_t>(song ? kMaxSongNotes : kMaxNotesPerPart);
    for (Row& r : rows)
        if (r.steps.size() < static_cast<size_t>(kMaxSteps)) r.steps.resize(kMaxSteps);
    if (audio.size() > static_cast<size_t>(kMaxAudioParts)) audio.resize(kMaxAudioParts);
    for (AudioPart& a : audio) {
        a.lengthSteps = std::clamp((a.lengthSteps + 15) / 16 * 16, 16, kMaxKeysSteps);
        if (!song) a.regions.clear();
        if (a.inserts.size() > static_cast<size_t>(kMaxInserts)) a.inserts.resize(kMaxInserts);
        for (AudioPart::Region& g : a.regions) {
            g.start = std::clamp(g.start, 0, kMaxSongSteps);
            g.length = std::clamp(g.length, 0, kMaxSongSteps - g.start);
        }
        if (a.sampleId < 0 || a.sampleId >= 64) a.sampleId = -1;
        a.volume = clampf(a.volume, 0.0f, 1.5f);
        a.pan = clampf(a.pan, -1.0f, 1.0f);
        a.trimStart = std::max(0.0f, a.trimStart);
        a.trimEnd = std::max(a.trimStart, a.trimEnd);
        a.nudge = clampf(a.nudge, -1.0f, 1.0f);
    }
    if (keys.size() > static_cast<size_t>(kMaxKeysParts)) keys.resize(kMaxKeysParts);
    for (KeysPart& k : keys) {
        int len = std::clamp((k.lengthSteps + 15) / 16 * 16, 16, maxLen);
        k.lengthSteps = len;
        if (k.notes.size() > maxNotes) k.notes.resize(maxNotes);
        if (k.inserts.size() > static_cast<size_t>(kMaxInserts)) k.inserts.resize(kMaxInserts);
        k.events.clear();
        k.events.reserve(k.notes.size() * 2);
        for (Note& n : k.notes) {
            n.pitch = std::clamp(n.pitch, 0, 127);
            n.velocity = clampf(n.velocity, 0.01f, 1.0f);
            n.start = clampf(n.start, 0.0f, len - 0.0625f);
            n.length = clampf(n.length, 0.0625f, len - n.start);
            // Swing pushes notes that start on an odd 1/16 step, like the drums.
            auto swung = [&](float t) {
                float r = std::round(t);
                if (std::fabs(t - r) < 1e-3f && (static_cast<int>(r) & 1)) return t + 0.5f * swing;
                return t;
            };
            float on = swung(n.start);
            float off = std::min(swung(n.start + n.length), static_cast<float>(len) - 0.001f);
            if (off <= on) off = std::min(on + 0.01f, static_cast<float>(len) - 0.0005f);
            k.events.push_back({on, n.pitch, n.velocity, true});
            k.events.push_back({off, n.pitch, 0.0f, false});
        }
        // Time order; at the same time, note-offs first so a repeated key restarts.
        std::stable_sort(k.events.begin(), k.events.end(), [](const KeysPart::Event& a, const KeysPart::Event& b) {
            if (a.pos != b.pos) return a.pos < b.pos;
            return !a.on && b.on;
        });
    }
}

bool Pattern::decode(const float* data, int size, Pattern& out) {
    if (!data || size < kHeaderSize) return false;
    const int version = static_cast<int>(data[0]);
    if (version < 1 || version > 7) return false;
    const int steps = static_cast<int>(data[1]);
    const int nRows = static_cast<int>(data[2]);
    if (steps < 1 || steps > kMaxSteps || nRows < 0 || nRows > kMaxRows) return false;
    const int rowSize = version >= 5 ? kRowSize : kRowSizeV4;
    if (size < kHeaderSize + nRows * rowSize) return false;
    for (int i = 0; i < kHeaderSize + nRows * rowSize; ++i)
        if (!std::isfinite(data[i])) return false;

    out.numSteps = steps;
    out.tempo = clampf(data[3], 40.0f, 300.0f);
    out.swing = clampf(data[4], 0.0f, 0.75f);
    out.masterVolume = clampf(data[5], 0.0f, 2.0f);
    out.rows.assign(nRows, Row{});
    const float* p = data + kHeaderSize;
    for (int r = 0; r < nRows; ++r, p += rowSize) {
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
        if (version >= 5) {
            row.voice.snap = clampf(p[10], 0.0f, 1.0f);
            row.choke = std::clamp(static_cast<int>(p[11]), 0, 8);
            for (int s = 0; s < kMaxSteps; ++s) {
                const float* q = p + 12 + s * 4;
                row.steps[s].velocity = clampf(q[0], 0.0f, 1.0f);
                row.steps[s].probability = clampf(q[1], 0.0f, 1.0f);
                row.steps[s].ratchet = std::clamp(static_cast<int>(q[2]), 1, 4);
                row.steps[s].nudge = clampf(q[3], -0.5f, 0.5f);
            }
        } else {
            // Older files: the FM metal hit kept its first sound.
            row.voice.snap = row.voice.type == SoundType::Perc ? 0.0f : 0.5f;
            for (int s = 0; s < kMaxSteps; ++s) {
                row.steps[s].velocity = clampf(p[10 + s * 2], 0.0f, 1.0f);
                row.steps[s].probability = clampf(p[11 + s * 2], 0.0f, 1.0f);
            }
        }
    }
    out.keys.clear();
    if (version >= 2) {
        const float* end = data + size;
        auto need = [&](long n) { return end - p >= n; };
        if (!need(1)) return false;
        int nParts = static_cast<int>(*p++);
        if (nParts < 0 || nParts > kMaxKeysParts) return false;
        for (int k = 0; k < nParts; ++k) {
            if (!need(6)) return false;
            KeysPart part;
            for (int i = 0; i < 6; ++i)
                if (!std::isfinite(p[i])) return false;
            part.lengthSteps = static_cast<int>(p[0]);
            part.volume = clampf(p[1], 0.0f, 1.5f);
            part.pan = clampf(p[2], -1.0f, 1.0f);
            part.mute = p[3] > 0.5f;
            part.solo = p[4] > 0.5f;
            int psize = static_cast<int>(p[5]);
            p += 6;
            if (psize < 0 || !need(psize + 1)) return false;
            if (!SynthPatch::decode(p, psize, part.patch)) return false;
            p += psize;
            int nNotes = static_cast<int>(*p++);
            if (nNotes < 0 || nNotes > kMaxNotesPerPart || !need(static_cast<long>(nNotes) * 4)) return false;
            part.notes.resize(nNotes);
            for (int i = 0; i < nNotes; ++i, p += 4) {
                for (int j = 0; j < 4; ++j)
                    if (!std::isfinite(p[j])) return false;
                part.notes[i] = {p[0], p[1], static_cast<int>(std::lround(p[2])), p[3]};
            }
            out.keys.push_back(std::move(part));
        }
    }
    out.audio.clear();
    if (version >= 3) {
        const float* end = data + size;
        if (end - p < 1 || !std::isfinite(*p)) return false;
        int nAudio = static_cast<int>(*p++);
        if (nAudio < 0 || nAudio > kMaxAudioParts || end - p < static_cast<long>(nAudio) * kAudioPartSize) return false;
        for (int a = 0; a < nAudio; ++a, p += kAudioPartSize) {
            for (int j = 0; j < kAudioPartSize; ++j)
                if (!std::isfinite(p[j])) return false;
            AudioPart ap;
            ap.sampleId = static_cast<int>(p[0]);
            ap.lengthSteps = static_cast<int>(p[1]);
            ap.volume = p[2];
            ap.pan = p[3];
            ap.mute = p[4] > 0.5f;
            ap.solo = p[5] > 0.5f;
            ap.trimStart = p[6];
            ap.trimEnd = p[7];
            ap.nudge = p[8];
            out.audio.push_back(ap);
        }
    }
    out.fxLanes.clear();
    if (version >= 4) {
        const float* end = data + size;
        if (end - p < 1 || !std::isfinite(*p)) return false;
        const int nLanes = static_cast<int>(*p++);
        if (nLanes < 0 || nLanes > kMaxFxLanes || end - p < static_cast<long>(nLanes) * kLaneSize) return false;
        for (int l = 0; l < nLanes; ++l, p += kLaneSize) {
            for (int j = 0; j < kLaneSize; ++j)
                if (!std::isfinite(p[j])) return false;
            const int type = static_cast<int>(p[0]);
            if (type < 0 || type >= static_cast<int>(FxType::Count)) return false;
            FxLane lane;
            lane.type = static_cast<FxType>(type);
            lane.enabled = p[1] > 0.5f;
            for (int j = 0; j < kFxParams; ++j) lane.p[j] = p[2 + j];
            lane.steps.assign(p + 2 + kFxParams, p + 2 + kFxParams + kMaxSteps);
            out.fxLanes.push_back(std::move(lane));
        }
    }
    out.drumVolume = 1.0f;
    out.drumPan = 0.0f;
    out.drumInserts.clear();
    if (version >= 6) {
        const float* end = data + size;
        auto readInserts = [&](std::vector<InsertSlot>& v) {
            if (end - p < 1 || !std::isfinite(*p)) return false;
            const int n = static_cast<int>(*p++);
            if (n < 0 || n > kMaxInserts || end - p < static_cast<long>(n) * kInsertSize) return false;
            v.clear();
            for (int i = 0; i < n; ++i, p += kInsertSize) {
                for (int j = 0; j < kInsertSize; ++j)
                    if (!std::isfinite(p[j])) return false;
                const int type = static_cast<int>(p[0]);
                if (type < 0 || type >= static_cast<int>(InsertType::Count)) return false;
                InsertSlot x;
                x.type = static_cast<InsertType>(type);
                x.enabled = p[1] > 0.5f;
                for (int j = 0; j < kInsertParams; ++j) x.p[j] = p[2 + j];
                v.push_back(x);
            }
            return true;
        };
        if (end - p < 2 || !std::isfinite(p[0]) || !std::isfinite(p[1])) return false;
        out.drumVolume = clampf(p[0], 0.0f, 1.5f);
        out.drumPan = clampf(p[1], -1.0f, 1.0f);
        p += 2;
        if (!readInserts(out.drumInserts)) return false;
        for (KeysPart& k : out.keys) if (!readInserts(k.inserts)) return false;
        for (AudioPart& a : out.audio) if (!readInserts(a.inserts)) return false;
    }
    if (version >= 7) {
        const float* end = data + size;
        if (end - p < static_cast<long>(out.keys.size())) return false;
        for (KeysPart& k : out.keys) {
            const float v = *p++;
            k.instrument = std::isfinite(v) && v >= 0.0f && v < 100000.0f ? static_cast<int>(v) : -1;
        }
    }
    out.prepare();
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
