// Tiberium Beats - JNI bridge between Kotlin and the C++ engine.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <jni.h>

#include <memory>
#include <string>
#include <vector>

#include "audio_stream.h"
#include "tb/engine.h"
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
TB_JNI(jfloatArray, nativeExport)(JNIEnv* env, jobject, jfloatArray patternData, jint bars, jint sampleRate,
                                  jint bitDepth, jfloat targetLufs, jboolean normalize, jstring path,
                                  jobject progress) {
    std::vector<float> v = toVector(env, patternData);
    tb::Pattern p;
    if (!tb::Pattern::decode(v.data(), static_cast<int>(v.size()), p)) return nullptr;

    auto e = host().engine();
    std::array<std::shared_ptr<const tb::SampleBuffer>, tb::kMaxSamples> samples{};
    for (int i = 0; i < tb::kMaxSamples; ++i) samples[i] = e->sample(i);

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

    tb::ExportResult r = tb::renderSong(p, samples, opt, cb);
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
