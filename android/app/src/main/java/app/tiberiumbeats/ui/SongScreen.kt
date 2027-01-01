// Tiberium Beats - the song: loops placed on a timeline, one track per part.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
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
import androidx.compose.material.icons.filled.ChevronLeft
import androidx.compose.material.icons.filled.ChevronRight
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.Piano
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Remove
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.FilterChipDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.tiberiumbeats.model.MAX_LOOPS
import app.tiberiumbeats.model.MAX_SONG_BARS
import app.tiberiumbeats.model.TrackRef
import app.tiberiumbeats.model.loopCount
import app.tiberiumbeats.model.loopLetter
import app.tiberiumbeats.model.loopName
import app.tiberiumbeats.model.track
import kotlin.math.roundToInt

private val LOOP_COLORS = listOf(
    Color(0xFF3DFF7A), Color(0xFFFFB020), Color(0xFF4CC9F0), Color(0xFFFF4D6D), Color(0xFFC77DFF),
    Color(0xFF90BE6D), Color(0xFFF15BB5), Color(0xFF00F5D4)
)

fun loopColor(i: Int): Color = LOOP_COLORS[((i % LOOP_COLORS.size) + LOOP_COLORS.size) % LOOP_COLORS.size]

private val BAR_W = 52.dp
private val ROW_H = 52.dp
private val HEAD_W = 104.dp
private val RULER_H = 24.dp

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SongScreen(vm: BeatViewModel, onBack: () -> Unit, onOpenLoop: () -> Unit) {
    val project by vm.project.collectAsState()
    val playing by vm.playing.collectAsState()
    val canUndo by vm.canUndo.collectAsState()
    val position = vm.position.collectAsState()
    var brushState by remember { mutableIntStateOf(project.currentLoop) }   // the loop that taps place
    var selected by remember { mutableStateOf<Pair<TrackRef, Int>?>(null) }  // track and start bar
    var menu by remember { mutableStateOf(false) }
    var confirmClear by remember { mutableStateOf(false) }

    DisposableEffect(Unit) {
        vm.setSongMode(true)
        onDispose { vm.setSongMode(false) }
    }

    val song = project.song
    val loops = project.loopCount
    val brush = brushState.coerceIn(0, loops - 1)
    val tracks: List<Pair<TrackRef, String>> = buildList {
        add(TrackRef.Drums to "Drums")
        project.keys.forEachIndexed { i, k -> add(TrackRef.Keys(i) to k.name) }
        project.audio.forEachIndexed { i, a -> add(TrackRef.Mic(i) to a.name) }
    }
    val shownBars = (song.bars + 8).coerceIn(16, MAX_SONG_BARS)
    val songSteps = maxOf(16, song.bars * 16)

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.background),
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back to the loop") }
                },
                title = { Text("Song") },
                actions = {
                    IconButton(onClick = vm::undo, enabled = canUndo) {
                        Icon(Icons.AutoMirrored.Filled.Undo, contentDescription = "Undo")
                    }
                    Box {
                        IconButton(onClick = { menu = true }) { Icon(Icons.Filled.MoreVert, contentDescription = "More") }
                        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                            DropdownMenuItem(text = { Text("Edit loop ${loopLetter(brush)}") },
                                onClick = { menu = false; vm.selectLoop(brush); onOpenLoop() })
                            DropdownMenuItem(text = { Text("Clear the song", color = TbColors.Danger) },
                                enabled = !song.isEmpty, onClick = { menu = false; confirmClear = true })
                        }
                    }
                }
            )
        }
    ) { pad ->
        Column(Modifier.padding(pad).fillMaxSize()) {
            // Transport and the loop to place
            Row(
                Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                FilledIconButton(
                    onClick = vm::togglePlay, modifier = Modifier.size(48.dp),
                    colors = IconButtonDefaults.filledIconButtonColors(
                        containerColor = if (playing) TbColors.Amber else TbColors.Tiberium)
                ) {
                    Icon(if (playing) Icons.Filled.Stop else Icons.Filled.PlayArrow,
                        contentDescription = if (playing) "Stop" else "Play the song")
                }
                Column(Modifier.weight(1f)) {
                    val pos = position.value
                    Text(
                        if (song.isEmpty) "No blocks yet"
                        else if (pos >= 0f) "Bar ${(pos % songSteps / 16f).toInt() + 1} of ${song.bars}"
                        else "${song.bars} ${if (song.bars == 1) "bar" else "bars"}, ${"%.0f".format(song.bars * 16 * 15f / project.tempo)} s",
                        fontSize = 14.sp, fontWeight = FontWeight.SemiBold
                    )
                    Text("${project.tempo.roundToInt()} BPM", fontSize = 12.sp, color = TbColors.TextDim)
                }
            }
            Row(
                Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = 12.dp),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text("Place:", fontSize = 13.sp, color = TbColors.TextDim)
                for (i in 0 until loops) {
                    FilterChip(
                        selected = brush == i, onClick = { brushState = i },
                        label = { Text(project.loopName(i), maxLines = 1) },
                        leadingIcon = { Box(Modifier.size(12.dp).clip(RoundedCornerShape(3.dp)).background(loopColor(i))) },
                        colors = FilterChipDefaults.filterChipColors(selectedContainerColor = loopColor(i).copy(alpha = 0.25f))
                    )
                }
                if (loops < MAX_LOOPS) TextButton(onClick = { vm.addLoop(copy = false); onOpenLoop() }) {
                    Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(4.dp))
                    Text("New loop")
                }
            }

            // The timeline
            Box(Modifier.weight(1f).fillMaxWidth()) {
                Row(Modifier.fillMaxSize().verticalScroll(rememberScrollState())) {
                    // Track names
                    Column(Modifier.width(HEAD_W)) {
                        Spacer(Modifier.height(RULER_H))
                        TrackHead("Whole loop", null, bold = true)
                        for ((t, name) in tracks) TrackHead(name, t)
                    }
                    Box(Modifier.weight(1f).horizontalScroll(rememberScrollState())) {
                        Timeline(
                            vm = vm, tracks = tracks.map { it.first }, bars = shownBars, songSteps = songSteps,
                            position = position, brush = brush, selected = selected,
                            onSelect = { selected = it }
                        )
                    }
                }
                if (song.isEmpty) {
                    Text(
                        "Pick a loop above, then tap a bar to place it. Tap the top row to place the whole loop at once.",
                        color = TbColors.TextDim, fontSize = 13.sp,
                        modifier = Modifier.align(Alignment.BottomCenter).padding(12.dp)
                            .clip(RoundedCornerShape(8.dp)).background(TbColors.Surface).padding(10.dp)
                    )
                }
            }

            // What to do with the selected block
            val sel = selected
            val clipIndex = sel?.let { (t, start) -> song.track(t).indexOfFirst { it.start == start } } ?: -1
            if (sel != null && clipIndex >= 0) {
                val (t, _) = sel
                val c = song.track(t)[clipIndex]
                Row(
                    Modifier.fillMaxWidth().background(TbColors.Surface).padding(horizontal = 8.dp, vertical = 6.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Box(Modifier.size(14.dp).clip(RoundedCornerShape(3.dp)).background(loopColor(c.loop)))
                    Spacer(Modifier.width(6.dp))
                    Text(
                        "${loopLetter(c.loop)}: bar ${c.start + 1}${if (c.bars > 1) " to ${c.end}" else ""}",
                        fontSize = 13.sp, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis
                    )
                    IconButton(onClick = {
                        vm.updateClip(t, clipIndex, c.start - 1, c.bars, keepUndo = true); selected = t to maxOf(0, c.start - 1)
                    }, enabled = c.start > 0) { Icon(Icons.Filled.ChevronLeft, contentDescription = "Move earlier") }
                    IconButton(onClick = {
                        vm.updateClip(t, clipIndex, c.start + 1, c.bars, keepUndo = true); selected = t to c.start + 1
                    }, enabled = c.end < MAX_SONG_BARS) { Icon(Icons.Filled.ChevronRight, contentDescription = "Move later") }
                    IconButton(onClick = { vm.updateClip(t, clipIndex, c.start, c.bars - 1, keepUndo = true) }, enabled = c.bars > 1) {
                        Icon(Icons.Filled.Remove, contentDescription = "Shorter")
                    }
                    IconButton(onClick = { vm.updateClip(t, clipIndex, c.start, c.bars + 1, keepUndo = true) }, enabled = c.end < MAX_SONG_BARS) {
                        Icon(Icons.Filled.Add, contentDescription = "Longer")
                    }
                    if (c.loop != brush && t !is TrackRef.Mic) TextButton(onClick = { vm.setClipLoop(t, clipIndex, brush) }) {
                        Text("Use ${loopLetter(brush)}")
                    }
                    IconButton(onClick = { vm.removeClip(t, clipIndex); selected = null }) {
                        Icon(Icons.Filled.Delete, contentDescription = "Delete this block", tint = TbColors.Danger)
                    }
                }
            }
        }
    }

    if (confirmClear) AlertDialog(
        onDismissRequest = { confirmClear = false },
        title = { Text("Clear the song?") },
        text = { Text("Every block goes. Your loops stay. You can get it back with Undo.") },
        confirmButton = {
            TextButton(onClick = { confirmClear = false; selected = null; vm.clearSong() }) { Text("Clear", color = TbColors.Danger) }
        },
        dismissButton = { TextButton(onClick = { confirmClear = false }) { Text("Cancel") } }
    )
}

@Composable
private fun TrackHead(name: String, t: TrackRef?, bold: Boolean = false) {
    Row(
        Modifier.width(HEAD_W).height(ROW_H).padding(horizontal = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        when (t) {
            is TrackRef.Keys -> Icon(Icons.Filled.Piano, contentDescription = null, tint = TbColors.TextDim, modifier = Modifier.size(16.dp))
            is TrackRef.Mic -> Icon(Icons.Filled.Mic, contentDescription = null, tint = TbColors.TextDim, modifier = Modifier.size(16.dp))
            else -> {}
        }
        if (t is TrackRef.Keys || t is TrackRef.Mic) Spacer(Modifier.width(4.dp))
        Text(name, fontSize = 13.sp, maxLines = 2, overflow = TextOverflow.Ellipsis,
            fontWeight = if (bold) FontWeight.SemiBold else FontWeight.Normal,
            color = if (bold) TbColors.Tiberium else TbColors.Text)
    }
}

@Composable
private fun Timeline(
    vm: BeatViewModel,
    tracks: List<TrackRef>,
    bars: Int,
    songSteps: Int,
    position: State<Float>,
    brush: Int,
    selected: Pair<TrackRef, Int>?,
    onSelect: (Pair<TrackRef, Int>?) -> Unit
) {
    val project by vm.project.collectAsState()
    val density = LocalDensity.current
    val width = BAR_W * bars
    val rows = tracks.size + 1   // + the "whole loop" row
    val height = RULER_H + ROW_H * rows
    Box(Modifier.width(width).height(height)) {
        // Bar numbers
        Row(Modifier.height(RULER_H)) {
            for (b in 0 until bars) {
                Text("${b + 1}", fontSize = 11.sp, color = if (b % 4 == 0) TbColors.Text else TbColors.TextDim,
                    modifier = Modifier.width(BAR_W).padding(start = 4.dp))
            }
        }
        // Grid and taps on empty space
        Canvas(
            Modifier.offset(y = RULER_H).width(width).height(ROW_H * rows)
                .pointerInput(tracks, brush, bars) {
                    detectTapGestures { o ->
                        val bar = (o.x / BAR_W.toPx()).toInt()
                        val row = (o.y / ROW_H.toPx()).toInt()
                        if (bar !in 0 until bars) return@detectTapGestures
                        if (row == 0) { vm.placeWholeLoop(bar, brush); onSelect(null) }
                        else tracks.getOrNull(row - 1)?.let { t ->
                            vm.placeClip(t, bar, brush)
                            onSelect(t to bar)
                        }
                    }
                }
        ) {
            val bw = BAR_W.toPx()
            val rh = ROW_H.toPx()
            for (r in 0 until rows) {
                drawRect(if (r == 0) TbColors.SurfaceHigh else if (r % 2 == 0) TbColors.Surface else TbColors.Background,
                    topLeft = Offset(0f, r * rh), size = androidx.compose.ui.geometry.Size(size.width, rh))
            }
            for (b in 0..bars) {
                val x = b * bw
                drawLine(if (b % 4 == 0) TbColors.StepOffAlt else TbColors.StepOff, Offset(x, 0f), Offset(x, size.height),
                    strokeWidth = if (b % 4 == 0) 2f else 1f)
            }
        }
        // Blocks
        tracks.forEachIndexed { r, t ->
            project.song.track(t).forEach { c ->
                val isSel = selected != null && selected.first == t && selected.second == c.start
                Box(
                    Modifier
                        .offset(x = BAR_W * c.start + 2.dp, y = RULER_H + ROW_H * (r + 1) + 4.dp)
                        .width(BAR_W * c.bars - 4.dp).height(ROW_H - 8.dp)
                        .clip(RoundedCornerShape(6.dp))
                        .background(loopColor(c.loop).copy(alpha = if (isSel) 0.95f else 0.6f))
                        .then(if (isSel) Modifier.border(2.dp, TbColors.Text, RoundedCornerShape(6.dp)) else Modifier)
                        .clickable { onSelect(if (isSel) null else t to c.start) }
                        .padding(horizontal = 6.dp),
                    contentAlignment = Alignment.CenterStart
                ) {
                    Text(if (t is TrackRef.Mic) "Take" else project.loopName(c.loop), fontSize = 12.sp, color = Color.Black,
                        fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Clip)
                }
            }
        }
        // Play head
        Box(
            Modifier
                .offset {
                    val p = position.value
                    val x = if (p < 0f) -100 else with(density) { (BAR_W.toPx() * ((p % songSteps) / 16f)).roundToInt() }
                    IntOffset(x, 0)
                }
                .width(2.dp).fillMaxHeight().background(TbColors.Amber)
        )
    }
}

