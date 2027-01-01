// Tiberium Beats - loops (patterns) and the song timeline that places them.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.model

import kotlinx.serialization.Serializable

const val MAX_LOOPS = 26          // A to Z
const val MAX_SONG_BARS = 128

/**
 * What one loop keeps for itself: its drum steps and the notes of each keyboard part.
 * The sounds (kit, synth sounds, volumes) are shared by every loop.
 */
@Serializable
data class LoopState(
    val name: String,
    val numSteps: Int = 16,
    val drumSteps: List<List<StepState>> = emptyList(),   // one list per drum row
    val notes: List<List<NoteState>> = emptyList(),       // one list per keyboard part
    val partLengths: List<Int> = emptyList(),             // one length per keyboard part
    val fxLanes: List<FxLaneState> = emptyList()          // FX lanes on the drums
)

/** A block on a song track: from bar `start` for `bars` bars it plays loop `loop`. */
@Serializable
data class ClipState(val start: Int, val bars: Int, val loop: Int) {
    val end: Int get() = start + bars
}

/** The song: one track for the drums, one per keyboard part and one per mic part. */
@Serializable
data class SongState(
    val drums: List<ClipState> = emptyList(),
    val keys: List<List<ClipState>> = emptyList(),
    val audio: List<List<ClipState>> = emptyList()
) {
    val isEmpty: Boolean get() = drums.isEmpty() && keys.all { it.isEmpty() } && audio.all { it.isEmpty() }
    /** Length in bars: the end of the last block. */
    val bars: Int get() = maxOf(
        drums.maxOfOrNull { it.end } ?: 0,
        keys.maxOfOrNull { t -> t.maxOfOrNull { it.end } ?: 0 } ?: 0,
        audio.maxOfOrNull { t -> t.maxOfOrNull { it.end } ?: 0 } ?: 0
    )
}

/** Which song track: the drums, a keyboard part or a mic part. */
sealed interface TrackRef {
    data object Drums : TrackRef
    data class Keys(val part: Int) : TrackRef
    data class Mic(val part: Int) : TrackRef
}

fun loopLetter(i: Int): String = if (i in 0 until 26) ('A' + i).toString() else "${i + 1}"

// ---------------------------------------------------------------- loops

val ProjectState.loopCount: Int get() = maxOf(1, loops.size)

fun ProjectState.loopName(i: Int): String = loops.getOrNull(i)?.name ?: "Loop ${loopLetter(i)}"

/** The current loop's data, taken from the rows and parts on screen. */
fun ProjectState.captureLoop(): LoopState = LoopState(
    name = loopName(currentLoop),
    numSteps = numSteps,
    drumSteps = rows.map { it.steps },
    notes = keys.map { it.notes },
    partLengths = keys.map { it.lengthSteps },
    fxLanes = fxLanes
)

/** The loop list with the current loop brought up to date. */
fun ProjectState.syncedLoops(): List<LoopState> {
    val list = loops.toMutableList()
    while (list.size < currentLoop + 1) list.add(LoopState(name = "Loop ${loopLetter(list.size)}"))
    list[currentLoop] = captureLoop()
    return list
}

/** Puts a loop's steps and notes into the rows and parts (everything else stays). */
fun ProjectState.withLoopData(l: LoopState): ProjectState = copy(
    numSteps = l.numSteps.coerceIn(8, MAX_STEPS),
    fxLanes = l.fxLanes,
    rows = rows.mapIndexed { i, r -> r.copy(steps = l.drumSteps.getOrNull(i)?.padSteps() ?: List(MAX_STEPS) { StepState() }) },
    keys = keys.mapIndexed { i, k ->
        k.copy(notes = l.notes.getOrNull(i) ?: emptyList(), lengthSteps = l.partLengths.getOrNull(i) ?: 16)
    }
)

private fun List<StepState>.padSteps(): List<StepState> =
    if (size >= MAX_STEPS) this else this + List(MAX_STEPS - size) { StepState() }

/** Makes another loop the one on screen. */
fun ProjectState.switchLoop(i: Int): ProjectState {
    val list = syncedLoops()
    if (i !in list.indices || i == currentLoop) return copy(loops = list)
    return copy(loops = list, currentLoop = i).withLoopData(list[i])
}

/** The project as it would be with loop i on screen (for playing it in the song). */
fun ProjectState.loopAsProject(i: Int): ProjectState =
    if (i == currentLoop) this else loops.getOrNull(i)?.let { withLoopData(it) } ?: withLoopData(LoopState(name = ""))

/** Changes every stored loop, for when a row or part is added, moved or removed. */
fun ProjectState.mapLoops(change: (LoopState) -> LoopState): ProjectState =
    copy(loops = syncedLoops().map(change))

// ---------------------------------------------------------------- song encoding

/** Flat encoding read by the C++ engine (see Song::decode). */
fun ProjectState.encodeSong(): FloatArray {
    val out = ArrayList<Float>(4096)
    val n = loopCount
    out.add(1f)
    out.add(n.toFloat())
    for (i in 0 until n) {
        val e = loopAsProject(i).encode()
        out.add(e.size.toFloat())
        for (v in e) out.add(v)
    }
    fun track(t: List<ClipState>) {
        val clips = t.filter { it.loop in 0 until n && it.bars > 0 && it.start >= 0 && it.end <= MAX_SONG_BARS }
        out.add(clips.size.toFloat())
        for (c in clips) { out.add(c.start * 16f); out.add(c.bars * 16f); out.add(c.loop.toFloat()) }
    }
    track(song.drums)
    val nk = keys.size.coerceAtMost(MAX_KEYS_PARTS)
    out.add(nk.toFloat())
    for (i in 0 until nk) track(song.keys.getOrNull(i) ?: emptyList())
    val na = audio.size.coerceAtMost(MAX_AUDIO_PARTS)
    out.add(na.toFloat())
    for (i in 0 until na) track(song.audio.getOrNull(i) ?: emptyList())
    return out.toFloatArray()
}

// ---------------------------------------------------------------- song editing

fun SongState.track(t: TrackRef): List<ClipState> = when (t) {
    TrackRef.Drums -> drums
    is TrackRef.Keys -> keys.getOrNull(t.part) ?: emptyList()
    is TrackRef.Mic -> audio.getOrNull(t.part) ?: emptyList()
}

fun SongState.withTrack(t: TrackRef, clips: List<ClipState>): SongState {
    val sorted = clips.sortedBy { it.start }
    fun List<List<ClipState>>.set(i: Int): List<List<ClipState>> {
        val l = toMutableList()
        while (l.size <= i) l.add(emptyList())
        l[i] = sorted
        return l
    }
    return when (t) {
        TrackRef.Drums -> copy(drums = sorted)
        is TrackRef.Keys -> copy(keys = keys.set(t.part))
        is TrackRef.Mic -> copy(audio = audio.set(t.part))
    }
}

/** Places a block, cutting away any part of other blocks it covers. */
fun List<ClipState>.placed(c: ClipState): List<ClipState> {
    val out = ArrayList<ClipState>()
    for (o in this) {
        if (o.end <= c.start || o.start >= c.end) { out.add(o); continue }
        if (o.start < c.start) out.add(o.copy(bars = c.start - o.start))
        if (o.end > c.end) out.add(o.copy(start = c.end, bars = o.end - c.end))
    }
    out.add(c)
    return out.sortedBy { it.start }
}

/** Removes track index i from a per-part track list, for when a part is deleted. */
fun List<List<ClipState>>.removedAt(i: Int): List<List<ClipState>> =
    if (i in indices) toMutableList().also { it.removeAt(i) } else this

fun List<List<ClipState>>.duplicatedAt(i: Int): List<List<ClipState>> =
    if (i in indices) toMutableList().also { it.add(i + 1, it[i]) } else this

/** Deletes loop `loop` from the song: its blocks go and later loops move down one. */
fun SongState.withoutLoop(loop: Int): SongState {
    fun List<ClipState>.fix() = filter { it.loop != loop }.map { if (it.loop > loop) it.copy(loop = it.loop - 1) else it }
    return SongState(drums.fix(), keys.map { it.fix() }, audio.map { it.fix() })
}
