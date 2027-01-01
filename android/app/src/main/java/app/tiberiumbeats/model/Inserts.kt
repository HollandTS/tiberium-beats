// Tiberium Beats - effects on a whole track (inserts), from Riffinery's track effects.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

import kotlinx.serialization.Serializable

const val MAX_INSERTS = 4
const val INSERT_PARAMS = 8

private val SYNC = listOf(
    0.5f to "1/32", 2f / 3f to "1/16 triplet", 1f to "1/16", 4f / 3f to "1/8 triplet", 1.5f to "1/16 dotted",
    2f to "1/8", 8f / 3f to "1/4 triplet", 3f to "1/8 dotted", 4f to "1/4", 6f to "1/4 dotted", 8f to "1/2",
    16f to "1 bar", 32f to "2 bars"
)
private fun choice(label: String, vararg o: Pair<Float, String>) = FxParam(label, options = o.toList())
private fun sync(label: String, minSteps: Float = 0f) = FxParam(label, options = SYNC.filter { it.first >= minSteps })
private fun hz(label: String, min: Float, max: Float) = FxParam(label, min, max, unit = " Hz", whole = true)
private fun db(label: String, min: Float, max: Float) = FxParam(label, min, max, unit = " dB")

/** The order matches InsertType in the C++ engine. Settings are in the order of inserts.h. */
enum class InsertType(val label: String, val color: Long, val params: List<FxParam>) {
    Eq("EQ", 0xFF4CC9F0, listOf(
        hz("Low cut", 20f, 1000f), db("Low (100 Hz)", -15f, 15f), hz("Mid frequency", 150f, 8000f),
        db("Mid", -15f, 15f), FxParam("Mid width (Q)", 0.3f, 6f), db("High (8 kHz)", -15f, 15f), hz("High cut", 1000f, 20000f))),
    Comp("Compressor", 0xFFFFD24A, listOf(
        db("Threshold", -60f, 0f), FxParam("Ratio", 1f, 20f, unit = ":1"), FxParam("Attack", 0.1f, 100f, unit = " ms"),
        FxParam("Release", 10f, 1000f, unit = " ms", whole = true), db("Knee", 0f, 30f), db("Makeup gain", 0f, 24f),
        FxParam("Mix (parallel)"))),
    Amp("Guitar Amp", 0xFFFF7B54, listOf(
        choice("Character", 0f to "Clean", 1f to "Crunch", 2f to "Lead", 3f to "High gain"),
        FxParam("Gain"), db("Bass", -12f, 12f), db("Middle", -12f, 12f), db("Treble", -12f, 12f),
        choice("Speaker", 0f to "1×12 combo", 1f to "4×12 stack", 2f to "Small radio", 3f to "None (direct)"),
        db("Output", -24f, 12f))),
    Drive("Drive", 0xFFEF476F, listOf(
        choice("Type", 0f to "Overdrive", 1f to "Distortion", 2f to "Fuzz", 3f to "Tape saturation"),
        FxParam("Drive"), hz("Tone", 500f, 16000f), db("Output", -24f, 12f), FxParam("Mix"))),
    Chorus("Chorus / Flanger", 0xFF7BDFF2, listOf(
        choice("Type", 0f to "Chorus", 1f to "Flanger", 2f to "Vibrato"),
        FxParam("Speed", 0.05f, 8f, unit = " Hz"), FxParam("Depth"), FxParam("Feedback", 0f, 0.9f), FxParam("Mix"))),
    Phaser("Phaser", 0xFFC77DFF, listOf(
        FxParam("Speed", 0.05f, 6f, unit = " Hz"), FxParam("Depth"),
        choice("Stages", 2f to "2", 4f to "4", 6f to "6", 8f to "8", 12f to "12"),
        FxParam("Feedback", 0f, 0.85f), hz("Center", 200f, 3000f), FxParam("Mix"))),
    Trem("Tremolo / Auto-pan", 0xFF8AC926, listOf(
        choice("Type", 0f to "Tremolo (volume)", 1f to "Auto-pan"), sync("Speed"),
        choice("Shape", 0f to "Smooth", 1f to "Triangle", 2f to "Chop"), FxParam("Depth"))),
    Delay("Delay", 0xFF3A86FF, listOf(
        sync("Time", 1f), choice("Type", 0f to "Ping-pong", 1f to "Stereo", 2f to "Mono"),
        FxParam("Feedback", 0f, 0.95f), hz("Tone (high cut)", 500f, 16000f), hz("Low cut", 20f, 1000f), FxParam("Mix"))),
    Reverb("Reverb", 0xFF9B5DE5, listOf(
        FxParam("Size", 0.3f, 8f, unit = " s"), FxParam("Brightness"), FxParam("Pre-delay", 0f, 200f, unit = " ms", whole = true),
        hz("Low cut", 20f, 1000f), FxParam("Mix"))),
    Filter("Filter / Wobble", 0xFF00F5D4, listOf(
        choice("Type", 0f to "Low pass", 1f to "High pass", 2f to "Band pass", 3f to "Notch"),
        choice("Slope", 0f to "12 dB/oct", 1f to "24 dB/oct"), hz("Cutoff", 20f, 20000f),
        FxParam("Resonance", 0.3f, 20f), FxParam("Wobble depth"), sync("Wobble speed"))),
    Lofi("Lo-Fi", 0xFFE9FF70, listOf(
        FxParam("Bits", 2f, 12f, whole = true), hz("Tone (high cut)", 500f, 16000f), hz("Low cut", 20f, 1000f), FxParam("Mix"))),
    Util("Gain / Width", 0xFFADB5BD, listOf(
        db("Gain", -24f, 24f), FxParam("Stereo width", 0f, 2f),
        choice("Mono", 0f to "Off", 1f to "On"), choice("Polarity", 0f to "Normal", 1f to "Inverted")));

    /** Default settings, the same as insertDefaults() in the engine. */
    fun defaults(): List<Float> = when (this) {
        Eq -> listOf(20f, 0f, 1000f, 0f, 1f, 0f, 20000f, 0f)
        Comp -> listOf(-18f, 4f, 10f, 150f, 6f, 4f, 1f, 0f)
        Amp -> listOf(1f, 0.5f, 0f, 0f, 0f, 0f, 0f, 0f)
        Drive -> listOf(0f, 0.4f, 6000f, 0f, 1f, 0f, 0f, 0f)
        Chorus -> listOf(0f, 0.8f, 0.5f, 0f, 0.5f, 0f, 0f, 0f)
        Phaser -> listOf(0.4f, 0.7f, 4f, 0.4f, 800f, 0.5f, 0f, 0f)
        Trem -> listOf(0f, 2f, 0f, 0.6f, 0f, 0f, 0f, 0f)
        Delay -> listOf(3f, 0f, 0.4f, 5000f, 150f, 0.3f, 0f, 0f)
        Reverb -> listOf(2f, 0.5f, 20f, 180f, 0.25f, 0f, 0f, 0f)
        Filter -> listOf(0f, 0f, 2000f, 1f, 0f, 4f, 0f, 0f)
        Lofi -> listOf(6f, 4000f, 150f, 1f, 0f, 0f, 0f, 0f)
        Util -> listOf(0f, 1f, 0f, 0f, 0f, 0f, 0f, 0f)
    }

    /** The Riffinery menu order. */
    companion object {
        val menuOrder = listOf(Amp, Drive, Eq, Comp, Filter, Chorus, Phaser, Trem, Delay, Reverb, Lofi, Util)
    }
}

/** One effect slot on a track. */
@Serializable
data class InsertState(
    val type: Int,
    val enabled: Boolean = true,
    val params: List<Float> = InsertType.entries[type.coerceIn(0, InsertType.entries.size - 1)].defaults(),
    val preset: String? = null     // the preset it came from, shown as its name
) {
    val kind: InsertType get() = InsertType.entries[type.coerceIn(0, InsertType.entries.size - 1)]
    fun param(i: Int): Float = params.getOrElse(i) { kind.defaults()[i] }
}

/** What a mixer strip edits: the drums (0), a keyboard part (1..8) or a mic part (9..16). */
sealed interface MixTrack {
    data object Drums : MixTrack
    data class Keys(val part: Int) : MixTrack
    data class Mic(val part: Int) : MixTrack
    val meterIndex: Int get() = when (this) {
        Drums -> 0
        is Keys -> 1 + part
        is Mic -> 9 + part
    }
}

/** Ready-made settings and chains, taken from Riffinery. */
object InsertPresets {
    data class Preset(val name: String, val type: InsertType, val values: Map<Int, Float>) {
        fun make(): InsertState {
            val p = type.defaults().toMutableList()
            for ((i, v) in values) p[i] = v
            return InsertState(type.ordinal, true, p, name)
        }
    }

    val presets = listOf(
        Preset("Low cut (clean up)", InsertType.Eq, mapOf(0 to 100f)),
        Preset("Bass boost", InsertType.Eq, mapOf(1 to 6f, 0 to 30f)),
        Preset("Air", InsertType.Eq, mapOf(5 to 5f, 0 to 60f)),
        Preset("Scooped", InsertType.Eq, mapOf(1 to 4f, 3 to -6f, 2 to 700f, 5 to 4f)),
        Preset("Telephone", InsertType.Eq, mapOf(0 to 450f, 6 to 3200f, 3 to 6f, 2 to 1500f)),
        Preset("Voice presence", InsertType.Eq, mapOf(0 to 90f, 3 to 3f, 2 to 3000f, 4 to 0.8f, 5 to 2f)),
        Preset("Gentle", InsertType.Comp, mapOf(0 to -16f, 1 to 2f, 2 to 20f, 3 to 200f, 5 to 2f)),
        Preset("Punchy drums", InsertType.Comp, mapOf(0 to -14f, 1 to 4f, 2 to 25f, 3 to 120f, 5 to 4f)),
        Preset("Vocal", InsertType.Comp, mapOf(0 to -22f, 1 to 3f, 2 to 6f, 3 to 160f, 5 to 5f)),
        Preset("Squash (parallel)", InsertType.Comp, mapOf(0 to -35f, 1 to 12f, 2 to 1f, 3 to 80f, 5 to 12f, 6 to 0.45f)),
        Preset("Limiter", InsertType.Comp, mapOf(0 to -6f, 1 to 20f, 2 to 0.5f, 3 to 60f, 4 to 0f, 5 to 4f)),
        Preset("Clean", InsertType.Amp, mapOf(0 to 0f, 1 to 0.35f, 2 to 2f, 4 to 2f, 5 to 0f)),
        Preset("Crunch", InsertType.Amp, mapOf(0 to 1f, 1 to 0.55f, 3 to 2f, 5 to 0f)),
        Preset("Lead", InsertType.Amp, mapOf(0 to 2f, 1 to 0.65f, 3 to 3f, 4 to 1f, 5 to 1f)),
        Preset("Metal", InsertType.Amp, mapOf(0 to 3f, 1 to 0.8f, 2 to 3f, 3 to -6f, 4 to 3f, 5 to 1f)),
        Preset("Industrial", InsertType.Amp, mapOf(0 to 3f, 1 to 0.95f, 3 to 5f, 4 to -2f, 5 to 2f)),
        Preset("Bass amp", InsertType.Amp, mapOf(0 to 0f, 1 to 0.45f, 2 to 5f, 3 to 1f, 4 to -3f, 5 to 1f)),
        Preset("Warm overdrive", InsertType.Drive, mapOf(0 to 0f, 1 to 0.35f)),
        Preset("Crunchy", InsertType.Drive, mapOf(0 to 1f, 1 to 0.5f, 2 to 5000f)),
        Preset("Fuzz box", InsertType.Drive, mapOf(0 to 2f, 1 to 0.7f, 2 to 4000f)),
        Preset("Tape warmth", InsertType.Drive, mapOf(0 to 3f, 1 to 0.4f, 2 to 12000f)),
        Preset("Parallel grit", InsertType.Drive, mapOf(0 to 1f, 1 to 0.8f, 4 to 0.35f)),
        Preset("Wide chorus", InsertType.Chorus, mapOf(0 to 0f, 1 to 0.6f, 2 to 0.6f, 4 to 0.5f)),
        Preset("Jet flanger", InsertType.Chorus, mapOf(0 to 1f, 1 to 0.15f, 2 to 0.9f, 3 to 0.7f, 4 to 0.5f)),
        Preset("Wobbly vibrato", InsertType.Chorus, mapOf(0 to 2f, 1 to 5f, 2 to 0.4f)),
        Preset("Slow swirl", InsertType.Phaser, mapOf(0 to 0.2f, 1 to 0.8f, 2 to 6f, 3 to 0.5f)),
        Preset("Fast phase", InsertType.Phaser, mapOf(0 to 2.5f, 1 to 0.6f, 2 to 4f, 3 to 0.3f)),
        Preset("Deep 12", InsertType.Phaser, mapOf(0 to 0.35f, 1 to 0.9f, 2 to 12f, 3 to 0.6f, 5 to 0.6f)),
        Preset("Tremolo 1/8", InsertType.Trem, mapOf(0 to 0f, 1 to 2f, 3 to 0.6f)),
        Preset("Chop 1/16", InsertType.Trem, mapOf(0 to 0f, 1 to 1f, 2 to 2f, 3 to 0.9f)),
        Preset("Auto-pan 1/4", InsertType.Trem, mapOf(0 to 1f, 1 to 4f, 3 to 0.8f)),
        Preset("Slow pan 1 bar", InsertType.Trem, mapOf(0 to 1f, 1 to 16f, 3 to 0.7f)),
        Preset("Slapback", InsertType.Delay, mapOf(0 to 1f, 1 to 2f, 2 to 0.15f, 5 to 0.25f, 3 to 7000f)),
        Preset("Dotted 1/8", InsertType.Delay, mapOf(0 to 3f, 1 to 0f, 2 to 0.45f, 5 to 0.3f)),
        Preset("Quarter echo", InsertType.Delay, mapOf(0 to 4f, 1 to 1f, 2 to 0.35f, 5 to 0.25f)),
        Preset("Dub space", InsertType.Delay, mapOf(0 to 3f, 1 to 0f, 2 to 0.7f, 3 to 2500f, 5 to 0.4f)),
        Preset("Small room", InsertType.Reverb, mapOf(0 to 0.8f, 1 to 0.5f, 2 to 5f, 4 to 0.2f)),
        Preset("Plate", InsertType.Reverb, mapOf(0 to 1.8f, 1 to 0.75f, 2 to 15f, 4 to 0.25f)),
        Preset("Hall", InsertType.Reverb, mapOf(0 to 3.2f, 1 to 0.45f, 2 to 30f, 4 to 0.3f)),
        Preset("Cathedral", InsertType.Reverb, mapOf(0 to 6.5f, 1 to 0.35f, 2 to 50f, 4 to 0.35f)),
        Preset("Dark industrial", InsertType.Reverb, mapOf(0 to 4f, 1 to 0.15f, 2 to 20f, 3 to 250f, 4 to 0.3f)),
        Preset("Low pass", InsertType.Filter, mapOf(0 to 0f, 2 to 1500f, 3 to 2f)),
        Preset("High pass", InsertType.Filter, mapOf(0 to 1f, 2 to 300f, 3 to 1f)),
        Preset("Wobble 1/8", InsertType.Filter, mapOf(0 to 0f, 1 to 1f, 2 to 600f, 3 to 6f, 4 to 0.8f, 5 to 2f)),
        Preset("Slow sweep 1 bar", InsertType.Filter, mapOf(0 to 0f, 2 to 900f, 3 to 4f, 4 to 0.7f, 5 to 16f)),
        Preset("Radio band", InsertType.Filter, mapOf(0 to 2f, 2 to 1200f, 3 to 2f)),
        Preset("8-bit", InsertType.Lofi, mapOf(0 to 8f, 1 to 6000f, 3 to 1f)),
        Preset("Crushed 4-bit", InsertType.Lofi, mapOf(0 to 4f, 1 to 3000f, 3 to 1f)),
        Preset("Old radio", InsertType.Lofi, mapOf(0 to 10f, 1 to 3000f, 2 to 400f, 3 to 0.8f)),
        Preset("Mono", InsertType.Util, mapOf(2 to 1f)),
        Preset("Extra wide", InsertType.Util, mapOf(1 to 1.6f)),
        Preset("+6 dB", InsertType.Util, mapOf(0 to 6f)),
        Preset("−6 dB", InsertType.Util, mapOf(0 to -6f)),
    )
    fun forType(t: InsertType) = presets.filter { it.type == t }

    /** Whole chains (up to four effects) for one track. */
    val chains = listOf(
        "Guitar · clean" to listOf(InsertType.Eq to mapOf(0 to 80f), InsertType.Comp to mapOf(0 to -18f, 1 to 3f, 2 to 15f, 5 to 4f), InsertType.Chorus to mapOf(1 to 0.6f, 2 to 0.5f, 4 to 0.35f), InsertType.Reverb to mapOf(0 to 1.4f, 4 to 0.2f)),
        "Guitar · crunch" to listOf(InsertType.Amp to mapOf(0 to 1f, 1 to 0.55f, 3 to 2f, 5 to 0f), InsertType.Delay to mapOf(0 to 3f, 2 to 0.3f, 5 to 0.18f), InsertType.Reverb to mapOf(0 to 1.2f, 4 to 0.15f)),
        "Guitar · metal" to listOf(InsertType.Amp to mapOf(0 to 3f, 1 to 0.8f, 2 to 3f, 3 to -6f, 4 to 3f, 5 to 1f), InsertType.Eq to mapOf(0 to 90f, 3 to 2f, 2 to 1800f), InsertType.Reverb to mapOf(0 to 0.9f, 4 to 0.12f)),
        "Bass guitar" to listOf(InsertType.Amp to mapOf(0 to 0f, 1 to 0.45f, 2 to 5f, 3 to 1f, 4 to -3f, 5 to 1f), InsertType.Comp to mapOf(0 to -14f, 1 to 4f, 2 to 25f, 3 to 120f, 5 to 4f)),
        "Vocal" to listOf(InsertType.Eq to mapOf(0 to 90f, 3 to 3f, 2 to 3000f, 4 to 0.8f, 5 to 2f), InsertType.Comp to mapOf(0 to -22f, 1 to 3f, 2 to 6f, 3 to 160f, 5 to 5f), InsertType.Delay to mapOf(0 to 2f, 1 to 0f, 2 to 0.25f, 5 to 0.12f), InsertType.Reverb to mapOf(0 to 1.8f, 1 to 0.75f, 2 to 15f, 4 to 0.25f)),
        "Drum bus punch" to listOf(InsertType.Comp to mapOf(0 to -14f, 1 to 4f, 2 to 25f, 3 to 120f, 5 to 4f), InsertType.Eq to mapOf(1 to 2f, 5 to 2f, 0 to 30f)),
        "Industrial (Tiberian Sun)" to listOf(InsertType.Drive to mapOf(0 to 1f, 1 to 0.45f, 2 to 5000f), InsertType.Lofi to mapOf(0 to 9f, 1 to 7000f, 3 to 0.5f), InsertType.Comp to mapOf(0 to -14f, 1 to 4f, 2 to 25f, 3 to 120f, 5 to 4f), InsertType.Reverb to mapOf(0 to 4f, 1 to 0.15f, 2 to 20f, 3 to 250f, 4 to 0.3f)),
        "Radio / telephone" to listOf(InsertType.Eq to mapOf(0 to 450f, 6 to 3200f, 3 to 6f, 2 to 1500f), InsertType.Drive to mapOf(0 to 0f, 1 to 0.3f), InsertType.Lofi to mapOf(0 to 10f, 1 to 3000f, 2 to 400f, 3 to 0.8f)),
        "Dub space" to listOf(InsertType.Filter to mapOf(0 to 1f, 2 to 150f), InsertType.Delay to mapOf(0 to 3f, 1 to 0f, 2 to 0.7f, 3 to 2500f, 5 to 0.4f), InsertType.Reverb to mapOf(0 to 4f, 1 to 0.4f, 4 to 0.3f)),
        "Wobble bass" to listOf(InsertType.Filter to mapOf(0 to 0f, 1 to 1f, 2 to 600f, 3 to 6f, 4 to 0.8f, 5 to 2f), InsertType.Drive to mapOf(0 to 3f, 1 to 0.4f, 2 to 12000f)),
    )

    fun chain(i: Int): List<InsertState> = chains[i].second.map { (t, values) ->
        Preset(chains[i].first, t, values).make().copy(preset = null)
    }

    /** A short readout of a setting, with its unit or choice. */
    fun format(p: FxParam, v: Float): String {
        p.options?.let { o -> return o.minByOrNull { kotlin.math.abs(it.first - v) }?.second ?: "" }
        val n = when {
            p.whole -> v.toInt().toString()
            kotlin.math.abs(v) >= 100 -> "%.0f".format(v)
            kotlin.math.abs(v) >= 10 -> "%.1f".format(v)
            else -> "%.2f".format(v)
        }
        return n + p.unit
    }
}

// ---------------------------------------------------------------- reading and changing a track

fun ProjectState.mixTracks(): List<MixTrack> =
    listOf(MixTrack.Drums) + keys.indices.take(MAX_KEYS_PARTS).map { MixTrack.Keys(it) } +
        audio.indices.take(MAX_AUDIO_PARTS).map { MixTrack.Mic(it) }

fun ProjectState.trackName(t: MixTrack): String = when (t) {
    MixTrack.Drums -> "Drums"
    is MixTrack.Keys -> keys.getOrNull(t.part)?.name ?: "Keys"
    is MixTrack.Mic -> audio.getOrNull(t.part)?.name ?: "Mic"
}

fun ProjectState.inserts(t: MixTrack): List<InsertState> = when (t) {
    MixTrack.Drums -> drumInserts
    is MixTrack.Keys -> keys.getOrNull(t.part)?.inserts ?: emptyList()
    is MixTrack.Mic -> audio.getOrNull(t.part)?.inserts ?: emptyList()
}

fun ProjectState.withInserts(t: MixTrack, list: List<InsertState>): ProjectState {
    val l = list.take(MAX_INSERTS)
    return when (t) {
        MixTrack.Drums -> copy(drumInserts = l)
        is MixTrack.Keys -> if (t.part !in keys.indices) this
            else copy(keys = keys.toMutableList().also { it[t.part] = it[t.part].copy(inserts = l) })
        is MixTrack.Mic -> if (t.part !in audio.indices) this
            else copy(audio = audio.toMutableList().also { it[t.part] = it[t.part].copy(inserts = l) })
    }
}

fun ProjectState.trackVolume(t: MixTrack): Float = when (t) {
    MixTrack.Drums -> drumVolume
    is MixTrack.Keys -> keys.getOrNull(t.part)?.volume ?: 0f
    is MixTrack.Mic -> audio.getOrNull(t.part)?.volume ?: 0f
}

fun ProjectState.trackPan(t: MixTrack): Float = when (t) {
    MixTrack.Drums -> drumPan
    is MixTrack.Keys -> keys.getOrNull(t.part)?.pan ?: 0f
    is MixTrack.Mic -> audio.getOrNull(t.part)?.pan ?: 0f
}

fun ProjectState.trackMuted(t: MixTrack): Boolean = when (t) {
    MixTrack.Drums -> false
    is MixTrack.Keys -> keys.getOrNull(t.part)?.mute ?: false
    is MixTrack.Mic -> audio.getOrNull(t.part)?.mute ?: false
}

fun ProjectState.withTrackMix(t: MixTrack, volume: Float, pan: Float): ProjectState {
    val v = volume.coerceIn(0f, 1.5f)
    val p = pan.coerceIn(-1f, 1f)
    return when (t) {
        MixTrack.Drums -> copy(drumVolume = v, drumPan = p)
        is MixTrack.Keys -> if (t.part !in keys.indices) this
            else copy(keys = keys.toMutableList().also { it[t.part] = it[t.part].copy(volume = v, pan = p) })
        is MixTrack.Mic -> if (t.part !in audio.indices) this
            else copy(audio = audio.toMutableList().also { it[t.part] = it[t.part].copy(volume = v, pan = p) })
    }
}
