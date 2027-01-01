// Tiberium Beats - the drum sequencer screen.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import app.tiberiumbeats.model.loopName
import app.tiberiumbeats.model.loopCount
import app.tiberiumbeats.model.MAX_LOOPS
import androidx.compose.material.icons.filled.ArrowDropDown
import androidx.compose.material.icons.filled.Timeline
import androidx.compose.material.icons.filled.Equalizer
import androidx.compose.material.icons.automirrored.filled.Undo
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.FileDownload
import androidx.compose.material.icons.filled.FolderOpen
import androidx.compose.material.icons.filled.FormatPaint
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.Piano
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.AssistChip
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.FilterChip
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.Fill
import app.tiberiumbeats.model.Kits
import app.tiberiumbeats.model.MAX_AUDIO_PARTS
import app.tiberiumbeats.model.MAX_KEYS_PARTS
import app.tiberiumbeats.model.MAX_ROWS
import app.tiberiumbeats.model.SynthInfo
import app.tiberiumbeats.model.RowState
import app.tiberiumbeats.model.Starters
import android.content.res.Configuration
import kotlin.math.roundToInt

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SequencerScreen(
    vm: BeatViewModel, onOpenPart: (Int) -> Unit, onOpenMic: (Int) -> Unit, onOpenSong: () -> Unit, onOpenMixer: () -> Unit
) {
    val project by vm.project.collectAsState()
    val playing by vm.playing.collectAsState()
    val step by vm.currentStep.collectAsState()
    val meter by vm.meter.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val message by vm.message.collectAsState()

    var page by remember { mutableIntStateOf(0) }
    var rowSheet by remember { mutableStateOf<Int?>(null) }
    var stepEdit by remember { mutableStateOf<Pair<Int, Int>?>(null) }
    var showExport by remember { mutableStateOf(false) }
    var showProjects by remember { mutableStateOf(false) }
    var showMaster by remember { mutableStateOf(false) }
    var showAbout by remember { mutableStateOf(false) }
    var showTempo by remember { mutableStateOf(false) }
    var menu by remember { mutableStateOf(false) }
    var showAddPart by remember { mutableStateOf(false) }
    val snackbar = remember { SnackbarHostState() }

    LaunchedEffect(message) {
        message?.let { snackbar.showSnackbar(it); vm.clearMessage() }
    }
    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE
    // How many steps fit on one page. Set from the screen width below.
    var perPage by remember { mutableIntStateOf(16) }
    val pageCount = (project.numSteps / perPage).coerceAtLeast(1)
    val curPage = page.coerceIn(0, pageCount - 1)
    // Follow the playhead to the page it is on.
    LaunchedEffect(step, perPage, project.numSteps) {
        if (playing && pageCount > 1 && step >= 0) page = step / perPage
    }
    val actions: @Composable RowScope.() -> Unit = {
        IconButton(onClick = onOpenMixer) {
            Icon(Icons.Filled.Equalizer, contentDescription = "Mixer and effects")
        }
        IconButton(onClick = vm::undo, enabled = canUndo) {
            Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
        }
        IconButton(onClick = { vm.refreshProjects(); showProjects = true }) {
            Icon(Icons.Filled.FolderOpen, contentDescription = "My beats")
        }
        IconButton(onClick = { vm.resetExport(); showExport = true }) {
            Icon(Icons.Filled.FileDownload, contentDescription = "Export song")
        }
        Box {
            IconButton(onClick = { menu = true }) { Icon(Icons.Filled.MoreVert, contentDescription = "More") }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                Text("Kit sounds (your steps stay)", style = MaterialTheme.typography.labelMedium, color = TbColors.TextDim,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp))
                Kits.names.forEach { kit ->
                    DropdownMenuItem(
                        text = { Text(if (kit == project.kit) "✓ $kit" else kit) },
                        onClick = { vm.setKit(kit); menu = false })
                }
                HorizontalDivider()
                Text("Kit beats (replace this loop's drums)", style = MaterialTheme.typography.labelMedium,
                    color = TbColors.TextDim, modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp))
                Starters.names.forEachIndexed { i, n ->
                    DropdownMenuItem(text = { Text(n) }, onClick = { vm.loadStarter(i); menu = false })
                }
                HorizontalDivider()
                DropdownMenuItem(text = { Text("Mixer and effects") }, onClick = { menu = false; onOpenMixer() })
                DropdownMenuItem(text = { Text("Master sound") }, onClick = { showMaster = true; menu = false })
                DropdownMenuItem(text = { Text("About") }, onClick = { showAbout = true; menu = false })
            }
        }
    }

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        snackbarHost = { SnackbarHost(snackbar) },
        topBar = {
            // Turned phone: no title bar, the buttons sit in the transport row to save height.
            if (!landscape) TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                title = {
                    Text(project.name, maxLines = 1, overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.combinedClickableCompat { vm.refreshProjects(); showProjects = true })
                },
                actions = actions
            )
        }
    ) { pad ->
        BoxWithConstraints(Modifier.padding(pad).fillMaxSize()) {
            val padWidth = if (landscape) 112.dp else 76.dp
            val fit = stepsPerPage(project.numSteps, maxWidth - padWidth - 18.dp)
            if (fit != perPage) perPage = fit
            Column(Modifier.fillMaxSize()) {
                TransportBar(
                    playing = playing,
                    tempo = project.tempo,
                    swing = project.swing,
                    numSteps = project.numSteps,
                    meter = meter,
                    compact = landscape,
                    onPlay = vm::togglePlay,
                    onTempoClick = { showTempo = true },
                    onSteps = vm::setNumSteps,
                    extra = if (landscape) actions else null
                )
                PartsStrip(
                    names = project.keys.map { it.name },
                    muted = project.keys.map { it.mute },
                    micNames = project.audio.map { if (it.file == null) "${it.name} (empty)" else it.name },
                    micMuted = project.audio.map { it.mute },
                    canAdd = project.keys.size < MAX_KEYS_PARTS || project.audio.size < MAX_AUDIO_PARTS,
                    onOpen = onOpenPart,
                    onOpenMic = onOpenMic,
                    onAdd = { showAddPart = true },
                    leading = { LoopPicker(vm, onOpenSong) }
                )
                if (pageCount > 1) {
                    SingleChoiceSegmentedButtonRow(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp)) {
                        for (i in 0 until pageCount) {
                            SegmentedButton(selected = curPage == i, onClick = { page = i },
                                shape = SegmentedButtonDefaults.itemShape(i, pageCount)) {
                                Text("${i * perPage + 1}–${(i + 1) * perPage}")
                            }
                        }
                    }
                }
                val visible = minOf(project.numSteps, perPage)
                val offset = curPage * perPage
                BoxWithConstraints(Modifier.weight(1f).fillMaxWidth()) {
                    // Make the rows fill the height, so every sound fits without scrolling when it can.
                    val addRoom = if (project.rows.size < MAX_ROWS) 44.dp else 8.dp
                    val rowHeight = ((maxHeight - addRoom) / project.rows.size.coerceAtLeast(1))
                        .coerceIn(34.dp, 60.dp)
                    LazyColumn(Modifier.fillMaxSize(), contentPadding = androidx.compose.foundation.layout.PaddingValues(bottom = 8.dp)) {
                        itemsIndexed(project.rows) { index, row ->
                            RowLine(
                                row = row,
                                index = index,
                                visible = visible,
                                offset = offset,
                                playStep = if (playing) step else -1,
                                rowHeight = rowHeight,
                                padWidth = padWidth,
                                onPreview = { vm.preview(index) },
                                onOpenSheet = { rowSheet = index },
                                onFill = { vm.fill(index, it) },
                                onToggle = { s -> vm.toggleStep(index, s) },
                                onPaint = { s, on -> vm.paintStep(index, s, on) },
                                onStepEdit = { s -> stepEdit = index to s },
                                onPaintStart = vm::markUndoPoint
                            )
                        }
                        item {
                            if (project.rows.size < MAX_ROWS) {
                                TextButton(onClick = { vm.addRow() }, modifier = Modifier.padding(start = 8.dp)) {
                                    Icon(Icons.Filled.Add, contentDescription = null)
                                    Spacer(Modifier.width(6.dp))
                                    Text("Add a sound")
                                }
                            }
                        }
                        item {
                            FxSection(vm, project, visible, offset, if (playing) step else -1, rowHeight, padWidth)
                        }
                    }
                }
            }
        }
    }

    rowSheet?.let { r ->
        if (r in project.rows.indices) RowSheet(vm, project, r, onDismiss = { rowSheet = null })
        else rowSheet = null
    }
    stepEdit?.let { (r, s) ->
        if (r in project.rows.indices) StepDialog(project.rows[r], s,
            onChange = { vm.setStep(r, s, it) }, onDismiss = { stepEdit = null })
        else stepEdit = null
    }
    if (showTempo) TempoDialog(project.tempo, project.swing, vm, onDismiss = { showTempo = false })
    if (showExport) ExportSheet(vm, project, onDismiss = { showExport = false })
    if (showProjects) ProjectsDialog(vm, onDismiss = { showProjects = false })
    if (showMaster) MasterDialog(vm, project, onDismiss = { showMaster = false })
    if (showAbout) AboutDialog(onDismiss = { showAbout = false })
    if (showAddPart) AddPartDialog(
        canKeys = project.keys.size < MAX_KEYS_PARTS,
        canMic = project.audio.size < MAX_AUDIO_PARTS,
        onKeys = { sound -> showAddPart = false; val i = vm.addKeysPart(sound); if (i >= 0) onOpenPart(i) },
        onMic = { showAddPart = false; val i = vm.addAudioPart(); if (i >= 0) onOpenMic(i) },
        onDismiss = { showAddPart = false }
    )
}

/** The parts of this loop: the drums (this screen) and keyboard parts. */
@Composable
private fun PartsStrip(
    names: List<String>, muted: List<Boolean>, micNames: List<String>, micMuted: List<Boolean>, canAdd: Boolean,
    onOpen: (Int) -> Unit, onOpenMic: (Int) -> Unit, onAdd: () -> Unit, leading: @Composable () -> Unit = {}
) {
    Row(
        Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = 12.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        leading()
        FilterChip(selected = true, onClick = {}, label = { Text("Drums") })
        names.forEachIndexed { i, n ->
            FilterChip(selected = false, onClick = { onOpen(i) },
                leadingIcon = { Icon(Icons.Filled.Piano, contentDescription = null, modifier = Modifier.size(18.dp)) },
                label = { Text(if (muted[i]) "$n (muted)" else n, maxLines = 1) })
        }
        micNames.forEachIndexed { i, n ->
            FilterChip(selected = false, onClick = { onOpenMic(i) },
                leadingIcon = { Icon(Icons.Filled.Mic, contentDescription = null, modifier = Modifier.size(18.dp)) },
                label = { Text(if (micMuted[i]) "$n (muted)" else n, maxLines = 1) })
        }
        if (canAdd) AssistChip(onClick = onAdd, label = { Text("Add") },
            leadingIcon = { Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(18.dp)) })
    }
}

/** The song button and the loop on screen, with a menu to switch, add, rename and delete loops. */
@Composable
private fun LoopPicker(vm: BeatViewModel, onOpenSong: () -> Unit) {
    val project by vm.project.collectAsState()
    var menu by remember { mutableStateOf(false) }
    var rename by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }
    val cur = project.currentLoop
    AssistChip(onClick = onOpenSong, label = { Text("Song") },
        leadingIcon = { Icon(Icons.Filled.Timeline, contentDescription = null, modifier = Modifier.size(18.dp)) })
    Box {
        AssistChip(
            onClick = { menu = true },
            label = { Text(project.loopName(cur), maxLines = 1) },
            leadingIcon = { Box(Modifier.size(12.dp).clip(RoundedCornerShape(3.dp)).background(loopColor(cur))) },
            trailingIcon = { Icon(Icons.Filled.ArrowDropDown, contentDescription = "Change loop", modifier = Modifier.size(18.dp)) }
        )
        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
            for (i in 0 until project.loopCount) {
                DropdownMenuItem(
                    text = { Text(if (i == cur) "✓ ${project.loopName(i)}" else project.loopName(i)) },
                    leadingIcon = { Box(Modifier.size(12.dp).clip(RoundedCornerShape(3.dp)).background(loopColor(i))) },
                    onClick = { menu = false; vm.selectLoop(i) }
                )
            }
            HorizontalDivider()
            if (project.loopCount < MAX_LOOPS) {
                DropdownMenuItem(text = { Text("New empty loop") }, onClick = { menu = false; vm.addLoop(copy = false) })
                DropdownMenuItem(text = { Text("Copy this loop") }, onClick = { menu = false; vm.addLoop(copy = true) })
            }
            DropdownMenuItem(text = { Text("Rename this loop") }, onClick = { menu = false; rename = true })
            if (project.loopCount > 1) DropdownMenuItem(text = { Text("Delete this loop", color = TbColors.Danger) },
                onClick = { menu = false; confirmDelete = true })
        }
    }
    if (rename) RenameDialog(project.loopName(cur), onDone = { vm.renameLoop(cur, it); rename = false }, onDismiss = { rename = false })
    if (confirmDelete) AlertDialog(
        onDismissRequest = { confirmDelete = false },
        title = { Text("Delete ${project.loopName(cur)}?") },
        text = { Text("Its steps, notes and blocks in the song go too. You can get it back with Undo.") },
        confirmButton = { TextButton(onClick = { confirmDelete = false; vm.deleteLoop(cur) }) { Text("Delete", color = TbColors.Danger) } },
        dismissButton = { TextButton(onClick = { confirmDelete = false }) { Text("Cancel") } }
    )
}

@Composable
private fun AddPartDialog(canKeys: Boolean, canMic: Boolean, onKeys: (Int) -> Unit, onMic: () -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Add to this loop") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                if (canMic) {
                    TextButton(onClick = onMic, modifier = Modifier.fillMaxWidth()) {
                        Icon(Icons.Filled.Mic, contentDescription = null)
                        Spacer(Modifier.width(8.dp))
                        Text("Record with the mic", modifier = Modifier.weight(1f))
                    }
                    Spacer(Modifier.height(8.dp))
                }
                if (canKeys) {
                    Text("Keyboard: pick a sound to start with. You can change it later.", color = TbColors.TextDim, fontSize = 13.sp)
                    Spacer(Modifier.height(4.dp))
                    SynthInfo.factoryNames.forEachIndexed { i, n ->
                        if (i > 0) TextButton(onClick = { onKeys(i) }, modifier = Modifier.fillMaxWidth()) {
                            Icon(Icons.Filled.Piano, contentDescription = null)
                            Spacer(Modifier.width(8.dp))
                            Text(n, modifier = Modifier.weight(1f))
                        }
                    }
                    TextButton(onClick = { onKeys(0) }, modifier = Modifier.fillMaxWidth()) {
                        Icon(Icons.Filled.Piano, contentDescription = null)
                        Spacer(Modifier.width(8.dp))
                        Text("Empty sound (build your own)", modifier = Modifier.weight(1f))
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@Composable
private fun TransportBar(
    playing: Boolean,
    tempo: Float,
    swing: Float,
    numSteps: Int,
    meter: Float,
    compact: Boolean,
    onPlay: () -> Unit,
    onTempoClick: () -> Unit,
    onSteps: (Int) -> Unit,
    extra: (@Composable RowScope.() -> Unit)?
) {
    val big = if (compact) 44.dp else 56.dp
    Row(
        Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = if (compact) 2.dp else 6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        FilledIconButton(
            onClick = onPlay,
            modifier = Modifier.size(big),
            colors = IconButtonDefaults.filledIconButtonColors(
                containerColor = if (playing) TbColors.Amber else TbColors.Tiberium)
        ) {
            Icon(if (playing) Icons.Filled.Stop else Icons.Filled.PlayArrow,
                contentDescription = if (playing) "Stop" else "Play", modifier = Modifier.size(big * 0.57f))
        }
        Spacer(Modifier.width(8.dp))
        // Output level
        val meterH = big - 8.dp
        Box(Modifier.width(6.dp).height(meterH).clip(RoundedCornerShape(3.dp)).background(TbColors.StepOff)) {
            val h = meterH * meter.coerceIn(0f, 1f)
            Box(Modifier.align(Alignment.BottomCenter).width(6.dp).height(h)
                .background(if (meter > 0.88f) TbColors.Amber else TbColors.Tiberium))
        }
        Spacer(Modifier.width(10.dp))
        Column(
            Modifier.clip(RoundedCornerShape(10.dp)).background(TbColors.Surface)
                .combinedClickableCompat(onTempoClick)
                .padding(horizontal = 12.dp, vertical = if (compact) 2.dp else 6.dp)
        ) {
            Text("${tempo.roundToInt()} BPM", fontWeight = FontWeight.Bold, fontSize = if (compact) 16.sp else 18.sp)
            Text("Swing ${(swing * 100).roundToInt()}%", color = TbColors.TextDim, fontSize = 12.sp)
        }
        Spacer(Modifier.weight(1f))
        SingleChoiceSegmentedButtonRow {
            listOf(8, 16, 32).forEachIndexed { i, n ->
                SegmentedButton(selected = numSteps == n, onClick = { onSteps(n) },
                    shape = SegmentedButtonDefaults.itemShape(i, 3), icon = {}) { Text("$n") }
            }
        }
        if (extra != null) {
            Spacer(Modifier.width(8.dp))
            extra()
        }
    }
}

/** The most steps that fit on one page: all of them if the cells stay at least 18 dp wide. */
private fun stepsPerPage(numSteps: Int, stripWidth: Dp): Int {
    var n = numSteps
    while (n > 8 && stripWidth / n < 18.dp) n /= 2
    return n
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun RowLine(
    row: RowState,
    index: Int,
    visible: Int,
    offset: Int,
    playStep: Int,
    rowHeight: Dp,
    padWidth: Dp,
    onPreview: () -> Unit,
    onOpenSheet: () -> Unit,
    onFill: (Fill) -> Unit,
    onToggle: (Int) -> Unit,
    onPaint: (Int, Boolean) -> Unit,
    onStepEdit: (Int) -> Unit,
    onPaintStart: () -> Unit
) {
    var fillMenu by remember { mutableStateOf(false) }
    val dim = row.mute
    val compact = rowHeight < 50.dp
    val iconSize = if (compact) 24.dp else 28.dp
    Row(
        Modifier.fillMaxWidth().height(rowHeight).padding(horizontal = 6.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        // The pad: tap to hear it, hold to open its settings.
        val name: @Composable () -> Unit = {
            Text(row.name, maxLines = 1, overflow = TextOverflow.Ellipsis, fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold, color = if (dim) TbColors.TextDim else TbColors.Text)
        }
        val tools: @Composable () -> Unit = {
            Box {
                Icon(Icons.Filled.FormatPaint, contentDescription = "Quick fill",
                    tint = TbColors.TextDim,
                    modifier = Modifier.size(iconSize).clip(CircleShape).combinedClickableCompat { fillMenu = true }.padding(4.dp))
                DropdownMenu(expanded = fillMenu, onDismissRequest = { fillMenu = false }) {
                    Fill.entries.forEach { f ->
                        DropdownMenuItem(text = { Text(f.label) }, onClick = { onFill(f); fillMenu = false })
                    }
                }
            }
            Icon(Icons.Filled.Tune, contentDescription = "Sound settings", tint = TbColors.TextDim,
                modifier = Modifier.size(iconSize).clip(CircleShape).combinedClickableCompat(onOpenSheet).padding(4.dp))
            if (row.mute) Text("M", color = TbColors.Amber, fontSize = 11.sp, fontWeight = FontWeight.Bold)
        }
        val padMod = Modifier.width(padWidth).fillMaxHeight().clip(RoundedCornerShape(8.dp))
            .background(if (row.solo) TbColors.TiberiumDim else TbColors.SurfaceHigh)
            .combinedClickable(onClick = onPreview, onLongClick = onOpenSheet)
        if (compact) {
            Row(padMod.padding(start = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.weight(1f)) { name() }
                tools()
            }
        } else {
            Column(padMod.padding(start = 8.dp, top = 4.dp)) {
                name()
                Row(verticalAlignment = Alignment.CenterVertically) { tools() }
            }
        }
        Spacer(Modifier.width(6.dp))
        StepStrip(row, visible, offset, playStep, onToggle, onPaint, onStepEdit, onPaintStart,
            Modifier.weight(1f).fillMaxHeight())
    }
}

@Composable
private fun StepStrip(
    row: RowState,
    visible: Int,
    offset: Int,
    playStep: Int,
    onToggle: (Int) -> Unit,
    onPaint: (Int, Boolean) -> Unit,
    onStepEdit: (Int) -> Unit,
    onPaintStart: () -> Unit,
    modifier: Modifier
) {
    val currentRow by rememberUpdatedState(row)
    Row(
        modifier.pointerInput(visible, offset) {
            awaitEachGesture {
                val down = awaitFirstDown(requireUnconsumed = false)
                fun cellAt(x: Float) = (x / (size.width / visible.toFloat())).toInt().coerceIn(0, visible - 1) + offset
                val first = cellAt(down.position.x)
                val result: String? = withTimeoutOrNull(viewConfiguration.longPressTimeoutMillis) {
                    while (true) {
                        val ev = awaitPointerEvent()
                        val c = ev.changes.firstOrNull { it.id == down.id } ?: return@withTimeoutOrNull "cancel"
                        if (c.isConsumed) return@withTimeoutOrNull "cancel"
                        if (!c.pressed) return@withTimeoutOrNull "tap"
                        val d = c.position - down.position
                        if (kotlin.math.abs(d.x) > viewConfiguration.touchSlop) return@withTimeoutOrNull "drag"
                        if (kotlin.math.abs(d.y) > viewConfiguration.touchSlop) return@withTimeoutOrNull "cancel"
                    }
                    @Suppress("UNREACHABLE_CODE") null
                }
                when (result) {
                    null -> onStepEdit(first)          // held still: edit the step
                    "tap" -> onToggle(first)
                    "drag" -> {
                        // Paint: start on an empty step = add hits, on a full one = erase.
                        val on = currentRow.step(first).v <= 0f
                        onPaintStart()
                        onPaint(first, on)
                        var last = first
                        while (true) {
                            val ev = awaitPointerEvent()
                            val c = ev.changes.firstOrNull { it.id == down.id } ?: break
                            if (!c.pressed) break
                            c.consume()
                            val cell = cellAt(c.position.x)
                            if (cell != last) { onPaint(cell, on); last = cell }
                        }
                    }
                    else -> Unit
                }
            }
        },
        horizontalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        for (i in 0 until visible) {
            val s = offset + i
            val st = row.step(s)
            val group = (s / 4) % 2 == 0
            val base = if (group) TbColors.StepOff else TbColors.StepOffAlt
            val color = if (st.v > 0f) lerpColor(TbColors.TiberiumDim, TbColors.Tiberium, st.v)
                        .copy(alpha = if (row.mute) 0.4f else 1f) else base
            Box(
                Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(4.dp)).background(color)
                    .then(if (s == playStep) Modifier.border(2.dp, Color.White, RoundedCornerShape(4.dp)) else Modifier)
            ) {
                if (st.v > 0f && (st.p < 1f || st.r > 1 || st.n != 0f)) {
                    val mark = buildString {
                        if (st.r > 1) append("×${st.r}")
                        if (st.n < 0f) append("‹") else if (st.n > 0f) append("›")
                        if (st.p < 1f) { if (isNotEmpty()) append(" "); append("${(st.p * 100).roundToInt()}") }
                    }
                    Text(mark, fontSize = 8.sp, color = Color.Black, maxLines = 1,
                        modifier = Modifier.align(Alignment.Center))
                }
            }
        }
    }
}

fun lerpColor(a: Color, b: Color, t: Float): Color {
    val k = t.coerceIn(0f, 1f)
    return Color(a.red + (b.red - a.red) * k, a.green + (b.green - a.green) * k,
        a.blue + (b.blue - a.blue) * k, 1f)
}

@OptIn(ExperimentalFoundationApi::class)
fun Modifier.combinedClickableCompat(onClick: () -> Unit): Modifier = this.combinedClickable(onClick = onClick)
