package io.github.yaminmahdi.rr95

/** Which picked files to copy, and where they go. */
class ImportPlan(
    /** Source path to path inside the Road Rash folder. */
    val game: Map<String, String>,
    /** Source path to path inside rr95data, for optional media the player adds to the port. */
    val extras: Map<String, String>,
    val bytes: Long,
    /** The first required file a partial Road Rash folder lacks, or null. */
    val missing: String?,
) {
    companion object {
        private const val EXTRAS = "rr95data"

        fun of(entries: List<ImportEntry>): ImportPlan {
            // Never let an archive name escape the folder it is unpacked into.
            val safe = entries.filter { entry -> entry.path.split('/').none { it.isEmpty() || it == "." || it == ".." } }
            val byLower = safe.associateBy { it.path.lowercase() }
            val marker = GameFiles.REQUIRED_FILES.first().lowercase()
            val roots = byLower.keys.filter { it == marker || it.endsWith("/$marker") }.map { it.removeSuffix(marker) }

            fun missingFrom(root: String): String? =
                GameFiles.REQUIRED_FILES.firstOrNull { root + it.lowercase() !in byLower }
                    ?: GameFiles.REQUIRED_FOLDERS.firstOrNull { folder ->
                        byLower.keys.none { it.startsWith(root + folder.lowercase() + "/") }
                    }

            val root = roots.minWithOrNull(compareBy({ missingFrom(it) != null }, { it.length }))
            val missing = root?.let(::missingFrom)

            fun under(prefix: String) = safe.filter { it.path.lowercase().startsWith(prefix) }
                .associate { it.path to it.path.substring(prefix.length) }

            val extras = byLower.keys.firstNotNullOfOrNull { path ->
                val at = "/$path".indexOf("/$EXTRAS/")
                if (at < 0) null else path.substring(0, at + EXTRAS.length + 1)
            }?.let(::under).orEmpty()
            val game = if (root == null || missing != null) emptyMap() else under(root).filterKeys { it !in extras }
            val sizes = safe.associate { it.path to it.size }
            return ImportPlan(game, extras, (game.keys + extras.keys).sumOf { sizes.getValue(it) }, missing)
        }
    }
}
