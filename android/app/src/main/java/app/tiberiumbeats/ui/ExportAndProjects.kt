// Tiberium Beats - export sheet and the list of saved beats.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import android.content.Intent
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.FileProvider
import app.tiberiumbeats.audio.ExportFormat
import app.tiberiumbeats.audio.LoudnessTarget
import app.tiberiumbeats.model.ProjectState
import app.tiberiumbeats.model.Starters
import java.text.DateFormat
import java.util.Date
import kotlin.math.roundToInt

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun ExportSheet(vm: BeatViewModel, project: ProjectState, onDismiss: () -> Unit) {
    val state by vm.exportState.collectAsState()
    var bars by remember { mutableStateOf(project.exportBars) }
    var format by remember { mutableStateOf(ExportFormat.Wav24) }
    var loud by remember { mutableStateOf(LoudnessTarget.Streaming) }
    val context = LocalContext.current
    val sheet = rememberModalBottomSheetState(skipPartiallyExpanded = true)

    ModalBottomSheet(onDismissRequest = { if (state !is ExportState.Running) onDismiss() }, sheetState = sheet) {
        Column(Modifier.fillMaxWidth().padding(horizontal = 20.dp).padding(bottom = 32.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Export song", style = MaterialTheme.typography.titleLarge)
            Text("Song length", fontWeight = FontWeight.SemiBold)
            if (!project.song.isEmpty) {
                val secs = project.secondsForBars(project.song.bars).roundToInt()
                Text("Your whole song: ${project.song.bars} bars, about ${secs / 60}:${"%02d".format(secs % 60)} long.",
                    color = TbColors.TextDim, fontSize = 13.sp)
            } else {
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf(4, 8, 16, 32, 64).forEach { b ->
                        FilterChip(selected = bars == b, onClick = { bars = b }, label = { Text("$b bars") })
                    }
                }
                val secs = project.secondsForBars(bars).roundToInt()
                Text("About ${secs / 60}:${"%02d".format(secs % 60)} long. Your loop repeats for the whole song. Place loops on the Song screen to build a real song.",
                    color = TbColors.TextDim, fontSize = 13.sp)
            }
            Text("Format", fontWeight = FontWeight.SemiBold)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                ExportFormat.entries.forEach { f ->
                    FilterChip(selected = format == f, onClick = { format = f }, label = { Text(f.label) })
                }
            }
            Text("Loudness", fontWeight = FontWeight.SemiBold)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                LoudnessTarget.entries.forEach { l ->
                    FilterChip(selected = loud == l, onClick = { loud = l }, label = { Text(l.label) })
                }
            }
            Spacer(Modifier.height(4.dp))
            when (val s = state) {
                is ExportState.Running -> {
                    LinearProgressIndicator(progress = { s.progress }, modifier = Modifier.fillMaxWidth())
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text("Making your song…", modifier = Modifier.weight(1f))
                        TextButton(onClick = vm::cancelExport) { Text("Cancel") }
                    }
                }
                is ExportState.Done -> {
                    val o = s.outcome
                    Text("Saved to ${o.savedWhere}", fontWeight = FontWeight.SemiBold, color = TbColors.Tiberium)
                    Text("Loudness %.1f LUFS, peak %.1f dB, %d seconds".format(o.lufs, o.truePeakDb, o.seconds.roundToInt()),
                        color = TbColors.TextDim, fontSize = 13.sp)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Button(onClick = {
                            val uri = FileProvider.getUriForFile(context, context.packageName + ".files", o.shareFile)
                            val send = Intent(Intent.ACTION_SEND).apply {
                                type = "audio/wav"
                                putExtra(Intent.EXTRA_STREAM, uri)
                                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                            }
                            context.startActivity(Intent.createChooser(send, "Share song"))
                        }) { Text("Share") }
                        OutlinedButton(onClick = { vm.resetExport() }) { Text("Export again") }
                    }
                }
                is ExportState.Failed -> {
                    Text(s.message, color = TbColors.Danger)
                    Button(onClick = { vm.export(bars, format, loud) }) { Text("Try again") }
                }
                ExportState.Idle -> {
                    Button(onClick = { vm.export(bars, format, loud) }, modifier = Modifier.fillMaxWidth()) {
                        Text("Export")
                    }
                }
            }
        }
    }
}

@Composable
fun ProjectsDialog(vm: BeatViewModel, onDismiss: () -> Unit) {
    val projects by vm.projects.collectAsState()
    val current = vm.currentProjectId
    var renaming by remember { mutableStateOf(false) }
    var newMenu by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf<String?>(null) }
    val fmt = remember { DateFormat.getDateTimeInstance(DateFormat.SHORT, DateFormat.SHORT) }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("My beats") },
        text = {
            Column {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(onClick = { newMenu = true }) { Text("New beat") }
                    OutlinedButton(onClick = { renaming = true }) { Text("Rename this one") }
                }
                Spacer(Modifier.height(8.dp))
                LazyColumn(Modifier.heightIn(max = 360.dp)) {
                    items(projects, key = { it.id }) { p ->
                        Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f)) {
                                Text(p.name, fontWeight = if (p.id == current) FontWeight.Bold else FontWeight.Normal,
                                    color = if (p.id == current) TbColors.Tiberium else TbColors.Text)
                                Text(fmt.format(Date(p.modified)), fontSize = 12.sp, color = TbColors.TextDim)
                            }
                            if (p.id != current) {
                                TextButton(onClick = { vm.openProject(p.id); onDismiss() }) { Text("Open") }
                                TextButton(onClick = { confirmDelete = p.id }) { Text("Delete", color = TbColors.Danger) }
                            }
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Close") } }
    )

    if (newMenu) {
        AlertDialog(
            onDismissRequest = { newMenu = false },
            title = { Text("Start from") },
            text = {
                Column {
                    Starters.names.forEachIndexed { i, n ->
                        TextButton(onClick = { vm.newProject(i); newMenu = false; onDismiss() }) { Text(n) }
                    }
                }
            },
            confirmButton = { TextButton(onClick = { newMenu = false }) { Text("Cancel") } }
        )
    }
    if (renaming) {
        val name = vm.project.collectAsState().value.name
        var text by remember { mutableStateOf(name) }
        AlertDialog(
            onDismissRequest = { renaming = false },
            title = { Text("Rename beat") },
            text = { OutlinedTextField(value = text, onValueChange = { text = it.take(40) }, singleLine = true) },
            confirmButton = {
                TextButton(onClick = { vm.rename(text); vm.saveNow(); vm.refreshProjects(); renaming = false }) { Text("OK") }
            },
            dismissButton = { TextButton(onClick = { renaming = false }) { Text("Cancel") } }
        )
    }
    confirmDelete?.let { id ->
        AlertDialog(
            onDismissRequest = { confirmDelete = null },
            title = { Text("Delete this beat?") },
            text = { Text("It can't be brought back.") },
            confirmButton = {
                TextButton(onClick = { vm.deleteProject(id); confirmDelete = null }) { Text("Delete", color = TbColors.Danger) }
            },
            dismissButton = { TextButton(onClick = { confirmDelete = null }) { Text("Cancel") } }
        )
    }
}
