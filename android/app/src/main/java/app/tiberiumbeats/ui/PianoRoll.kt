// Tiberium Beats - the piano roll: tap to add a note, drag to move, drag the end to make it longer.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.waitForUpOrCancellation
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.max
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.KeysPartState
import app.tiberiumbeats.model.NoteState
import app.tiberiumbeats.model.Scale
import app.tiberiumbeats.model.isBlackKey
import app.tiberiumbeats.model.noteName
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.roundToInt

const val ROLL_TOP = 108     // C8
const val ROLL_BOTTOM = 21   // A0
const val ROLL_ROWS = ROLL_TOP - ROLL_BOTTOM + 1

@Composable
fun PianoRoll(
    part: KeysPartState,
    partIndex: Int,
    scale: Scale,
    root: Int,
    snap: Float,                 // grid in 1/16 steps
    position: State<Float>,      // play position in steps, -1 when stopped
    vm: BeatViewModel,
    onNoteLongPress: (Int) -> Unit,
    modifier: Modifier = Modifier,
    rowHeight: Dp = 20.dp
) {
    val len = part.lengthSteps
    val notesNow by rememberUpdatedState(part.notes)
    val snapNow by rememberUpdatedState(snap)
    val longPress by rememberUpdatedState(onNoteLongPress)
    var lastLen by remember { mutableFloatStateOf(1f) }
    LaunchedEffect(snap) { lastLen = snap }
    val scope = rememberCoroutineScope()
    val density = LocalDensity.current
    val keyW = 44.dp

    BoxWithConstraints(modifier) {
        val stepW = max((maxWidth - keyW) / len, 20.dp)
        val vScroll = rememberScrollState()
        val hScroll = rememberScrollState()
        var centered by remember(partIndex) { mutableStateOf(false) }
        // Start with the notes (or middle C) in view.
        LaunchedEffect(partIndex, vScroll.maxValue) {
            if (!centered && vScroll.maxValue > 0) {
                val center = if (part.notes.isEmpty()) 60 else part.notes.map { it.p }.average().roundToInt()
                val rowPx = with(density) { rowHeight.toPx() }
                val y = (ROLL_TOP - center) * rowPx - constraints.maxHeight / 2f
                vScroll.scrollTo(y.roundToInt().coerceIn(0, vScroll.maxValue))
                centered = true
            }
        }
        Row(Modifier.fillMaxSize().verticalScroll(vScroll)) {
            // Piano keys on the left: tap to hear a note.
            Column(Modifier.width(keyW)) {
                for (pitch in ROLL_TOP downTo ROLL_BOTTOM) {
                    val black = isBlackKey(pitch)
                    Box(
                        Modifier.fillMaxWidth().height(rowHeight)
                            .background(if (black) Color(0xFF151A16) else Color(0xFFD9E3DC))
                            .pointerInput(partIndex, pitch) {
                                awaitEachGesture {
                                    awaitFirstDown()
                                    vm.previewNote(partIndex, pitch, true)
                                    waitForUpOrCancellation()
                                    vm.previewNote(partIndex, pitch, false)
                                }
                            },
                        contentAlignment = Alignment.CenterEnd
                    ) {
                        if (pitch % 12 == 0) {
                            Text(noteName(pitch), fontSize = 10.sp, color = Color(0xFF26302A),
                                modifier = Modifier.padding(end = 4.dp))
                        }
                    }
                }
            }
            Box(Modifier.weight(1f).horizontalScroll(hScroll)) {
                Canvas(
                    Modifier.size(stepW * len, rowHeight * ROLL_ROWS)
                        .pointerInput(partIndex, stepW, rowHeight, len) {
                            val stepPx = stepW.toPx()
                            val rowPx = rowHeight.toPx()
                            awaitEachGesture {
                                val down = awaitFirstDown(requireUnconsumed = false)
                                val notes = notesNow
                                val t = down.position.x / stepPx
                                val pitch = ROLL_TOP - (down.position.y / rowPx).toInt()
                                val hit = notes.indexOfLast { it.p == pitch && t >= it.s && t < it.s + it.l }
                                if (hit < 0) {
                                    // Empty space: a tap adds a note, a swipe scrolls.
                                    val up = waitForUpOrCancellation()
                                    if (up != null && pitch in ROLL_BOTTOM..ROLL_TOP) {
                                        val g = snapNow
                                        val s = (floor(t / g) * g).coerceIn(0f, len - g)
                                        vm.addNote(partIndex, NoteState(s, lastLen.coerceAtMost(len - s), pitch, 0.8f))
                                        vm.previewNote(partIndex, pitch, true)
                                        scope.launch { delay(200); vm.previewNote(partIndex, pitch, false) }
                                    }
                                    return@awaitEachGesture
                                }
                                down.consume()
                                val orig = notes[hit]
                                val edge = minOf(24.dp.toPx(), orig.l * stepPx * 0.45f)
                                val resize = down.position.x > (orig.s + orig.l) * stepPx - edge
                                var sounding = orig.p
                                vm.previewNote(partIndex, sounding, true, orig.v)
                                val result: String? = withTimeoutOrNull(viewConfiguration.longPressTimeoutMillis) {
                                    while (true) {
                                        val ev = awaitPointerEvent()
                                        val c = ev.changes.firstOrNull { it.id == down.id } ?: return@withTimeoutOrNull "cancel"
                                        if (!c.pressed) return@withTimeoutOrNull "tap"
                                        val d = c.position - down.position
                                        if (abs(d.x) > viewConfiguration.touchSlop || abs(d.y) > viewConfiguration.touchSlop) {
                                            return@withTimeoutOrNull "drag"
                                        }
                                        c.consume()
                                    }
                                    @Suppress("UNREACHABLE_CODE") null
                                }
                                when (result) {
                                    null -> {
                                        // Held still: change how loud this note is.
                                        longPress(hit)
                                        while (true) {
                                            val ev = awaitPointerEvent()
                                            val c = ev.changes.firstOrNull { it.id == down.id } ?: break
                                            c.consume()
                                            if (!c.pressed) break
                                        }
                                    }
                                    "tap" -> vm.removeNote(partIndex, hit)
                                    "drag" -> {
                                        vm.markUndoPoint()
                                        while (true) {
                                            val ev = awaitPointerEvent()
                                            val c = ev.changes.firstOrNull { it.id == down.id } ?: break
                                            if (!c.pressed) break
                                            c.consume()
                                            val d = c.position - down.position
                                            val g = snapNow
                                            val moved = if (resize) {
                                                val l = (kotlin.math.round((orig.s + orig.l + d.x / stepPx) / g) * g - orig.s)
                                                    .coerceIn(g.coerceAtMost(orig.l), len - orig.s)
                                                lastLen = l
                                                orig.copy(l = l)
                                            } else {
                                                val s = (kotlin.math.round((orig.s + d.x / stepPx) / g) * g)
                                                    .coerceIn(0f, len - orig.l.coerceAtMost(len.toFloat()))
                                                val p = (orig.p - (d.y / rowPx).roundToInt()).coerceIn(ROLL_BOTTOM, ROLL_TOP)
                                                orig.copy(s = s, p = p)
                                            }
                                            if (moved.p != sounding) {
                                                vm.previewNote(partIndex, sounding, false)
                                                sounding = moved.p
                                                vm.previewNote(partIndex, sounding, true, orig.v)
                                            }
                                            vm.updateNote(partIndex, hit, moved)
                                        }
                                    }
                                    else -> Unit
                                }
                                vm.previewNote(partIndex, sounding, false)
                            }
                        }
                ) {
                    val stepPx = stepW.toPx()
                    val rowPx = rowHeight.toPx()
                    // Rows: notes of the scale are lighter, the root note is tinted.
                    for (r in 0 until ROLL_ROWS) {
                        val pitch = ROLL_TOP - r
                        val inScale = scale.contains(pitch, root)
                        val isRoot = ((pitch - root) % 12 + 12) % 12 == 0
                        val c = when {
                            isRoot -> Color(0xFF1C3324)
                            inScale -> Color(0xFF1C241F)
                            else -> Color(0xFF111613)
                        }
                        drawRect(c, Offset(0f, r * rowPx), Size(size.width, rowPx - 1f))
                    }
                    for (s in 0..len) {
                        val x = s * stepPx
                        val (col, w) = when {
                            s % 16 == 0 -> Color(0xFF6E8A76) to 2f
                            s % 4 == 0 -> Color(0xFF3B4A40) to 1.5f
                            else -> Color(0xFF242E27) to 1f
                        }
                        drawLine(col, Offset(x, 0f), Offset(x, size.height), w)
                    }
                    for (n in part.notes) {
                        val x = n.s * stepPx
                        val y = (ROLL_TOP - n.p) * rowPx
                        val w = (n.l * stepPx).coerceAtLeast(4f)
                        val body = lerpColor(TbColors.TiberiumDim, TbColors.Tiberium, n.v)
                        drawRoundRect(body, Offset(x + 1f, y + 1f), Size(w - 2f, rowPx - 3f), CornerRadius(4f, 4f))
                        // The grab line at the end, for making the note longer.
                        if (w > 14f) drawLine(Color(0x99000000), Offset(x + w - 6f, y + 4f), Offset(x + w - 6f, y + rowPx - 6f), 2f)
                    }
                    val pos = position.value
                    if (pos >= 0f) {
                        val x = (pos % len) * stepPx
                        drawLine(TbColors.Amber, Offset(x, 0f), Offset(x, size.height), 2.5f)
                    }
                }
            }
        }
    }
}
