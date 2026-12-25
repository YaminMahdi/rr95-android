package com.mlab.road.rash

import android.content.Context
import java.io.InputStream
import java.util.zip.ZipInputStream

/** Road Rash files packed from assets/data into the APK, when the build had them. */
object BundledGame {
    private const val ASSET = "roadrash.zip"
    private val ROOTS = setOf("AUDIO", "DATA", "IMAGES", "TEXT")

    /** True when this APK carries the game files. An APK built without assets/data has an empty archive. */
    fun available(context: Context): Boolean = runCatching {
        context.assets.open(ASSET).use { zip -> hasGame(zip) }
    }.getOrDefault(false)

    /** True when [zip] holds a file inside one of the game's folders. */
    internal fun hasGame(zip: InputStream): Boolean = ZipInputStream(zip).use { archive ->
        generateSequence { archive.nextEntry }.any { entry ->
            val slash = entry.name.indexOf('/')
            if (entry.isDirectory || slash <= 0 || slash == entry.name.lastIndex) {
                false
            } else {
                val root = entry.name.substring(0, slash)
                ROOTS.any { it.equals(root, ignoreCase = true) }
            }
        }
    }

    /** Copies the bundled files into private storage through the same checks as a player's import. */
    fun import(
        context: Context,
        files: GameFiles,
        cancelled: () -> Boolean,
        progress: (done: Long, total: Long) -> Unit,
    ): Boolean = Importer(files).run(ZipSource { context.assets.open(ASSET) }, cancelled, progress)
}
