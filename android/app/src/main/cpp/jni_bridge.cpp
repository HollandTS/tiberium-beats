// Tiberium Beats - JNI bridge between Kotlin and the C++ engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <jni.h>

#include <memory>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <mutex>

#include "audio_stream.h"
#include "tb/engine.h"
#include "tb/song.h"
#include "tb/synth.h"
#include "tb/wavetable.h"
#include "tb/wav_writer.h"

namespace {
AudioHost& host() {
    static AudioHost h;
    return h;
}

std::vector<float> toVector(JNIEnv* env, jfloatArray a) {
    std::vector<float> v;
    if (!a) return v;
    const jsize n = env->GetArrayLength(a);
    v.resize(static_cast<size_t>(n));
    env->GetFloatArrayRegion(a, 0, n, v.data());
    return v;
}
}  // namespace

#define TB_JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_app_tiberiumbeats_audio_NativeEngine_##name

TB_JNI(jboolean, nativeStart)(JNIEnv*, jobject) { return host().start() ? JNI_TRUE : JNI_FALSE; }

TB_JNI(void, nativeStop)(JNIEnv*, jobject) { host().stop(); }

TB_JNI(jboolean, nativeSetPattern)(JNIEnv* env, jobject, jfloatArray data) {
    std::vector<float> v = toVector(env, data);
    tb::Pattern p;
    if (!tb::Pattern::decode(v.data(), static_cast<int>(v.size()), p)) return JNI_FALSE;
    host().engine()->setPattern(p);
    return JNI_TRUE;
}

TB_JNI(void, nativePlay)(JNIEnv*, jobject) { host().engine()->play(); }

TB_JNI(void, nativeStopPlayback)(JNIEnv*, jobject) { host().engine()->stop(); }

TB_JNI(void, nativePreview)(JNIEnv*, jobject, jint row, jfloat velocity) {
    host().engine()->preview(row, velocity);
}

TB_JNI(jint, nativeCurrentStep)(JNIEnv*, jobject) { return host().engine()->currentStep(); }

TB_JNI(void, nativeMeter)(JNIEnv* env, jobject, jfloatArray out) {
    auto e = host().engine();
    const float v[3] = {e->peakLeft(), e->peakRight(), e->gainReductionDb()};
    if (out && env->GetArrayLength(out) >= 3) env->SetFloatArrayRegion(out, 0, 3, v);
}

// Fills out with, for each track (0 drums, 1..8 keyboard parts, 9..16 mic parts), its peak level
// since the last call, then for each track its effect slots' gain reduction in dB.
TB_JNI(void, nativeTrackMeters)(JNIEnv* env, jobject, jfloatArray out) {
    constexpr int kT = tb::Engine::kTracks;
    float v[kT * (1 + tb::kMaxInserts)];
    auto e = host().engine();
    for (int t = 0; t < kT; ++t) {
        v[t] = e->takeTrackPeak(t);
        for (int k = 0; k < tb::kMaxInserts; ++k) v[kT + t * tb::kMaxInserts + k] = e->insertReduction(t, k);
    }
    const int n = static_cast<int>(sizeof(v) / sizeof(v[0]));
    if (out && env->GetArrayLength(out) >= n) env->SetFloatArrayRegion(out, 0, n, v);
}

// ------------------------------------------------------------------ recorded instruments

namespace {
std::mutex gInstMutex;
std::shared_ptr<tb::Instrument> gPending[tb::kMaxInstruments];

int16_t toPcm16(float v) {
    v = std::max(-1.0f, std::min(1.0f, v));
    return static_cast<int16_t>(std::lround(v * 32767.0f));
}
}  // namespace

// Starts building an instrument for slot; add its notes with nativeInstrumentZone, then commit.
TB_JNI(void, nativeInstrumentBegin)(JNIEnv*, jobject, jint slot, jint id, jfloat release, jfloat gain) {
    if (slot < 0 || slot >= tb::kMaxInstruments) return;
    std::lock_guard<std::mutex> lock(gInstMutex);
    auto inst = std::make_shared<tb::Instrument>();
    inst->id = id;
    inst->release = std::max(0.01f, std::min(5.0f, release));
    inst->gain = std::max(0.0f, std::min(4.0f, gain));
    gPending[slot] = inst;
}

TB_JNI(void, nativeInstrumentZone)(JNIEnv* env, jobject, jint slot, jint key, jfloat sampleRate,
                                    jfloatArray left, jfloatArray right) {
    if (slot < 0 || slot >= tb::kMaxInstruments || !left) return;
    std::lock_guard<std::mutex> lock(gInstMutex);
    auto& inst = gPending[slot];
    if (!inst) return;
    tb::InstrumentZone z;
    z.key = std::max(0, std::min(127, static_cast<int>(key)));
    z.sampleRate = sampleRate > 1000.0f ? sampleRate : 44100.0f;
    std::vector<float> l = toVector(env, left);
    std::vector<float> r = right ? toVector(env, right) : std::vector<float>{};
    z.left.resize(l.size());
    for (size_t i = 0; i < l.size(); ++i) z.left[i] = toPcm16(l[i]);
    if (r.size() == l.size()) {
        z.right.resize(r.size());
        for (size_t i = 0; i < r.size(); ++i) z.right[i] = toPcm16(r[i]);
    }
    inst->zones.push_back(std::move(z));
}

TB_JNI(jboolean, nativeInstrumentCommit)(JNIEnv*, jobject, jint slot) {
    if (slot < 0 || slot >= tb::kMaxInstruments) return JNI_FALSE;
    std::shared_ptr<tb::Instrument> inst;
    {
        std::lock_guard<std::mutex> lock(gInstMutex);
        inst = std::move(gPending[slot]);
    }
    if (!inst || inst->zones.empty()) return JNI_FALSE;
    std::sort(inst->zones.begin(), inst->zones.end(), [](const tb::InstrumentZone& a, const tb::InstrumentZone& b) { return a.key < b.key; });
    host().engine()->setInstrument(slot, inst);
    return JNI_TRUE;
}

TB_JNI(void, nativeClearInstrument)(JNIEnv*, jobject, jint slot) {
    host().engine()->setInstrument(slot, nullptr);
}

TB_JNI(void, nativeSetSample)(JNIEnv* env, jobject, jint id, jfloatArray left, jfloatArray right,
                               jfloat sampleRate) {
    auto s = std::make_shared<tb::SampleBuffer>();
    s->left = toVector(env, left);
    s->right = toVector(env, right);
    if (s->right.size() != s->left.size()) s->right.clear();
    s->sampleRate = sampleRate > 1000.0f ? sampleRate : 48000.0f;
    host().engine()->setSample(id, s->left.empty() ? nullptr : s);
}

TB_JNI(void, nativeClearSample)(JNIEnv*, jobject, jint id) { host().engine()->setSample(id, nullptr); }

TB_JNI(void, nativeSetMaster)(JNIEnv*, jobject, jfloat glue, jfloat clip, jfloat air, jfloat monoBassHz) {
    auto e = host().engine();
    tb::MasterSettings m = e->master();
    m.glueAmount = glue;
    m.clipAmount = clip;
    m.airDb = air;
    m.monoBassHz = monoBassHz;
    e->setMaster(m);
}

TB_JNI(void, nativeCollectGarbage)(JNIEnv*, jobject) { host().engine()->collectGarbage(); }

// Renders the whole song to a WAV file. Returns [lufs, truePeakDb, seconds],
// or null if it failed or was cancelled.
static jfloatArray exportPattern(JNIEnv* env, const tb::Pattern& p, jint bars, jint sampleRate, jint bitDepth,
                                 jfloat targetLufs, jboolean normalize, jstring path, jobject progress) {
    auto e = host().engine();
    std::array<std::shared_ptr<const tb::SampleBuffer>, tb::kMaxSamples> samples{};
    for (int i = 0; i < tb::kMaxSamples; ++i) samples[i] = e->sample(i);
    tb::InstrumentSet instruments{};
    for (int i = 0; i < tb::kMaxInstruments; ++i) instruments[static_cast<size_t>(i)] = e->instrument(i);

    tb::ExportOptions opt;
    opt.sampleRate = static_cast<float>(sampleRate);
    opt.bars = bars;
    opt.targetLufs = targetLufs;
    opt.normalize = normalize == JNI_TRUE;
    opt.master = e->master();

    jmethodID onProgress = nullptr;
    if (progress) {
        jclass cls = env->GetObjectClass(progress);
        onProgress = env->GetMethodID(cls, "onProgress", "(F)Z");
        env->DeleteLocalRef(cls);
    }
    auto cb = [&](float f) -> bool {
        if (!onProgress) return true;
        jboolean keep = env->CallBooleanMethod(progress, onProgress, f);
        if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
        return keep == JNI_TRUE;
    };

    tb::ExportResult r = tb::renderSong(p, samples, opt, cb, instruments);
    if (r.cancelled || r.left.empty()) return nullptr;

    const char* cpath = env->GetStringUTFChars(path, nullptr);
    std::string spath(cpath ? cpath : "");
    if (cpath) env->ReleaseStringUTFChars(path, cpath);
    const tb::WavFormat fmt = bitDepth == 16 ? tb::WavFormat::Pcm16
                            : bitDepth == 32 ? tb::WavFormat::Float32 : tb::WavFormat::Pcm24;
    if (!tb::writeWav(spath, r.left.data(), r.right.data(), static_cast<long>(r.left.size()), sampleRate, fmt))
        return nullptr;

    const float out[3] = {static_cast<float>(r.loudness.integratedLufs), static_cast<float>(r.loudness.truePeakDb),
                          static_cast<float>(r.left.size()) / static_cast<float>(sampleRate)};
    jfloatArray result = env->NewFloatArray(3);
    env->SetFloatArrayRegion(result, 0, 3, out);
    return result;
}

TB_JNI(jfloatArray, nativeExport)(JNIEnv* env, jobject, jfloatArray patternData, jint bars, jint sampleRate,
                                  jint bitDepth, jfloat targetLufs, jboolean normalize, jstring path,
                                  jobject progress) {
    std::vector<float> v = toVector(env, patternData);
    tb::Pattern p;
    if (!tb::Pattern::decode(v.data(), static_cast<int>(v.size()), p)) return nullptr;
    return exportPattern(env, p, bars, sampleRate, bitDepth, targetLufs, normalize, path, progress);
}

// ------------------------------------------------------------------ song

// Plays the song (loops on the timeline) instead of one loop.
TB_JNI(jboolean, nativeSetSong)(JNIEnv* env, jobject, jfloatArray data) {
    std::vector<float> v = toVector(env, data);
    tb::Song song;
    if (!tb::Song::decode(v.data(), static_cast<int>(v.size()), song)) return JNI_FALSE;
    host().engine()->setPattern(song.flatten());
    return JNI_TRUE;
}

// Renders the whole song to a WAV file, like nativeExport.
TB_JNI(jfloatArray, nativeExportSong)(JNIEnv* env, jobject, jfloatArray data, jint sampleRate, jint bitDepth,
                                      jfloat targetLufs, jboolean normalize, jstring path, jobject progress) {
    std::vector<float> v = toVector(env, data);
    tb::Song song;
    if (!tb::Song::decode(v.data(), static_cast<int>(v.size()), song)) return nullptr;
    tb::Pattern p = song.flatten();
    return exportPattern(env, p, p.numSteps / 16, sampleRate, bitDepth, targetLufs, normalize, path, progress);
}

// ------------------------------------------------------------------ keyboard parts and synth

TB_JNI(void, nativeNoteOn)(JNIEnv*, jobject, jint part, jint pitch, jfloat velocity) {
    host().engine()->noteOn(part, pitch, velocity);
}

TB_JNI(void, nativeNoteOff)(JNIEnv*, jobject, jint part, jint pitch) { host().engine()->noteOff(part, pitch); }

TB_JNI(jfloat, nativePosition)(JNIEnv*, jobject) { return host().engine()->positionSteps(); }

// Per knob: min, max, default, skew, kind, modulatable (6 floats each).
TB_JNI(jfloatArray, nativeParamTable)(JNIEnv* env, jobject) {
    std::vector<float> v;
    v.reserve(tb::kNumSynthParams * 6);
    for (int p = 0; p < tb::kNumSynthParams; ++p) {
        const tb::ParamInfo& i = tb::paramInfo(p);
        v.push_back(i.min);
        v.push_back(i.max);
        v.push_back(i.def);
        v.push_back(i.skew);
        v.push_back(static_cast<float>(static_cast<int>(i.kind)));
        v.push_back(i.modulatable ? 1.0f : 0.0f);
    }
    jfloatArray out = env->NewFloatArray(static_cast<jsize>(v.size()));
    env->SetFloatArrayRegion(out, 0, static_cast<jsize>(v.size()), v.data());
    return out;
}

// 0 = knob ids, 1 = knob names, 2 = modulation sources, 3 = wavetable names, 4 = factory sound names.
TB_JNI(jobjectArray, nativeSynthStrings)(JNIEnv* env, jobject, jint which) {
    std::vector<std::string> s;
    switch (which) {
        case 0: for (int p = 0; p < tb::kNumSynthParams; ++p) s.emplace_back(tb::paramInfo(p).id); break;
        case 1: for (int p = 0; p < tb::kNumSynthParams; ++p) s.emplace_back(tb::paramInfo(p).name); break;
        case 2:
            for (int m = 0; m < static_cast<int>(tb::ModSource::Count); ++m)
                s.emplace_back(tb::modSourceName(static_cast<tb::ModSource>(m)));
            break;
        case 3: for (int t = 0; t < tb::kNumBuiltinTables; ++t) s.emplace_back(tb::builtinTableName(t)); break;
        case 4: for (const auto& p : tb::factoryPatches()) s.push_back(p.name); break;
        default: break;
    }
    jclass str = env->FindClass("java/lang/String");
    jobjectArray out = env->NewObjectArray(static_cast<jsize>(s.size()), str, nullptr);
    for (size_t i = 0; i < s.size(); ++i) {
        jstring js = env->NewStringUTF(s[i].c_str());
        env->SetObjectArrayElement(out, static_cast<jsize>(i), js);
        env->DeleteLocalRef(js);
    }
    return out;
}

TB_JNI(jfloatArray, nativeFactoryPatch)(JNIEnv* env, jobject, jint index) {
    static const std::vector<tb::SynthPatch> patches = tb::factoryPatches();
    if (index < 0 || index >= static_cast<jint>(patches.size())) return nullptr;
    std::vector<float> v = patches[static_cast<size_t>(index)].encode();
    jfloatArray out = env->NewFloatArray(static_cast<jsize>(v.size()));
    env->SetFloatArrayRegion(out, 0, static_cast<jsize>(v.size()), v.data());
    return out;
}

// One cycle of a wavetable at a position, for drawing its shape.
TB_JNI(jfloatArray, nativeTableShape)(JNIEnv* env, jobject, jint table, jfloat pos, jint points) {
    const auto& tables = tb::builtinTables();
    if (table < 0 || table >= static_cast<jint>(tables.size()) || points < 2 || points > 4096) return nullptr;
    std::vector<float> v(static_cast<size_t>(points));
    for (int i = 0; i < points; ++i)
        v[static_cast<size_t>(i)] = tables[static_cast<size_t>(table)]->sample(0, pos, static_cast<double>(i) / points);
    jfloatArray out = env->NewFloatArray(points);
    env->SetFloatArrayRegion(out, 0, points, v.data());
    return out;
}

// ------------------------------------------------------------------ mic recording

TB_JNI(jboolean, nativeInputStart)(JNIEnv*, jobject) { return host().startInput() ? JNI_TRUE : JNI_FALSE; }

TB_JNI(void, nativeInputStop)(JNIEnv*, jobject) { host().stopInput(); }

TB_JNI(jfloat, nativeInputLevel)(JNIEnv*, jobject) { return host().inputLevel(); }

// Clicks on each beat while the play position is below untilStep (negative = off).
TB_JNI(void, nativeSetClick)(JNIEnv*, jobject, jfloat untilStep) { host().engine()->setClick(untilStep); }

TB_JNI(jboolean, nativeLatencyTestStart)(JNIEnv*, jobject) {
    return host().startLatencyTest() ? JNI_TRUE : JNI_FALSE;
}

// Returns null while running, or [state, found, correctionMs, spreadMs] where
// state is 1 for a good result, 0 for an unsure one and -1 if it could not run.
TB_JNI(jfloatArray, nativeLatencyTestPoll)(JNIEnv* env, jobject) {
    tb::LatencyResult r;
    const int s = host().pollLatencyTest(r);
    if (s == 0) return nullptr;
    const float v[4] = {s < 0 ? -1.0f : (r.ok ? 1.0f : 0.0f), static_cast<float>(r.found),
                        static_cast<float>(r.correctionMs), static_cast<float>(r.spreadMs)};
    jfloatArray out = env->NewFloatArray(4);
    env->SetFloatArrayRegion(out, 0, 4, v);
    return out;
}

TB_JNI(void, nativeArmTake)(JNIEnv*, jobject, jint startStep, jint lengthSteps) {
    host().armTake(startStep, lengthSteps);
}

// -1 failed, 0 still recording, 1 ready.
TB_JNI(jint, nativePollTake)(JNIEnv*, jobject, jfloat offsetMs) { return host().pollTake(offsetMs); }

TB_JNI(void, nativeCancelTake)(JNIEnv*, jobject) { host().cancelTake(); }

// A small picture of the finished take: the peak of each slice.
TB_JNI(jfloatArray, nativeTakeOverview)(JNIEnv* env, jobject, jint points) {
    const auto& t = host().take();
    if (t.empty() || points < 1 || points > 4096) return nullptr;
    std::vector<float> o = tb::overview(t.data(), static_cast<int64_t>(t.size()), points);
    jfloatArray out = env->NewFloatArray(points);
    env->SetFloatArrayRegion(out, 0, points, o.data());
    return out;
}

TB_JNI(jfloat, nativeTakeSeconds)(JNIEnv*, jobject) {
    const auto& t = host().take();
    return t.empty() ? 0.0f : static_cast<float>(t.size()) / host().takeSampleRate();
}

// Saves the finished take as a 24-bit WAV at `path` and loads it into sample slot `slot`.
TB_JNI(jboolean, nativeKeepTake)(JNIEnv* env, jobject, jint slot, jstring path) {
    const auto& t = host().take();
    if (t.empty() || slot < 0 || slot >= tb::kMaxSamples) return JNI_FALSE;
    const char* cpath = env->GetStringUTFChars(path, nullptr);
    std::string spath(cpath ? cpath : "");
    if (cpath) env->ReleaseStringUTFChars(path, cpath);
    const int rate = static_cast<int>(host().takeSampleRate());
    if (!tb::writeWav(spath, t.data(), t.data(), static_cast<long>(t.size()), rate, tb::WavFormat::Pcm24))
        return JNI_FALSE;
    auto s = std::make_shared<tb::SampleBuffer>();
    s->left = t;
    s->sampleRate = static_cast<float>(rate);
    host().engine()->setSample(slot, s);
    return JNI_TRUE;
}
