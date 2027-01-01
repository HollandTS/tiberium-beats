// Tiberium Beats - the mixer (a level, volume and pan for each part) and each part's effects.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.Undo
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.AssistChip
import androidx.compose.material3.AssistChipDefaults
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
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.audio.TRACKS
import app.tiberiumbeats.model.InsertPresets
import app.tiberiumbeats.model.InsertState
import app.tiberiumbeats.model.InsertType
import app.tiberiumbeats.model.MAX_INSERTS
import app.tiberiumbeats.model.MixTrack
import app.tiberiumbeats.model.inserts
import app.tiberiumbeats.model.mixTracks
import app.tiberiumbeats.model.trackMuted
import app.tiberiumbeats.model.trackName
import app.tiberiumbeats.model.trackPan
import app.tiberiumbeats.model.trackVolume
import kotlin.math.log10
import kotlin.math.roundToInt

/** A level from 0 to 1 on a dB scale: -48 dB is empty, 0 dB is full. */
private fun meterFill(peak: Float): Float =
    if (peak <= 0f) 0f else ((20f * log10(peak) + 48f) / 48f).coerceIn(0f, 1f)

@Composable
private fun LevelBar(peak: Float, modifier: Modifier = Modifier) {
    val fill = meterFill(peak)
    val color = when {
        peak >= 1f -> TbColors.Danger
        peak >= 0.7f -> TbColors.Amber
        else -> TbColors.Tiberium
    }
    Box(modifier.height(8.dp).clip(RoundedCornerShape(4.dp)).background(TbColors.StepOff)) {
        Box(Modifier.fillMaxWidth(fill).height(8.dp).background(color))
    }
}

@Composable
private fun PlayButton(vm: BeatViewModel) {
    val playing by vm.playing.collectAsState()
    FilledIconButton(
        onClick = vm::togglePlay, modifier = Modifier.size(44.dp),
        colors = IconButtonDefaults.filledIconButtonColors(containerColor = if (playing) TbColors.Amber else TbColors.Tiberium)
    ) {
        Icon(if (playing) Icons.Filled.Stop else Icons.Filled.PlayArrow, contentDescription = if (playing) "Stop" else "Play")
    }
}

private fun mixPanLabel(p: Float): String = when {
    p < -0.02f -> "L ${(-p * 100).roundToInt()}"
    p > 0.02f -> "R ${(p * 100).roundToInt()}"
    else -> "Center"
}

// ---------------------------------------------------------------- the mixer

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun MixerScreen(vm: BeatViewModel, onBack: () -> Unit, onOpenTrack: (MixTrack) -> Unit) {
    val project by vm.project.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val meters by vm.trackMeters.collectAsState()
    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back") }
                },
                title = { Text("Mixer") },
                actions = {
                    IconButton(onClick = vm::undo, enabled = canUndo) {
                        Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
                    }
                    PlayButton(vm)
                    Spacer(Modifier.width(8.dp))
                }
            )
        }
    ) { pad ->
        Column(
            Modifier.padding(pad).fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text("Each part has a volume, a pan and up to $MAX_INSERTS effects. Tap Effects to change them.",
                fontSize = 13.sp, color = TbColors.TextDim)
            for (t in project.mixTracks()) {
                val ins = project.inserts(t)
                Column(
                    Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(TbColors.Surface).padding(12.dp),
                    verticalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text(project.trackName(t), fontWeight = FontWeight.SemiBold, fontSize = 16.sp, maxLines = 1,
                            modifier = Modifier.weight(1f))
                        if (project.trackMuted(t)) Text("Muted", color = TbColors.Danger, fontSize = 12.sp)
                    }
                    LevelBar(meters.getOrElse(t.meterIndex) { 0f }, Modifier.fillMaxWidth())
                    val vol = project.trackVolume(t)
                    val pan = project.trackPan(t)
                    LabeledSlider("Volume", vol, 0f..1.5f, { "${(it * 100).roundToInt()}%" },
                        onStart = vm::markUndoPoint) { vm.setTrackMix(t, it, pan) }
                    LabeledSlider("Pan", pan, -1f..1f, ::mixPanLabel, onStart = vm::markUndoPoint) {
                        vm.setTrackMix(t, vol, if (kotlin.math.abs(it) < 0.04f) 0f else it)
                    }
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        ins.forEach { x ->
                            AssistChip(
                                onClick = { onOpenTrack(t) },
                                label = { Text(x.preset ?: x.kind.label, maxLines = 1) },
                                leadingIcon = {
                                    Box(Modifier.size(10.dp).clip(RoundedCornerShape(5.dp))
                                        .background(if (x.enabled) Color(x.kind.color) else TbColors.StepOff))
                                },
                                colors = AssistChipDefaults.assistChipColors(
                                    labelColor = if (x.enabled) TbColors.Text else TbColors.TextDim)
                            )
                        }
                        AssistChip(
                            onClick = { onOpenTrack(t) },
                            label = { Text(if (ins.isEmpty()) "Add effects" else "Effects") },
                            leadingIcon = { Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(16.dp)) }
                        )
                    }
                }
            }
            Spacer(Modifier.height(16.dp))
        }
    }
}

// ---------------------------------------------------------------- one part's effects

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun TrackFxScreen(vm: BeatViewModel, track: MixTrack, onBack: () -> Unit) {
    val project by vm.project.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val meters by vm.trackMeters.collectAsState()
    val ins = project.inserts(track)
    var adding by remember { mutableStateOf(false) }
    var chains by remember { mutableStateOf(false) }
    var confirmClear by remember { mutableStateOf(false) }
    var shown by remember { mutableStateOf(0) }   // the effect whose settings show

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back to the mixer") }
                },
                title = { Text("${project.trackName(track)} effects", maxLines = 1) },
                actions = {
                    IconButton(onClick = vm::undo, enabled = canUndo) {
                        Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
                    }
                    PlayButton(vm)
                    Spacer(Modifier.width(8.dp))
                }
            )
        }
    ) { pad ->
        Column(
            Modifier.padding(pad).fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            LevelBar(meters.getOrElse(track.meterIndex) { 0f }, Modifier.fillMaxWidth())
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                Box {
                    OutlinedButton(onClick = { chains = true }) { Text("Ready-made chains") }
                    DropdownMenu(expanded = chains, onDismissRequest = { chains = false }) {
                        Text("Replaces this part's effects", fontSize = 12.sp, color = TbColors.TextDim,
                            modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp))
                        InsertPresets.chains.forEachIndexed { i, (name, list) ->
                            DropdownMenuItem(
                                text = {
                                    Column {
                                        Text(name)
                                        Text(list.joinToString(" → ") { it.first.label }, fontSize = 11.sp, color = TbColors.TextDim)
                                    }
                                },
                                onClick = { chains = false; vm.useChain(track, i); shown = 0 }
                            )
                        }
                    }
                }
                if (ins.isNotEmpty()) TextButton(onClick = { confirmClear = true }) { Text("Remove all") }
            }
            if (ins.isEmpty()) {
                Text("No effects yet. Pick a ready-made chain, or add effects one by one. The sound goes through them from top to bottom.",
                    fontSize = 14.sp, color = TbColors.TextDim)
            }
            ins.forEachIndexed { i, x ->
                InsertCard(
                    vm, track, i, x, ins.size, expanded = shown == i,
                    reduction = meters.getOrElse(TRACKS + track.meterIndex * MAX_INSERTS + i) { 0f },
                    onExpand = { shown = if (shown == i) -1 else i }
                )
            }
            if (ins.size < MAX_INSERTS) {
                OutlinedButton(onClick = { adding = true }, modifier = Modifier.fillMaxWidth()) {
                    Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(6.dp))
                    Text("Add an effect (${ins.size} of $MAX_INSERTS)")
                }
            } else {
                Text("This part has the most effects it can take ($MAX_INSERTS).", fontSize = 13.sp, color = TbColors.TextDim)
            }
            Spacer(Modifier.height(16.dp))
        }
    }

    if (adding) AddInsertDialog(
        onPick = { type, preset ->
            adding = false
            val added = if (preset != null) vm.addInsert(track, preset.make()) else vm.addInsertType(track, type)
            if (added) shown = ins.size
        },
        onDismiss = { adding = false }
    )
    if (confirmClear) AlertDialog(
        onDismissRequest = { confirmClear = false },
        title = { Text("Remove all effects?") },
        text = { Text("This takes every effect off ${project.trackName(track)}. Undo brings them back.") },
        confirmButton = { TextButton(onClick = { confirmClear = false; vm.clearInserts(track) }) { Text("Remove") } },
        dismissButton = { TextButton(onClick = { confirmClear = false }) { Text("Cancel") } }
    )
}

@Composable
private fun InsertCard(
    vm: BeatViewModel, track: MixTrack, index: Int, x: InsertState, count: Int,
    expanded: Boolean, reduction: Float, onExpand: () -> Unit
) {
    val type = x.kind
    val color = Color(type.color)
    var presets by remember { mutableStateOf(false) }
    Column(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(TbColors.Surface)
    ) {
        Row(
            Modifier.fillMaxWidth().clickable(onClick = onExpand).padding(start = 12.dp, end = 4.dp, top = 6.dp, bottom = 6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(Modifier.size(12.dp).clip(RoundedCornerShape(6.dp)).background(if (x.enabled) color else TbColors.StepOff))
            Spacer(Modifier.width(8.dp))
            Column(Modifier.weight(1f)) {
                Text("${index + 1}. ${type.label}", fontWeight = FontWeight.SemiBold, fontSize = 15.sp, maxLines = 1,
                    color = if (x.enabled) TbColors.Text else TbColors.TextDim)
                if (x.preset != null) Text(x.preset, fontSize = 12.sp, color = TbColors.TextDim, maxLines = 1)
            }
            if (type == InsertType.Comp && reduction > 0.2f) {
                Text("−${"%.1f".format(reduction)} dB", fontSize = 12.sp, color = TbColors.Amber)
                Spacer(Modifier.width(4.dp))
            }
            Switch(checked = x.enabled, onCheckedChange = { vm.toggleInsert(track, index) })
            Icon(if (expanded) Icons.Filled.KeyboardArrowUp else Icons.Filled.KeyboardArrowDown,
                contentDescription = if (expanded) "Hide settings" else "Show settings",
                tint = TbColors.TextDim, modifier = Modifier.padding(start = 4.dp))
        }
        if (expanded) {
            HorizontalDivider(color = TbColors.StepOff)
            Column(Modifier.padding(horizontal = 12.dp, vertical = 8.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    val list = InsertPresets.forType(type)
                    if (list.isNotEmpty()) Box {
                        FilterChip(selected = false, onClick = { presets = true }, label = { Text("Presets") },
                            trailingIcon = { Icon(Icons.Filled.KeyboardArrowDown, contentDescription = null) })
                        DropdownMenu(expanded = presets, onDismissRequest = { presets = false }) {
                            list.forEach { p ->
                                DropdownMenuItem(text = { Text(if (p.name == x.preset) "✓ ${p.name}" else p.name) },
                                    onClick = { presets = false; vm.setInsertPreset(track, index, p) })
                            }
                        }
                    }
                    Spacer(Modifier.weight(1f))
                    IconButton(onClick = { vm.moveInsert(track, index, -1) }, enabled = index > 0) {
                        Icon(Icons.Filled.KeyboardArrowUp, contentDescription = "Move up")
                    }
                    IconButton(onClick = { vm.moveInsert(track, index, 1) }, enabled = index < count - 1) {
                        Icon(Icons.Filled.KeyboardArrowDown, contentDescription = "Move down")
                    }
                    IconButton(onClick = { vm.removeInsert(track, index) }) {
                        Icon(Icons.Filled.Close, contentDescription = "Remove this effect", tint = TbColors.Danger)
                    }
                }
                type.params.forEachIndexed { pi, def ->
                    FxParamControl(def, x.param(pi), onStart = vm::markUndoPoint) { v ->
                        vm.setInsertParam(track, index, pi, v)
                    }
                }
            }
        }
    }
}

@Composable
private fun AddInsertDialog(onPick: (InsertType, InsertPresets.Preset?) -> Unit, onDismiss: () -> Unit) {
    var type by remember { mutableStateOf<InsertType?>(null) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(type?.label ?: "Add an effect") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                val t = type
                if (t == null) {
                    InsertType.menuOrder.forEach { ty ->
                        Row(
                            Modifier.fillMaxWidth().clickable { type = ty }.padding(vertical = 10.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Box(Modifier.size(12.dp).clip(RoundedCornerShape(6.dp)).background(Color(ty.color)))
                            Spacer(Modifier.width(10.dp))
                            Text(ty.label, fontSize = 16.sp)
                        }
                    }
                } else {
                    Text("Start from:", fontSize = 13.sp, color = TbColors.TextDim)
                    Row(Modifier.fillMaxWidth().clickable { onPick(t, null) }.padding(vertical = 10.dp)) {
                        Text("Default settings", fontSize = 16.sp)
                    }
                    InsertPresets.forType(t).forEach { p ->
                        Row(Modifier.fillMaxWidth().clickable { onPick(t, p) }.padding(vertical = 10.dp)) {
                            Text(p.name, fontSize = 16.sp)
                        }
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = {
            TextButton(onClick = { if (type != null) type = null else onDismiss() }) {
                Text(if (type != null) "Back" else "Cancel")
            }
        }
    )
}
