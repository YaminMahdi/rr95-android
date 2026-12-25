package io.github.yaminmahdi.rr95

import android.content.ContentResolver
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import java.io.FileInputStream
import java.io.FilterInputStream
import java.io.IOException
import java.io.InputStream
import java.util.zip.ZipInputStream

/** One file to import. [path] uses forward slashes and starts at the root of what the player picked. */
class ImportEntry(val path: String, val size: Long)

/** Something the player picked that holds Road Rash: a folder, a ZIP file or a CD image. */
interface ImportSource {
    fun entries(): List<ImportEntry>

    /** Calls [use] with the content of each entry in [wanted], in whatever order is cheapest to read. */
    fun read(wanted: Set<String>, use: (path: String, content: InputStream) -> Unit)
}

fun openImportFile(resolver: ContentResolver, uri: Uri): ImportSource {
    val start = ByteArray(4)
    resolver.open(uri).use { input ->
        var count = 0
        while (count < start.size) {
            val got = input.read(start, count, start.size - count)
            if (got < 0) break
            count += got
        }
    }
    val zip = start[0] == 'P'.code.toByte() && start[1] == 'K'.code.toByte()
    return if (zip) ZipSource(resolver, uri) else DiscSource(resolver, uri)
}

private fun ContentResolver.open(uri: Uri): InputStream =
    openInputStream(uri) ?: throw IOException("The file could not be opened")

class FolderSource(private val resolver: ContentResolver, private val tree: Uri) : ImportSource {
    private val documents = HashMap<String, String>()

    override fun entries(): List<ImportEntry> {
        val found = ArrayList<ImportEntry>()
        val pending = ArrayDeque(listOf("" to DocumentsContract.getTreeDocumentId(tree)))
        while (pending.isNotEmpty()) {
            val (folder, id) = pending.removeFirst()
            val children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id)
            val columns = arrayOf(
                Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE,
            )
            resolver.query(children, columns, null, null, null)?.use { rows ->
                while (rows.moveToNext()) {
                    val name = rows.getString(1) ?: continue
                    val path = if (folder.isEmpty()) name else "$folder/$name"
                    if (rows.getString(2) == Document.MIME_TYPE_DIR) {
                        // Deep enough for a drive or a Downloads folder with the game a few levels in.
                        if (path.count { it == '/' } < MAX_DEPTH) pending.add(path to rows.getString(0))
                    } else {
                        documents[path] = rows.getString(0)
                        found.add(ImportEntry(path, rows.getLong(3)))
                    }
                }
            }
            if (found.size > MAX_FILES) throw IOException("That folder holds too many files. Pick the Road Rash folder itself.")
        }
        return found
    }

    override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) {
        for (path in wanted) {
            val document = DocumentsContract.buildDocumentUriUsingTree(tree, documents.getValue(path))
            resolver.open(document).use { use(path, it) }
        }
    }

    private companion object {
        const val MAX_DEPTH = 8
        const val MAX_FILES = 20_000
    }
}

class ZipSource(private val resolver: ContentResolver, private val uri: Uri) : ImportSource {
    private inline fun walk(visit: (String, ZipInputStream) -> Unit) {
        ZipInputStream(resolver.open(uri).buffered(BUFFER)).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
                if (!entry.isDirectory) visit(entry.name.replace('\\', '/').trimStart('/'), zip)
            }
        }
    }

    override fun entries(): List<ImportEntry> {
        val found = ArrayList<ImportEntry>()
        val scratch = ByteArray(BUFFER)
        walk { name, zip ->
            // The sizes sit after the data in streamed archives, so count what actually unpacks.
            var size = 0L
            while (true) {
                val count = zip.read(scratch)
                if (count < 0) break
                size += count
            }
            found.add(ImportEntry(name, size))
        }
        return found
    }

    override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = walk { name, zip ->
        if (name in wanted) {
            use(name, object : FilterInputStream(zip) {
                override fun close() = Unit
            })
        }
    }

    private companion object {
        const val BUFFER = 1 shl 16
    }
}

/** An ISO 9660 image of the 1996 CD, with plain 2048-byte sectors (.iso) or raw 2352-byte ones (.bin). */
class DiscSource(private val resolver: ContentResolver, private val uri: Uri) : ImportSource {
    private class Extent(val sector: Long, val size: Long)

    private val extents = HashMap<String, Extent>()

    private fun <T> withDisc(use: (DiscReader) -> T): T {
        val descriptor = resolver.openFileDescriptor(uri, "r") ?: throw IOException("The file could not be opened")
        return descriptor.use { FileInputStream(it.fileDescriptor).use { stream -> use(DiscReader(stream.channel)) } }
    }

    override fun entries(): List<ImportEntry> = withDisc { disc ->
        disc.files().map { file ->
            extents[file.path] = Extent(file.sector, file.size)
            ImportEntry(file.path, file.size)
        }
    }

    override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = withDisc { disc ->
        for (path in wanted.sortedBy { extents.getValue(it).sector }) {
            val extent = extents.getValue(path)
            disc.open(extent.sector, extent.size).use { use(path, it) }
        }
    }
}
