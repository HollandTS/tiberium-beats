// Tiberium Beats - project data (what gets saved) and the engine encoding.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

import kotlinx.serialization.Serializable

const val MAX_STEPS = 32
const val MAX_ROWS = 16
const val MAX_AUDIO_PARTS = 8
const val AUDIO_SAMPLE_BASE = 16   // engine sample slot of the first mic part

/** A part that plays one mic recording (a "take") in time with the loop. */
@Serializable
data class AudioPartState(
    val name: String,
    val file: String? = null,          // file name inside the project's audio folder
    val lengthSteps: Int = 16,
    val volume: Float = 0.9f,
    val pan: Float = 0f,
    val mute: Boolean = false,
    val solo: Boolean = false,
    val trimStart: Float = 0f,         // seconds into the take
    val trimEnd: Float = 1000f,        // seconds into the take
    val nudge: Float = 0f,             // seconds, + plays later
    val inserts: List<InsertState> = emptyList()
)

enum class SoundType(val label: String) {
    Kick("Kick"),
    Snare("Snare"),
    Clap("Clap"),
    ClosedHat("Closed hat"),
    OpenHat("Open hat"),
    LowTom("Low tom"),
    HighTom("High tom"),
    Perc("FM Metal"),
    Sample("Sample"),
    Boom("808 Boom"),
    Ride("Ride"),
    Crash("Crash"),
    Rim("Rimshot"),
    Cowbell("Cowbell"),
    Anvil("Anvil"),
    Zap("Laser Zap"),
    Slam("Slam"),
    Shaker("Shaker");
}

@Serializable
data class StepState(
    val v: Float = 0f,   // velocity, 0 = off
    val p: Float = 1f,   // probability
    val r: Int = 1,      // roll: 1 = one hit, 2..4 = that many hits in the step
    val n: Float = 0f    // nudge: -0.5..0.5 of a step, early or late
)

@Serializable
data class RowState(
    val name: String,
    val sound: Int,
    val sampleFile: String? = null,  // file name inside the project's audio folder
    val volume: Float = 0.8f,
    val pan: Float = 0f,
    val tune: Float = 0f,
    val decay: Float = 0.5f,
    val tone: Float = 0.5f,
    val drive: Float = 0f,
    val mute: Boolean = false,
    val solo: Boolean = false,
    val steps: List<StepState> = List(MAX_STEPS) { StepState() },
    val snap: Float? = null,   // attack character; null = the old default for this sound
    val choke: Int = 0         // rows in the same group (1..8) cut each other off
) {
    val soundType: SoundType get() = SoundType.entries.getOrElse(sound) { SoundType.Kick }
    /** Older projects had no snap; the FM metal hit then sounded like snap 0. */
    val snapValue: Float get() = snap ?: if (soundType == SoundType.Perc) 0f else 0.5f
    fun step(i: Int): StepState = steps.getOrElse(i) { StepState() }
    fun withStep(i: Int, s: StepState): RowState {
        val list = steps.toMutableList()
        while (list.size < MAX_STEPS) list.add(StepState())
        list[i] = s
        return copy(steps = list)
    }
}

@Serializable
data class ProjectState(
    val version: Int = 1,
    val name: String = "My beat",
    val numSteps: Int = 16,
    val tempo: Float = 120f,
    val swing: Float = 0f,
    val masterVolume: Float = 1f,
    val kit: String = Kits.DEFAULT,
    val rows: List<RowState> = emptyList(),
    val exportBars: Int = 8,
    val glue: Float = 0.5f,
    val punch: Float = 0.5f,
    val air: Float = 1f,
    val monoBass: Boolean = true,
    val keys: List<KeysPartState> = emptyList(),
    val scaleRoot: Int = 9,           // 0 = C ... 9 = A
    val scale: String = "Minor",
    val audio: List<AudioPartState> = emptyList(),
    val fxLanes: List<FxLaneState> = emptyList(), // FX lanes on the drums, for the loop on screen
    val loops: List<LoopState> = emptyList(),   // every loop's steps and notes (see Song.kt)
    val currentLoop: Int = 0,                   // the loop on screen
    val song: SongState = SongState(),
    val drumVolume: Float = 1f,                 // all the drums, after their effects
    val drumPan: Float = 0f,
    val drumInserts: List<InsertState> = emptyList()
) {
    val scaleKind: Scale get() = Scale.entries.firstOrNull { it.name == scale } ?: Scale.Minor

    /** Flat encoding read by the C++ engine (see Pattern::decode). */
    fun encode(): FloatArray {
        val header = 6
        val rowSize = 12 + MAX_STEPS * 4
        val parts = keys.take(MAX_KEYS_PARTS).map { k ->
            val patch = k.patch.encode()
            val notes = k.notes.take(MAX_NOTES)
            val a = FloatArray(6 + patch.size + 1 + notes.size * 4)
            a[0] = k.lengthSteps.toFloat()
            a[1] = k.volume
            a[2] = k.pan
            a[3] = if (k.mute) 1f else 0f
            a[4] = if (k.solo) 1f else 0f
            a[5] = patch.size.toFloat()
            patch.copyInto(a, 6)
            var o = 6 + patch.size
            a[o++] = notes.size.toFloat()
            for (n in notes) {
                a[o++] = n.s; a[o++] = n.l; a[o++] = n.p.toFloat(); a[o++] = n.v
            }
            a
        }
        val drumSize = header + rows.size * rowSize
        val mics = audio.take(MAX_AUDIO_PARTS)
        val lanes = fxLanes.take(MAX_FX_LANES)
        val laneSize = 2 + 6 + MAX_STEPS
        val keysIns = keys.take(MAX_KEYS_PARTS).map { it.inserts.take(MAX_INSERTS) }
        val micIns = mics.map { it.inserts.take(MAX_INSERTS) }
        val drumIns = drumInserts.take(MAX_INSERTS)
        val insSize = 2 + INSERT_PARAMS
        val mixSize = 2 + (1 + drumIns.size * insSize) + keysIns.sumOf { 1 + it.size * insSize } + micIns.sumOf { 1 + it.size * insSize } +
            keysIns.size
        val out = FloatArray(drumSize + 1 + parts.sumOf { it.size } + 1 + mics.size * 9 + 1 + lanes.size * laneSize + mixSize)
        out[0] = 7f
        out[1] = numSteps.toFloat()
        out[2] = rows.size.toFloat()
        out[3] = tempo
        out[4] = swing
        out[5] = masterVolume
        rows.forEachIndexed { i, r ->
            val b = header + i * rowSize
            out[b] = r.sound.toFloat()
            out[b + 1] = if (r.soundType == SoundType.Sample && r.sampleFile != null) i.toFloat() else -1f
            out[b + 2] = r.volume
            out[b + 3] = r.pan
            out[b + 4] = r.tune
            out[b + 5] = r.decay
            out[b + 6] = r.tone
            out[b + 7] = r.drive
            out[b + 8] = if (r.mute) 1f else 0f
            out[b + 9] = if (r.solo) 1f else 0f
            out[b + 10] = r.snapValue
            out[b + 11] = r.choke.toFloat()
            for (s in 0 until MAX_STEPS) {
                val st = r.step(s)
                out[b + 12 + s * 4] = st.v
                out[b + 13 + s * 4] = st.p
                out[b + 14 + s * 4] = st.r.coerceIn(1, 4).toFloat()
                out[b + 15 + s * 4] = st.n.coerceIn(-0.5f, 0.5f)
            }
        }
        var o = drumSize
        out[o++] = parts.size.toFloat()
        for (a in parts) { a.copyInto(out, o); o += a.size }
        out[o++] = mics.size.toFloat()
        mics.forEachIndexed { i, m ->
            out[o++] = if (m.file != null) (AUDIO_SAMPLE_BASE + i).toFloat() else -1f
            out[o++] = m.lengthSteps.toFloat()
            out[o++] = m.volume
            out[o++] = m.pan
            out[o++] = if (m.mute) 1f else 0f
            out[o++] = if (m.solo) 1f else 0f
            out[o++] = m.trimStart
            out[o++] = m.trimEnd
            out[o++] = m.nudge
        }
        out[o++] = lanes.size.toFloat()
        for (l in lanes) {
            out[o++] = l.type.toFloat()
            out[o++] = if (l.enabled) 1f else 0f
            for (i in 0 until 6) out[o++] = l.params.getOrElse(i) { 0f }
            for (i in 0 until MAX_STEPS) out[o++] = l.step(i)
        }
        fun inserts(list: List<InsertState>) {
            out[o++] = list.size.toFloat()
            for (x in list) {
                out[o++] = x.kind.ordinal.toFloat()
                out[o++] = if (x.enabled) 1f else 0f
                for (i in 0 until INSERT_PARAMS) out[o++] = x.param(i)
            }
        }
        out[o++] = drumVolume
        out[o++] = drumPan
        inserts(drumIns)
        keysIns.forEach { inserts(it) }
        micIns.forEach { inserts(it) }
        keys.take(MAX_KEYS_PARTS).forEach { out[o++] = (Instruments.byKey(it.instrument)?.id ?: -1).toFloat() }
        return out
    }

    fun secondsForBars(bars: Int): Float = bars * 16f / (tempo / 60f * 4f)
}

enum class Fill(val label: String) {
    Every1("All"), Every2("Every 2"), Every4("Every 4"), Every8("Every 8"),
    Offbeats("Off-beats"), Invert("Invert"), Clear("Clear")
}

fun RowState.filled(numSteps: Int, fill: Fill, velocity: Float = 0.8f): RowState {
    var r = this
    for (s in 0 until numSteps) {
        val cur = r.step(s)
        val on = when (fill) {
            Fill.Every1 -> true
            Fill.Every2 -> s % 2 == 0
            Fill.Every4 -> s % 4 == 0
            Fill.Every8 -> s % 8 == 0
            Fill.Offbeats -> s % 4 == 2
            Fill.Clear -> false
            Fill.Invert -> cur.v <= 0f
        }
        r = r.withStep(s, if (on) StepState(if (fill == Fill.Invert || cur.v <= 0f) velocity else cur.v, 1f) else StepState(0f, 1f))
    }
    return r
}
