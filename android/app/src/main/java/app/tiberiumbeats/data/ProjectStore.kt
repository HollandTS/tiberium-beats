// Tiberium Beats - saves projects as folders: project.json + audio/.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.data

import android.content.Context
import android.net.Uri
import app.tiberiumbeats.model.ProjectState
import kotlinx.serialization.json.Json
import java.io.File
import java.util.UUID

data class ProjectInfo(val id: String, val name: String, val modified: Long)

class ProjectStore(private val context: Context) {
    private val json = Json { ignoreUnknownKeys = true; prettyPrint = true; encodeDefaults = true }
    private val root = File(context.filesDir, "projects").apply { mkdirs() }
    private val prefs = context.getSharedPreferences("tiberium", Context.MODE_PRIVATE)

    var currentId: String?
        get() = prefs.getString("current", null)
        set(v) { prefs.edit().putString("current", v).apply() }

    fun folder(id: String) = File(root, id)
    fun audioFolder(id: String) = File(folder(id), "audio").apply { mkdirs() }

    fun newId(): String = UUID.randomUUID().toString().take(8)

    fun list(): List<ProjectInfo> = root.listFiles()?.mapNotNull { dir ->
        val f = File(dir, "project.json")
        if (!f.exists()) return@mapNotNull null
        val name = runCatching { json.decodeFromString<ProjectState>(f.readText()).name }.getOrDefault(dir.name)
        ProjectInfo(dir.name, name, f.lastModified())
    }?.sortedByDescending { it.modified } ?: emptyList()

    fun load(id: String): ProjectState? = runCatching {
        json.decodeFromString<ProjectState>(File(folder(id), "project.json").readText())
    }.getOrNull()

    fun save(id: String, state: ProjectState) {
        val dir = folder(id).apply { mkdirs() }
        val tmp = File(dir, "project.json.tmp")
        tmp.writeText(json.encodeToString(ProjectState.serializer(), state))
        // Write to a temp file first so a crash never leaves a half-written project.
        tmp.renameTo(File(dir, "project.json"))
    }

    fun delete(id: String) {
        folder(id).deleteRecursively()
    }

    /** Copies a picked sound file into the project so the project keeps working. */
    fun importAudio(id: String, uri: Uri, displayName: String): File {
        val safe = displayName.replace(Regex("[^A-Za-z0-9._ -]"), "_").take(60).ifBlank { "sample" }
        var target = File(audioFolder(id), safe)
        var n = 2
        while (target.exists()) {
            target = File(audioFolder(id), "${safe.substringBeforeLast('.')}-$n.${safe.substringAfterLast('.', "wav")}")
            n++
        }
        context.contentResolver.openInputStream(uri).use { input ->
            requireNotNull(input) { "Could not open the file" }
            target.outputStream().use { input.copyTo(it) }
        }
        return target
    }
}
