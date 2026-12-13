// Tiberium Beats - the on-screen piano keys and scale pads.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.Scale
import app.tiberiumbeats.model.noteName

private val WHITE_OFFSETS = intArrayOf(0, 2, 4, 5, 7, 9, 11)
// White key index inside an octave that has a black key on its right side.
private val HAS_BLACK = booleanArrayOf(true, true, false, true, true, true, false)

/**
 * Multi-touch: every finger plays its own note, and sliding a finger moves to the next key.
 * pitchAt returns the note under a point (or null) and a velocity 0..1.
 */
private fun Modifier.noteTouch(
    pitchAt: (Offset, IntSize) -> Pair<Int, Float>?,
    onDown: (Int, Float) -> Unit,
    onUp: (Int) -> Unit,
    pressed: MutableList<Int>
): Modifier = pointerInput(Unit) {
    awaitPointerEventScope {
        val active = HashMap<PointerId, Int>()
        try {
            while (true) {
                val ev = awaitPointerEvent()
                for (c in ev.changes) {
                    val hit = if (c.pressed) pitchAt(c.position, size) else null
                    val old = active[c.id]
                    if (old != hit?.first) {
                        if (old != null) {
                            active.remove(c.id)
                            if (old !in active.values) { onUp(old); pressed.remove(old) }
                        }
                        if (hit != null) {
                            if (hit.first !in active.values) { onDown(hit.first, hit.second); pressed.add(hit.first) }
                            active[c.id] = hit.first
                        }
                    }
                    c.consume()
                }
            }
        } finally {
            // The keys left the screen while fingers were down: let those notes go.
            active.values.toSet().forEach { onUp(it) }
            pressed.clear()
        }
    }
}

/** Number of white keys from a C to fill the width with keys about 36 dp wide. */
fun whiteKeysFor(widthDp: Float): Int = (widthDp / 36f).toInt().coerceIn(7, 29)

@Composable
fun PianoKeys(
    lowest: Int,              // a C
    whiteKeys: Int,
    scale: Scale,
    root: Int,
    onDown: (Int, Float) -> Unit,
    onUp: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    val pressed = remember { mutableStateListOf<Int>() }
    val down by rememberUpdatedState(onDown)
    val up by rememberUpdatedState(onUp)
    val low by rememberUpdatedState(lowest)
    val count by rememberUpdatedState(whiteKeys)
    val measurer = rememberTextMeasurer()
    fun whitePitch(lo: Int, w: Int) = lo + (w / 7) * 12 + WHITE_OFFSETS[w % 7]

    Canvas(modifier.noteTouch(
        pitchAt = { pos, size ->
            val n = count
            val ww = size.width / n.toFloat()
            if (pos.x < 0 || pos.x >= size.width || pos.y < 0 || pos.y >= size.height) return@noteTouch null
            val vel = (0.45f + 0.55f * pos.y / size.height).coerceIn(0.05f, 1f)
            val w = (pos.x / ww).toInt().coerceIn(0, n - 1)
            if (pos.y < size.height * 0.6f) {
                // Black keys sit over the line between two white keys.
                val local = pos.x - w * ww
                if (local > ww * 0.7f && HAS_BLACK[w % 7] && w < n - 1) return@noteTouch whitePitch(low, w) + 1 to vel
                if (local < ww * 0.3f && w > 0 && HAS_BLACK[(w - 1) % 7]) return@noteTouch whitePitch(low, w - 1) + 1 to vel
            }
            whitePitch(low, w) to vel
        },
        onDown = { p, v -> down(p, v) },
        onUp = { p -> up(p) },
        pressed = pressed
    )) {
        val n = whiteKeys
        val ww = size.width / n
        for (w in 0 until n) {
            val p = whitePitch(lowest, w)
            val inScale = scale.contains(p, root)
            val color = when {
                p in pressed -> TbColors.Tiberium
                !inScale -> Color(0xFFB9C4BC)
                else -> Color(0xFFF2F7F3)
            }
            drawRoundRect(color, Offset(w * ww + 1f, 0f), Size(ww - 2f, size.height), CornerRadius(6f, 6f))
            if (p % 12 == 0) {
                val t = measurer.measure(noteName(p), TextStyle(fontSize = 10.sp, color = Color(0xFF3A4A3F)))
                drawText(t, topLeft = Offset(w * ww + (ww - t.size.width) / 2f, size.height - t.size.height - 4f))
            }
        }
        for (w in 0 until n - 1) {
            if (!HAS_BLACK[w % 7]) continue
            val p = whitePitch(lowest, w) + 1
            val color = when {
                p in pressed -> TbColors.Tiberium
                scale.contains(p, root) -> Color(0xFF26302A)
                else -> Color(0xFF111512)
            }
            drawRoundRect(color, Offset((w + 1) * ww - ww * 0.3f, 0f), Size(ww * 0.6f, size.height * 0.6f),
                CornerRadius(5f, 5f))
        }
    }
}

/** Pads with only the notes of the scale: two rows, the top row an octave up. */
@Composable
fun ScalePads(
    lowest: Int,
    scale: Scale,
    root: Int,
    onDown: (Int, Float) -> Unit,
    onUp: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    val pressed = remember { mutableStateListOf<Int>() }
    val down by rememberUpdatedState(onDown)
    val up by rememberUpdatedState(onUp)
    val measurer = rememberTextMeasurer()
    val cols = 8
    // Notes of the scale from the root at or above lowest.
    val notes = remember(lowest, scale, root) {
        val start = lowest + ((root - lowest) % 12 + 12) % 12
        val list = ArrayList<Int>()
        var oct = 0
        while (list.size < cols * 2) {
            for (st in scale.steps) {
                if (list.size < cols * 2) list.add(start + oct * 12 + st)
            }
            oct++
        }
        // Bottom row = first 8 notes; top row = the same notes an octave up for a 7-note scale.
        val bottom = list.take(cols)
        val top = bottom.map { it + 12 }
        bottom + top
    }
    val noteList by rememberUpdatedState(notes)

    Canvas(modifier.noteTouch(
        pitchAt = { pos, size ->
            if (pos.x < 0 || pos.x >= size.width || pos.y < 0 || pos.y >= size.height) return@noteTouch null
            val c = (pos.x / (size.width / cols.toFloat())).toInt().coerceIn(0, cols - 1)
            val r = if (pos.y < size.height / 2f) 1 else 0
            val local = (pos.y % (size.height / 2f)) / (size.height / 2f)
            noteList[r * cols + c].coerceIn(0, 127) to (0.45f + 0.55f * local).coerceIn(0.05f, 1f)
        },
        onDown = { p, v -> down(p, v) },
        onUp = { p -> up(p) },
        pressed = pressed
    )) {
        val pw = size.width / cols
        val ph = size.height / 2f
        for (r in 0..1) for (c in 0 until cols) {
            val p = notes[r * cols + c]
            val isRoot = ((p - root) % 12 + 12) % 12 == 0
            val color = when {
                p in pressed -> TbColors.Tiberium
                isRoot -> TbColors.TiberiumDim
                else -> TbColors.SurfaceHigh
            }
            val top = (1 - r) * ph
            drawRoundRect(color, Offset(c * pw + 3f, top + 3f), Size(pw - 6f, ph - 6f), CornerRadius(12f, 12f))
            val t = measurer.measure(noteName(p), TextStyle(fontSize = 12.sp, color = TbColors.Text))
            drawText(t, topLeft = Offset(c * pw + (pw - t.size.width) / 2f, top + (ph - t.size.height) / 2f))
        }
    }
}
