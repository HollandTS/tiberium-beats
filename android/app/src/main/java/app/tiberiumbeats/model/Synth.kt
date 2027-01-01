// Tiberium Beats - synth sounds and keyboard parts (what gets saved).
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

import app.tiberiumbeats.audio.NativeEngine
import kotlinx.serialization.Serializable
import kotlin.math.pow

enum class ParamKind { Continuous, Integer, Toggle, Choice }

data class ParamDef(
    val index: Int,
    val id: String,
    val name: String,
    val min: Float,
    val max: Float,
    val def: Float,
    val skew: Float,
    val kind: ParamKind,
    val modulatable: Boolean
) {
    fun toNorm(value: Float): Float {
        if (max <= min) return 0f
        val n = ((value - min) / (max - min)).coerceIn(0f, 1f)
        return if (skew == 1f) n else n.pow(1f / skew)
    }

    fun fromNorm(norm: Float): Float {
        var n = norm.coerceIn(0f, 1f)
        if (skew != 1f) n = n.pow(skew)
        val v = min + (max - min) * n
        return if (kind == ParamKind.Continuous) v else kotlin.math.round(v)
    }

    fun clamp(value: Float): Float = value.coerceIn(min, max)
}

/** Knob list, names and factory sounds, read once from the C++ engine so both sides agree. */
object SynthInfo {
    val params: List<ParamDef> by lazy {
        val t = NativeEngine.nativeParamTable()
        val ids = NativeEngine.nativeSynthStrings(0)
        val names = NativeEngine.nativeSynthStrings(1)
        ids.indices.map { i ->
            ParamDef(
                index = i, id = ids[i], name = names[i],
                min = t[i * 6], max = t[i * 6 + 1], def = t[i * 6 + 2], skew = t[i * 6 + 3],
                kind = ParamKind.entries.getOrElse(t[i * 6 + 4].toInt()) { ParamKind.Continuous },
                modulatable = t[i * 6 + 5] > 0.5f
            )
        }
    }
    private val byId: Map<String, ParamDef> by lazy { params.associateBy { it.id } }
    fun param(id: String): ParamDef? = byId[id]

    /** Index 0 is "None". The order matches the engine's ModSource and must only grow at the end. */
    val modSources: List<String> by lazy { NativeEngine.nativeSynthStrings(2).toList() }
    val tableNames: List<String> by lazy { NativeEngine.nativeSynthStrings(3).toList() }
    val factoryNames: List<String> by lazy { NativeEngine.nativeSynthStrings(4).toList() }

    const val MOD_SLOTS = 16

    fun factory(index: Int): SynthPatchState {
        val data = NativeEngine.nativeFactoryPatch(index) ?: return SynthPatchState()
        return SynthPatchState.fromEngine(factoryNames.getOrElse(index) { "Sound" }, data)
    }

    fun shape(table: Int, pos: Float, points: Int = 128): FloatArray =
        NativeEngine.nativeTableShape(table, pos, points) ?: FloatArray(points)
}

@Serializable
data class ModState(
    val source: Int = 0,          // index into SynthInfo.modSources, 0 = none
    val dest: String = "cutoff",  // knob id
    val amount: Float = 0f        // -1..1 of the knob's range
)

/** A synth sound. Knobs are saved by their id, so new knobs in later versions keep old sounds working. */
@Serializable
data class SynthPatchState(
    val name: String = "Init",
    val values: Map<String, Float> = emptyMap(),
    val mods: List<ModState> = emptyList()
) {
    fun value(id: String): Float {
        val p = SynthInfo.param(id) ?: return 0f
        return values[id]?.let(p::clamp) ?: p.def
    }

    fun with(id: String, v: Float): SynthPatchState {
        val p = SynthInfo.param(id) ?: return this
        return copy(values = values + (id to p.clamp(v)))
    }

    /** Engine format: [1, numParams, values..., numSlots, (source, dest, amount)...]. */
    fun encode(): FloatArray {
        val ps = SynthInfo.params
        val out = FloatArray(3 + ps.size + SynthInfo.MOD_SLOTS * 3)
        out[0] = 1f
        out[1] = ps.size.toFloat()
        ps.forEach { p -> out[2 + p.index] = value(p.id) }
        var o = 2 + ps.size
        out[o++] = SynthInfo.MOD_SLOTS.toFloat()
        for (s in 0 until SynthInfo.MOD_SLOTS) {
            val m = mods.getOrNull(s)
            val dest = m?.let { SynthInfo.param(it.dest) }
            if (m != null && dest != null && m.source > 0 && dest.modulatable) {
                out[o] = m.source.toFloat()
                out[o + 1] = dest.index.toFloat()
                out[o + 2] = m.amount.coerceIn(-1f, 1f)
            }
            o += 3
        }
        return out
    }

    companion object {
        fun fromEngine(name: String, d: FloatArray): SynthPatchState {
            val ps = SynthInfo.params
            if (d.size < 3) return SynthPatchState(name)
            val n = d[1].toInt()
            val values = HashMap<String, Float>()
            for (i in 0 until minOf(n, ps.size)) {
                val p = ps[i]
                // Only keep what differs from the default, so saved files stay small.
                if (d[2 + i] != p.def) values[p.id] = d[2 + i]
            }
            var o = 2 + n
            val mods = ArrayList<ModState>()
            if (o < d.size) {
                val slots = d[o++].toInt()
                for (s in 0 until slots) {
                    if (o + 2 >= d.size) break
                    val src = d[o].toInt()
                    val dst = d[o + 1].toInt()
                    if (src > 0 && dst in ps.indices) mods.add(ModState(src, ps[dst].id, d[o + 2]))
                    o += 3
                }
            }
            return SynthPatchState(name, values, mods)
        }
    }
}

@Serializable
data class NoteState(
    val s: Float,          // start, in 1/16 steps
    val l: Float,          // length, in 1/16 steps
    val p: Int,            // MIDI pitch, 60 = middle C
    val v: Float = 0.8f    // velocity
)

const val MAX_KEYS_PARTS = 8
const val MAX_NOTES = 512

@Serializable
data class KeysPartState(
    val name: String,
    val patch: SynthPatchState = SynthPatchState(),
    val lengthSteps: Int = 16,      // 16, 32 or 64 (1, 2 or 4 bars)
    val volume: Float = 0.8f,
    val pan: Float = 0f,
    val mute: Boolean = false,
    val solo: Boolean = false,
    val notes: List<NoteState> = emptyList(),
    val inserts: List<InsertState> = emptyList(),
    val instrument: String? = null   // a recorded instrument (Instruments.key), or null for the synth
)

private val NOTE_NAMES = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
fun noteName(pitch: Int): String = NOTE_NAMES[((pitch % 12) + 12) % 12] + (pitch / 12 - 1)
fun isBlackKey(pitch: Int): Boolean = NOTE_NAMES[((pitch % 12) + 12) % 12].length > 1

enum class Scale(val label: String, val steps: IntArray) {
    Minor("Minor", intArrayOf(0, 2, 3, 5, 7, 8, 10)),
    Major("Major", intArrayOf(0, 2, 4, 5, 7, 9, 11)),
    Phrygian("Dark (Phrygian)", intArrayOf(0, 1, 3, 5, 7, 8, 10)),
    HarmonicMinor("Harmonic minor", intArrayOf(0, 2, 3, 5, 7, 8, 11)),
    Dorian("Dorian", intArrayOf(0, 2, 3, 5, 7, 9, 10)),
    PentaMinor("Pentatonic minor", intArrayOf(0, 3, 5, 7, 10)),
    Chromatic("All notes", intArrayOf(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11));

    fun contains(pitch: Int, root: Int): Boolean = (((pitch - root) % 12) + 12) % 12 in steps
}
