// Tiberium Beats - built-in kits and starter beats (all synthesized, no sample files).
// The 7 kits come from Riffinery.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

data class VoicePreset(val tune: Float, val decay: Float, val tone: Float, val drive: Float, val snap: Float = 0.5f, val choke: Int = 0)

/** One row of a kit: its sound, a 16-step pattern (X = accent, x = normal, o = ghost, 2-4 = roll), volume and pan. */
data class KitRow(
    val type: SoundType, val name: String,
    val tune: Float, val decay: Float, val tone: Float, val drive: Float, val snap: Float, val choke: Int,
    val pattern: String, val volume: Float, val pan: Float
) {
    val preset: VoicePreset get() = VoicePreset(tune, decay, tone, drive, snap, choke)
}

data class Kit(val name: String, val bpm: Float, val swing: Float, val rows: List<KitRow>)

object Kits {
    const val DEFAULT = "808 Dark"

    val list: List<Kit> = listOf(
        Kit("Tiberian Industrial", 112f, 0.0f, listOf(
            KitRow(SoundType.Kick, "Kick", -3.0f, 0.6f, 0.3f, 0.6f, 0.7f, 0, "X..x..x.X..x....", 0.9f, 0.0f),
            KitRow(SoundType.Snare, "Snare", -2.0f, 0.55f, 0.3f, 0.45f, 0.8f, 0, "....X.......X..o", 0.8f, 0.0f),
            KitRow(SoundType.Slam, "Slam", -2.0f, 0.45f, 0.35f, 0.5f, 0.6f, 0, ".......x......x.", 0.55f, -0.3f),
            KitRow(SoundType.Anvil, "Anvil", -5.0f, 0.5f, 0.4f, 0.2f, 0.6f, 0, "..x.......x.....", 0.4f, 0.35f),
            KitRow(SoundType.ClosedHat, "Closed Hat", -3.0f, 0.3f, 0.3f, 0.2f, 0.3f, 1, "x.x.x.x.x.x.x.x.", 0.35f, 0.2f),
            KitRow(SoundType.OpenHat, "Open Hat", -3.0f, 0.6f, 0.3f, 0.2f, 0.3f, 1, "...............x", 0.35f, 0.2f),
            KitRow(SoundType.LowTom, "Low Tom", -2.0f, 0.5f, 0.4f, 0.35f, 0.5f, 0, ".............x.x", 0.5f, -0.3f),
            KitRow(SoundType.Perc, "FM Metal", -5.0f, 0.5f, 0.7f, 0.3f, 0.5f, 0, "......o.......o.", 0.35f, -0.4f),
        )),
        Kit("Soviet March", 128f, 0.0f, listOf(
            KitRow(SoundType.Kick, "Kick", -1.0f, 0.5f, 0.4f, 0.4f, 0.8f, 0, "X...x...X...x...", 0.95f, 0.0f),
            KitRow(SoundType.Snare, "Snare", 0.0f, 0.5f, 0.55f, 0.3f, 0.9f, 0, "....X..o....X.3.", 0.8f, 0.0f),
            KitRow(SoundType.Snare, "Roll Snare", 2.0f, 0.25f, 0.7f, 0.1f, 0.3f, 0, "o.o.o.o.o.o.2.o.", 0.35f, 0.3f),
            KitRow(SoundType.Anvil, "Anvil", 0.0f, 0.6f, 0.6f, 0.1f, 0.8f, 0, "X...............", 0.5f, -0.2f),
            KitRow(SoundType.ClosedHat, "Closed Hat", 0.0f, 0.35f, 0.5f, 0.0f, 0.2f, 1, "x.x.x.x.x.x.x.x.", 0.35f, 0.25f),
            KitRow(SoundType.OpenHat, "Open Hat", 0.0f, 0.5f, 0.5f, 0.0f, 0.2f, 1, "..x...x...x...x.", 0.3f, 0.25f),
            KitRow(SoundType.Crash, "Crash", 0.0f, 0.6f, 0.5f, 0.0f, 0.5f, 0, "X...............", 0.35f, -0.3f),
            KitRow(SoundType.HighTom, "High Tom", 0.0f, 0.45f, 0.5f, 0.2f, 0.5f, 0, "............x.x.", 0.5f, 0.3f),
        )),
        Kit("Nod Cyber", 138f, 0.05f, listOf(
            KitRow(SoundType.Kick, "Kick", -2.0f, 0.45f, 0.55f, 0.35f, 0.6f, 0, "X...X...X...X...", 0.95f, 0.0f),
            KitRow(SoundType.Boom, "808 Boom", -5.0f, 0.6f, 0.4f, 0.3f, 0.5f, 0, "x.......x..x....", 0.7f, 0.0f),
            KitRow(SoundType.Clap, "Clap", 0.0f, 0.5f, 0.5f, 0.15f, 0.5f, 0, "....X.......X...", 0.7f, 0.0f),
            KitRow(SoundType.ClosedHat, "Closed Hat", 1.0f, 0.3f, 0.65f, 0.0f, 0.4f, 1, "..x...x...x...x.", 0.4f, 0.2f),
            KitRow(SoundType.OpenHat, "Open Hat", 1.0f, 0.45f, 0.6f, 0.0f, 0.3f, 1, "..o...o...o...o.", 0.0f, -0.2f),
            KitRow(SoundType.Zap, "Laser Zap", 0.0f, 0.3f, 0.5f, 0.2f, 0.3f, 0, ".......x.....x..", 0.4f, 0.4f),
            KitRow(SoundType.Perc, "FM Metal", 0.0f, 0.35f, 0.5f, 0.0f, 0.6f, 0, "...o......o...o.", 0.35f, -0.4f),
            KitRow(SoundType.Shaker, "Shaker", 0.0f, 0.3f, 0.5f, 0.0f, 0.5f, 0, "oxoxoxoxoxoxoxox", 0.25f, 0.1f),
        )),
        Kit("GDI Ops", 120f, 0.1f, listOf(
            KitRow(SoundType.Kick, "Kick", -1.0f, 0.45f, 0.6f, 0.15f, 0.5f, 0, "X.....x...X.....", 0.9f, 0.0f),
            KitRow(SoundType.Snare, "Snare", 1.0f, 0.45f, 0.65f, 0.05f, 0.6f, 0, "....X.......X..o", 0.8f, 0.0f),
            KitRow(SoundType.Rim, "Rimshot", 0.0f, 0.5f, 0.5f, 0.0f, 0.5f, 0, "..o.....o..o....", 0.4f, -0.3f),
            KitRow(SoundType.ClosedHat, "Closed Hat", 1.0f, 0.35f, 0.7f, 0.0f, 0.3f, 1, "xoxoxoxoxoxoxoxo", 0.4f, 0.25f),
            KitRow(SoundType.OpenHat, "Open Hat", 1.0f, 0.45f, 0.7f, 0.0f, 0.3f, 1, "..........x.....", 0.35f, 0.25f),
            KitRow(SoundType.Ride, "Ride", 0.0f, 0.5f, 0.5f, 0.0f, 0.5f, 0, "x...x...x...x...", 0.2f, -0.3f),
            KitRow(SoundType.LowTom, "Low Tom", 1.0f, 0.45f, 0.6f, 0.0f, 0.5f, 0, "..............x.", 0.5f, -0.3f),
            KitRow(SoundType.HighTom, "High Tom", 1.0f, 0.45f, 0.6f, 0.0f, 0.5f, 0, ".............x..", 0.5f, 0.3f),
        )),
        Kit("Allied Breaks", 140f, 0.15f, listOf(
            KitRow(SoundType.Kick, "Kick", -1.0f, 0.4f, 0.65f, 0.1f, 0.4f, 0, "X.........X..x..", 0.9f, 0.0f),
            KitRow(SoundType.Snare, "Snare", 1.0f, 0.45f, 0.7f, 0.05f, 0.6f, 0, "....X..o.o..X..o", 0.8f, 0.0f),
            KitRow(SoundType.ClosedHat, "Closed Hat", 1.0f, 0.35f, 0.7f, 0.0f, 0.2f, 1, "x.x.x.x.x.x.x.x.", 0.4f, 0.25f),
            KitRow(SoundType.OpenHat, "Open Hat", 1.0f, 0.45f, 0.7f, 0.0f, 0.2f, 1, ".......x........", 0.35f, 0.25f),
            KitRow(SoundType.Perc, "FM Metal", 0.0f, 0.3f, 0.6f, 0.0f, 0.4f, 0, "...x.......o....", 0.35f, -0.4f),
            KitRow(SoundType.Cowbell, "Cowbell", 0.0f, 0.3f, 0.5f, 0.0f, 0.5f, 0, "..........o.....", 0.25f, 0.4f),
            KitRow(SoundType.Shaker, "Shaker", 0.0f, 0.25f, 0.6f, 0.0f, 0.3f, 0, "oooooooooooooooo", 0.2f, -0.1f),
            KitRow(SoundType.Crash, "Crash", 0.0f, 0.5f, 0.6f, 0.0f, 0.5f, 0, "x...............", 0.3f, -0.3f),
        )),
        Kit("Yuri Psychic", 100f, 0.0f, listOf(
            KitRow(SoundType.Boom, "808 Boom", -7.0f, 0.8f, 0.5f, 0.45f, 0.5f, 0, "X.......X.x.....", 0.85f, 0.0f),
            KitRow(SoundType.Clap, "Clap", -3.0f, 0.8f, 0.35f, 0.2f, 0.7f, 0, "....X.......X...", 0.65f, 0.0f),
            KitRow(SoundType.Slam, "Slam", -5.0f, 0.7f, 0.2f, 0.3f, 0.9f, 0, ".........x......", 0.4f, 0.3f),
            KitRow(SoundType.ClosedHat, "Closed Hat", -2.0f, 0.25f, 0.4f, 0.1f, 0.6f, 1, "x.xxx.x.x.xxx.x.", 0.3f, 0.2f),
            KitRow(SoundType.OpenHat, "Open Hat", -2.0f, 0.7f, 0.4f, 0.1f, 0.5f, 1, "......x.........", 0.3f, 0.2f),
            KitRow(SoundType.Zap, "Laser Zap", -12.0f, 0.6f, 0.9f, 0.3f, 0.6f, 0, "..............x.", 0.35f, -0.3f),
            KitRow(SoundType.Anvil, "Anvil", -10.0f, 0.8f, 0.3f, 0.1f, 0.3f, 0, "...x............", 0.3f, -0.4f),
            KitRow(SoundType.Perc, "FM Metal", -8.0f, 0.6f, 0.8f, 0.2f, 0.9f, 0, ".o.....o.....o..", 0.3f, 0.45f),
        )),
        Kit("808 Dark", 128f, 0.0f, listOf(
            KitRow(SoundType.Kick, "Kick", 0.0f, 0.45f, 0.5f, 0.15f, 0.5f, 0, "X...X...X...X...", 0.9f, 0.0f),
            KitRow(SoundType.Snare, "Snare", 0.0f, 0.5f, 0.45f, 0.1f, 0.5f, 0, "....X.......X...", 0.8f, 0.0f),
            KitRow(SoundType.Clap, "Clap", 0.0f, 0.5f, 0.5f, 0.0f, 0.5f, 0, "....X.......X...", 0.6f, 0.0f),
            KitRow(SoundType.ClosedHat, "Closed Hat", 0.0f, 0.4f, 0.45f, 0.0f, 0.2f, 1, "x...x...x...x...", 0.45f, 0.2f),
            KitRow(SoundType.OpenHat, "Open Hat", 0.0f, 0.5f, 0.45f, 0.0f, 0.2f, 1, "..x...x...x...x.", 0.4f, -0.2f),
            KitRow(SoundType.LowTom, "Low Tom", 0.0f, 0.5f, 0.4f, 0.1f, 0.5f, 0, "................", 0.5f, -0.3f),
            KitRow(SoundType.HighTom, "High Tom", 0.0f, 0.5f, 0.4f, 0.1f, 0.5f, 0, "................", 0.5f, 0.3f),
            KitRow(SoundType.Perc, "FM Metal", 0.0f, 0.35f, 0.5f, 0.0f, 0.3f, 0, "................", 0.4f, 0.0f),
        )),

    )

    val names: List<String> = list.map { it.name }

    private fun kit(name: String): Kit? = list.firstOrNull { it.name == name }

    /** Sound settings for a type in a kit. Types a kit does not use come from 808 Dark, or plain defaults. */
    fun preset(kit: String, type: SoundType): VoicePreset =
        kit(kit)?.rows?.firstOrNull { it.type == type }?.preset
            ?: kit(DEFAULT)?.rows?.firstOrNull { it.type == type }?.preset
            ?: list.firstNotNullOfOrNull { k -> k.rows.firstOrNull { it.type == type }?.preset }
            ?: VoicePreset(0f, 0.5f, 0.5f, 0f)

    fun newRow(kit: String, type: SoundType, volume: Float = 0.8f, pan: Float = 0f): RowState {
        val p = preset(kit, type)
        return RowState(name = type.label, sound = type.ordinal, volume = volume, pan = pan,
            tune = p.tune, decay = p.decay, tone = p.tone, drive = p.drive, snap = p.snap, choke = p.choke)
    }

    /** Applies a kit's sound to every synthesized row; steps stay as they are. */
    fun apply(project: ProjectState, kit: String): ProjectState = project.copy(
        kit = kit,
        rows = project.rows.map { r ->
            if (r.soundType == SoundType.Sample) r else {
                val p = preset(kit, r.soundType)
                r.copy(tune = p.tune, decay = p.decay, tone = p.tone, drive = p.drive, snap = p.snap, choke = p.choke)
            }
        }
    )

    /** A kit's rows with its beat, as drum rows. */
    fun rows(k: Kit): List<RowState> = k.rows.map { kr ->
        var r = RowState(name = kr.name, sound = kr.type.ordinal, volume = kr.volume, pan = kr.pan,
            tune = kr.tune, decay = kr.decay, tone = kr.tone, drive = kr.drive, snap = kr.snap, choke = kr.choke)
        for (i in 0 until 16) {
            val st = when (val c = kr.pattern.getOrElse(i % kr.pattern.length) { '.' }) {
                'X' -> StepState(1f)
                'x' -> StepState(0.8f)
                'o' -> StepState(0.45f)
                in '2'..'4' -> StepState(0.7f, r = c - '0')
                else -> null
            }
            if (st != null) r = r.withStep(i, st)
        }
        r
    }
}

object Starters {
    /** Each kit with its beat, then an empty beat. */
    val names: List<String> = Kits.names + "Empty"

    fun make(which: Int, name: String = "My beat"): ProjectState {
        val k = Kits.list.getOrNull(which)
        if (k != null) return ProjectState(name = name, tempo = k.bpm, swing = k.swing, kit = k.name, rows = Kits.rows(k))
        val d = Kits.DEFAULT
        return ProjectState(name = name, kit = d, rows = listOf(
            Kits.newRow(d, SoundType.Kick, 0.9f),
            Kits.newRow(d, SoundType.Snare, 0.8f),
            Kits.newRow(d, SoundType.ClosedHat, 0.45f),
            Kits.newRow(d, SoundType.OpenHat, 0.4f),
        ))
    }
}
