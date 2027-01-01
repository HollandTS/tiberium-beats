// Tiberium Beats - row settings, step editor, tempo, master and about dialogs.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Remove
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.AssistChip
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.Fill
import app.tiberiumbeats.model.ProjectState
import app.tiberiumbeats.model.RowState
import app.tiberiumbeats.model.SoundType
import app.tiberiumbeats.model.StepState
import kotlin.math.roundToInt

/** A labeled slider that makes one undo entry per drag. */
@Composable
fun LabeledSlider(
    label: String,
    value: Float,
    range: ClosedFloatingPointRange<Float>,
    display: (Float) -> String,
    steps: Int = 0,
    onStart: () -> Unit = {},
    onChange: (Float) -> Unit
) {
    var dragging by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth()) {
        Row(Modifier.fillMaxWidth()) {
            Text(label, modifier = Modifier.weight(1f), fontSize = 14.sp)
            Text(display(value), color = TbColors.TextDim, fontSize = 14.sp)
        }
        Slider(
            value = value.coerceIn(range.start, range.endInclusive),
            valueRange = range,
            steps = steps,
            onValueChange = {
                if (!dragging) { dragging = true; onStart() }
                onChange(it)
            },
            onValueChangeFinished = { dragging = false }
        )
    }
}

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun RowSheet(vm: BeatViewModel, project: ProjectState, index: Int, onDismiss: () -> Unit) {
    val row: RowState = project.rows[index]
    val state = rememberModalBottomSheetState(skipPartiallyExpanded = true)
    var renaming by remember { mutableStateOf(false) }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) vm.importSample(index, uri)
    }
    fun upd(change: (RowState) -> RowState) = vm.updateRow(index, keepUndo = false, change = change)

    ModalBottomSheet(onDismissRequest = onDismiss, sheetState = state) {
        Column(
            Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(horizontal = 20.dp)
                .padding(bottom = 32.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(row.name, style = MaterialTheme.typography.titleLarge, modifier = Modifier.weight(1f))
                TextButton(onClick = { vm.preview(index) }) { Text("Hear it") }
                TextButton(onClick = { renaming = true }) { Text("Rename") }
            }

            Text("Sound", fontWeight = FontWeight.SemiBold)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                SoundType.entries.filter { it != SoundType.Sample }.forEach { t ->
                    FilterChip(selected = row.soundType == t, onClick = { vm.setSound(index, t); vm.preview(index) },
                        label = { Text(t.label) })
                }
            }
            OutlinedButton(onClick = { picker.launch(arrayOf("audio/*")) }, modifier = Modifier.fillMaxWidth()) {
                Text(if (row.soundType == SoundType.Sample && row.sampleFile != null)
                    "Sample: ${row.sampleFile} (tap to change)" else "Load your own sample…")
            }

            Text("Quick fill", fontWeight = FontWeight.SemiBold)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Fill.entries.forEach { f -> AssistChip(onClick = { vm.fill(index, f) }, label = { Text(f.label) }) }
            }

            LabeledSlider("Volume", row.volume, 0f..1f, { "${(it * 100).roundToInt()}%" },
                onStart = vm::markUndoPoint) { v -> upd { it.copy(volume = v) } }
            LabeledSlider("Pan", row.pan, -1f..1f, { panText(it) },
                onStart = vm::markUndoPoint) { v -> upd { it.copy(pan = if (kotlin.math.abs(v) < 0.04f) 0f else v) } }
            LabeledSlider("Pitch", row.tune, -24f..24f, { t -> "${if (t > 0) "+" else ""}${t.roundToInt()} st" },
                steps = 47, onStart = vm::markUndoPoint) { v -> upd { it.copy(tune = v.roundToInt().toFloat()) } }
            LabeledSlider("Length", row.decay, 0f..1f, { "${(it * 100).roundToInt()}%" },
                onStart = vm::markUndoPoint) { v -> upd { it.copy(decay = v) } }
            LabeledSlider(if (row.soundType == SoundType.Sample) "Brightness (filter)" else "Tone", row.tone, 0f..1f,
                { "${(it * 100).roundToInt()}%" }, onStart = vm::markUndoPoint) { v -> upd { it.copy(tone = v) } }
            LabeledSlider("Drive", row.drive, 0f..1f, { "${(it * 100).roundToInt()}%" },
                onStart = vm::markUndoPoint) { v -> upd { it.copy(drive = v) } }
            if (row.soundType != SoundType.Sample) {
                LabeledSlider("Snap (attack)", row.snapValue, 0f..1f, { "${(it * 100).roundToInt()}%" },
                    onStart = vm::markUndoPoint) { v -> upd { it.copy(snap = v) } }
            }
            Text("Choke group: sounds in the same group cut each other off, like an open and a closed hat.",
                fontSize = 13.sp, color = TbColors.TextDim)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                (0..4).forEach { g ->
                    FilterChip(selected = row.choke == g, onClick = { vm.updateRow(index, true) { it.copy(choke = g) } },
                        label = { Text(if (g == 0) "None" else "Group $g") })
                }
            }

            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Mute", modifier = Modifier.weight(1f))
                Switch(checked = row.mute, onCheckedChange = { m -> vm.updateRow(index, true) { it.copy(mute = m) } })
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Solo (only hear this one)", modifier = Modifier.weight(1f))
                Switch(checked = row.solo, onCheckedChange = { s -> vm.updateRow(index, true) { it.copy(solo = s) } })
            }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedButton(onClick = { vm.duplicateRow(index); onDismiss() }) { Text("Duplicate") }
                OutlinedButton(onClick = { vm.removeRow(index); onDismiss() }) {
                    Text("Delete", color = TbColors.Danger)
                }
            }
        }
    }

    if (renaming) {
        var text by remember { mutableStateOf(row.name) }
        AlertDialog(
            onDismissRequest = { renaming = false },
            title = { Text("Rename") },
            text = { OutlinedTextField(value = text, onValueChange = { text = it.take(20) }, singleLine = true) },
            confirmButton = {
                TextButton(onClick = {
                    vm.updateRow(index, true) { it.copy(name = text.ifBlank { it.name }) }
                    renaming = false
                }) { Text("OK") }
            },
            dismissButton = { TextButton(onClick = { renaming = false }) { Text("Cancel") } }
        )
    }
}

private fun panText(p: Float): String = when {
    kotlin.math.abs(p) < 0.04f -> "Center"
    p < 0 -> "${(-p * 100).roundToInt()}% left"
    else -> "${(p * 100).roundToInt()}% right"
}

@Composable
fun StepDialog(row: RowState, step: Int, onChange: (StepState) -> Unit, onDismiss: () -> Unit) {
    val s = row.step(step)
    var vel by remember { mutableFloatStateOf(if (s.v > 0f) s.v else 0.8f) }
    var prob by remember { mutableFloatStateOf(s.p) }
    var roll by remember { mutableStateOf(s.r.coerceIn(1, 4)) }
    var nudge by remember { mutableFloatStateOf(s.n) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("${row.name}, step ${step + 1}") },
        text = {
            Column {
                LabeledSlider("Velocity (how hard)", vel, 0.05f..1f, { "${(it * 100).roundToInt()}%" }) { vel = it }
                LabeledSlider("Chance to play", prob, 0.05f..1f, { "${(it * 100).roundToInt()}%" }) { prob = it }
                Text("Roll (hits in this step)", fontSize = 14.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    (1..4).forEach { n ->
                        FilterChip(selected = roll == n, onClick = { roll = n }, label = { Text(if (n == 1) "Off" else "×$n") })
                    }
                }
                LabeledSlider("Nudge (early or late)", nudge, -0.5f..0.5f, { v ->
                    val pct = (kotlin.math.abs(v) * 100).roundToInt()
                    when { v < -0.01f -> "$pct% early"; v > 0.01f -> "$pct% late"; else -> "On the beat" }
                }) { nudge = if (kotlin.math.abs(it) < 0.02f) 0f else it }
            }
        },
        confirmButton = { TextButton(onClick = { onChange(StepState(vel, prob, roll, nudge)); onDismiss() }) { Text("OK") } },
        dismissButton = {
            TextButton(onClick = { onChange(StepState(0f, 1f)); onDismiss() }) { Text("Remove step") }
        }
    )
}

@Composable
fun TempoDialog(tempo: Float, swing: Float, vm: BeatViewModel, onDismiss: () -> Unit) {
    var tapTimes by remember { mutableStateOf(listOf<Long>()) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Tempo and swing") },
        text = {
            Column {
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    IconButton(onClick = { vm.setTempo(tempo - 1, true) }) { Icon(Icons.Filled.Remove, "Slower") }
                    Text("${tempo.roundToInt()} BPM", style = MaterialTheme.typography.headlineMedium,
                        modifier = Modifier.weight(1f), textAlign = androidx.compose.ui.text.style.TextAlign.Center)
                    IconButton(onClick = { vm.setTempo(tempo + 1, true) }) { Icon(Icons.Filled.Add, "Faster") }
                }
                Slider(value = tempo, valueRange = 60f..200f, onValueChange = { vm.setTempo(it.roundToInt().toFloat()) },
                    onValueChangeFinished = {})
                OutlinedButton(modifier = Modifier.fillMaxWidth(), onClick = {
                    val now = System.currentTimeMillis()
                    val list = (tapTimes + now).filter { now - it < 3000 }.takeLast(6)
                    tapTimes = list
                    if (list.size >= 3) {
                        val avg = (list.last() - list.first()).toFloat() / (list.size - 1)
                        vm.setTempo(60000f / avg, true)
                    }
                }) { Text("Tap tempo") }
                Spacer(Modifier.height(12.dp))
                LabeledSlider("Swing", swing, 0f..0.75f, { "${(it * 100).roundToInt()}%" },
                    onStart = vm::markUndoPoint) { vm.setSwing(it) }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Done") } }
    )
}

@Composable
fun MasterDialog(vm: BeatViewModel, project: ProjectState, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Master sound") },
        text = {
            Column {
                Text("These shape the whole beat, for playing and for export.", color = TbColors.TextDim, fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                LabeledSlider("Glue (gentle compression)", project.glue, 0f..1f, { "${(it * 100).roundToInt()}%" }) {
                    vm.setMaster(it, project.punch, project.air, project.monoBass)
                }
                LabeledSlider("Punch (soft clipper)", project.punch, 0f..1f, { "${(it * 100).roundToInt()}%" }) {
                    vm.setMaster(project.glue, it, project.air, project.monoBass)
                }
                LabeledSlider("Air (high shelf)", project.air, 0f..3f, { "+%.1f dB".format(it) }) {
                    vm.setMaster(project.glue, project.punch, it, project.monoBass)
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Mono bass below 120 Hz", modifier = Modifier.weight(1f))
                    Switch(checked = project.monoBass,
                        onCheckedChange = { vm.setMaster(project.glue, project.punch, project.air, it) })
                }
                Text("A true-peak limiter at -1 dB always protects the output.", color = TbColors.TextDim, fontSize = 12.sp)
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Done") } }
    )
}

@Composable
fun AboutDialog(onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Tiberium Beats") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                Text("A simple music maker. Open source under the GNU GPL version 3 or later.")
                Spacer(Modifier.height(8.dp))
                Text("All built-in drum sounds are synthesized by the app itself.", fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                Text("Recorded instruments (from Riffinery):", fontWeight = FontWeight.SemiBold)
                Text("• Salamander Grand Piano by Alexander Holm, CC BY 3.0", fontSize = 13.sp)
                Text("• FluidR3 GM SoundFont by Frank Wen, CC BY 3.0", fontSize = 13.sp)
                Text("• VSCO 2 Community Edition by Versilian Studios, CC0", fontSize = 13.sp)
                Text("Track effects, kits and FX lanes are ported from Riffinery (GPL).", fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                Text("Uses:", fontWeight = FontWeight.SemiBold)
                Text("• Oboe audio library, © Google, Apache License 2.0", fontSize = 13.sp)
                Text("• Jetpack Compose and AndroidX, © Google, Apache License 2.0", fontSize = 13.sp)
                Text("• kotlinx.serialization and coroutines, © JetBrains, Apache License 2.0", fontSize = 13.sp)
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Close") } }
    )
}
