// Tiberium Beats - a keyboard part: piano roll on top, playable keys at the bottom.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import android.content.res.Configuration
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.Undo
import androidx.compose.material.icons.filled.FiberManualRecord
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.clickable
import androidx.compose.ui.graphics.Color
import app.tiberiumbeats.model.Instruments
import app.tiberiumbeats.model.Scale
import app.tiberiumbeats.model.loopCount
import app.tiberiumbeats.model.loopName
import app.tiberiumbeats.model.noteName
import kotlin.math.log10
import kotlin.math.roundToInt

private val SNAPS = listOf(0.5f to "1/32", 1f to "1/16", 2f to "1/8", 4f to "1/4", 16f to "1 bar")
private val ROOT_NAMES = listOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun KeysScreen(vm: BeatViewModel, partIndex: Int, onBack: () -> Unit, onSound: () -> Unit) {
    val project by vm.project.collectAsState()
    val playing by vm.playing.collectAsState()
    val recording by vm.recording.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val position = vm.position.collectAsState()
    val part = project.keys.getOrNull(partIndex) ?: return

    var snapIdx by remember { mutableIntStateOf(1) }
    var base by remember { mutableIntStateOf(48) }      // lowest key: C3
    var usePads by remember { mutableStateOf(false) }
    var menu by remember { mutableStateOf(false) }
    var snapMenu by remember { mutableStateOf(false) }
    var rename by remember { mutableStateOf(false) }
    var velocityNote by remember { mutableStateOf<Int?>(null) }
    var showScale by remember { mutableStateOf(false) }
    var showMix by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }
    var pickSound by remember { mutableStateOf(false) }
    val loadingInst by vm.instrumentsLoading.collectAsState()
    val inst = Instruments.byKey(part.instrument)
    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    DisposableEffect(partIndex) {
        onDispose { vm.allKeysUp(partIndex); vm.stopRecording() }
    }

    val actions: @Composable RowScope.() -> Unit = {
        TextButton(onClick = { pickSound = true }) {
            Icon(Icons.Filled.Tune, contentDescription = null)
            Spacer(Modifier.width(4.dp))
            Text(
                when {
                    inst == null -> "Synth"
                    inst.key in loadingInst -> "Loading…"
                    else -> inst.name
                },
                maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.widthIn(max = 120.dp)
            )
        }
        IconButton(onClick = vm::undo, enabled = canUndo) {
            Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
        }
        Box {
            IconButton(onClick = { menu = true }) { Icon(Icons.Filled.MoreVert, contentDescription = "More") }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                Text("Length", style = MaterialTheme.typography.labelMedium, color = TbColors.TextDim,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp))
                listOf(16 to "1 bar", 32 to "2 bars", 64 to "4 bars").forEach { (n, label) ->
                    DropdownMenuItem(text = { Text(if (part.lengthSteps == n) "✓ $label" else label) },
                        onClick = { vm.setPartLength(partIndex, n); menu = false })
                }
                HorizontalDivider()
                DropdownMenuItem(text = { Text("Key and scale") }, onClick = { showScale = true; menu = false })
                DropdownMenuItem(text = { Text("Snap notes to the ${SNAPS[snapIdx].second} grid") },
                    onClick = { vm.quantizePart(partIndex, SNAPS[snapIdx].first); menu = false })
                DropdownMenuItem(text = { Text("Notes one octave up") }, onClick = { vm.transposePart(partIndex, 12); menu = false })
                DropdownMenuItem(text = { Text("Notes one octave down") }, onClick = { vm.transposePart(partIndex, -12); menu = false })
                HorizontalDivider()
                DropdownMenuItem(text = { Text("Volume and pan") }, onClick = { showMix = true; menu = false })
                DropdownMenuItem(text = { Text(if (part.mute) "Unmute" else "Mute") },
                    onClick = { vm.togglePartMute(partIndex); menu = false })
                DropdownMenuItem(text = { Text(if (part.solo) "Stop solo" else "Solo (only this part)") },
                    onClick = { vm.togglePartSolo(partIndex); menu = false })
                DropdownMenuItem(text = { Text("Rename") }, onClick = { rename = true; menu = false })
                DropdownMenuItem(text = { Text("Make a copy") }, onClick = { vm.duplicateKeysPart(partIndex); menu = false })
                DropdownMenuItem(text = { Text("Clear all notes") }, onClick = { vm.clearPart(partIndex); menu = false })
                DropdownMenuItem(text = { Text("Delete this part", color = TbColors.Danger) },
                    onClick = { confirmDelete = true; menu = false })
            }
        }
    }

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            if (!landscape) TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back to the loop") }
                },
                title = {
                    Column(Modifier.combinedClickableCompat { rename = true }) {
                        Text(part.name, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        if (project.loopCount > 1) Text(project.loopName(project.currentLoop), fontSize = 12.sp, color = TbColors.TextDim)
                    }
                },
                actions = actions
            )
        }
    ) { pad ->
        Column(Modifier.padding(pad).fillMaxSize()) {
            // Controls: play, record, grid, octave, keys or pads.
            Row(
                Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = if (landscape) 0.dp else 4.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                if (landscape) {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back to the loop") }
                }
                FilledIconButton(
                    onClick = vm::togglePlay, modifier = Modifier.size(44.dp),
                    colors = IconButtonDefaults.filledIconButtonColors(
                        containerColor = if (playing) TbColors.Amber else TbColors.Tiberium)
                ) {
                    Icon(if (playing) Icons.Filled.Stop else Icons.Filled.PlayArrow,
                        contentDescription = if (playing) "Stop" else "Play")
                }
                FilledIconButton(
                    onClick = vm::toggleRecord, modifier = Modifier.size(44.dp),
                    colors = IconButtonDefaults.filledIconButtonColors(
                        containerColor = if (recording) TbColors.Danger else TbColors.SurfaceHigh)
                ) {
                    Icon(Icons.Filled.FiberManualRecord, contentDescription = if (recording) "Stop recording" else "Record what you play",
                        tint = if (recording) TbColors.Text else TbColors.Danger)
                }
                Box {
                    FilterChip(selected = false, onClick = { snapMenu = true },
                        label = { Text("Grid ${SNAPS[snapIdx].second}") })
                    DropdownMenu(expanded = snapMenu, onDismissRequest = { snapMenu = false }) {
                        SNAPS.forEachIndexed { i, (_, label) ->
                            DropdownMenuItem(text = { Text(if (i == snapIdx) "✓ $label" else label) },
                                onClick = { snapIdx = i; snapMenu = false })
                        }
                    }
                }
                Spacer(Modifier.weight(1f))
                IconButton(onClick = { base = (base - 12).coerceAtLeast(24) }, modifier = Modifier.size(36.dp)) {
                    Icon(Icons.Filled.KeyboardArrowDown, contentDescription = "Octave down")
                }
                Text(noteName(base), fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
                IconButton(onClick = { base = (base + 12).coerceAtMost(84) }, modifier = Modifier.size(36.dp)) {
                    Icon(Icons.Filled.KeyboardArrowUp, contentDescription = "Octave up")
                }
                FilterChip(selected = usePads, onClick = { usePads = !usePads }, label = { Text("Pads") })
                if (landscape) actions()
            }
            Box(Modifier.weight(1f).fillMaxWidth()) {
                PianoRoll(
                    part = part, partIndex = partIndex,
                    scale = project.scaleKind, root = project.scaleRoot,
                    snap = SNAPS[snapIdx].first, position = position, vm = vm,
                    onNoteLongPress = { velocityNote = it },
                    modifier = Modifier.fillMaxSize(),
                    rowHeight = if (landscape) 18.dp else 20.dp
                )
                if (part.notes.isEmpty()) {
                    Text(
                        "Tap the grid to add a note, or press the red button and play the keys.",
                        color = TbColors.TextDim, fontSize = 13.sp, textAlign = TextAlign.Center,
                        modifier = Modifier.align(Alignment.TopCenter).padding(top = 12.dp, start = 56.dp, end = 12.dp)
                            .clip(RoundedCornerShape(8.dp)).background(TbColors.Surface).padding(8.dp)
                    )
                }
            }
            BoxWithConstraints(Modifier.fillMaxWidth().height(if (landscape) 100.dp else 140.dp).padding(4.dp)) {
                val onDown = { p: Int, v: Float -> vm.keyDown(partIndex, p, v) }
                val onUp = { p: Int -> vm.keyUp(partIndex, p) }
                if (usePads) {
                    ScalePads(base, project.scaleKind, project.scaleRoot, onDown, onUp, Modifier.fillMaxSize())
                } else {
                    PianoKeys(base, whiteKeysFor(maxWidth.value), project.scaleKind, project.scaleRoot,
                        onDown, onUp, Modifier.fillMaxSize())
                }
            }
        }
    }

    if (rename) RenameDialog(part.name, onDone = { vm.renameKeysPart(partIndex, it); rename = false },
        onDismiss = { rename = false })
    velocityNote?.let { i ->
        val n = part.notes.getOrNull(i)
        if (n == null) velocityNote = null
        else AlertDialog(
            onDismissRequest = { velocityNote = null },
            title = { Text("How loud: ${noteName(n.p)}") },
            text = {
                LabeledSlider("Velocity", n.v, 0.05f..1f, { "${(it * 100).roundToInt()}%" },
                    onStart = vm::markUndoPoint) { vm.updateNote(partIndex, i, n.copy(v = it)) }
            },
            confirmButton = { TextButton(onClick = { velocityNote = null }) { Text("Done") } }
        )
    }
    if (showScale) ScaleDialog(project.scaleRoot, project.scaleKind,
        onChange = { r, s -> vm.setScale(r, s) }, onDismiss = { showScale = false })
    if (showMix) AlertDialog(
        onDismissRequest = { showMix = false },
        title = { Text(part.name) },
        text = {
            Column {
                LabeledSlider("Volume", part.volume, 0f..1.5f, ::gainText, onStart = vm::markUndoPoint) {
                    vm.setPartMix(partIndex, it, part.pan)
                }
                LabeledSlider("Pan", part.pan, -1f..1f, ::panLabel, onStart = vm::markUndoPoint) {
                    vm.setPartMix(partIndex, part.volume, it)
                }
            }
        },
        confirmButton = { TextButton(onClick = { showMix = false }) { Text("Done") } }
    )
    if (pickSound) InstrumentDialog(
        current = part.instrument,
        onSynth = { pickSound = false; vm.setPartInstrument(partIndex, null); onSound() },
        onPick = { vm.setPartInstrument(partIndex, it) },
        onDismiss = { pickSound = false }
    )
    if (confirmDelete) AlertDialog(
        onDismissRequest = { confirmDelete = false },
        title = { Text("Delete ${part.name}?") },
        text = { Text("Its notes and sound go too. You can get it back with Undo.") },
        confirmButton = {
            TextButton(onClick = { confirmDelete = false; onBack(); vm.removeKeysPart(partIndex) }) {
                Text("Delete", color = TbColors.Danger)
            }
        },
        dismissButton = { TextButton(onClick = { confirmDelete = false }) { Text("Cancel") } }
    )
}

fun gainText(v: Float): String =
    if (v <= 0.0001f) "Off" else "${"%.1f".format(20f * log10(v / 0.8f))} dB"

fun panLabel(p: Float): String = when {
    p < -0.02f -> "${(-p * 100).roundToInt()}% left"
    p > 0.02f -> "${(p * 100).roundToInt()}% right"
    else -> "Center"
}

@Composable
fun RenameDialog(current: String, onDone: (String) -> Unit, onDismiss: () -> Unit) {
    var text by remember { mutableStateOf(current) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Name") },
        text = { OutlinedTextField(value = text, onValueChange = { text = it.take(24) }, singleLine = true) },
        confirmButton = { TextButton(onClick = { onDone(text) }) { Text("Save") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ScaleDialog(root: Int, scale: Scale, onChange: (Int, Scale) -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Key and scale") },
        text = {
            Column {
                Text("Notes in the scale are lighter in the grid and on the keys. The pads only play these notes.",
                    color = TbColors.TextDim, fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                Text("Key", fontWeight = FontWeight.SemiBold)
                FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    ROOT_NAMES.forEachIndexed { i, n ->
                        FilterChip(selected = i == root, onClick = { onChange(i, scale) }, label = { Text(n) })
                    }
                }
                Spacer(Modifier.height(8.dp))
                Text("Scale", fontWeight = FontWeight.SemiBold)
                FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    Scale.entries.forEach { s ->
                        FilterChip(selected = s == scale, onClick = { onChange(root, s) }, label = { Text(s.label) })
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Done") } }
    )
}

/** Picks the sound of a keyboard part: the synth (your own sound) or a recorded instrument. */
@Composable
private fun InstrumentDialog(current: String?, onSynth: () -> Unit, onPick: (String) -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Sound") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                Row(
                    Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp))
                        .background(if (current == null) TbColors.TiberiumDim.copy(alpha = 0.4f) else TbColors.Surface)
                        .clickable(onClick = onSynth).padding(12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(Modifier.weight(1f)) {
                        Text("Synth", fontWeight = FontWeight.SemiBold)
                        Text("Make your own sound in the sound designer", fontSize = 12.sp, color = TbColors.TextDim)
                    }
                    Icon(Icons.Filled.Tune, contentDescription = null, tint = TbColors.TextDim)
                }
                Spacer(Modifier.height(10.dp))
                Text("Recorded instruments. Tap one, then play the keys to hear it.", fontSize = 12.sp, color = TbColors.TextDim)
                Instruments.byCategory.forEach { (cat, list) ->
                    Text(cat, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, color = TbColors.Tiberium,
                        modifier = Modifier.padding(top = 10.dp, bottom = 2.dp))
                    list.forEach { d ->
                        Row(
                            Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp))
                                .background(if (d.key == current) TbColors.TiberiumDim.copy(alpha = 0.4f) else Color.Transparent)
                                .clickable { onPick(d.key) }.padding(horizontal = 12.dp, vertical = 9.dp)
                        ) {
                            Text(if (d.key == current) "✓ ${d.name}" else d.name, fontSize = 15.sp)
                        }
                    }
                }
                Spacer(Modifier.height(8.dp))
                Text(Instruments.CREDIT, fontSize = 11.sp, color = TbColors.TextDim)
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Done") } }
    )
}
