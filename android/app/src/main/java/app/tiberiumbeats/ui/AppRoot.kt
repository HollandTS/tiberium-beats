// Tiberium Beats - which screen is showing: the loop (drums), a keyboard part, or its sound.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.activity.compose.BackHandler
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue

sealed interface Screen {
    data object Loop : Screen
    data class Keys(val part: Int) : Screen
    data class Sound(val part: Int) : Screen
    data class Mic(val part: Int) : Screen
    data object Song : Screen
    data object Mixer : Screen
    data class TrackFx(val track: app.tiberiumbeats.model.MixTrack) : Screen
}

@Composable
fun AppRoot(vm: BeatViewModel) {
    var screen by remember { mutableStateOf<Screen>(Screen.Loop) }
    val project by vm.project.collectAsState()
    val part = when (val s = screen) {
        is Screen.Keys -> s.part
        is Screen.Sound -> s.part
        else -> -1
    }
    val micPart = (screen as? Screen.Mic)?.part ?: -1
    // A part that was deleted (or undone away): go back to the loop.
    val fxTrack = (screen as? Screen.TrackFx)?.track
    LaunchedEffect(part, project.keys.size, micPart, project.audio.size, fxTrack) {
        when (fxTrack) {
            is app.tiberiumbeats.model.MixTrack.Keys -> if (fxTrack.part >= project.keys.size) screen = Screen.Mixer
            is app.tiberiumbeats.model.MixTrack.Mic -> if (fxTrack.part >= project.audio.size) screen = Screen.Mixer
            else -> {}
        }
        if (part >= 0 && part >= project.keys.size) screen = Screen.Loop
        if (micPart >= 0 && micPart >= project.audio.size) screen = Screen.Loop
    }
    BackHandler(enabled = screen != Screen.Loop) {
        screen = when (val s = screen) {
            is Screen.Sound -> Screen.Keys(s.part)
            is Screen.TrackFx -> Screen.Mixer
            else -> Screen.Loop
        }
    }
    when (val s = screen) {
        Screen.Loop -> SequencerScreen(vm, onOpenPart = { screen = Screen.Keys(it) }, onOpenMic = { screen = Screen.Mic(it) },
            onOpenSong = { screen = Screen.Song }, onOpenMixer = { screen = Screen.Mixer })
        Screen.Mixer -> MixerScreen(vm, onBack = { screen = Screen.Loop }, onOpenTrack = { screen = Screen.TrackFx(it) })
        is Screen.TrackFx -> TrackFxScreen(vm, s.track, onBack = { screen = Screen.Mixer })
        Screen.Song -> SongScreen(vm, onBack = { screen = Screen.Loop }, onOpenLoop = { screen = Screen.Loop })
        is Screen.Mic -> MicScreen(vm, s.part, onBack = { screen = Screen.Loop })
        is Screen.Keys -> KeysScreen(vm, s.part, onBack = { screen = Screen.Loop }, onSound = { screen = Screen.Sound(s.part) })
        is Screen.Sound -> SoundScreen(vm, s.part, onBack = { screen = Screen.Keys(s.part) })
    }
}
