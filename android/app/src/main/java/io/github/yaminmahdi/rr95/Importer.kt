package io.github.yaminmahdi.rr95

import java.io.File
import java.io.IOException

/** Copies the player's own Road Rash files into rr95's private storage. */
class Importer(private val files: GameFiles) {
    class Problem(message: String) : IOException(message)

    /** Returns true when Road Rash itself was imported, false when only optional rr95data media was. */
    fun run(source: ImportSource, cancelled: () -> Boolean, progress: (done: Long, total: Long) -> Unit): Boolean {
        val plan = ImportPlan.of(source.entries())
        if (plan.game.isEmpty() && plan.extras.isEmpty()) {
            throw Problem(plan.missing?.let { "This copy of Road Rash has no $it." } ?: "There is no Road Rash game in there.")
        }
        val home = files.home.apply { mkdirs() }
        if (home.usableSpace < plan.bytes + SPARE_BYTES) {
            throw Problem("Road Rash needs ${(plan.bytes + SPARE_BYTES) / MEGABYTE} MB of free space.")
        }
        // The old files stay in place until the new ones are complete.
        val staging = File(files.imported.parentFile, "roadrash.part")
        staging.deleteRecursively()
        try {
            val targets = plan.game.mapValues { File(staging, it.value) } +
                plan.extras.mapValues { File(home, "rr95data/${it.value}") }
            var done = 0L
            source.read(targets.keys) { path, content ->
                val target = targets.getValue(path)
                target.parentFile?.mkdirs()
                target.outputStream().use { output ->
                    val buffer = ByteArray(BUFFER)
                    while (true) {
                        if (cancelled()) throw Problem("Import cancelled.")
                        val count = content.read(buffer)
                        if (count < 0) break
                        output.write(buffer, 0, count)
                        done += count
                        progress(done, plan.bytes)
                    }
                }
            }
            if (plan.game.isEmpty()) return false
            GameFiles.missingFrom(staging)?.let { throw Problem("$it did not copy. Try again.") }
            files.imported.deleteRecursively()
            if (!staging.renameTo(files.imported)) throw Problem("The imported files could not be saved.")
            return true
        } finally {
            staging.deleteRecursively()
        }
    }

    private companion object {
        const val BUFFER = 1 shl 17
        const val MEGABYTE = 1L shl 20
        const val SPARE_BYTES = 64 * MEGABYTE
    }
}
