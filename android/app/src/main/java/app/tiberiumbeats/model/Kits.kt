// Tiberium Beats - built-in kits and starter beats (all synthesized, no sample files).
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

data class VoicePreset(val tune: Float, val decay: Float, val tone: Float, val drive: Float)

object Kits {
    const val DEFAULT = "808 Dark"

    private val dark = mapOf(
        SoundType.Kick to VoicePreset(0f, 0.45f, 0.5f, 0.15f),
        SoundType.Snare to VoicePreset(0f, 0.5f, 0.45f, 0.1f),
        SoundType.Clap to VoicePreset(0f, 0.5f, 0.5f, 0f),
        SoundType.ClosedHat to VoicePreset(0f, 0.4f, 0.45f, 0f),
        SoundType.OpenHat to VoicePreset(0f, 0.5f, 0.45f, 0f),
        SoundType.LowTom to VoicePreset(0f, 0.5f, 0.4f, 0.1f),
        SoundType.HighTom to VoicePreset(0f, 0.5f, 0.4f, 0.1f),
        SoundType.Perc to VoicePreset(0f, 0.35f, 0.5f, 0f),
    )
    private val industrial = mapOf(
        SoundType.Kick to VoicePreset(-3f, 0.6f, 0.3f, 0.6f),
        SoundType.Snare to VoicePreset(-2f, 0.6f, 0.3f, 0.45f),
        SoundType.Clap to VoicePreset(-2f, 0.7f, 0.35f, 0.3f),
        SoundType.ClosedHat to VoicePreset(-3f, 0.3f, 0.3f, 0.2f),
        SoundType.OpenHat to VoicePreset(-3f, 0.6f, 0.3f, 0.2f),
        SoundType.LowTom to VoicePreset(-2f, 0.5f, 0.4f, 0.35f),
        SoundType.HighTom to VoicePreset(-2f, 0.5f, 0.4f, 0.35f),
        SoundType.Perc to VoicePreset(-5f, 0.5f, 0.7f, 0.3f),
    )
    private val breakbeat = mapOf(
        SoundType.Kick to VoicePreset(-1f, 0.4f, 0.65f, 0.1f),
        SoundType.Snare to VoicePreset(1f, 0.45f, 0.7f, 0.05f),
        SoundType.Clap to VoicePreset(1f, 0.4f, 0.65f, 0f),
        SoundType.ClosedHat to VoicePreset(1f, 0.35f, 0.7f, 0f),
        SoundType.OpenHat to VoicePreset(1f, 0.45f, 0.7f, 0f),
        SoundType.LowTom to VoicePreset(1f, 0.45f, 0.6f, 0f),
        SoundType.HighTom to VoicePreset(1f, 0.45f, 0.6f, 0f),
        SoundType.Perc to VoicePreset(0f, 0.3f, 0.6f, 0f),
    )

    val all: Map<String, Map<SoundType, VoicePreset>> = linkedMapOf(
        "808 Dark" to dark,
        "Industrial" to industrial,
        "Breakbeat" to breakbeat,
    )

    fun preset(kit: String, type: SoundType): VoicePreset =
        all[kit]?.get(type) ?: dark[type] ?: VoicePreset(0f, 0.5f, 0.5f, 0f)

    fun newRow(kit: String, type: SoundType, volume: Float = 0.8f, pan: Float = 0f): RowState {
        val p = preset(kit, type)
        return RowState(name = type.label, sound = type.ordinal, volume = volume, pan = pan,
            tune = p.tune, decay = p.decay, tone = p.tone, drive = p.drive)
    }

    /** Applies a kit's sound to every synthesized row; steps stay as they are. */
    fun apply(project: ProjectState, kit: String): ProjectState = project.copy(
        kit = kit,
        rows = project.rows.map { r ->
            if (r.soundType == SoundType.Sample) r else {
                val p = preset(kit, r.soundType)
                r.copy(tune = p.tune, decay = p.decay, tone = p.tone, drive = p.drive)
            }
        }
    )
}

object Starters {
    val names = listOf("Four on the floor", "Breakbeat", "Industrial", "Empty")

    private fun RowState.hits(vararg steps: Int, v: Float = 0.85f): RowState {
        var r = this
        for (s in steps) r = r.withStep(s, StepState(v, 1f))
        return r
    }

    fun make(which: Int, name: String = "My beat"): ProjectState = when (which) {
        0 -> {
            val k = "808 Dark"
            ProjectState(name = name, tempo = 128f, kit = k, rows = listOf(
                Kits.newRow(k, SoundType.Kick, 0.9f).filled(16, Fill.Every4, 0.95f),
                Kits.newRow(k, SoundType.Clap, 0.7f).hits(4, 12),
                Kits.newRow(k, SoundType.ClosedHat, 0.45f, 0.2f).hits(0, 4, 8, 12, v = 0.6f),
                Kits.newRow(k, SoundType.OpenHat, 0.4f, -0.2f).filled(16, Fill.Offbeats, 0.7f),
            ))
        }
        1 -> {
            val k = "Breakbeat"
            ProjectState(name = name, tempo = 140f, swing = 0.15f, kit = k, rows = listOf(
                Kits.newRow(k, SoundType.Kick, 0.9f).hits(0, 10, v = 0.95f).hits(7, v = 0.6f),
                Kits.newRow(k, SoundType.Snare, 0.8f).hits(4, 12, v = 0.9f).hits(15, v = 0.45f),
                Kits.newRow(k, SoundType.ClosedHat, 0.4f, 0.25f).filled(16, Fill.Every2, 0.55f),
                Kits.newRow(k, SoundType.Perc, 0.35f, -0.4f).hits(3, v = 0.6f)
                    .withStep(11, StepState(0.6f, 0.5f)),
            ))
        }
        2 -> {
            val k = "Industrial"
            ProjectState(name = name, tempo = 112f, kit = k, rows = listOf(
                Kits.newRow(k, SoundType.Kick, 0.9f).hits(0, 3, 8, 11, v = 0.9f),
                Kits.newRow(k, SoundType.Snare, 0.75f).hits(4, 12, v = 0.9f),
                Kits.newRow(k, SoundType.Perc, 0.4f, 0.3f).hits(2, 7, 14, v = 0.65f),
                Kits.newRow(k, SoundType.ClosedHat, 0.35f, -0.25f).filled(16, Fill.Every2, 0.5f),
                Kits.newRow(k, SoundType.LowTom, 0.55f, -0.3f).hits(13, 15, v = 0.7f),
            ))
        }
        else -> {
            val k = Kits.DEFAULT
            ProjectState(name = name, kit = k, rows = listOf(
                Kits.newRow(k, SoundType.Kick, 0.9f),
                Kits.newRow(k, SoundType.Snare, 0.8f),
                Kits.newRow(k, SoundType.ClosedHat, 0.45f),
                Kits.newRow(k, SoundType.OpenHat, 0.4f),
            ))
        }
    }
}
