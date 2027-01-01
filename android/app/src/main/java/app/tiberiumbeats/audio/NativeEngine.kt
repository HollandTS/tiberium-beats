// Tiberium Beats - Kotlin side of the native sound engine.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.audio

/** Called during export with progress 0..1. Return false to cancel. */
fun interface ExportProgress {
    fun onProgress(fraction: Float): Boolean
}

/** Tracks: 0 drums, 1..8 keyboard parts, 9..16 mic parts. */
const val TRACKS = 17
const val TRACK_METER_SIZE = TRACKS * 5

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
    /** Per track peaks, then effect gain reductions; see [TRACK_METER_SIZE]. */
    external fun nativeTrackMeters(out: FloatArray)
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

    // Recorded instruments: begin, add each note's recording, then commit.
    external fun nativeInstrumentBegin(slot: Int, id: Int, release: Float, gain: Float)
    external fun nativeInstrumentZone(slot: Int, key: Int, sampleRate: Float, left: FloatArray, right: FloatArray?)
    external fun nativeInstrumentCommit(slot: Int): Boolean
    external fun nativeClearInstrument(slot: Int)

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
