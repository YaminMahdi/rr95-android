package io.github.yaminmahdi.rr95

import java.io.File
import java.io.IOException

/** Copies the player's own Road Rash files into rr95's private storage. */
class Importer(private val files: GameFiles) {
    class Problem(message: String) : IOException(message)

    /** Returns true when Road Rash is ready to play, false when only optional rr95data media was imported. */
    fun run(source: ImportSource, cancelled: () -> Boolean, progress: (done: Long, total: Long) -> Unit): Boolean = synchronized(lock) {
        val check = { if (cancelled()) throw Problem("Import cancelled.") }
        // Left behind when the app is closed halfway, and in the way of the free space needed below.
        val staging = File(files.imported.parentFile, "roadrash.part")
        staging.deleteRecursively()
        if (files.previous.exists()) {
            if (!files.imported.exists()) {
                if (!files.previous.renameTo(files.imported)) throw Problem(NOT_SAVED)
            } else if (!files.previous.deleteRecursively()) throw Problem(NOT_SAVED)
        }
        val plan = ImportPlan.of(source.entries(check))
        check()
        plan.missing?.let { throw Problem("This copy of Road Rash has no $it.") }
        if (plan.game.isEmpty() && plan.extras.isEmpty()) throw Problem("There is no Road Rash game in there.")
        val home = files.home.apply { mkdirs() }
        if (home.usableSpace < plan.bytes + SPARE_BYTES) {
            throw Problem("Road Rash needs ${(plan.bytes + SPARE_BYTES) / MEGABYTE} MB of free space.")
        }
        // The old files stay in place until the new ones are complete.
        val game = File(staging, "game")
        val extras = File(staging, "rr95data")
        try {
            val targets = plan.game.mapValues { game to it.value } + plan.extras.mapValues { extras to it.value }
            val copied = HashMap<String, Long>()
            var done = 0L
            source.read(targets.keys) { path, content ->
                val (folder, name) = targets.getValue(path)
                val target = GameFiles.target(folder, name)
                target.parentFile?.mkdirs()
                copied[path] = target.outputStream().use { output ->
                    val start = done
                    val buffer = ByteArray(BUFFER)
                    while (true) {
                        check()
                        val count = content.read(buffer)
                        if (count < 0) break
                        output.write(buffer, 0, count)
                        done += count
                        progress(minOf(done, plan.bytes), plan.bytes)
                    }
                    done - start
                }
            }
            for ((path, target) in targets) {
                val file = GameFiles.target(target.first, target.second)
                val size = plan.sizes.getValue(path).takeIf { it > 0 } ?: copied[path]
                if (!file.isFile || file.length() != size) throw Problem("${target.second} did not copy. Try again.")
            }
            val media = extras.walk().filter(File::isFile).map { file ->
                val target = GameFiles.target(File(home, "rr95data"), file.relativeTo(extras).invariantSeparatorsPath)
                val parent = target.parentFile ?: throw Problem(NOT_SAVED)
                if (target.isDirectory || (!parent.isDirectory && !parent.mkdirs())) throw Problem(NOT_SAVED)
                file to target.canonicalFile
            }.toList()
            check()
            for ((file, target) in media) {
                // Replace in one rename on Android. Some desktop file systems require moving the old file first.
                if (file.renameTo(target)) continue
                val backup = File(staging, "previous-media")
                if (!target.isFile || !target.renameTo(backup)) throw Problem(NOT_SAVED)
                if (!file.renameTo(target)) {
                    backup.renameTo(target)
                    throw Problem(NOT_SAVED)
                }
                backup.delete()
            }
            if (plan.game.isNotEmpty()) {
                // Deleting the old copy takes a while, so move it away whole first.
                val old = files.previous
                if (files.imported.exists() && !files.imported.renameTo(old)) throw Problem(NOT_SAVED)
                if (!game.renameTo(files.imported)) {
                    old.renameTo(files.imported)
                    throw Problem(NOT_SAVED)
                }
                old.deleteRecursively()
            }
            files.find() != null
        } finally {
            staging.deleteRecursively()
        }
    }

    private companion object {
        /** One import at a time: a closed screen's import may still be stopping when the next one starts. */
        val lock = Any()
        const val NOT_SAVED = "The imported files could not be saved."
        const val BUFFER = 1 shl 17
        const val MEGABYTE = 1L shl 20
        const val SPARE_BYTES = 64 * MEGABYTE
    }
}
