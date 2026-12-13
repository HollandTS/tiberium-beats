// Tiberium Beats - a mic part: record a take in time with the loop, then trim it.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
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
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.RangeSlider
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import kotlin.math.roundToInt

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MicScreen(vm: BeatViewModel, partIndex: Int, onBack: () -> Unit) {
    val project by vm.project.collectAsState()
    val playing by vm.playing.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val mic by vm.micState.collectAsState()
    val level by vm.micLevel.collectAsState()
    val latency by vm.latencyState.collectAsState()
    val offset by vm.micOffsetMs.collectAsState()
    val tested by vm.latencyTested.collectAsState()
    val part = project.audio.getOrNull(partIndex) ?: return
    val context = LocalContext.current

    var granted by remember {
        mutableStateOf(ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED)
    }
    var askedOnce by rememberSaveable { mutableStateOf(false) }
    val askPermission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { ok ->
        granted = ok
        askedOnce = true
    }
    var countIn by rememberSaveable { mutableStateOf(true) }
    var click by rememberSaveable { mutableStateOf(true) }
    var menu by remember { mutableStateOf(false) }
    var rename by remember { mutableStateOf(false) }
    var showMix by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }

    LaunchedEffect(granted) { if (granted) vm.startMic() }
    DisposableEffect(Unit) { onDispose { vm.stopMic() } }

    val busy = mic is MicState.Waiting || mic is MicState.Recording
    val bars = part.lengthSteps / 16

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back to the loop") }
                },
                title = {
                    Text(part.name, maxLines = 1, overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.combinedClickableCompat { rename = true })
                },
                actions = {
                    IconButton(onClick = vm::undo, enabled = canUndo && !busy) {
                        Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
                    }
                    Box {
                        IconButton(onClick = { menu = true }) { Icon(Icons.Filled.MoreVert, contentDescription = "More") }
                        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                            Text("Length", style = MaterialTheme.typography.labelMedium, color = TbColors.TextDim,
                                modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp))
                            listOf(16 to "1 bar", 32 to "2 bars", 64 to "4 bars").forEach { (n, label) ->
                                DropdownMenuItem(text = { Text(if (part.lengthSteps == n) "✓ $label" else label) },
                                    enabled = !busy, onClick = { vm.setAudioLength(partIndex, n); menu = false })
                            }
                            HorizontalDivider()
                            DropdownMenuItem(text = { Text("Volume and pan") }, onClick = { showMix = true; menu = false })
                            DropdownMenuItem(text = { Text(if (part.mute) "Unmute" else "Mute") },
                                onClick = { vm.toggleAudioMute(partIndex); menu = false })
                            DropdownMenuItem(text = { Text(if (part.solo) "Stop solo" else "Solo (only this part)") },
                                onClick = { vm.toggleAudioSolo(partIndex); menu = false })
                            DropdownMenuItem(text = { Text("Rename") }, onClick = { rename = true; menu = false })
                            DropdownMenuItem(text = { Text("Delete this part", color = TbColors.Danger) },
                                enabled = !busy, onClick = { confirmDelete = true; menu = false })
                        }
                    }
                }
            )
        }
    ) { pad ->
        Column(
            Modifier.padding(pad).fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 16.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            if (!granted) {
                Panel {
                    Text("To record, Tiberium Beats needs to use the microphone. Nothing leaves your phone.",
                        fontSize = 14.sp)
                    Spacer(Modifier.height(8.dp))
                    if (askedOnce) {
                        Text("If no question pops up, allow the microphone in the app settings.",
                            color = TbColors.TextDim, fontSize = 13.sp)
                        Spacer(Modifier.height(8.dp))
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Button(onClick = { askPermission.launch(Manifest.permission.RECORD_AUDIO) }) { Text("Allow microphone") }
                        if (askedOnce) OutlinedButton(onClick = {
                            context.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                                Uri.fromParts("package", context.packageName, null)))
                        }) { Text("App settings") }
                    }
                }
                return@Column
            }

            // Mic level
            Column {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Filled.Mic, contentDescription = null, tint = TbColors.TextDim, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(6.dp))
                    Text("Mic level", fontSize = 13.sp, color = TbColors.TextDim, modifier = Modifier.weight(1f))
                    if (level > 0.95f) Text("Too loud: move back a little", fontSize = 12.sp, color = TbColors.Danger)
                }
                Spacer(Modifier.height(4.dp))
                LevelBar(level)
            }

            // Record controls
            Panel {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilledIconButton(
                        onClick = vm::togglePlay, enabled = !busy, modifier = Modifier.size(44.dp),
                        colors = IconButtonDefaults.filledIconButtonColors(
                            containerColor = if (playing) TbColors.Amber else TbColors.Tiberium)
                    ) {
                        Icon(if (playing) Icons.Filled.Stop else Icons.Filled.PlayArrow,
                            contentDescription = if (playing) "Stop" else "Play the loop")
                    }
                    FilterChip(selected = countIn, onClick = { countIn = !countIn }, enabled = !busy,
                        label = { Text("Count-in") })
                    FilterChip(selected = click, onClick = { click = !click }, enabled = !busy,
                        label = { Text("Click") })
                }
                Spacer(Modifier.height(10.dp))
                when (val m = mic) {
                    MicState.Idle -> {
                        Button(
                            onClick = { vm.recordTake(partIndex, countIn, click) },
                            colors = ButtonDefaults.buttonColors(containerColor = TbColors.Danger, contentColor = TbColors.Text),
                            modifier = Modifier.fillMaxWidth().height(56.dp)
                        ) {
                            Icon(Icons.Filled.Mic, contentDescription = null)
                            Spacer(Modifier.width(8.dp))
                            Text(if (part.file == null) "Record $bars ${if (bars == 1) "bar" else "bars"}" else "Record again",
                                fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
                        }
                        Spacer(Modifier.height(6.dp))
                        Text(
                            when {
                                playing -> "Recording starts on the next bar."
                                countIn -> "You get one bar of clicks first, then recording starts."
                                else -> "Recording starts right away, with the loop."
                            },
                            color = TbColors.TextDim, fontSize = 13.sp
                        )
                    }
                    is MicState.Waiting -> {
                        Text(if (m.beatsLeft > 0) "Get ready: ${m.beatsLeft}" else "Starts on the next bar…",
                            fontSize = 22.sp, fontWeight = FontWeight.Bold, color = TbColors.Amber)
                        Spacer(Modifier.height(8.dp))
                        OutlinedButton(onClick = vm::cancelTake) { Text("Cancel") }
                    }
                    is MicState.Recording -> {
                        Text("Recording…", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = TbColors.Danger)
                        Spacer(Modifier.height(8.dp))
                        LinearProgressIndicator(progress = { m.progress }, modifier = Modifier.fillMaxWidth().height(8.dp),
                            color = TbColors.Danger, trackColor = TbColors.StepOff)
                        Spacer(Modifier.height(8.dp))
                        OutlinedButton(onClick = vm::cancelTake) { Text("Cancel") }
                    }
                    is MicState.Review -> {
                        Text("New take", fontWeight = FontWeight.SemiBold)
                        Spacer(Modifier.height(6.dp))
                        Waveform(m.shape, 0f, 1f, Modifier.fillMaxWidth().height(80.dp))
                        if ((m.shape.maxOrNull() ?: 0f) < 0.02f) {
                            Spacer(Modifier.height(4.dp))
                            Text("This take is very quiet. Check the mic is not covered.", color = TbColors.Amber, fontSize = 13.sp)
                        }
                        Spacer(Modifier.height(8.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Button(onClick = vm::keepTake) { Text("Keep it") }
                            OutlinedButton(onClick = { vm.discardTake(); vm.recordTake(partIndex, countIn, click) }) { Text("Try again") }
                            TextButton(onClick = vm::discardTake) { Text("Throw away") }
                        }
                    }
                    is MicState.Failed -> {
                        Text(m.message, color = TbColors.Danger, fontSize = 14.sp)
                        Spacer(Modifier.height(8.dp))
                        OutlinedButton(onClick = vm::clearMicMessage) { Text("OK") }
                    }
                }
            }

            // The kept take, with trim and nudge
            if (part.file != null) {
                val shape by produceState<BeatViewModel.TakeShape?>(null, part.file) { value = vm.takeShape(part.file) }
                Panel {
                    Text("Your take", fontWeight = FontWeight.SemiBold)
                    Spacer(Modifier.height(6.dp))
                    val s = shape
                    if (s == null) {
                        Text("Loading…", color = TbColors.TextDim, fontSize = 13.sp)
                    } else {
                        val len = s.seconds.coerceAtLeast(0.01f)
                        val start = part.trimStart.coerceIn(0f, len)
                        val end = part.trimEnd.coerceIn(start, len)
                        Waveform(s.peaks, start / len, end / len, Modifier.fillMaxWidth().height(80.dp))
                        Spacer(Modifier.height(4.dp))
                        Text("Trim: drag the ends to cut the start or the end", fontSize = 13.sp, color = TbColors.TextDim)
                        var dragging by remember { mutableStateOf(false) }
                        RangeSlider(
                            value = start..end, valueRange = 0f..len,
                            onValueChange = {
                                if (!dragging) { vm.markUndoPoint(); dragging = true }
                                vm.setAudioTrim(partIndex, it.start, it.endInclusive)
                            },
                            onValueChangeFinished = { dragging = false }
                        )
                        Text("${"%.2f".format(start)} s to ${"%.2f".format(end)} s", fontSize = 12.sp, color = TbColors.TextDim)
                        Spacer(Modifier.height(8.dp))
                        LabeledSlider("Move it", part.nudge * 1000f, -100f..100f, ::nudgeLabel, onStart = vm::markUndoPoint) {
                            vm.setAudioNudge(partIndex, it / 1000f)
                        }
                    }
                }
            }

            // Phone delay
            Panel {
                Text("Phone delay", fontWeight = FontWeight.SemiBold)
                Spacer(Modifier.height(4.dp))
                Text(
                    if (tested) "Your phone's delay was measured. Run the test again if you change headphones or speakers."
                    else "Run this test once so your takes land exactly on the beat. Turn the volume up and unplug headphones. The phone plays 8 clicks and listens to them.",
                    color = TbColors.TextDim, fontSize = 13.sp
                )
                Spacer(Modifier.height(8.dp))
                when (val l = latency) {
                    LatencyState.Running -> {
                        Text("Listening… keep quiet for a moment.", color = TbColors.Amber)
                        Spacer(Modifier.height(6.dp))
                        LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                    }
                    is LatencyState.Done -> {
                        Text(l.message, color = if (l.good) TbColors.Tiberium else TbColors.Amber, fontSize = 13.sp)
                        Spacer(Modifier.height(6.dp))
                        OutlinedButton(onClick = vm::runLatencyTest, enabled = !busy) { Text("Run the test again") }
                    }
                    LatencyState.Idle -> OutlinedButton(onClick = vm::runLatencyTest, enabled = !busy) { Text("Run the delay test") }
                }
                Spacer(Modifier.height(8.dp))
                LabeledSlider("Delay fix", offset, -200f..200f, { "${it.roundToInt()} ms" }) { vm.setMicOffset(it) }
                Text("If takes sound late, move this to the right. If they sound early, move it to the left.",
                    color = TbColors.TextDim, fontSize = 12.sp)
            }
            Spacer(Modifier.height(16.dp))
        }
    }

    if (rename) RenameDialog(part.name, onDone = { vm.renameAudioPart(partIndex, it); rename = false },
        onDismiss = { rename = false })
    if (showMix) AlertDialog(
        onDismissRequest = { showMix = false },
        title = { Text(part.name) },
        text = {
            Column {
                LabeledSlider("Volume", part.volume, 0f..1.5f, ::gainText, onStart = vm::markUndoPoint) {
                    vm.setAudioMix(partIndex, it, part.pan)
                }
                LabeledSlider("Pan", part.pan, -1f..1f, ::panLabel, onStart = vm::markUndoPoint) {
                    vm.setAudioMix(partIndex, part.volume, it)
                }
            }
        },
        confirmButton = { TextButton(onClick = { showMix = false }) { Text("Done") } }
    )
    if (confirmDelete) AlertDialog(
        onDismissRequest = { confirmDelete = false },
        title = { Text("Delete ${part.name}?") },
        text = { Text("Its recording goes too. You can get it back with Undo.") },
        confirmButton = {
            TextButton(onClick = { confirmDelete = false; onBack(); vm.removeAudioPart(partIndex) }) {
                Text("Delete", color = TbColors.Danger)
            }
        },
        dismissButton = { TextButton(onClick = { confirmDelete = false }) { Text("Cancel") } }
    )
}

private fun nudgeLabel(ms: Float): String = when {
    ms > 0.5f -> "${ms.roundToInt()} ms later"
    ms < -0.5f -> "${(-ms).roundToInt()} ms earlier"
    else -> "On time"
}

@Composable
private fun Panel(content: @Composable () -> Unit) {
    Column(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(TbColors.Surface).padding(12.dp)
    ) { content() }
}

@Composable
private fun LevelBar(level: Float) {
    val l = level.coerceIn(0f, 1f)
    Canvas(Modifier.fillMaxWidth().height(10.dp).clip(RoundedCornerShape(5.dp))) {
        drawRect(TbColors.StepOff)
        val color = when {
            l > 0.95f -> TbColors.Danger
            l > 0.6f -> TbColors.Amber
            else -> TbColors.Tiberium
        }
        // A square-root scale makes quiet sounds easier to see.
        drawRect(color, size = Size(size.width * kotlin.math.sqrt(l), size.height))
    }
}

/** Draws a take's peaks. The part between from and to (0..1) is bright; the trimmed parts are dim. */
@Composable
private fun Waveform(peaks: FloatArray, from: Float, to: Float, modifier: Modifier) {
    Canvas(modifier.clip(RoundedCornerShape(8.dp)).background(TbColors.StepOff)) {
        if (peaks.isEmpty()) return@Canvas
        val maxPeak = (peaks.maxOrNull() ?: 0f).coerceAtLeast(0.05f)
        val w = size.width / peaks.size
        val mid = size.height / 2f
        peaks.forEachIndexed { i, p ->
            val x = i * w
            val f = (i + 0.5f) / peaks.size
            val inside = f in from..to
            val h = (p / maxPeak).coerceIn(0f, 1f) * mid * 0.95f
            drawRect(
                if (inside) TbColors.Tiberium else TbColors.TiberiumDim.copy(alpha = 0.5f),
                topLeft = Offset(x, mid - h), size = Size(maxOf(1f, w * 0.8f), maxOf(1f, h * 2f))
            )
        }
        if (from > 0f) drawRect(Color.Black.copy(alpha = 0.35f), size = Size(size.width * from, size.height))
        if (to < 1f) drawRect(Color.Black.copy(alpha = 0.35f), topLeft = Offset(size.width * to, 0f),
            size = Size(size.width * (1f - to), size.height))
    }
}
