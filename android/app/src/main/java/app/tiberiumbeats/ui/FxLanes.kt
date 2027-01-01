// Tiberium Beats - FX lanes under the drums: paint steps where an effect happens.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.AutoAwesome
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.AssistChip
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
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
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.Fill
import app.tiberiumbeats.model.FxLaneState
import app.tiberiumbeats.model.FxParam
import app.tiberiumbeats.model.FxPresets
import app.tiberiumbeats.model.FxType
import app.tiberiumbeats.model.MAX_FX_LANES
import app.tiberiumbeats.model.ProjectState
import kotlin.math.roundToInt

/** The FX lanes of the loop on screen, with buttons to add lanes or a ready-made FX pattern. */
@Composable
fun FxSection(
    vm: BeatViewModel,
    project: ProjectState,
    visible: Int,
    offset: Int,
    playStep: Int,
    rowHeight: Dp,
    padWidth: Dp
) {
    var sheet by remember { mutableStateOf<Int?>(null) }
    var strength by remember { mutableStateOf<Pair<Int, Int>?>(null) }
    var addDialog by remember { mutableStateOf(false) }
    var patternDialog by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth()) {
        Row(
            Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 2.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Text("FX lanes", fontWeight = FontWeight.SemiBold, fontSize = 13.sp, color = TbColors.TextDim,
                modifier = Modifier.weight(1f).padding(start = 4.dp))
            if (project.fxLanes.size < MAX_FX_LANES) AssistChip(onClick = { addDialog = true }, label = { Text("Add FX") },
                leadingIcon = { Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(18.dp)) })
            AssistChip(onClick = { patternDialog = true }, label = { Text("FX patterns") },
                leadingIcon = { Icon(Icons.Filled.AutoAwesome, contentDescription = null, modifier = Modifier.size(18.dp)) })
        }
        if (project.fxLanes.isEmpty()) {
            Text("Add an effect, then tap steps where it happens: stutter, tape stop, reverse and more.",
                color = TbColors.TextDim, fontSize = 12.sp, modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp))
        }
        project.fxLanes.forEachIndexed { i, lane ->
            FxLaneLine(
                lane = lane, visible = visible, offset = offset, playStep = playStep,
                rowHeight = (rowHeight * 0.8f).coerceAtLeast(32.dp), padWidth = padWidth,
                onOpen = { sheet = i },
                onToggle = { s -> vm.toggleFxStep(i, s) },
                onPaint = { s, on -> vm.paintFxStep(i, s, on) },
                onPaintStart = vm::markUndoPoint,
                onHold = { s -> strength = i to s }
            )
        }
    }

    sheet?.let { i ->
        val lane = project.fxLanes.getOrNull(i)
        if (lane == null) sheet = null
        else FxLaneDialog(vm, i, lane, project.fxLanes.size, onDismiss = { sheet = null })
    }
    strength?.let { (i, s) ->
        val lane = project.fxLanes.getOrNull(i)
        if (lane == null) strength = null
        else AlertDialog(
            onDismissRequest = { strength = null },
            title = { Text("${lane.preset}: step ${s + 1}") },
            text = {
                Column {
                    Text("How strong the effect is on this step.", fontSize = 13.sp, color = TbColors.TextDim)
                    listOf(1f to "Full", 0.8f to "Strong", 0.5f to "Half", 0f to "Off").forEach { (v, label) ->
                        TextButton(onClick = { vm.setFxStep(i, s, v); strength = null }, modifier = Modifier.fillMaxWidth()) {
                            Text(if (lane.step(s) == v) "✓ $label" else label, modifier = Modifier.weight(1f))
                        }
                    }
                }
            },
            confirmButton = { TextButton(onClick = { strength = null }) { Text("Cancel") } }
        )
    }
    if (addDialog) AddFxDialog(
        onPick = { name -> addDialog = false; val i = vm.addFxLane(name); if (i >= 0) sheet = null },
        onDismiss = { addDialog = false }
    )
    if (patternDialog) AlertDialog(
        onDismissRequest = { patternDialog = false },
        title = { Text("FX patterns") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                Text("A ready-made set of lanes for the whole beat. It takes the place of the lanes this loop has now; Undo brings them back.",
                    fontSize = 13.sp, color = TbColors.TextDim)
                Spacer(Modifier.height(4.dp))
                FxPresets.patterns.forEach { (name, lanes) ->
                    TextButton(onClick = { patternDialog = false; vm.useFxPattern(name) }, modifier = Modifier.fillMaxWidth()) {
                        Column(Modifier.weight(1f)) {
                            Text(name)
                            Text(lanes.joinToString(", ") { it.first }, fontSize = 11.sp, color = TbColors.TextDim,
                                maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = { patternDialog = false }) { Text("Cancel") } }
    )
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun FxLaneLine(
    lane: FxLaneState,
    visible: Int,
    offset: Int,
    playStep: Int,
    rowHeight: Dp,
    padWidth: Dp,
    onOpen: () -> Unit,
    onToggle: (Int) -> Unit,
    onPaint: (Int, Boolean) -> Unit,
    onPaintStart: () -> Unit,
    onHold: (Int) -> Unit
) {
    val color = Color(lane.fxType.color)
    val current by rememberUpdatedState(lane)
    Row(
        Modifier.fillMaxWidth().height(rowHeight).padding(horizontal = 6.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Row(
            Modifier.width(padWidth).fillMaxHeight().clip(RoundedCornerShape(8.dp)).background(TbColors.SurfaceHigh)
                .combinedClickable(onClick = onOpen, onLongClick = onOpen),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(Modifier.width(5.dp).fillMaxHeight().background(if (lane.enabled) color else TbColors.TextDim))
            Text(lane.preset, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, maxLines = 2, overflow = TextOverflow.Ellipsis,
                color = if (lane.enabled) TbColors.Text else TbColors.TextDim, modifier = Modifier.padding(start = 6.dp, end = 4.dp))
        }
        Spacer(Modifier.width(6.dp))
        Row(
            Modifier.weight(1f).fillMaxHeight().pointerInput(visible, offset) {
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
                        null -> onHold(first)
                        "tap" -> onToggle(first)
                        "drag" -> {
                            val on = current.step(first) <= 0f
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
                val v = lane.step(s)
                val base = if ((s / 4) % 2 == 0) TbColors.StepOff else TbColors.StepOffAlt
                val fill = if (v > 0f) color.copy(alpha = (0.35f + 0.65f * v) * if (lane.enabled) 1f else 0.4f) else base
                Box(
                    Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(4.dp)).background(fill)
                        .then(if (s == playStep) Modifier.border(2.dp, Color.White, RoundedCornerShape(4.dp)) else Modifier)
                )
            }
        }
    }
}

@Composable
private fun AddFxDialog(onPick: (String) -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Add an effect") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                FxType.entries.forEach { t ->
                    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = 8.dp)) {
                        Box(Modifier.size(10.dp).clip(RoundedCornerShape(2.dp)).background(Color(t.color)))
                        Spacer(Modifier.width(6.dp))
                        Text(t.label, fontWeight = FontWeight.SemiBold, fontSize = 13.sp, color = TbColors.TextDim)
                    }
                    FxPresets.all.filter { it.type == t }.forEach { p ->
                        TextButton(onClick = { onPick(p.name) }, modifier = Modifier.fillMaxWidth()) {
                            Text(p.name, modifier = Modifier.weight(1f))
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun FxLaneDialog(vm: BeatViewModel, index: Int, lane: FxLaneState, laneCount: Int, onDismiss: () -> Unit) {
    var presetMenu by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(14.dp).clip(RoundedCornerShape(3.dp)).background(Color(lane.fxType.color)))
                Spacer(Modifier.width(8.dp))
                Text(lane.preset, modifier = Modifier.weight(1f))
                Switch(checked = lane.enabled, onCheckedChange = { vm.toggleFxLane(index) })
            }
        },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                Box {
                    FilterChip(selected = false, onClick = { presetMenu = true },
                        label = { Text("Effect: ${lane.preset}") },
                        trailingIcon = { Icon(Icons.Filled.KeyboardArrowDown, contentDescription = null) })
                    DropdownMenu(expanded = presetMenu, onDismissRequest = { presetMenu = false }) {
                        FxPresets.all.forEach { p ->
                            DropdownMenuItem(
                                text = { Text(if (p.name == lane.preset) "✓ ${p.name}" else p.name) },
                                leadingIcon = { Box(Modifier.size(10.dp).clip(RoundedCornerShape(2.dp)).background(Color(p.type.color))) },
                                onClick = { presetMenu = false; vm.setFxPreset(index, p.name) }
                            )
                        }
                    }
                }
                Spacer(Modifier.height(6.dp))
                lane.fxType.params.forEachIndexed { pi, def ->
                    FxParamControl(def, lane.params.getOrElse(pi) { 0f },
                        onStart = vm::markUndoPoint, onChange = { vm.setFxParam(index, pi, it) })
                }
                Spacer(Modifier.height(6.dp))
                HorizontalDivider()
                Text("Quick fill", fontSize = 13.sp, color = TbColors.TextDim, modifier = Modifier.padding(top = 6.dp))
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf(Fill.Every1, Fill.Every2, Fill.Every4, Fill.Offbeats, Fill.Invert, Fill.Clear).forEach { f ->
                        AssistChip(onClick = { vm.fillFxLane(index, f) }, label = { Text(f.label) })
                    }
                    AssistChip(onClick = { vm.fillFxLaneLastBeat(index) }, label = { Text("Last beat of each bar") })
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Order", fontSize = 13.sp, color = TbColors.TextDim, modifier = Modifier.weight(1f))
                    IconButton(onClick = { vm.moveFxLane(index, -1); onDismiss() }, enabled = index > 0) {
                        Icon(Icons.Filled.KeyboardArrowUp, contentDescription = "Move up")
                    }
                    IconButton(onClick = { vm.moveFxLane(index, 1); onDismiss() }, enabled = index < laneCount - 1) {
                        Icon(Icons.Filled.KeyboardArrowDown, contentDescription = "Move down")
                    }
                }
                TextButton(onClick = { confirmDelete = true }) { Text("Delete this lane", color = TbColors.Danger) }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Done") } }
    )
    if (confirmDelete) AlertDialog(
        onDismissRequest = { confirmDelete = false },
        title = { Text("Delete ${lane.preset}?") },
        text = { Text("You can get it back with Undo.") },
        confirmButton = { TextButton(onClick = { confirmDelete = false; onDismiss(); vm.removeFxLane(index) }) { Text("Delete", color = TbColors.Danger) } },
        dismissButton = { TextButton(onClick = { confirmDelete = false }) { Text("Cancel") } }
    )
}

@Composable
internal fun FxParamControl(def: FxParam, value: Float, onStart: () -> Unit, onChange: (Float) -> Unit) {
    val options = def.options
    if (options != null) {
        var menu by remember { mutableStateOf(false) }
        val cur = options.minByOrNull { kotlin.math.abs(it.first - value) }?.second ?: ""
        Row(Modifier.fillMaxWidth().padding(vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(def.label, fontSize = 14.sp, modifier = Modifier.weight(1f))
            Box {
                FilterChip(selected = false, onClick = { menu = true }, label = { Text(cur) },
                    trailingIcon = { Icon(Icons.Filled.KeyboardArrowDown, contentDescription = null) })
                DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                    options.forEach { (v, label) ->
                        DropdownMenuItem(text = { Text(if (label == cur) "✓ $label" else label) },
                            onClick = { menu = false; onStart(); onChange(v) })
                    }
                }
            }
        }
    } else {
        LabeledSlider(def.label, value, def.min..def.max, { v ->
            if (def.whole) "${v.roundToInt()}${def.unit}"
            else if (def.unit.isEmpty() && def.min >= 0f && def.max <= 2f) "${(v * 100).roundToInt()}%"
            else "${"%.1f".format(v)}${def.unit}"
        }, onStart = onStart) { onChange(if (def.whole) it.roundToInt().toFloat() else it) }
    }
}
