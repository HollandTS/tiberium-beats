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
import app.tiberiumbeats.model.Fill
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
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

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

    private val _recording = MutableStateFlow(false)
    val recording: StateFlow<Boolean> = _recording.asStateFlow()

    private val _meter = MutableStateFlow(0f)
    val meter: StateFlow<Float> = _meter.asStateFlow()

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

    // Which file is loaded in each engine sample slot (slot = row index).
    private val loadedSlots = arrayOfNulls<String>(MAX_ROWS)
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
            while (isActive) {
                _step.value = NativeEngine.nativeCurrentStep()
                _position.value = NativeEngine.nativePosition()
                NativeEngine.nativeMeter(m)
                _meter.value = maxOf(m[0], m[1])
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
            tone = if (type == SoundType.Sample) 1f else p.tone, drive = p.drive)
    }

    fun addRow(type: SoundType = SoundType.Perc) = edit { p ->
        if (p.rows.size >= MAX_ROWS) p else p.copy(rows = p.rows + Kits.newRow(p.kit, type, 0.7f))
    }

    fun removeRow(row: Int) = edit { p ->
        if (row !in p.rows.indices) p else p.copy(rows = p.rows.toMutableList().also { it.removeAt(row) })
    }

    fun duplicateRow(row: Int) = edit { p ->
        if (row !in p.rows.indices || p.rows.size >= MAX_ROWS) p
        else p.copy(rows = p.rows.toMutableList().also { it.add(row + 1, it[row].copy(name = it[row].name + " 2")) })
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
    fun loadStarter(which: Int) = edit { Starters.make(which, it.name) }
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
        edit { p -> if (part !in p.keys.indices) p else p.copy(keys = p.keys.toMutableList().also { it.removeAt(part) }) }
    }

    fun duplicateKeysPart(part: Int) = edit { p ->
        if (part !in p.keys.indices || p.keys.size >= MAX_KEYS_PARTS) p
        else p.copy(keys = p.keys.toMutableList().also { it.add(part + 1, it[part].copy(name = it[part].name + " 2")) })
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
        NativeEngine.nativeSetPattern(p.encode())
        NativeEngine.nativeSetMaster(p.glue, p.punch, p.air, if (p.monoBass) 120f else 0f)
    }

    /** Makes sure each sample row's file is loaded into its engine slot. */
    private fun syncSamples(p: ProjectState) {
        for (i in 0 until MAX_ROWS) {
            val r = p.rows.getOrNull(i)
            val path = if (r != null && r.soundType == SoundType.Sample && r.sampleFile != null)
                File(store.audioFolder(projectId), r.sampleFile).absolutePath else null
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

    override fun onCleared() {
        saveNow()
        super.onCleared()
    }
}
