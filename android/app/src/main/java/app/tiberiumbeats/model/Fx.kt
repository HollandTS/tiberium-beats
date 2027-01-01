// Tiberium Beats - FX lanes on the drums (from Riffinery): types, presets and FX patterns.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

import kotlinx.serialization.Serializable

const val MAX_FX_LANES = 8

enum class FxKind { Slice, Mod, Send }

/** One setting of an effect. With options it is a choice; otherwise a slider. */
data class FxParam(
    val label: String,
    val min: Float = 0f,
    val max: Float = 1f,
    val options: List<Pair<Float, String>>? = null,
    val unit: String = "",
    val whole: Boolean = false
)

private fun choice(label: String, vararg o: Pair<Float, String>) = FxParam(label, options = o.toList())

/** The order matches FxType in the C++ engine. */
enum class FxType(val label: String, val kind: FxKind, val color: Long, val params: List<FxParam>) {
    Stutter("Stutter", FxKind.Slice, 0xFFFF4D6D, listOf(
        choice("Repeats per step", 1f to "1 (1/16)", 2f to "2 (1/32)", 3f to "3 (triplet)", 4f to "4 (1/64)", 6f to "6", 8f to "8 (1/128)"),
        choice("Capture", 0f to "First step of the run", 1f to "Each step"),
        FxParam("Pitch drift", -24f, 24f, unit = " st", whole = true),
        FxParam("Fade over the run"),
        FxParam("Repeat length", 0.1f, 1f))),
    Loop("Loop Roll", FxKind.Slice, 0xFFFF9F1C, listOf(
        choice("Loop length", 0.25f to "1/64", 0.5f to "1/32", 1f to "1/16", 2f to "1/8", 3f to "3/16", 4f to "1/4", 8f to "1/2"),
        FxParam("Gate", 0.1f, 1f),
        FxParam("Fade over the run"))),
    Reverse("Reverse", FxKind.Slice, 0xFFC77DFF, listOf(
        choice("Mode", 0f to "Reverse the whole run", 1f to "Each step"))),
    Tape("Tape Stop", FxKind.Slice, 0xFF4CC9F0, listOf(
        choice("Direction", 0f to "Stop (slow down)", 1f to "Start (speed up)"),
        FxParam("Curve", 0.3f, 4f),
        FxParam("End speed", 0.02f, 0.8f))),
    Shuffle("Shuffle", FxKind.Slice, 0xFFF15BB5, listOf(
        FxParam("Jump range", 1f, 16f, unit = " steps", whole = true),
        FxParam("Seed", 1f, 99f, whole = true),
        choice("Variation", 0f to "Same every loop", 1f to "New every loop"))),
    Pitch("Pitch", FxKind.Slice, 0xFF90BE6D, listOf(
        FxParam("Semitones", -24f, 24f, unit = " st", whole = true),
        choice("Glide in the step", 0f to "Off", 1f to "Up", 2f to "Down"))),
    Filter("Filter", FxKind.Mod, 0xFF00F5D4, listOf(
        choice("Type", 0f to "Low pass", 1f to "High pass", 2f to "Band pass"),
        FxParam("Resonance", 0.5f, 20f),
        choice("Motion in the step", 0f to "Static", 1f to "Sweep up", 2f to "Sweep down"),
        FxParam("Low frequency", 40f, 2000f, unit = " Hz", whole = true),
        FxParam("High frequency", 1000f, 18000f, unit = " Hz", whole = true))),
    Gate("Trance Gate", FxKind.Mod, 0xFFFEE440, listOf(
        choice("Chops per step", 1f to "1", 2f to "2", 3f to "3", 4f to "4", 6f to "6", 8f to "8"),
        FxParam("Open time", 0.05f, 0.95f),
        FxParam("Depth"))),
    Crush("Crush", FxKind.Mod, 0xFFEF476F, listOf(
        choice("Mode", 0f to "Bit crush", 1f to "Overdrive", 2f to "Wave fold"),
        FxParam("Amount"))),
    Volume("Volume", FxKind.Mod, 0xFFADB5BD, listOf(
        choice("Shape", 0f to "Set level", 1f to "Fade in", 2f to "Fade out", 3f to "Duck"))),
    Pan("Auto Pan", FxKind.Mod, 0xFF8AC926, listOf(
        choice("Mode", 0f to "Left and right", 1f to "By strength", 2f to "Sweep in the step"))),
    Echo("Echo Throw", FxKind.Send, 0xFF3A86FF, listOf(
        choice("Delay time", 0.5f to "1/32", 1f to "1/16", 2f to "1/8", 3f to "3/16 (dotted)", 4f to "1/4", 6f to "3/8"),
        FxParam("Feedback", 0f, 0.92f),
        FxParam("Tone", 500f, 16000f, unit = " Hz", whole = true),
        FxParam("Stereo spread"))),
    Verb("Reverb Throw", FxKind.Send, 0xFF9B5DE5, listOf(
        FxParam("Size", 0.3f, 6f, unit = " s"),
        FxParam("Brightness"),
        FxParam("Return level", 0f, 1.5f)));

    /** Default settings, the same as fxDefaults() in the engine. */
    fun defaults(): List<Float> = when (this) {
        Stutter -> listOf(2f, 0f, 0f, 0f, 1f, 0f)
        Loop -> listOf(2f, 1f, 0f, 0f, 0f, 0f)
        Reverse -> listOf(0f, 0f, 0f, 0f, 0f, 0f)
        Tape -> listOf(0f, 1.5f, 0.05f, 0f, 0f, 0f)
        Shuffle -> listOf(8f, 7f, 0f, 0f, 0f, 0f)
        Pitch -> listOf(-12f, 0f, 0f, 0f, 0f, 0f)
        Filter -> listOf(0f, 6f, 0f, 150f, 9000f, 0f)
        Gate -> listOf(2f, 0.5f, 1f, 0f, 0f, 0f)
        Crush -> listOf(0f, 0.7f, 0f, 0f, 0f, 0f)
        Volume -> listOf(0f, 0f, 0f, 0f, 0f, 0f)
        Pan -> listOf(0f, 0f, 0f, 0f, 0f, 0f)
        Echo -> listOf(3f, 0.55f, 4000f, 0.6f, 0f, 0f)
        Verb -> listOf(2.2f, 0.5f, 0.8f, 0f, 0f, 0f)
    }
}

@Serializable
data class FxLaneState(
    val type: Int,
    val preset: String,
    val params: List<Float>,
    val enabled: Boolean = true,
    val steps: List<Float> = List(MAX_STEPS) { 0f }   // strength per step, 0 = off
) {
    val fxType: FxType get() = FxType.entries.getOrElse(type) { FxType.Stutter }
    fun step(i: Int): Float = steps.getOrElse(i) { 0f }
    fun withStep(i: Int, v: Float): FxLaneState {
        val l = steps.toMutableList()
        while (l.size < MAX_STEPS) l.add(0f)
        l[i] = v.coerceIn(0f, 1f)
        return copy(steps = l)
    }
}

object FxPresets {
    /** Name, type, and the settings that differ from the defaults (by index). */
    class Preset(val name: String, val type: FxType, val set: Map<Int, Float> = emptyMap())

    val all = listOf(
        Preset("Stutter 1/32", FxType.Stutter, mapOf(0 to 2f)),
        Preset("Stutter 1/64 Rise", FxType.Stutter, mapOf(0 to 4f, 2 to 12f)),
        Preset("Stutter Dive", FxType.Stutter, mapOf(0 to 4f, 2 to -24f, 3 to 0.6f)),
        Preset("Triplet Glitch", FxType.Stutter, mapOf(0 to 3f, 1 to 1f, 4 to 0.6f)),
        Preset("Machine Gun", FxType.Stutter, mapOf(0 to 8f, 1 to 1f, 4 to 0.5f)),
        Preset("Roll 1/8", FxType.Loop, mapOf(0 to 2f)),
        Preset("Roll 1/16 Fade", FxType.Loop, mapOf(0 to 1f, 2 to 0.7f)),
        Preset("Roll 1/4 Half-bar", FxType.Loop, mapOf(0 to 4f)),
        Preset("Reverse Run", FxType.Reverse, mapOf(0 to 0f)),
        Preset("Reverse Steps", FxType.Reverse, mapOf(0 to 1f)),
        Preset("Tape Stop", FxType.Tape, mapOf(0 to 0f, 1 to 1.5f)),
        Preset("Tape Brake Fast", FxType.Tape, mapOf(0 to 0f, 1 to 0.5f)),
        Preset("Tape Start", FxType.Tape, mapOf(0 to 1f, 1 to 1.2f)),
        Preset("Beat Shuffle", FxType.Shuffle, mapOf(0 to 8f, 1 to 7f)),
        Preset("Chaos Shuffle", FxType.Shuffle, mapOf(0 to 16f, 1 to 3f, 2 to 1f)),
        Preset("Octave Down", FxType.Pitch, mapOf(0 to -12f)),
        Preset("Octave Up", FxType.Pitch, mapOf(0 to 12f)),
        Preset("Pitch Dive", FxType.Pitch, mapOf(0 to -12f, 1 to 2f)),
        Preset("Low Pass Sweep", FxType.Filter, mapOf(0 to 0f, 2 to 2f, 1 to 8f)),
        Preset("High Pass Riser", FxType.Filter, mapOf(0 to 1f, 2 to 1f, 1 to 6f, 3 to 80f, 4 to 6000f)),
        Preset("Telephone Band", FxType.Filter, mapOf(0 to 2f, 1 to 3f, 3 to 800f, 4 to 2500f)),
        Preset("Gate 1/32", FxType.Gate, mapOf(0 to 2f, 1 to 0.5f)),
        Preset("Gate Triplet", FxType.Gate, mapOf(0 to 3f, 1 to 0.4f)),
        Preset("Gate Choppy", FxType.Gate, mapOf(0 to 4f, 1 to 0.25f)),
        Preset("Bitcrush", FxType.Crush, mapOf(0 to 0f, 1 to 0.7f)),
        Preset("Overdrive", FxType.Crush, mapOf(0 to 1f, 1 to 0.6f)),
        Preset("Wave Fold", FxType.Crush, mapOf(0 to 2f, 1 to 0.6f)),
        Preset("Volume Duck", FxType.Volume, mapOf(0 to 3f)),
        Preset("Fade Out", FxType.Volume, mapOf(0 to 2f)),
        Preset("Ping Pan", FxType.Pan, mapOf(0 to 0f)),
        Preset("Dub Echo 3/16", FxType.Echo, mapOf(0 to 3f, 1 to 0.6f)),
        Preset("Slap Echo 1/16", FxType.Echo, mapOf(0 to 1f, 1 to 0.3f, 2 to 8000f)),
        Preset("Endless Echo", FxType.Echo, mapOf(0 to 4f, 1 to 0.88f, 2 to 2500f)),
        Preset("Reverb Throw", FxType.Verb, mapOf(0 to 2.2f)),
        Preset("Cathedral", FxType.Verb, mapOf(0 to 5f, 1 to 0.3f, 2 to 1f)),
    )

    fun find(name: String): Preset = all.firstOrNull { it.name == name } ?: all[0]

    fun settings(p: Preset): List<Float> = p.type.defaults().mapIndexed { i, d -> p.set[i] ?: d }

    fun lane(name: String): FxLaneState {
        val p = find(name)
        return FxLaneState(type = p.type.ordinal, preset = p.name, params = settings(p))
    }

    /** Whole-beat FX patterns (Looperator style). X = full, x = 80%, o = half, . = off. */
    val patterns: List<Pair<String, List<Pair<String, String>>>> = listOf(
        "Glitch Cascade" to listOf("Stutter 1/32" to "........XX......", "Stutter 1/64 Rise" to "............XXXX", "Gate Choppy" to "....XX.........."),
        "Build-Up Riser" to listOf("High Pass Riser" to "oooooooxxxxxXXXX", "Stutter 1/64 Rise" to "............XXXX", "Reverb Throw" to "...............X"),
        "Tape Drop" to listOf("Tape Stop" to "............XXXX", "Low Pass Sweep" to "............XXXX"),
        "Reverse Swells" to listOf("Reverse Run" to "....XXXX....XXXX", "Reverb Throw" to ".......X.......X"),
        "Half-Time Roll" to listOf("Roll 1/8" to "........XXXXXXXX", "Volume Duck" to "X...X...X...X..."),
        "Trance Gate" to listOf("Gate 1/32" to "XXXXXXXXXXXXXXXX"),
        "Dub Throws" to listOf("Dub Echo 3/16" to "...X.......X...X", "Telephone Band" to "..............XX"),
        "Stutter Edit" to listOf("Machine Gun" to "............XX..", "Stutter Dive" to "..............XX", "Bitcrush" to "............XXXX", "Ping Pan" to "............XXXX"),
        "Beat Shuffle" to listOf("Beat Shuffle" to "..XX..X...XX.XX.", "Reverse Steps" to ".....X.......X.."),
        "Octave Chops" to listOf("Octave Down" to "..XX......XX....", "Triplet Glitch" to ".......X.......X"),
    )

    /** The lanes of an FX pattern, stretched to the loop's length. */
    fun pattern(name: String, numSteps: Int): List<FxLaneState> {
        val p = patterns.firstOrNull { it.first == name }?.second ?: return emptyList()
        return p.map { (preset, pat) ->
            var l = lane(preset)
            for (i in 0 until numSteps.coerceAtMost(MAX_STEPS)) {
                val v = when (pat[i % pat.length]) { 'X' -> 1f; 'x' -> 0.8f; 'o' -> 0.5f; else -> 0f }
                if (v > 0f) l = l.withStep(i, v)
            }
            l
        }
    }
}
