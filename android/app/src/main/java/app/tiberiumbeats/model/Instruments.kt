// Tiberium Beats - recorded instruments for keyboard parts (from Riffinery's instruments).
// The files are in assets/inst/<key>/<note>.ogg. Credits are in assets/inst/CREDITS.md.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

/** One recorded instrument. [id] is what the engine uses; never renumber, add new ones at the end. */
class InstrumentDef(
    val id: Int,
    val key: String,
    val name: String,
    val category: String,
    val pack: String,
    val release: Float,
    val gain: Float,
    val notes: IntArray
) {
    fun file(note: Int) = "inst/$key/$note.ogg"
}

object Instruments {
    val all = listOf(
        InstrumentDef(0, "piano", "Grand Piano", "Keys", "Salamander", 0.35f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(1, "electric_piano_1", "Electric Piano", "Keys", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(2, "church_organ", "Church Organ", "Keys", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(3, "string_ensemble_1", "String Ensemble", "Strings", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(4, "strings", "Violin Section", "Strings", "VSCO 2", 0.35f, 1.0f, intArrayOf(55, 57, 59, 62, 66, 69, 72, 76, 79, 83, 86)),
        InstrumentDef(5, "cello", "Cello Section", "Strings", "VSCO 2", 0.35f, 1.0f, intArrayOf(36, 40, 43, 47, 50, 53, 57, 60, 64, 67, 71, 74, 77)),
        InstrumentDef(6, "pizzicato_strings", "Pizzicato Strings", "Strings", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(7, "brass_section", "Brass Section", "Brass", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(8, "horn", "French Horn", "Brass", "VSCO 2", 0.3f, 1.0f, intArrayOf(33, 36, 39, 43, 46, 50, 53, 57, 60, 74, 77)),
        InstrumentDef(9, "flute", "Flute", "Woodwinds", "VSCO 2", 0.25f, 1.0f, intArrayOf(60, 64, 69, 72, 76, 81, 84, 88, 93, 96)),
        InstrumentDef(10, "choir_aahs", "Choir Aahs", "Choir", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(11, "vibraphone", "Vibraphone", "Bells", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(12, "tubular_bells", "Tubular Bells", "Bells", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(13, "distortion_guitar", "Distortion Guitar", "Guitar", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(14, "electric_bass_finger", "Electric Bass", "Bass", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(15, "synth_bass_1", "Synth Bass 1", "Synth", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(16, "lead_2_sawtooth", "Saw Lead", "Synth", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(17, "pad_2_warm", "Warm Pad", "Pads", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(18, "pad_7_halo", "Halo Pad", "Pads", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(19, "pad_8_sweep", "Sweep Pad", "Pads", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(20, "fx_4_atmosphere", "Atmosphere FX", "Cinematic FX", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(21, "taiko_drum", "Taiko", "Drums and hits", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(22, "timpani", "Timpani", "Drums and hits", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
        InstrumentDef(23, "orchestra_hit", "Orchestra Hit", "Cinematic FX", "FluidR3 GM", 0.25f, 1.0f, intArrayOf(21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 63, 66, 69, 72, 75, 78, 81, 84, 87, 90, 93, 96, 99, 102, 105, 108)),
    )

    fun byKey(key: String?): InstrumentDef? = if (key == null) null else all.firstOrNull { it.key == key }

    /** Categories in menu order, each with its instruments. */
    val byCategory: List<Pair<String, List<InstrumentDef>>> =
        all.groupBy { it.category }.toList()

    const val CREDIT = "Piano: Salamander Grand Piano by Alexander Holm (CC BY 3.0). " +
        "Instruments: FluidR3 GM by Frank Wen (CC BY 3.0) and VSCO 2 Community Edition by Versilian Studios (CC0)."
}
