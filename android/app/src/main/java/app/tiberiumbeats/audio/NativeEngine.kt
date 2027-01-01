// Tiberium Beats - Kotlin side of the native sound engine.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.audio

/** Called during export with progress 0..1. Return false to cancel. */
fun interface ExportProgress {
    fun onProgress(fraction: Float): Boolean
}

object NativeEngine {
    init {
        System.loadLibrary("tiberium")
    }

    external fun nativeStart(): Boolean
    external fun nativeStop()
    external fun nativeSetPattern(data: FloatArray): Boolean
    external fun nativePlay()
    external fun nativeStopPlayback()
    external fun nativePreview(row: Int, velocity: Float)
    external fun nativeCurrentStep(): Int
    external fun nativeMeter(out: FloatArray)
    external fun nativeSetSample(id: Int, left: FloatArray, right: FloatArray?, sampleRate: Float)
    external fun nativeClearSample(id: Int)
    external fun nativeSetMaster(glue: Float, clip: Float, air: Float, monoBassHz: Float)
    external fun nativeCollectGarbage()
    external fun nativeExport(
        pattern: FloatArray,
        bars: Int,
        sampleRate: Int,
        bitDepth: Int,
        targetLufs: Float,
        normalize: Boolean,
        path: String,
        progress: ExportProgress?
    ): FloatArray?

    // Keyboard parts and the synth
    external fun nativeNoteOn(part: Int, pitch: Int, velocity: Float)
    external fun nativeNoteOff(part: Int, pitch: Int)
    external fun nativePosition(): Float
    external fun nativeParamTable(): FloatArray
    external fun nativeSynthStrings(which: Int): Array<String>
    external fun nativeFactoryPatch(index: Int): FloatArray?
    external fun nativeTableShape(table: Int, pos: Float, points: Int): FloatArray?

    // Song
    external fun nativeSetSong(data: FloatArray): Boolean
    external fun nativeExportSong(
        data: FloatArray, sampleRate: Int, bitDepth: Int, targetLufs: Float, normalize: Boolean,
        path: String, progress: ExportProgress?
    ): FloatArray?

    // Mic recording
    external fun nativeInputStart(): Boolean
    external fun nativeInputStop()
    external fun nativeInputLevel(): Float
    external fun nativeSetClick(untilStep: Float)
    external fun nativeLatencyTestStart(): Boolean
    external fun nativeLatencyTestPoll(): FloatArray?
    external fun nativeArmTake(startStep: Int, lengthSteps: Int)
    external fun nativePollTake(offsetMs: Float): Int
    external fun nativeCancelTake()
    external fun nativeTakeOverview(points: Int): FloatArray?
    external fun nativeTakeSeconds(): Float
    external fun nativeKeepTake(slot: Int, path: String): Boolean
}
