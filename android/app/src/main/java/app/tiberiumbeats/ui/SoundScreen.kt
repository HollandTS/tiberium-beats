// Tiberium Beats - the sound designer: an Easy page with big knobs, and a Build page with everything.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import android.content.res.Configuration
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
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
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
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
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.ModState
import app.tiberiumbeats.model.ParamDef
import app.tiberiumbeats.model.ParamKind
import app.tiberiumbeats.model.SynthInfo
import app.tiberiumbeats.model.SynthPatchState
import kotlin.math.pow
import kotlin.math.roundToInt

private val FILTER_TYPES = listOf("Low 12", "Low 24", "High 12", "High 24", "Band", "Notch", "Dirty low")
private val LFO_SHAPES = listOf("Sine", "Triangle", "Saw down", "Saw up", "Square", "Random")
private val PLAY_MODES = listOf("Chords (poly)", "One note (mono)", "Slide (legato)")
private val SYNC_DIVS = listOf("4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/4 triplet", "1/8", "1/8 triplet",
    "1/16", "1/16 triplet", "1/32")

/** Section names, for the modulation list ("Osc A Position"). */
private fun section(id: String): String = when {
    id.startsWith("a_") -> "Osc A"
    id.startsWith("b_") -> "Osc B"
    id.startsWith("sub") -> "Sub"
    id.startsWith("noise") -> "Noise"
    id.startsWith("e1_") -> "Volume env"
    id.startsWith("e2_") -> "Env 2"
    id.startsWith("e3_") -> "Env 3"
    id.startsWith("l") && id.length > 2 && id[1].isDigit() -> "LFO ${id[1]}"
    id == "fm" || id == "volume" -> ""
    else -> "Filter"
}

fun paramLabel(p: ParamDef): String {
    val s = section(p.id)
    return if (s.isEmpty() || p.name.startsWith(s)) p.name else "$s ${p.name.lowercase()}"
}

private fun choiceLabels(p: ParamDef): List<String>? = when {
    p.id.endsWith("_table") -> SynthInfo.tableNames
    p.id == "filt_type" -> FILTER_TYPES
    p.id == "sub_oct" -> listOf("1 octave down", "2 octaves down")
    p.id == "sub_shape" -> listOf("Sine", "Square")
    p.id.endsWith("_shape") -> LFO_SHAPES
    p.id == "mode" -> PLAY_MODES
    else -> null
}

private fun secs(v: Float): String = if (v < 1f) "${(v * 1000).roundToInt()} ms" else "${"%.2f".format(v)} s"

/** How a knob's value reads, in plain units. */
fun displayValue(p: ParamDef, v: Float, patch: SynthPatchState): String {
    choiceLabels(p)?.let { return it.getOrElse((v - p.min).roundToInt()) { "?" } }
    val id = p.id
    return when {
        p.kind == ParamKind.Toggle -> if (v > 0.5f) "On" else "Off"
        id == "cutoff" -> {
            val hz = 20f * 1000f.pow(v)
            if (hz < 1000f) "${hz.roundToInt()} Hz" else "${"%.1f".format(hz / 1000f)} kHz"
        }
        id.matches(Regex("e\\d_[adr]")) || id == "glide" -> secs(v)
        id == "volume" -> "${"%.1f".format(v)} dB"
        id.endsWith("_oct") -> if (v == 0f) "0" else "${if (v > 0) "+" else ""}${v.roundToInt()} oct"
        id.endsWith("_semi") -> "${if (v > 0) "+" else ""}${v.roundToInt()} st"
        id.endsWith("_fine") -> "${if (v > 0) "+" else ""}${v.roundToInt()} ct"
        id.endsWith("_pan") -> panLabel(v)
        id.endsWith("_unison") -> if (v <= 1f) "1 voice" else "${v.roundToInt()} voices"
        id == "voices" -> "${v.roundToInt()}"
        id.matches(Regex("l\\d_rate")) -> {
            val sync = patch.value("l${id[1]}_sync") > 0.5f
            if (sync) SYNC_DIVS.getOrElse((v * 10).roundToInt()) { "?" }
            else "${"%.2f".format(0.02f * 1000f.pow(v))} Hz"
        }
        p.min < 0f -> "${if (v > 0) "+" else ""}${(v * 100).roundToInt()}%"
        else -> "${(v * 100).roundToInt()}%"
    }
}

/**
 * A round knob: drag up or down to turn it, double tap to reset.
 * norm is 0..1; amount (if given) draws a modulation ring.
 */
@Composable
fun Knob(
    label: String,
    norm: Float,
    valueText: String,
    onStart: () -> Unit,
    onChange: (Float) -> Unit,
    onReset: () -> Unit,
    size: Dp = 56.dp,
    bipolar: Boolean = false
) {
    val current by rememberUpdatedState(norm)
    val change by rememberUpdatedState(onChange)
    val start by rememberUpdatedState(onStart)
    val reset by rememberUpdatedState(onReset)
    var dragValue by remember { mutableStateOf(norm) }
    Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.width(size + 22.dp)) {
        Canvas(
            Modifier.size(size)
                .pointerInput(Unit) {
                    detectVerticalDragGestures(
                        onDragStart = { dragValue = current; start() },
                        onVerticalDrag = { c, dy ->
                            c.consume()
                            // A drag of 200 dp turns the knob from one end to the other.
                            dragValue = (dragValue - dy / (200.dp.toPx())).coerceIn(0f, 1f)
                            change(dragValue)
                        }
                    )
                }
                .pointerInput(Unit) { detectTapGestures(onDoubleTap = { start(); reset() }) }
        ) {
            val stroke = 5.dp.toPx()
            val inset = stroke / 2 + 2f
            val arcSize = Size(this.size.width - inset * 2, this.size.height - inset * 2)
            val tl = Offset(inset, inset)
            drawArc(TbColors.StepOff, 135f, 270f, false, tl, arcSize, style = Stroke(stroke, cap = StrokeCap.Round))
            val from = if (bipolar) 270f else 135f
            val sweep = if (bipolar) (norm - 0.5f) * 270f else norm * 270f
            drawArc(TbColors.Tiberium, from, sweep, false, tl, arcSize, style = Stroke(stroke, cap = StrokeCap.Round))
            // Pointer line
            val ang = Math.toRadians((135.0 + norm * 270.0)).toFloat()
            val c = center
            val r = this.size.minDimension / 2 - stroke * 2.2f
            drawLine(TbColors.Text, c, Offset(c.x + r * kotlin.math.cos(ang), c.y + r * kotlin.math.sin(ang)),
                strokeWidth = 3.dp.toPx(), cap = StrokeCap.Round)
        }
        Text(label, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center)
        Text(valueText, fontSize = 11.sp, color = TbColors.TextDim, maxLines = 1, textAlign = TextAlign.Center)
    }
}

/** The right control for a knob id: a knob, a switch or a choice list. */
@Composable
fun ParamControl(vm: BeatViewModel, part: Int, patch: SynthPatchState, id: String, label: String? = null, size: Dp = 52.dp) {
    val p = SynthInfo.param(id) ?: return
    val v = patch.value(id)
    val name = label ?: p.name
    when {
        p.kind == ParamKind.Toggle -> Column(horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier.width(size + 22.dp)) {
            Switch(checked = v > 0.5f, onCheckedChange = { vm.setParam(part, id, if (it) 1f else 0f, true) })
            Text(name, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        choiceLabels(p) != null -> {
            val labels = choiceLabels(p)!!
            var open by remember { mutableStateOf(false) }
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Box {
                    FilterChip(selected = false, onClick = { open = true },
                        label = { Text(labels.getOrElse((v - p.min).roundToInt()) { "?" }, maxLines = 1) })
                    DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
                        labels.forEachIndexed { i, l ->
                            DropdownMenuItem(text = { Text(l) }, onClick = {
                                vm.setParam(part, id, p.min + i, true); open = false
                            })
                        }
                    }
                }
                Text(name, fontSize = 12.sp, color = TbColors.TextDim)
            }
        }
        else -> Knob(
            label = name,
            norm = p.toNorm(v),
            valueText = displayValue(p, v, patch),
            onStart = vm::markUndoPoint,
            onChange = { n -> vm.setParam(part, id, p.fromNorm(n)) },
            onReset = { vm.setParam(part, id, p.def) },
            size = size,
            bipolar = p.min < 0f && p.max > 0f
        )
    }
}

/** Draws one cycle of the oscillator's wavetable at its position. */
@Composable
fun WavePicture(table: Int, pos: Float, modifier: Modifier = Modifier) {
    val q = (pos * 64).roundToInt()
    val shape = remember(table, q) { SynthInfo.shape(table, q / 64f, 160) }
    Canvas(modifier.clip(RoundedCornerShape(8.dp)).background(Color(0xFF0D1410))) {
        val mid = size.height / 2
        drawLine(TbColors.StepOff, Offset(0f, mid), Offset(size.width, mid), 1f)
        val path = Path()
        shape.forEachIndexed { i, s ->
            val x = i * size.width / (shape.size - 1)
            val y = mid - s.coerceIn(-1f, 1f) * mid * 0.85f
            if (i == 0) path.moveTo(x, y) else path.lineTo(x, y)
        }
        drawPath(path, TbColors.Tiberium, style = Stroke(2.dp.toPx()))
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SoundScreen(vm: BeatViewModel, partIndex: Int, onBack: () -> Unit) {
    val project by vm.project.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val part = project.keys.getOrNull(partIndex) ?: return
    val patch = part.patch
    var tab by remember { mutableIntStateOf(0) }
    var base by remember { mutableIntStateOf(48) }
    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    DisposableEffect(partIndex) { onDispose { vm.allKeysUp(partIndex) } }

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back") }
                },
                title = { Text("Sound: ${patch.name}", maxLines = 1, overflow = TextOverflow.Ellipsis) },
                actions = {
                    IconButton(onClick = vm::undo, enabled = canUndo) {
                        Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
                    }
                }
            )
        }
    ) { pad ->
        Column(Modifier.padding(pad).fillMaxSize()) {
            SingleChoiceSegmentedButtonRow(Modifier.fillMaxWidth().padding(horizontal = 12.dp)) {
                listOf("Easy", "Build").forEachIndexed { i, t ->
                    SegmentedButton(selected = tab == i, onClick = { tab = i },
                        shape = SegmentedButtonDefaults.itemShape(i, 2)) { Text(t) }
                }
            }
            Box(Modifier.weight(1f).fillMaxWidth()) {
                if (tab == 0) EasyPage(vm, partIndex, patch) else BuildPage(vm, partIndex, patch)
            }
            // Keys to try the sound.
            Row(Modifier.fillMaxWidth().height(if (landscape) 80.dp else 110.dp).padding(4.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.width(40.dp)) {
                    TextButton(onClick = { base = (base + 12).coerceAtMost(84) }) { Text("+") }
                    Text(app.tiberiumbeats.model.noteName(base), fontSize = 11.sp)
                    TextButton(onClick = { base = (base - 12).coerceAtLeast(24) }) { Text("−") }
                }
                BoxWithConstraints(Modifier.weight(1f).fillMaxSize()) {
                    PianoKeys(base, whiteKeysFor(maxWidth.value), project.scaleKind, project.scaleRoot,
                        onDown = { p, v -> vm.previewNote(partIndex, p, true, v) },
                        onUp = { p -> vm.previewNote(partIndex, p, false) },
                        modifier = Modifier.fillMaxSize())
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun EasyPage(vm: BeatViewModel, part: Int, patch: SynthPatchState) {
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(12.dp)) {
        Text("Start from a sound", fontWeight = FontWeight.SemiBold)
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            SynthInfo.factoryNames.forEachIndexed { i, n ->
                FilterChip(selected = patch.name == n, onClick = { vm.setPartSound(part, i) }, label = { Text(n) })
            }
        }
        Spacer(Modifier.height(8.dp))
        WavePicture(patch.value("a_table").roundToInt(), patch.value("a_pos"),
            Modifier.fillMaxWidth().height(72.dp))
        Spacer(Modifier.height(8.dp))
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            ParamControl(vm, part, patch, "a_pos", "Shape", 64.dp)
            ParamControl(vm, part, patch, "cutoff", "Bright", 64.dp)
            ParamControl(vm, part, patch, "reso", "Bite", 64.dp)
            ParamControl(vm, part, patch, "drive", "Dirt", 64.dp)
            ParamControl(vm, part, patch, "a_detune", "Wide", 64.dp)
            ParamControl(vm, part, patch, "e1_a", "Fade in", 64.dp)
            ParamControl(vm, part, patch, "e1_r", "Fade out", 64.dp)
            ParamControl(vm, part, patch, "volume", "Volume", 64.dp)
            // Macros that this sound uses, named after what they move.
            for (m in 1..4) {
                val src = SynthInfo.modSources.indexOf("Macro $m")
                val targets = patch.mods.filter { it.source == src && src > 0 }
                    .mapNotNull { SynthInfo.param(it.dest)?.let(::paramLabel) }
                if (targets.isNotEmpty()) {
                    ParamControl(vm, part, patch, "macro$m", "Move: ${targets.first()}", 64.dp)
                }
            }
        }
        Spacer(Modifier.height(8.dp))
        Text("Drag a knob up or down. Double tap a knob to reset it. The Build page has every setting.",
            color = TbColors.TextDim, fontSize = 13.sp)
    }
}

@Composable
private fun Section(title: String, content: @Composable () -> Unit) {
    Column(
        Modifier.fillMaxWidth().padding(vertical = 4.dp).clip(RoundedCornerShape(12.dp))
            .background(TbColors.Surface).padding(10.dp)
    ) {
        Text(title, fontWeight = FontWeight.Bold, color = TbColors.Tiberium)
        Spacer(Modifier.height(6.dp))
        content()
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Knobs(vm: BeatViewModel, part: Int, patch: SynthPatchState, ids: List<String>) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        ids.forEach { ParamControl(vm, part, patch, it) }
    }
}

@Composable
private fun BuildPage(vm: BeatViewModel, part: Int, patch: SynthPatchState) {
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 12.dp, vertical = 6.dp)) {
        for (osc in listOf("a", "b")) {
            Section("Oscillator ${osc.uppercase()}") {
                WavePicture(patch.value("${osc}_table").roundToInt(), patch.value("${osc}_pos"),
                    Modifier.fillMaxWidth().height(56.dp))
                Spacer(Modifier.height(6.dp))
                Knobs(vm, part, patch, listOf("${osc}_on", "${osc}_table", "${osc}_pos", "${osc}_level", "${osc}_oct",
                    "${osc}_semi", "${osc}_fine", "${osc}_unison", "${osc}_detune", "${osc}_width", "${osc}_pan") +
                    if (osc == "b") listOf("fm") else emptyList())
                if (osc == "b") Text("FM from B: oscillator B bends oscillator A for metal and bell sounds, even when B is off.",
                    color = TbColors.TextDim, fontSize = 12.sp)
            }
        }
        Section("Sub and noise") { Knobs(vm, part, patch, listOf("sub_level", "sub_oct", "sub_shape", "noise_level", "noise_tone")) }
        Section("Filter") {
            Knobs(vm, part, patch, listOf("filt_on", "filt_type", "cutoff", "reso", "drive", "keytrack", "filt_env"))
            Text("Env amount uses envelope 2.", color = TbColors.TextDim, fontSize = 12.sp)
        }
        Section("Volume envelope") { Knobs(vm, part, patch, listOf("e1_a", "e1_d", "e1_s", "e1_r")) }
        Section("Envelope 2 (filter)") { Knobs(vm, part, patch, listOf("e2_a", "e2_d", "e2_s", "e2_r")) }
        Section("Envelope 3") { Knobs(vm, part, patch, listOf("e3_a", "e3_d", "e3_s", "e3_r")) }
        for (l in 1..4) {
            Section("LFO $l") { Knobs(vm, part, patch, listOf("l${l}_shape", "l${l}_rate", "l${l}_sync", "l${l}_retrig")) }
        }
        Section("Play") { Knobs(vm, part, patch, listOf("mode", "voices", "glide", "vel_amp", "volume")) }
        Section("Macros") { Knobs(vm, part, patch, listOf("macro1", "macro2", "macro3", "macro4")) }
        Section("Modulation") { ModList(vm, part, patch) }
        Spacer(Modifier.height(12.dp))
    }
}

/** Who moves what: a source (LFO, envelope, macro...) moves a knob by an amount. */
@Composable
private fun ModList(vm: BeatViewModel, part: Int, patch: SynthPatchState) {
    val mods = patch.mods.filter { it.source > 0 }
    val dests = remember { SynthInfo.params.filter { it.modulatable } }
    mods.forEachIndexed { i, m ->
        var srcOpen by remember { mutableStateOf(false) }
        var dstOpen by remember { mutableStateOf(false) }
        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
            Box {
                FilterChip(selected = false, onClick = { srcOpen = true },
                    label = { Text(SynthInfo.modSources.getOrElse(m.source) { "?" }, maxLines = 1) })
                DropdownMenu(expanded = srcOpen, onDismissRequest = { srcOpen = false }) {
                    SynthInfo.modSources.forEachIndexed { s, name ->
                        if (s > 0) DropdownMenuItem(text = { Text(name) }, onClick = {
                            vm.setMods(part, mods.toMutableList().also { it[i] = m.copy(source = s) }); srcOpen = false
                        })
                    }
                }
            }
            Text(" moves ", color = TbColors.TextDim, fontSize = 12.sp)
            Box(Modifier.weight(1f)) {
                FilterChip(selected = false, onClick = { dstOpen = true },
                    label = { Text(SynthInfo.param(m.dest)?.let(::paramLabel) ?: m.dest, maxLines = 1,
                        overflow = TextOverflow.Ellipsis) })
                DropdownMenu(expanded = dstOpen, onDismissRequest = { dstOpen = false }) {
                    dests.forEach { d ->
                        DropdownMenuItem(text = { Text(paramLabel(d)) }, onClick = {
                            vm.setMods(part, mods.toMutableList().also { it[i] = m.copy(dest = d.id) }); dstOpen = false
                        })
                    }
                }
            }
            IconButton(onClick = { vm.setMods(part, mods.toMutableList().also { it.removeAt(i) }) }) {
                Icon(Icons.Filled.Close, contentDescription = "Remove")
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Slider(value = m.amount, valueRange = -1f..1f, modifier = Modifier.weight(1f),
                onValueChange = { a -> vm.setModAmount(part, i, a) },
                onValueChangeFinished = {})
            Text("${if (m.amount > 0) "+" else ""}${(m.amount * 100).roundToInt()}%",
                fontSize = 12.sp, modifier = Modifier.width(48.dp), textAlign = TextAlign.End)
        }
    }
    if (mods.size < SynthInfo.MOD_SLOTS) {
        TextButton(onClick = { vm.setMods(part, mods + ModState(source = 3, dest = "cutoff", amount = 0.3f)) }) {
            Icon(Icons.Filled.Add, contentDescription = null)
            Spacer(Modifier.width(4.dp))
            Text("Add a movement")
        }
    }
    Text("Example: LFO 1 moves Filter cutoff makes a wobble. Macros are the Move knobs on the Easy page.",
        color = TbColors.TextDim, fontSize = 12.sp)
}
