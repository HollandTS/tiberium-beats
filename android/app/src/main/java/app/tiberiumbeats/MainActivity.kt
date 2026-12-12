// Tiberium Beats - main activity.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import app.tiberiumbeats.ui.BeatViewModel
import app.tiberiumbeats.ui.SequencerScreen
import app.tiberiumbeats.ui.TiberiumTheme

class MainActivity : ComponentActivity() {
    private val vm: BeatViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            TiberiumTheme {
                SequencerScreen(vm)
            }
        }
    }

    override fun onStart() {
        super.onStart()
        vm.onAppVisible()
    }

    override fun onStop() {
        vm.onAppHidden()
        super.onStop()
    }
}
