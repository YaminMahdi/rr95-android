package io.github.yaminmahdi.rr95

/** Which picked files to copy, and where they go. */
class ImportPlan(
    /** Source path to path inside the Road Rash folder. */
    val game: Map<String, String>,
    /** Source path to path inside rr95data, for optional media the player adds to the port. */
    val extras: Map<String, String>,
    /** The listed size of each file to copy; 0 may also mean that nobody knows. */
    val sizes: Map<String, Long>,
    /** The first required file a partial Road Rash folder lacks, or null. */
    val missing: String?,
) {
    val bytes: Long = sizes.values.sum()

    companion object {
        private const val EXTRAS = "rr95data"

        fun of(entries: List<ImportEntry>): ImportPlan {
            // Never let an archive name escape the folder it is unpacked into.
            val safe = entries.filter { entry -> entry.path.split('/').none { it.isEmpty() || it == "." || it == ".." } }
            // Names that differ only by case are one file to the game; the last one counts, as when unpacking on Windows.
            val byLower = safe.associateBy { it.path.lowercase() }

            // Lower case can be longer than the name it came from, so count folders instead of letters.
            fun under(prefix: String) = byLower.filterKeys { it.startsWith(prefix) }.values
                .associate { file -> file.path to file.path.split('/').drop(prefix.count { it == '/' }).joinToString("/") }

            val extras = byLower.keys.firstNotNullOfOrNull { path ->
                val at = "/$path".indexOf("/$EXTRAS/")
                if (at < 0) null else path.substring(0, at + EXTRAS.length + 1)
            }?.let(::under).orEmpty()

            val rest = byLower.filterValues { it.path !in extras }.keys
            val roots = GameFiles.REQUIRED_FILES.map(String::lowercase).flatMap { file ->
                rest.filter { it == file || it.endsWith("/$file") }.map { it.removeSuffix(file) }
            }.toSet()

            fun missingFrom(root: String): List<String> =
                GameFiles.REQUIRED_FILES.filter { root + it.lowercase() !in rest } +
                    GameFiles.REQUIRED_FOLDERS.filter { folder -> rest.none { it.startsWith(root + folder.lowercase() + "/") } }

            val root = roots.minWithOrNull(compareBy({ missingFrom(it).size }, { it.length }))
            val missing = root?.let(::missingFrom)?.firstOrNull()
            val game = if (root == null || missing != null) emptyMap() else under(root) - extras.keys
            val sizes = (game.keys + extras.keys).associateWith { byLower.getValue(it.lowercase()).size }
            return ImportPlan(game, extras, sizes, missing)
        }
    }
}
