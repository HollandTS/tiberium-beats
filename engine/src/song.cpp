// Tiberium Beats - a song: loops placed on a timeline, one track per part.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tb/song.h"

#include <algorithm>
#include <cmath>

namespace tb {

namespace {
int clipEnd(const Clip& c) { return c.start + c.length; }

bool validClip(const Clip& c, int numPatterns) {
    return c.start >= 0 && c.length > 0 && c.start + c.length <= kMaxSongSteps && c.pattern >= 0 &&
           c.pattern < numPatterns;
}
}  // namespace

int Song::lengthSteps() const {
    int end = 0;
    for (const Clip& c : drums) end = std::max(end, clipEnd(c));
    for (const auto& t : keys) for (const Clip& c : t) end = std::max(end, clipEnd(c));
    for (const auto& t : audio) for (const Clip& c : t) end = std::max(end, clipEnd(c));
    end = (end + 15) / 16 * 16;
    return std::clamp(end, 16, kMaxSongSteps);
}

Pattern Song::flatten() const {
    Pattern out;
    if (patterns.empty()) return out;
    const int n = static_cast<int>(patterns.size());
    const int len = lengthSteps();
    out = patterns[0];
    out.song = true;
    out.numSteps = len;

    // Drums: copy each block's steps into the song's row, repeating the loop.
    for (Row& r : out.rows) r.steps.assign(static_cast<size_t>(len), Step{});
    for (const Clip& c : drums) {
        if (!validClip(c, n)) continue;
        const Pattern& q = patterns[static_cast<size_t>(c.pattern)];
        const int qs = std::max(1, q.numSteps);
        const int end = std::min(clipEnd(c), len);
        for (size_t r = 0; r < out.rows.size() && r < q.rows.size(); ++r) {
            const auto& src = q.rows[r].steps;
            for (int s = c.start; s < end; ++s) {
                const int local = (s - c.start) % qs;
                if (local < static_cast<int>(src.size())) out.rows[r].steps[static_cast<size_t>(s)] = src[static_cast<size_t>(local)];
            }
        }
    }

    // FX lanes: every loop's lanes, each painted only where that loop's drum blocks are.
    out.fxLanes.clear();
    std::vector<int> laneBase(static_cast<size_t>(n), -1);
    for (const Clip& c : drums) {
        if (!validClip(c, n)) continue;
        const Pattern& q = patterns[static_cast<size_t>(c.pattern)];
        if (q.fxLanes.empty()) continue;
        if (laneBase[static_cast<size_t>(c.pattern)] < 0) {
            if (out.fxLanes.size() + q.fxLanes.size() > static_cast<size_t>(kMaxSongFxLanes)) continue;
            laneBase[static_cast<size_t>(c.pattern)] = static_cast<int>(out.fxLanes.size());
            for (const FxLane& l : q.fxLanes) {
                FxLane copy = l;
                copy.steps.assign(static_cast<size_t>(len), 0.0f);
                out.fxLanes.push_back(std::move(copy));
            }
        }
        const int base = laneBase[static_cast<size_t>(c.pattern)];
        const int qs = std::max(1, q.numSteps);
        const int end = std::min(clipEnd(c), len);
        for (size_t k = 0; k < q.fxLanes.size(); ++k) {
            const auto& src = q.fxLanes[k].steps;
            auto& dst = out.fxLanes[static_cast<size_t>(base) + k].steps;
            for (int s = c.start; s < end; ++s) {
                const int local = (s - c.start) % qs;
                if (local < static_cast<int>(src.size())) dst[static_cast<size_t>(s)] = src[static_cast<size_t>(local)];
            }
        }
    }

    // Keyboard parts: place each block's notes, repeated, cut at the block's end.
    for (size_t i = 0; i < out.keys.size(); ++i) {
        KeysPart& k = out.keys[i];
        k.notes.clear();
        k.lengthSteps = len;
        if (i >= keys.size()) continue;
        for (const Clip& c : keys[i]) {
            if (!validClip(c, n)) continue;
            const Pattern& q = patterns[static_cast<size_t>(c.pattern)];
            if (i >= q.keys.size()) continue;
            const KeysPart& src = q.keys[i];
            const int partLen = std::max(16, src.lengthSteps);
            const int end = std::min(clipEnd(c), len);
            for (int at = c.start; at < end; at += partLen) {
                for (const Note& note : src.notes) {
                    const float start = static_cast<float>(at) + note.start;
                    if (start >= static_cast<float>(end)) continue;
                    if (k.notes.size() >= static_cast<size_t>(kMaxSongNotes)) break;
                    Note m = note;
                    m.start = start;
                    m.length = std::min(note.length, static_cast<float>(end) - start);
                    k.notes.push_back(m);
                }
            }
        }
    }

    // Mic parts: the take plays inside its blocks only.
    for (size_t i = 0; i < out.audio.size(); ++i) {
        AudioPart& a = out.audio[i];
        a.regions.clear();
        if (i < audio.size())
            for (const Clip& c : audio[i])
                if (validClip(c, n) && c.start < len) a.regions.push_back({c.start, std::min(c.length, len - c.start)});
        // No blocks: keep it silent rather than looping everywhere.
        if (a.regions.empty()) a.sampleId = -1;
    }
    return out;
}

std::vector<float> Song::encode() const {
    std::vector<float> d;
    d.push_back(1.0f);
    d.push_back(static_cast<float>(patterns.size()));
    for (const Pattern& p : patterns) {
        std::vector<float> e = p.encode();
        d.push_back(static_cast<float>(e.size()));
        d.insert(d.end(), e.begin(), e.end());
    }
    auto track = [&](const std::vector<Clip>& t) {
        d.push_back(static_cast<float>(t.size()));
        for (const Clip& c : t) {
            d.push_back(static_cast<float>(c.start));
            d.push_back(static_cast<float>(c.length));
            d.push_back(static_cast<float>(c.pattern));
        }
    };
    track(drums);
    d.push_back(static_cast<float>(keys.size()));
    for (const auto& t : keys) track(t);
    d.push_back(static_cast<float>(audio.size()));
    for (const auto& t : audio) track(t);
    return d;
}

bool Song::decode(const float* data, int size, Song& out) {
    if (!data || size < 2) return false;
    const float* p = data;
    const float* end = data + size;
    auto take = [&](float& v) {
        if (p >= end || !std::isfinite(*p)) return false;
        v = *p++;
        return true;
    };
    float f = 0;
    if (!take(f) || static_cast<int>(f) != 1) return false;
    if (!take(f)) return false;
    const int np = static_cast<int>(f);
    if (np < 1 || np > kMaxSongPatterns) return false;
    out = Song{};
    out.patterns.resize(static_cast<size_t>(np));
    for (int i = 0; i < np; ++i) {
        if (!take(f)) return false;
        const int sz = static_cast<int>(f);
        if (sz < 1 || sz > end - p) return false;
        if (!Pattern::decode(p, sz, out.patterns[static_cast<size_t>(i)])) return false;
        p += sz;
    }
    auto track = [&](std::vector<Clip>& t) {
        float v = 0;
        if (!take(v)) return false;
        const int nc = static_cast<int>(v);
        if (nc < 0 || nc > kMaxClipsPerTrack || end - p < static_cast<long>(nc) * 3) return false;
        for (int c = 0; c < nc; ++c) {
            Clip clip;
            float a = 0, b = 0, q = 0;
            if (!take(a) || !take(b) || !take(q)) return false;
            clip.start = static_cast<int>(a);
            clip.length = static_cast<int>(b);
            clip.pattern = static_cast<int>(q);
            if (validClip(clip, np)) t.push_back(clip);
        }
        return true;
    };
    if (!track(out.drums)) return false;
    if (!take(f)) return false;
    const int nk = static_cast<int>(f);
    if (nk < 0 || nk > kMaxKeysParts) return false;
    out.keys.resize(static_cast<size_t>(nk));
    for (auto& t : out.keys) if (!track(t)) return false;
    if (!take(f)) return false;
    const int na = static_cast<int>(f);
    if (na < 0 || na > kMaxAudioParts) return false;
    out.audio.resize(static_cast<size_t>(na));
    for (auto& t : out.audio) if (!track(t)) return false;
    return true;
}

}  // namespace tb
