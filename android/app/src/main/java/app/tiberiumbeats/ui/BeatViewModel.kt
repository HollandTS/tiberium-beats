// Tiberium Beats - app state: the current beat, playback, saving and export.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import android.app.Application
import android.net.Uri
import android.provider.OpenableColumns
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import app.tiberiumbeats.audio.DecodedSample
import app.tiberiumbeats.audio.ExportFormat
import app.tiberiumbeats.audio.ExportOutcome
import app.tiberiumbeats.audio.Exporter
import app.tiberiumbeats.audio.LoudnessTarget
import app.tiberiumbeats.audio.NativeEngine
import app.tiberiumbeats.audio.SampleDecoder
import app.tiberiumbeats.data.ProjectInfo
import app.tiberiumbeats.data.ProjectStore
import app.tiberiumbeats.model.AUDIO_SAMPLE_BASE
import app.tiberiumbeats.model.AudioPartState
import app.tiberiumbeats.model.Fill
import app.tiberiumbeats.model.MAX_AUDIO_PARTS
import app.tiberiumbeats.model.KeysPartState
import app.tiberiumbeats.model.MAX_KEYS_PARTS
import app.tiberiumbeats.model.MAX_NOTES
import app.tiberiumbeats.model.ModState
import app.tiberiumbeats.model.NoteState
import app.tiberiumbeats.model.Scale
import app.tiberiumbeats.model.SynthInfo
import app.tiberiumbeats.model.Kits
import app.tiberiumbeats.model.MAX_ROWS
import app.tiberiumbeats.model.ProjectState
import app.tiberiumbeats.model.RowState
import app.tiberiumbeats.model.SoundType
import app.tiberiumbeats.model.Starters
import app.tiberiumbeats.model.StepState
import app.tiberiumbeats.model.filled
import app.tiberiumbeats.model.ClipState
import app.tiberiumbeats.model.FxLaneState
import app.tiberiumbeats.model.FxPresets
import app.tiberiumbeats.model.MAX_FX_LANES
import app.tiberiumbeats.model.LoopState
import app.tiberiumbeats.model.MAX_LOOPS
import app.tiberiumbeats.model.MAX_SONG_BARS
import app.tiberiumbeats.model.TrackRef
import app.tiberiumbeats.model.duplicatedAt
import app.tiberiumbeats.model.encodeSong
import app.tiberiumbeats.model.loopCount
import app.tiberiumbeats.model.loopLetter
import app.tiberiumbeats.model.mapLoops
import app.tiberiumbeats.model.placed
import app.tiberiumbeats.model.removedAt
import app.tiberiumbeats.model.switchLoop
import app.tiberiumbeats.model.syncedLoops
import app.tiberiumbeats.model.track
import app.tiberiumbeats.model.withLoopData
import app.tiberiumbeats.model.withTrack
import app.tiberiumbeats.model.withoutLoop
import app.tiberiumbeats.model.InsertPresets
import app.tiberiumbeats.model.InsertState
import app.tiberiumbeats.model.InsertType
import app.tiberiumbeats.model.MAX_INSERTS
import app.tiberiumbeats.model.MixTrack
import app.tiberiumbeats.model.inserts
import app.tiberiumbeats.model.withInserts
import app.tiberiumbeats.model.withTrackMix
import app.tiberiumbeats.audio.TRACKS
import app.tiberiumbeats.audio.TRACK_METER_SIZE
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.sync.withLock
import app.tiberiumbeats.model.Instruments
import java.io.File

/** What the mic screen is doing. */
sealed interface MicState {
    data object Idle : MicState
    /** Waiting for the take to start; beatsLeft counts down the count-in (0 when there is none). */
    data class Waiting(val beatsLeft: Int) : MicState
    data class Recording(val progress: Float) : MicState
    data class Review(val part: Int, val shape: FloatArray, val seconds: Float) : MicState
    data class Failed(val message: String) : MicState
}

/** The phone delay test. */
sealed interface LatencyState {
    data object Idle : LatencyState
    data object Running : LatencyState
    data class Done(val good: Boolean, val message: String) : LatencyState
}

sealed interface ExportState {
    data object Idle : ExportState
    data class Running(val progress: Float) : ExportState
    data class Done(val outcome: ExportOutcome) : ExportState
    data class Failed(val message: String) : ExportState
}

class BeatViewModel(app: Application) : AndroidViewModel(app) {
    private val store = ProjectStore(app)
    private var projectId: String

    private val _project = MutableStateFlow(ProjectState())
    val project: StateFlow<ProjectState> = _project.asStateFlow()

    private val _playing = MutableStateFlow(false)
    val playing: StateFlow<Boolean> = _playing.asStateFlow()

    private val _step = MutableStateFlow(-1)
    val currentStep: StateFlow<Int> = _step.asStateFlow()

    // Play position in 1/16 steps (with fractions), -1 when stopped.
    private val _position = MutableStateFlow(-1f)
    val position: StateFlow<Float> = _position.asStateFlow()

    /** True while the song screen plays the song instead of the current loop. */
    private val _songMode = MutableStateFlow(false)
    val songMode: StateFlow<Boolean> = _songMode.asStateFlow()

    private val _recording = MutableStateFlow(false)
    val recording: StateFlow<Boolean> = _recording.asStateFlow()

    private val _meter = MutableStateFlow(0f)
    val meter: StateFlow<Float> = _meter.asStateFlow()

    /** Per track: level (0..1+, falls slowly), then compressor gain reduction in dB per effect slot. */
    private val _trackMeters = MutableStateFlow(FloatArray(TRACK_METER_SIZE))
    val trackMeters: StateFlow<FloatArray> = _trackMeters.asStateFlow()

    private val _export = MutableStateFlow<ExportState>(ExportState.Idle)
    val exportState: StateFlow<ExportState> = _export.asStateFlow()

    private val _message = MutableStateFlow<String?>(null)
    val message: StateFlow<String?> = _message.asStateFlow()

    private val _projects = MutableStateFlow<List<ProjectInfo>>(emptyList())
    val projects: StateFlow<List<ProjectInfo>> = _projects.asStateFlow()

    private val undoStack = ArrayDeque<ProjectState>()
    private val _canUndo = MutableStateFlow(false)
    val canUndo: StateFlow<Boolean> = _canUndo.asStateFlow()

    private var saveJob: Job? = null
    private var pollJob: Job? = null
    private var exportCancelled = false

    // Which file is loaded in each engine sample slot (slot = row index, mic parts from 16).
    private val loadedSlots = arrayOfNulls<String>(AUDIO_SAMPLE_BASE + MAX_AUDIO_PARTS)

    private val prefs = app.getSharedPreferences("tiberium", android.content.Context.MODE_PRIVATE)

    private val _mic = MutableStateFlow<MicState>(MicState.Idle)
    val micState: StateFlow<MicState> = _mic.asStateFlow()

    private val _micLevel = MutableStateFlow(0f)
    val micLevel: StateFlow<Float> = _micLevel.asStateFlow()

    private val _micOn = MutableStateFlow(false)
    val micOn: StateFlow<Boolean> = _micOn.asStateFlow()

    private val _latency = MutableStateFlow<LatencyState>(LatencyState.Idle)
    val latencyState: StateFlow<LatencyState> = _latency.asStateFlow()

    /** Moves takes to make up for the phone's delay. + means the sound moves earlier. */
    private val _micOffset = MutableStateFlow(prefs.getFloat("mic_offset_ms", 0f))
    val micOffsetMs: StateFlow<Float> = _micOffset.asStateFlow()

    private val _latencyTested = MutableStateFlow(prefs.getBoolean("mic_tested", false))
    val latencyTested: StateFlow<Boolean> = _latencyTested.asStateFlow()

    private var levelJob: Job? = null
    private var takeJob: Job? = null
    private var takeStartedPlay = false
    private val decodeCache = HashMap<String, DecodedSample>()

    init {
        val existing = store.currentId?.takeIf { store.load(it) != null }
        if (existing != null) {
            projectId = existing
            _project.value = store.load(existing)!!
        } else {
            projectId = store.newId()
            store.currentId = projectId
            _project.value = Starters.make(0)
            store.save(projectId, _project.value)
        }
        pushToEngine(_project.value)
        refreshProjects()
    }

    // ------------------------------------------------------------ audio life cycle

    fun onAppVisible() {
        if (!NativeEngine.nativeStart()) _message.value = "Could not open the audio output"
    }

    fun onAppHidden() {
        allKeysUp()
        stopRecording()
        stopMic()
        if (_playing.value) togglePlay()
        NativeEngine.nativeStop()
        saveNow()
    }

    fun togglePlay() {
        if (_playing.value) {
            NativeEngine.nativeStopPlayback()
            _playing.value = false
            _step.value = -1
            _position.value = -1f
            _recording.value = false
            recordStarts.clear()
            pollJob?.cancel()
            _meter.value = 0f
            _trackMeters.value = FloatArray(TRACK_METER_SIZE)
        } else {
            NativeEngine.nativePlay()
            _playing.value = true
            startPolling()
        }
    }

    private fun startPolling() {
        pollJob?.cancel()
        pollJob = viewModelScope.launch {
            val m = FloatArray(3)
            val t = FloatArray(TRACK_METER_SIZE)
            var tick = 0
            while (isActive) {
                _step.value = NativeEngine.nativeCurrentStep()
                _position.value = NativeEngine.nativePosition()
                NativeEngine.nativeMeter(m)
                _meter.value = maxOf(m[0], m[1])
                if (++tick % 3 == 0) {   // the mixer meters, about 20 times a second
                    NativeEngine.nativeTrackMeters(t)
                    val old = _trackMeters.value
                    val next = t.copyOf()
                    for (i in 0 until TRACKS) next[i] = maxOf(t[i], old[i] * 0.8f)
                    _trackMeters.value = next
                }
                delay(16)
            }
        }
    }

    fun preview(row: Int) = NativeEngine.nativePreview(row, 0.85f)

    // ------------------------------------------------------------ editing

    private fun edit(keepUndo: Boolean = true, change: (ProjectState) -> ProjectState) {
        val old = _project.value
        val new = change(old)
        if (new == old) return
        if (keepUndo) {
            undoStack.addLast(old)
            while (undoStack.size > 100) undoStack.removeFirst()
            _canUndo.value = true
        }
        _project.value = new
        pushToEngine(new)
        scheduleSave()
    }

    fun undo() {
        val prev = undoStack.removeLastOrNull() ?: return
        _canUndo.value = undoStack.isNotEmpty()
        _project.value = prev
        pushToEngine(prev)
        scheduleSave()
    }

    private fun editRow(row: Int, change: (RowState) -> RowState) = edit { p ->
        if (row !in p.rows.indices) p
        else p.copy(rows = p.rows.toMutableList().also { it[row] = change(it[row]) })
    }

    fun toggleStep(row: Int, step: Int) = editRow(row) { r ->
        val s = r.step(step)
        r.withStep(step, if (s.v > 0f) StepState(0f, 1f) else StepState(0.8f, 1f))
    }

    fun paintStep(row: Int, step: Int, on: Boolean) = editRow(row) { r ->
        val s = r.step(step)
        if ((s.v > 0f) == on) r else r.withStep(step, if (on) StepState(0.8f, 1f) else StepState(0f, 1f))
    }

    fun setStep(row: Int, step: Int, s: StepState) = editRow(row) { it.withStep(step, s) }

    fun fill(row: Int, fill: Fill) = edit { p ->
        if (row !in p.rows.indices) p
        else p.copy(rows = p.rows.toMutableList().also { it[row] = it[row].filled(p.numSteps, fill) })
    }

    /** For sliders: one undo entry per drag is enough, so slider moves skip undo. */
    fun updateRow(row: Int, keepUndo: Boolean, change: (RowState) -> RowState) = edit(keepUndo) { p ->
        if (row !in p.rows.indices) p
        else p.copy(rows = p.rows.toMutableList().also { it[row] = change(it[row]) })
    }

    fun markUndoPoint() {
        undoStack.addLast(_project.value)
        while (undoStack.size > 100) undoStack.removeFirst()
        _canUndo.value = true
    }

    fun setSound(row: Int, type: SoundType) = editRow(row) { r ->
        val p = Kits.preset(_project.value.kit, type)
        r.copy(sound = type.ordinal, name = if (r.name == r.soundType.label || r.soundType == SoundType.Sample) type.label else r.name,
            tune = p.tune, decay = if (type == SoundType.Sample) 1f else p.decay,
            tone = if (type == SoundType.Sample) 1f else p.tone, drive = p.drive, snap = p.snap, choke = p.choke)
    }

    fun addRow(type: SoundType = SoundType.Perc) = edit { p ->
        if (p.rows.size >= MAX_ROWS) p else p.copy(rows = p.rows + Kits.newRow(p.kit, type, 0.7f))
    }

    fun removeRow(row: Int) = edit { p ->
        if (row !in p.rows.indices) p
        else p.mapLoops { l -> l.copy(drumSteps = l.drumSteps.withoutIndex(row)) }
            .copy(rows = p.rows.toMutableList().also { it.removeAt(row) })
    }

    fun duplicateRow(row: Int) = edit { p ->
        if (row !in p.rows.indices || p.rows.size >= MAX_ROWS) p
        else p.mapLoops { l -> l.copy(drumSteps = l.drumSteps.withCopyAt(row)) }
            .copy(rows = p.rows.toMutableList().also { it.add(row + 1, it[row].copy(name = it[row].name + " 2")) })
    }

    fun setNumSteps(n: Int) = edit { p ->
        // Going from 16 to 32 copies the first half, like FL Studio's pattern length.
        if (n == p.numSteps) p else if (n > p.numSteps) p.copy(numSteps = n, rows = p.rows.map { r ->
            var rr = r
            for (s in p.numSteps until n) rr = rr.withStep(s, r.step(s % p.numSteps))
            rr
        }) else p.copy(numSteps = n)
    }

    fun setTempo(bpm: Float, keepUndo: Boolean = false) = edit(keepUndo) { it.copy(tempo = bpm.coerceIn(40f, 300f)) }
    fun setSwing(sw: Float, keepUndo: Boolean = false) = edit(keepUndo) { it.copy(swing = sw.coerceIn(0f, 0.75f)) }
    fun setKit(kit: String) = edit { Kits.apply(it, kit) }
    /** Replaces this loop's drums with a starter beat. Other loops lose their drum steps, since the rows change. */
    fun loadStarter(which: Int) = edit { p ->
        val s = Starters.make(which, p.name)
        val loops = p.syncedLoops().mapIndexed { i, l -> if (i == p.currentLoop) l else l.copy(drumSteps = emptyList()) }
        p.copy(rows = s.rows, numSteps = s.numSteps, tempo = s.tempo, swing = s.swing, kit = s.kit, loops = loops)
    }
    fun setMaster(glue: Float, punch: Float, air: Float, monoBass: Boolean) =
        edit(false) { it.copy(glue = glue, punch = punch, air = air, monoBass = monoBass) }
    fun rename(name: String) = edit(false) { it.copy(name = name.take(40).ifBlank { "My beat" }) }
    fun setExportBars(bars: Int) = edit(false) { it.copy(exportBars = bars) }


    // ------------------------------------------------------------ keyboard parts

    private fun editPart(part: Int, keepUndo: Boolean = true, change: (KeysPartState) -> KeysPartState) = edit(keepUndo) { p ->
        if (part !in p.keys.indices) p
        else p.copy(keys = p.keys.toMutableList().also { it[part] = change(it[part]) })
    }

    /** Adds a keyboard part with a factory sound. Returns its index, or -1 if there is no room. */
    fun addKeysPart(sound: Int): Int {
        val p = _project.value
        if (p.keys.size >= MAX_KEYS_PARTS) return -1
        val patch = SynthInfo.factory(sound)
        edit { it.copy(keys = it.keys + KeysPartState(name = patch.name, patch = patch)) }
        return _project.value.keys.size - 1
    }

    fun removeKeysPart(part: Int) {
        allKeysUp(part)
        edit { p ->
            if (part !in p.keys.indices) p
            else p.mapLoops { l -> l.copy(notes = l.notes.withoutIndex(part), partLengths = l.partLengths.withoutIndex(part)) }
                .copy(keys = p.keys.toMutableList().also { it.removeAt(part) }, song = p.song.copy(keys = p.song.keys.removedAt(part)))
        }
    }

    fun duplicateKeysPart(part: Int) = edit { p ->
        if (part !in p.keys.indices || p.keys.size >= MAX_KEYS_PARTS) p
        else p.mapLoops { l -> l.copy(notes = l.notes.withCopyAt(part), partLengths = l.partLengths.withCopyAt(part)) }
            .copy(keys = p.keys.toMutableList().also { it.add(part + 1, it[part].copy(name = it[part].name + " 2")) },
                song = p.song.copy(keys = p.song.keys.duplicatedAt(part)))
    }

    fun renameKeysPart(part: Int, name: String) = editPart(part, false) { it.copy(name = name.take(24).ifBlank { it.name }) }

    /** Loads a factory sound into the part. Keeps the notes. */
    fun setPartSound(part: Int, sound: Int) = editPart(part) { k ->
        val patch = SynthInfo.factory(sound)
        k.copy(patch = patch, name = if (k.name == k.patch.name) patch.name else k.name)
    }

    fun setParam(part: Int, id: String, value: Float, keepUndo: Boolean = false) =
        editPart(part, keepUndo) { it.copy(patch = it.patch.with(id, value)) }

    fun setMods(part: Int, mods: List<ModState>) = editPart(part) { it.copy(patch = it.patch.copy(mods = mods)) }

    /** Slider moves on a modulation amount skip undo. The index counts only the used slots. */
    fun setModAmount(part: Int, index: Int, amount: Float) = editPart(part, false) { k ->
        val m = k.patch.mods.filter { it.source > 0 }.toMutableList()
        if (index in m.indices) m[index] = m[index].copy(amount = amount.coerceIn(-1f, 1f))
        k.copy(patch = k.patch.copy(mods = m))
    }

    fun setPartLength(part: Int, steps: Int) = editPart(part) { k ->
        val len = steps.coerceIn(16, 64)
        // Making it longer repeats the notes, like the drum steps do.
        val notes = if (len > k.lengthSteps && k.notes.isNotEmpty()) {
            val out = k.notes.toMutableList()
            var start = k.lengthSteps
            while (start < len) {
                k.notes.forEach { n -> if (n.s + start < len) out.add(n.copy(s = n.s + start)) }
                start += k.lengthSteps
            }
            out.take(MAX_NOTES)
        } else k.notes.filter { it.s < len }.map { if (it.s + it.l > len) it.copy(l = len - it.s) else it }
        k.copy(lengthSteps = len, notes = notes)
    }

    fun setPartMix(part: Int, volume: Float, pan: Float, keepUndo: Boolean = false) =
        editPart(part, keepUndo) { it.copy(volume = volume.coerceIn(0f, 1.5f), pan = pan.coerceIn(-1f, 1f)) }

    fun togglePartMute(part: Int) = editPart(part) { it.copy(mute = !it.mute) }
    fun togglePartSolo(part: Int) = editPart(part) { it.copy(solo = !it.solo) }

    fun addNote(part: Int, note: NoteState) = editPart(part) { k ->
        if (k.notes.size >= MAX_NOTES) k
        else k.copy(notes = k.notes.filterNot { it.p == note.p && kotlin.math.abs(it.s - note.s) < 0.01f } + clampNote(note, k.lengthSteps))
    }

    fun removeNote(part: Int, index: Int) = editPart(part) { k ->
        if (index !in k.notes.indices) k else k.copy(notes = k.notes.toMutableList().also { it.removeAt(index) })
    }

    /** For dragging: no undo entry per move. Call markUndoPoint() when the drag starts. */
    fun updateNote(part: Int, index: Int, note: NoteState) = editPart(part, false) { k ->
        if (index !in k.notes.indices) k
        else k.copy(notes = k.notes.toMutableList().also { it[index] = clampNote(note, k.lengthSteps) })
    }

    private fun clampNote(n: NoteState, len: Int): NoteState {
        val s = n.s.coerceIn(0f, len - 0.0625f)
        return n.copy(s = s, l = n.l.coerceIn(0.0625f, len - s), p = n.p.coerceIn(0, 127), v = n.v.coerceIn(0.05f, 1f))
    }

    /** Moves note starts to the nearest grid line. grid is in steps (1 = 1/16). */
    fun quantizePart(part: Int, grid: Float) = editPart(part) { k ->
        k.copy(notes = k.notes.map { n ->
            val s = (kotlin.math.round(n.s / grid) * grid).coerceIn(0f, k.lengthSteps - grid)
            clampNote(n.copy(s = s, l = maxOf(grid, kotlin.math.round(n.l / grid) * grid)), k.lengthSteps)
        }.distinctBy { it.p to it.s })
    }

    fun clearPart(part: Int) = editPart(part) { it.copy(notes = emptyList()) }

    fun transposePart(part: Int, semis: Int) = editPart(part) { k ->
        k.copy(notes = k.notes.map { it.copy(p = (it.p + semis).coerceIn(0, 127)) })
    }

    fun setScale(root: Int, scale: Scale) = edit { it.copy(scaleRoot = ((root % 12) + 12) % 12, scale = scale.name) }

    // ------------------------------------------------------------ playing the keys

    private val downKeys = HashSet<Long>()
    private val recordStarts = HashMap<Long, Pair<Float, Float>>()   // key -> (start step, velocity)
    private fun keyOf(part: Int, pitch: Int) = part.toLong() * 1000 + pitch

    fun keyDown(part: Int, pitch: Int, velocity: Float = 0.8f) {
        if (part !in _project.value.keys.indices || pitch !in 0..127) return
        val k = keyOf(part, pitch)
        if (!downKeys.add(k)) return
        NativeEngine.nativeNoteOn(part, pitch, velocity.coerceIn(0.05f, 1f))
        if (_recording.value && _playing.value) {
            val len = _project.value.keys[part].lengthSteps
            val pos = NativeEngine.nativePosition()
            if (pos >= 0f) recordStarts[k] = (pos % len) to velocity
        }
    }

    fun keyUp(part: Int, pitch: Int) {
        val k = keyOf(part, pitch)
        if (!downKeys.remove(k)) return
        NativeEngine.nativeNoteOff(part, pitch)
        val start = recordStarts.remove(k) ?: return
        val keys = _project.value.keys
        if (part !in keys.indices) return
        val len = keys[part].lengthSteps
        val pos = NativeEngine.nativePosition()
        var length = (pos % len) - start.first
        if (length <= 0f) length += len
        // Snap the start to the nearest 1/16 so it lands on the beat.
        var s = kotlin.math.round(start.first)
        if (s >= len) s -= len
        val l = maxOf(0.5f, kotlin.math.round(length * 2f) / 2f)
        addNote(part, NoteState(s, l, pitch, start.second))
    }

    fun allKeysUp(part: Int? = null) {
        val list = downKeys.toList()
        for (k in list) {
            val pt = (k / 1000).toInt()
            if (part == null || pt == part) keyUp(pt, (k % 1000).toInt())
        }
    }

    /** Plays a note without recording it (for the piano roll and the sound designer). */
    fun previewNote(part: Int, pitch: Int, on: Boolean, velocity: Float = 0.8f) {
        if (part !in _project.value.keys.indices || pitch !in 0..127) return
        if (on) NativeEngine.nativeNoteOn(part, pitch, velocity) else NativeEngine.nativeNoteOff(part, pitch)
    }

    fun toggleRecord() {
        _recording.value = !_recording.value
        // Recording starts playback, so you can play along right away.
        if (_recording.value && !_playing.value) togglePlay()
    }

    fun stopRecording() { _recording.value = false; recordStarts.clear() }

    // ------------------------------------------------------------ FX lanes on the drums

    private fun editLane(lane: Int, keepUndo: Boolean = true, change: (FxLaneState) -> FxLaneState) = edit(keepUndo) { p ->
        if (lane !in p.fxLanes.indices) p
        else p.copy(fxLanes = p.fxLanes.toMutableList().also { it[lane] = change(it[lane]) })
    }

    /** Adds a lane with a preset. Returns its index, or -1 if there is no room. */
    fun addFxLane(preset: String): Int {
        if (_project.value.fxLanes.size >= MAX_FX_LANES) return -1
        edit { it.copy(fxLanes = it.fxLanes + FxPresets.lane(preset)) }
        return _project.value.fxLanes.size - 1
    }

    /** Puts a ready-made FX pattern on this loop. It takes the place of the lanes that were there. */
    fun useFxPattern(name: String) = edit { p -> p.copy(fxLanes = FxPresets.pattern(name, p.numSteps)) }

    fun removeFxLane(lane: Int) = edit { p ->
        if (lane !in p.fxLanes.indices) p else p.copy(fxLanes = p.fxLanes.toMutableList().also { it.removeAt(lane) })
    }

    fun moveFxLane(lane: Int, by: Int) = edit { p ->
        val to = lane + by
        if (lane !in p.fxLanes.indices || to !in p.fxLanes.indices) p
        else p.copy(fxLanes = p.fxLanes.toMutableList().also { val x = it.removeAt(lane); it.add(to, x) })
    }

    fun toggleFxStep(lane: Int, step: Int) = editLane(lane) { l -> l.withStep(step, if (l.step(step) > 0f) 0f else 1f) }
    fun paintFxStep(lane: Int, step: Int, on: Boolean) = editLane(lane, false) { l ->
        if ((l.step(step) > 0f) == on) l else l.withStep(step, if (on) 1f else 0f)
    }
    fun setFxStep(lane: Int, step: Int, v: Float) = editLane(lane) { it.withStep(step, v) }

    fun fillFxLane(lane: Int, fill: Fill) = editLane(lane) { l ->
        val n = _project.value.numSteps
        var out = l
        for (s in 0 until n) {
            val cur = l.step(s)
            val on = when (fill) {
                Fill.Every1 -> true
                Fill.Every2 -> s % 2 == 0
                Fill.Every4 -> s % 4 == 0
                Fill.Every8 -> s % 8 == 0
                Fill.Offbeats -> s % 4 == 2
                Fill.Clear -> false
                Fill.Invert -> cur <= 0f
            }
            out = out.withStep(s, if (on) (if (cur > 0f && fill != Fill.Invert) cur else 1f) else 0f)
        }
        out
    }

    /** The last beat of every bar: the classic place for a fill. */
    fun fillFxLaneLastBeat(lane: Int) = editLane(lane) { l ->
        var out = l
        for (s in 0 until _project.value.numSteps) out = out.withStep(s, if (s % 16 >= 12) 1f else 0f)
        out
    }

    /** Slider moves skip undo; call markUndoPoint() when a drag starts. */
    fun setFxParam(lane: Int, index: Int, value: Float) = editLane(lane, false) { l ->
        val ps = l.params.toMutableList()
        while (ps.size < 6) ps.add(0f)
        ps[index] = value
        l.copy(params = ps)
    }

    /** Changes a lane's effect to another preset. Its painted steps stay. */
    fun setFxPreset(lane: Int, preset: String) = editLane(lane) { l ->
        val fresh = FxPresets.lane(preset)
        fresh.copy(steps = l.steps, enabled = l.enabled)
    }

    fun toggleFxLane(lane: Int) = editLane(lane) { it.copy(enabled = !it.enabled) }

    // ------------------------------------------------------------ loops

    /** Shows another loop in the editors. */
    fun selectLoop(i: Int) = edit(false) { it.switchLoop(i) }

    /** Adds a loop after the others and shows it. copy = start from the current loop's steps and notes. */
    fun addLoop(copy: Boolean) = edit { p ->
        val list = p.syncedLoops()
        if (list.size >= MAX_LOOPS) return@edit p
        val cur = list[p.currentLoop]
        val fresh = if (copy) cur.copy(name = "Loop ${loopLetter(list.size)}")
        else LoopState(name = "Loop ${loopLetter(list.size)}", numSteps = cur.numSteps, partLengths = cur.partLengths)
        p.copy(loops = list + fresh).switchLoop(list.size)
    }

    fun renameLoop(i: Int, name: String) = edit(false) { p ->
        val list = p.syncedLoops()
        if (i !in list.indices) p else p.copy(loops = list.toMutableList().also { it[i] = it[i].copy(name = name.take(20).ifBlank { it[i].name }) })
    }

    /** Deletes a loop and its blocks in the song. The last loop can't be deleted. */
    fun deleteLoop(i: Int) = edit { p ->
        val list = p.syncedLoops().toMutableList()
        if (list.size <= 1 || i !in list.indices) return@edit p
        list.removeAt(i)
        val next = (if (p.currentLoop > i) p.currentLoop - 1 else p.currentLoop).coerceIn(0, list.size - 1)
        p.copy(loops = list, currentLoop = next, song = p.song.withoutLoop(i)).withLoopData(list[next])
    }

    // ------------------------------------------------------------ song

    /** Plays the song (true) or the current loop (false). The song screen turns this on. */
    fun setSongMode(on: Boolean) {
        if (_songMode.value == on) return
        val wasPlaying = _playing.value
        if (wasPlaying) togglePlay()
        _songMode.value = on
        pushToEngine(_project.value)
    }

    /** How many bars loop `loop` lasts on a track. */
    fun loopBars(loop: Int, t: TrackRef): Int {
        val p = _project.value
        val l = p.syncedLoops().getOrNull(loop) ?: return 1
        val steps = when (t) {
            TrackRef.Drums -> l.numSteps
            is TrackRef.Keys -> l.partLengths.getOrNull(t.part) ?: 16
            is TrackRef.Mic -> p.audio.getOrNull(t.part)?.lengthSteps ?: 16
        }
        return maxOf(1, (steps + 15) / 16)
    }

    /** Puts loop `loop` on a track at bar `start`. */
    fun placeClip(t: TrackRef, start: Int, loop: Int) = edit { p ->
        val bars = loopBars(loop, t).coerceAtMost(MAX_SONG_BARS - start)
        if (start !in 0 until MAX_SONG_BARS || bars <= 0) p
        else p.copy(song = p.song.withTrack(t, p.song.track(t).placed(ClipState(start, bars, loop))))
    }

    /** Puts a whole loop (every part that has something in it) at bar `start`. */
    fun placeWholeLoop(start: Int, loop: Int) = edit { p ->
        if (start !in 0 until MAX_SONG_BARS) return@edit p
        val l = p.syncedLoops().getOrNull(loop) ?: return@edit p
        val tracks = buildList<TrackRef> {
            if (l.drumSteps.any { r -> r.any { it.v > 0f } }) add(TrackRef.Drums)
            p.keys.indices.forEach { if (l.notes.getOrNull(it)?.isNotEmpty() == true) add(TrackRef.Keys(it)) }
            p.audio.indices.forEach { if (p.audio[it].file != null) add(TrackRef.Mic(it)) }
        }
        if (tracks.isEmpty()) return@edit p
        val bars = tracks.maxOf { loopBars(loop, it) }.coerceAtMost(MAX_SONG_BARS - start)
        var song = p.song
        for (t in tracks) song = song.withTrack(t, song.track(t).placed(ClipState(start, bars, loop)))
        p.copy(song = song)
    }

    fun removeClip(t: TrackRef, index: Int) = edit { p ->
        val c = p.song.track(t)
        if (index !in c.indices) p else p.copy(song = p.song.withTrack(t, c.toMutableList().also { it.removeAt(index) }))
    }

    /** Moves or resizes a block. Drags skip undo; call markUndoPoint() when a drag starts. */
    fun updateClip(t: TrackRef, index: Int, start: Int, bars: Int, keepUndo: Boolean = false) = edit(keepUndo) { p ->
        val c = p.song.track(t)
        if (index !in c.indices) return@edit p
        val s = start.coerceIn(0, MAX_SONG_BARS - 1)
        val b = bars.coerceIn(1, MAX_SONG_BARS - s)
        val others = c.toMutableList().also { it.removeAt(index) }
        p.copy(song = p.song.withTrack(t, others.placed(c[index].copy(start = s, bars = b))))
    }

    fun setClipLoop(t: TrackRef, index: Int, loop: Int) = edit { p ->
        val c = p.song.track(t)
        if (index !in c.indices) p else p.copy(song = p.song.withTrack(t, c.toMutableList().also { it[index] = it[index].copy(loop = loop) }))
    }

    fun clearSong() = edit { it.copy(song = app.tiberiumbeats.model.SongState()) }

    // ------------------------------------------------------------ mic parts

    // ------------------------------------------------------------ mixer and track effects

    fun setTrackMix(track: MixTrack, volume: Float, pan: Float, keepUndo: Boolean = false) =
        edit(keepUndo) { it.withTrackMix(track, volume, pan) }

    private fun editInserts(track: MixTrack, keepUndo: Boolean = true, change: (List<InsertState>) -> List<InsertState>) =
        edit(keepUndo) { p -> p.withInserts(track, change(p.inserts(track))) }

    /** Adds an effect, or replaces slot [slot] when it is given. Returns false when the track is full. */
    fun addInsert(track: MixTrack, insert: InsertState, slot: Int? = null): Boolean {
        val cur = _project.value.inserts(track)
        if (slot == null && cur.size >= MAX_INSERTS) return false
        editInserts(track) { l ->
            if (slot != null && slot in l.indices) l.toMutableList().also { it[slot] = insert } else l + insert
        }
        return true
    }

    fun addInsertType(track: MixTrack, type: InsertType, slot: Int? = null) = addInsert(track, InsertState(type.ordinal), slot)

    fun useChain(track: MixTrack, chain: Int) {
        if (chain !in InsertPresets.chains.indices) return
        editInserts(track) { InsertPresets.chain(chain) }
    }

    fun removeInsert(track: MixTrack, slot: Int) = editInserts(track) { l ->
        if (slot in l.indices) l.toMutableList().also { it.removeAt(slot) } else l
    }

    fun clearInserts(track: MixTrack) = editInserts(track) { emptyList() }

    fun moveInsert(track: MixTrack, slot: Int, by: Int) = editInserts(track) { l ->
        val to = slot + by
        if (slot !in l.indices || to !in l.indices) l
        else l.toMutableList().also { val x = it.removeAt(slot); it.add(to, x) }
    }

    fun toggleInsert(track: MixTrack, slot: Int) = editInserts(track) { l ->
        if (slot !in l.indices) l else l.toMutableList().also { it[slot] = it[slot].copy(enabled = !it[slot].enabled) }
    }

    fun setInsertParam(track: MixTrack, slot: Int, param: Int, value: Float, keepUndo: Boolean = false) =
        editInserts(track, keepUndo) { l ->
            if (slot !in l.indices) l
            else l.toMutableList().also { list ->
                val x = list[slot]
                val ps = List(x.kind.defaults().size) { i -> if (i == param) value else x.param(i) }
                list[slot] = x.copy(params = ps, preset = null)
            }
        }

    fun setInsertPreset(track: MixTrack, slot: Int, preset: InsertPresets.Preset) = editInserts(track) { l ->
        if (slot !in l.indices) l else l.toMutableList().also { it[slot] = preset.make().copy(enabled = it[slot].enabled) }
    }


    private fun editAudio(part: Int, keepUndo: Boolean = true, change: (AudioPartState) -> AudioPartState) = edit(keepUndo) { p ->
        if (part !in p.audio.indices) p
        else p.copy(audio = p.audio.toMutableList().also { it[part] = change(it[part]) })
    }

    /** Adds an empty mic part. Returns its index, or -1 if there is no room. */
    fun addAudioPart(): Int {
        val p = _project.value
        if (p.audio.size >= MAX_AUDIO_PARTS) return -1
        var n = p.audio.size + 1
        while (p.audio.any { it.name == "Mic $n" }) n++
        edit { it.copy(audio = it.audio + AudioPartState(name = "Mic $n")) }
        return _project.value.audio.size - 1
    }

    fun removeAudioPart(part: Int) = edit { p ->
        if (part !in p.audio.indices) p
        else p.copy(audio = p.audio.toMutableList().also { it.removeAt(part) }, song = p.song.copy(audio = p.song.audio.removedAt(part)))
    }

    fun renameAudioPart(part: Int, name: String) = editAudio(part, false) { it.copy(name = name.take(24).ifBlank { it.name }) }
    fun setAudioMix(part: Int, volume: Float, pan: Float, keepUndo: Boolean = false) =
        editAudio(part, keepUndo) { it.copy(volume = volume.coerceIn(0f, 1.5f), pan = pan.coerceIn(-1f, 1f)) }
    fun toggleAudioMute(part: Int) = editAudio(part) { it.copy(mute = !it.mute) }
    fun toggleAudioSolo(part: Int) = editAudio(part) { it.copy(solo = !it.solo) }
    fun setAudioLength(part: Int, steps: Int) = editAudio(part) { it.copy(lengthSteps = steps.coerceIn(16, 64)) }

    /** Trim in seconds. Slider drags skip undo; call markUndoPoint() when a drag starts. */
    fun setAudioTrim(part: Int, start: Float, end: Float) = editAudio(part, false) {
        val s = start.coerceAtLeast(0f)
        it.copy(trimStart = s, trimEnd = end.coerceAtLeast(s + 0.01f))
    }

    fun setAudioNudge(part: Int, seconds: Float) = editAudio(part, false) { it.copy(nudge = seconds.coerceIn(-0.25f, 0.25f)) }

    /** Opens the mic. Call when the mic screen shows and the permission is granted. */
    fun startMic(): Boolean {
        if (_micOn.value) return true
        if (!NativeEngine.nativeInputStart()) {
            _mic.value = MicState.Failed("Could not open the microphone. Close other apps that use it and try again.")
            return false
        }
        _micOn.value = true
        levelJob?.cancel()
        levelJob = viewModelScope.launch {
            while (isActive) {
                val l = NativeEngine.nativeInputLevel()
                _micLevel.value = maxOf(l, _micLevel.value * 0.8f)
                delay(50)
            }
        }
        return true
    }

    fun stopMic() {
        takeJob?.cancel()
        levelJob?.cancel()
        if (_mic.value is MicState.Waiting || _mic.value is MicState.Recording) {
            NativeEngine.nativeCancelTake()
            _mic.value = MicState.Idle
        }
        NativeEngine.nativeSetClick(-1f)
        if (takeStartedPlay && _playing.value) togglePlay()
        takeStartedPlay = false
        if (_micOn.value) NativeEngine.nativeInputStop()
        _micOn.value = false
        _micLevel.value = 0f
        if (_latency.value is LatencyState.Running) _latency.value = LatencyState.Idle
    }

    /**
     * Records one take for a mic part. When stopped, playback starts from the top,
     * with a one-bar count-in if asked. When playing, the take starts on the next bar.
     */
    fun recordTake(part: Int, countIn: Boolean, click: Boolean) {
        val p = _project.value
        if (part !in p.audio.indices || !startMic()) return
        if (_mic.value is MicState.Waiting || _mic.value is MicState.Recording) return
        setSongMode(false)
        val len = p.audio[part].lengthSteps
        val start: Int
        if (_playing.value) {
            val pos = maxOf(0f, NativeEngine.nativePosition())
            start = (kotlin.math.ceil((pos + 2f) / 16f) * 16f).toInt()
            takeStartedPlay = false
            NativeEngine.nativeSetClick(if (click) (start + len).toFloat() else -1f)
            NativeEngine.nativeArmTake(start, len)
        } else {
            start = if (countIn) 16 else 0
            val clickUntil = if (click) start + len else start
            NativeEngine.nativeSetClick(if (clickUntil > 0) clickUntil.toFloat() else -1f)
            NativeEngine.nativeArmTake(start, len)
            togglePlay()
            takeStartedPlay = true
        }
        _mic.value = MicState.Waiting(if (takeStartedPlay && start > 0) 4 else 0)
        val stepSeconds = 15f / p.tempo
        takeJob?.cancel()
        takeJob = viewModelScope.launch {
            val deadline = System.currentTimeMillis() + ((start + len) * stepSeconds * 1000f).toLong() + 15000L
            while (isActive) {
                val r = NativeEngine.nativePollTake(_micOffset.value)
                if (r == 1) {
                    finishTake(part)
                    return@launch
                }
                if (r == -1 || System.currentTimeMillis() > deadline) {
                    if (r != -1) NativeEngine.nativeCancelTake()
                    endTakePlayback()
                    _mic.value = MicState.Failed("The recording did not work. Please try again.")
                    return@launch
                }
                val pos = NativeEngine.nativePosition()
                _mic.value = if (pos < start) {
                    MicState.Waiting(if (takeStartedPlay && start > 0) kotlin.math.ceil((start - pos) / 4f).toInt().coerceIn(1, 4) else 0)
                } else {
                    MicState.Recording(((pos - start) / len).coerceIn(0f, 1f))
                }
                delay(30)
            }
        }
    }

    private fun endTakePlayback() {
        NativeEngine.nativeSetClick(-1f)
        if (takeStartedPlay && _playing.value) togglePlay()
        takeStartedPlay = false
    }

    private fun finishTake(part: Int) {
        endTakePlayback()
        val shape = NativeEngine.nativeTakeOverview(200) ?: FloatArray(200)
        _mic.value = MicState.Review(part, shape, NativeEngine.nativeTakeSeconds())
    }

    fun cancelTake() {
        takeJob?.cancel()
        NativeEngine.nativeCancelTake()
        endTakePlayback()
        _mic.value = MicState.Idle
    }

    /** Keeps the take that is on screen: saves it in the project and puts it in the part. */
    fun keepTake() {
        val review = _mic.value as? MicState.Review ?: return
        val part = review.part
        if (part !in _project.value.audio.indices) { _mic.value = MicState.Idle; return }
        val name = "mic-${System.currentTimeMillis()}.wav"
        val file = File(store.audioFolder(projectId), name)
        val slot = AUDIO_SAMPLE_BASE + part
        if (!NativeEngine.nativeKeepTake(slot, file.absolutePath)) {
            _mic.value = MicState.Failed("Could not save the recording. Is the phone full?")
            return
        }
        loadedSlots[slot] = file.absolutePath
        shapeCache[file.absolutePath] = TakeShape(review.shape, review.seconds)
        editAudio(part) { it.copy(file = name, trimStart = 0f, trimEnd = review.seconds, nudge = 0f) }
        _mic.value = MicState.Idle
    }

    fun discardTake() { _mic.value = MicState.Idle }

    /** A take's picture (peaks) and length in seconds, for the trim view. Null if it can't be read. */
    class TakeShape(val peaks: FloatArray, val seconds: Float)
    private val shapeCache = HashMap<String, TakeShape>()

    suspend fun takeShape(file: String): TakeShape? {
        val path = File(store.audioFolder(projectId), file).absolutePath
        shapeCache[path]?.let { return it }
        val d = decodeCache[path] ?: withContext(Dispatchers.Default) {
            runCatching { SampleDecoder.decode(File(path)) }.getOrNull()
        } ?: return null
        val points = 200
        val n = d.left.size
        val peaks = FloatArray(points) { p ->
            val a = (n.toLong() * p / points).toInt()
            val b = maxOf(a + 1, (n.toLong() * (p + 1) / points).toInt()).coerceAtMost(n)
            var m = 0f
            for (i in a until b) m = maxOf(m, kotlin.math.abs(d.left[i]))
            m
        }
        val shape = TakeShape(peaks, n / d.sampleRate)
        shapeCache[path] = shape
        return shape
    }

    fun clearMicMessage() { if (_mic.value is MicState.Failed) _mic.value = MicState.Idle }

    fun setMicOffset(ms: Float) {
        val v = ms.coerceIn(-200f, 200f)
        _micOffset.value = v
        prefs.edit().putFloat("mic_offset_ms", v).apply()
    }

    /** Plays 8 clicks through the speaker and listens for them, to measure the phone's delay. */
    fun runLatencyTest() {
        if (_latency.value is LatencyState.Running) return
        if (_playing.value) togglePlay()
        if (!startMic()) return
        _latency.value = LatencyState.Running
        viewModelScope.launch {
            delay(300)  // let the mic settle
            if (!NativeEngine.nativeLatencyTestStart()) {
                _latency.value = LatencyState.Done(false, "The test could not start. Please try again.")
                return@launch
            }
            val deadline = System.currentTimeMillis() + 10000L
            var result: FloatArray? = null
            while (isActive && result == null && System.currentTimeMillis() < deadline) {
                delay(100)
                result = NativeEngine.nativeLatencyTestPoll()
            }
            val r = result
            _latency.value = when {
                r == null || r[0] < 0f -> LatencyState.Done(false, "The test could not run. Please try again.")
                r[0] > 0f -> {
                    setMicOffset(r[2])
                    _latencyTested.value = true
                    prefs.edit().putBoolean("mic_tested", true).apply()
                    LatencyState.Done(true, "Done. Your takes will now land on the beat (fix: ${"%.0f".format(r[2])} ms).")
                }
                else -> LatencyState.Done(false,
                    "I heard ${r[1].toInt()} of 8 clicks clearly. Unplug headphones, turn the volume up, and try again somewhere quiet.")
            }
        }
    }

    // ------------------------------------------------------------ samples

    fun importSample(row: Int, uri: Uri) {
        viewModelScope.launch {
            try {
                val name = withContext(Dispatchers.IO) { displayName(uri) }
                val file = withContext(Dispatchers.IO) { store.importAudio(projectId, uri, name) }
                val decoded = withContext(Dispatchers.Default) { SampleDecoder.decode(file) }
                decodeCache[file.absolutePath] = decoded
                edit { p ->
                    if (row !in p.rows.indices) p else p.copy(rows = p.rows.toMutableList().also {
                        it[row] = it[row].copy(sound = SoundType.Sample.ordinal, sampleFile = file.name,
                            name = file.nameWithoutExtension.take(14), decay = 1f, tone = 1f, tune = 0f, drive = 0f)
                    })
                }
            } catch (e: Exception) {
                _message.value = "Could not load that sound: ${e.message ?: "unknown error"}"
            }
        }
    }

    private fun displayName(uri: Uri): String {
        getApplication<Application>().contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { c -> if (c.moveToFirst()) return c.getString(0) ?: "sample.wav" }
        return uri.lastPathSegment ?: "sample.wav"
    }

    private fun pushToEngine(p: ProjectState) {
        syncSamples(p)
        syncInstruments(p)
        if (_songMode.value && !p.song.isEmpty) NativeEngine.nativeSetSong(p.encodeSong())
        else NativeEngine.nativeSetPattern(p.encode())
        NativeEngine.nativeSetMaster(p.glue, p.punch, p.air, if (p.monoBass) 120f else 0f)
    }

    // ------------------------------------------------------------ recorded instruments

    private val instSlots = arrayOfNulls<String>(8)            // instrument key in each engine slot
    @Volatile private var instWanted: List<String> = emptyList()
    private val instMutex = kotlinx.coroutines.sync.Mutex()
    private val _instLoading = MutableStateFlow<Set<String>>(emptySet())
    /** Instruments that are still being read from the app (their parts are silent until then). */
    val instrumentsLoading: StateFlow<Set<String>> = _instLoading.asStateFlow()

    /** Loads the instruments that the keyboard parts use, and unloads the rest. */
    private fun syncInstruments(p: ProjectState) {
        val wanted = p.keys.mapNotNull { it.instrument }.filter { Instruments.byKey(it) != null }.distinct().take(instSlots.size)
        if (wanted == instWanted) return
        instWanted = wanted
        viewModelScope.launch(Dispatchers.IO) {
            instMutex.withLock {
                val now = instWanted
                for (i in instSlots.indices) {
                    if (instSlots[i] != null && instSlots[i] !in now) {
                        NativeEngine.nativeClearInstrument(i)
                        instSlots[i] = null
                    }
                }
                for (key in now) {
                    if (key in instSlots) continue
                    val slot = instSlots.indexOfFirst { it == null }
                    if (slot < 0) break
                    val def = Instruments.byKey(key) ?: continue
                    _instLoading.value = _instLoading.value + key
                    try {
                        NativeEngine.nativeInstrumentBegin(slot, def.id, def.release, def.gain)
                        val assets = getApplication<Application>().assets
                        for (note in def.notes) {
                            val d = runCatching { SampleDecoder.decodeAsset(assets, def.file(note), 5f) }.getOrNull() ?: continue
                            NativeEngine.nativeInstrumentZone(slot, note, d.sampleRate, d.left, d.right)
                        }
                        if (NativeEngine.nativeInstrumentCommit(slot)) instSlots[slot] = key
                        else _message.value = "Could not load ${def.name}"
                    } finally {
                        _instLoading.value = _instLoading.value - key
                    }
                }
            }
        }
    }

    /** Switches a keyboard part between the synth (null) and a recorded instrument. */
    fun setPartInstrument(part: Int, key: String?) = editPart(part) { it.copy(instrument = key) }

    /** Makes sure each sample row's file and each mic take is loaded into its engine slot. */
    private fun syncSamples(p: ProjectState) {
        for (i in loadedSlots.indices) {
            val r = p.rows.getOrNull(i)
            val m = if (i >= AUDIO_SAMPLE_BASE) p.audio.getOrNull(i - AUDIO_SAMPLE_BASE) else null
            val path = if (i < MAX_ROWS) {
                if (r != null && r.soundType == SoundType.Sample && r.sampleFile != null)
                    File(store.audioFolder(projectId), r.sampleFile).absolutePath else null
            } else if (m?.file != null) File(store.audioFolder(projectId), m.file).absolutePath else null
            if (loadedSlots[i] == path) continue
            loadedSlots[i] = path
            if (path == null) {
                NativeEngine.nativeClearSample(i)
                continue
            }
            val cached = decodeCache[path]
            if (cached != null) {
                NativeEngine.nativeSetSample(i, cached.left, cached.right, cached.sampleRate)
            } else {
                val slot = i
                viewModelScope.launch {
                    val d = withContext(Dispatchers.Default) { runCatching { SampleDecoder.decode(File(path)) }.getOrNull() }
                    if (d != null && loadedSlots[slot] == path) {
                        decodeCache[path] = d
                        NativeEngine.nativeSetSample(slot, d.left, d.right, d.sampleRate)
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ saving & projects

    private fun scheduleSave() {
        saveJob?.cancel()
        saveJob = viewModelScope.launch {
            delay(800)
            withContext(Dispatchers.IO) { store.save(projectId, _project.value) }
        }
    }

    fun saveNow() {
        saveJob?.cancel()
        store.save(projectId, _project.value)
    }

    fun refreshProjects() {
        _projects.value = store.list()
    }

    private fun switchTo(id: String, state: ProjectState) {
        saveNow()
        cancelTake()
        _songMode.value = false
        if (_playing.value) togglePlay()
        projectId = id
        store.currentId = id
        undoStack.clear()
        _canUndo.value = false
        loadedSlots.fill(null)
        decodeCache.clear()
        _project.value = state
        pushToEngine(state)
        store.save(id, state)
        refreshProjects()
    }

    fun newProject(starter: Int) {
        val n = store.list().size + 1
        switchTo(store.newId(), Starters.make(starter, "Beat $n"))
    }

    fun openProject(id: String) {
        val p = store.load(id) ?: return
        switchTo(id, p)
    }

    fun deleteProject(id: String) {
        if (id == projectId) return
        store.delete(id)
        refreshProjects()
    }

    val currentProjectId: String get() = projectId

    fun clearMessage() { _message.value = null }

    // ------------------------------------------------------------ export

    fun export(bars: Int, format: ExportFormat, loudness: LoudnessTarget) {
        if (_export.value is ExportState.Running) return
        exportCancelled = false
        setExportBars(bars)
        saveNow()
        val snapshot = _project.value
        _export.value = ExportState.Running(0f)
        viewModelScope.launch {
            val outcome = withContext(Dispatchers.Default) {
                runCatching {
                    Exporter.export(getApplication(), snapshot, bars, format, loudness) { f ->
                        _export.value = ExportState.Running(f)
                        !exportCancelled
                    }
                }
            }
            _export.value = when {
                exportCancelled -> ExportState.Idle
                outcome.isFailure -> ExportState.Failed(outcome.exceptionOrNull()?.message ?: "Export failed")
                outcome.getOrNull() == null -> ExportState.Failed("Export failed")
                else -> ExportState.Done(outcome.getOrNull()!!)
            }
        }
    }

    fun cancelExport() { exportCancelled = true }
    fun resetExport() { if (_export.value !is ExportState.Running) _export.value = ExportState.Idle }

    private fun <T> List<T>.withoutIndex(i: Int): List<T> = if (i in indices) toMutableList().also { it.removeAt(i) } else this
    private fun <T> List<T>.withCopyAt(i: Int): List<T> = if (i in indices) toMutableList().also { it.add(i + 1, it[i]) } else this

    override fun onCleared() {
        saveNow()
        super.onCleared()
    }
}
