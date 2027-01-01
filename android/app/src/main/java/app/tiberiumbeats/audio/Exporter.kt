// Tiberium Beats - exports the whole song to a WAV file in the Music folder.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.audio

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import app.tiberiumbeats.model.ProjectState
import app.tiberiumbeats.model.encodeSong
import java.io.File

enum class ExportFormat(val label: String, val sampleRate: Int, val bitDepth: Int) {
    Wav24("WAV 24-bit, 48 kHz", 48000, 24),
    Wav16("WAV 16-bit, 44.1 kHz", 44100, 16),
}

enum class LoudnessTarget(val label: String, val lufs: Float?) {
    Streaming("Streaming (-14 LUFS)", -14f),
    Loud("Loud (-9 LUFS)", -9f),
    Off("Off (no change)", null),
}

data class ExportOutcome(
    val shareFile: File,      // copy in the app's cache, for the Share button
    val savedWhere: String,   // where the user can find it
    val lufs: Float,
    val truePeakDb: Float,
    val seconds: Float
)

object Exporter {
    fun export(
        context: Context,
        project: ProjectState,
        bars: Int,
        format: ExportFormat,
        loudness: LoudnessTarget,
        progress: ExportProgress
    ): ExportOutcome? {
        val dir = File(context.cacheDir, "export").apply { mkdirs() }
        dir.listFiles()?.forEach { it.delete() }
        val base = project.name.replace(Regex("[^A-Za-z0-9 _-]"), "").trim().ifBlank { "beat" }
        val file = File(dir, "$base.wav")
        // With blocks on the song timeline, the whole song is exported; otherwise the loop, repeated.
        val res = if (!project.song.isEmpty) NativeEngine.nativeExportSong(
            project.encodeSong(), format.sampleRate, format.bitDepth,
            loudness.lufs ?: -14f, loudness.lufs != null, file.absolutePath, progress
        ) else NativeEngine.nativeExport(
            project.encode(), bars, format.sampleRate, format.bitDepth,
            loudness.lufs ?: -14f, loudness.lufs != null, file.absolutePath, progress
        ) ?: return null
        if (res == null) return null
        val where = saveToMusic(context, file)
        return ExportOutcome(file, where, res[0], res[1], res[2])
    }

    private fun saveToMusic(context: Context, file: File): String {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = ContentValues().apply {
                put(MediaStore.Audio.Media.DISPLAY_NAME, file.name)
                put(MediaStore.Audio.Media.MIME_TYPE, "audio/wav")
                put(MediaStore.Audio.Media.RELATIVE_PATH, Environment.DIRECTORY_MUSIC + "/Tiberium Beats")
                put(MediaStore.Audio.Media.IS_PENDING, 1)
            }
            val resolver = context.contentResolver
            val uri: Uri = resolver.insert(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, values)
                ?: return "the app only (could not save to Music)"
            resolver.openOutputStream(uri)?.use { out -> file.inputStream().use { it.copyTo(out) } }
            values.clear()
            values.put(MediaStore.Audio.Media.IS_PENDING, 0)
            resolver.update(uri, values, null, null)
            "Music/Tiberium Beats"
        } else {
            val target = File(context.getExternalFilesDir(Environment.DIRECTORY_MUSIC), file.name)
            file.copyTo(target, overwrite = true)
            target.absolutePath
        }
    }
}
