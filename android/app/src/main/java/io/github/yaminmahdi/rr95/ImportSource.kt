package io.github.yaminmahdi.rr95

import android.content.ContentResolver
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import java.io.EOFException
import java.io.FileInputStream
import java.io.FilterInputStream
import java.io.IOException
import java.io.InputStream
import java.util.zip.ZipInputStream

/** One file to import. [path] uses forward slashes and starts at the root of what the player picked. */
class ImportEntry(val path: String, val size: Long)

/** Something the player picked that holds Road Rash: a folder, a ZIP file or a CD image. */
interface ImportSource {
    /** Lists every file. [check] is called often and throws once the player has cancelled. */
    fun entries(check: () -> Unit): List<ImportEntry>

    /** Calls [use] with the content of each entry in [wanted], in whatever order is cheapest to read. */
    fun read(wanted: Set<String>, use: (path: String, content: InputStream) -> Unit)
}

fun openImportFile(resolver: ContentResolver, uri: Uri): ImportSource = openImportFile(
    { resolver.open(uri) },
    {
        val file = resolver.openFileDescriptor(uri, "r") ?: throw IOException("The file could not be opened")
        ParcelFileDescriptor.AutoCloseInputStream(file)
    },
)

/** A ZIP file is read from start to end through [stream], a CD image at any position through [disc]. */
fun openImportFile(stream: () -> InputStream, disc: () -> FileInputStream): ImportSource {
    val start = ByteArray(4)
    stream().use { input ->
        var count = 0
        while (count < start.size) {
            val got = input.read(start, count, start.size - count)
            if (got < 0) break
            count += got
        }
    }
    val zip = start[0] == 'P'.code.toByte() && start[1] == 'K'.code.toByte()
    return if (zip) ZipSource(stream) else DiscSource(disc)
}

private fun ContentResolver.open(uri: Uri): InputStream =
    openInputStream(uri) ?: throw IOException("The file could not be opened")

/** A folder the player picked. Android names each folder and file in it by a document id. */
interface PickedFolder {
    class Item(val id: String, val name: String, val isFolder: Boolean, val size: Long)

    val id: String
    fun list(id: String): List<Item>
    fun open(id: String): InputStream
}

private class DocumentTree(private val resolver: ContentResolver, private val tree: Uri) : PickedFolder {
    override val id: String get() = DocumentsContract.getTreeDocumentId(tree)

    override fun list(id: String): List<PickedFolder.Item> {
        val found = ArrayList<PickedFolder.Item>()
        val columns = arrayOf(
            Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE,
        )
        resolver.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), columns, null, null, null)?.use { rows ->
            while (rows.moveToNext()) {
                val name = rows.getString(1) ?: continue
                val isFolder = rows.getString(2) == Document.MIME_TYPE_DIR
                found.add(PickedFolder.Item(rows.getString(0), name, isFolder, rows.getLong(3)))
            }
        }
        return found
    }

    override fun open(id: String): InputStream = resolver.open(DocumentsContract.buildDocumentUriUsingTree(tree, id))
}

class FolderSource(private val picked: PickedFolder) : ImportSource {
    constructor(resolver: ContentResolver, tree: Uri) : this(DocumentTree(resolver, tree))

    private val documents = HashMap<String, String>()

    override fun entries(check: () -> Unit): List<ImportEntry> {
        val found = ArrayList<ImportEntry>()
        val pending = ArrayDeque(listOf("" to picked.id))
        while (pending.isNotEmpty()) {
            check()
            val (folder, id) = pending.removeFirst()
            for (item in picked.list(id)) {
                val path = if (folder.isEmpty()) item.name else "$folder/${item.name}"
                if (item.isFolder) {
                    // Deep enough for a drive or a Downloads folder with the game a few levels in.
                    if (path.count { it == '/' } < MAX_DEPTH) pending.add(path to item.id)
                } else {
                    documents[path] = item.id
                    found.add(ImportEntry(path, item.size))
                }
            }
            if (found.size > MAX_FILES) throw IOException("That folder holds too many files. Pick the Road Rash folder itself.")
        }
        return found
    }

    override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) {
        for (path in wanted) picked.open(documents.getValue(path)).use { use(path, it) }
    }

    private companion object {
        const val MAX_DEPTH = 8
        const val MAX_FILES = 20_000
    }
}

class ZipSource(private val open: () -> InputStream) : ImportSource {
    private inline fun walk(visit: (String, ZipInputStream) -> Unit) {
        try {
            // Latin-1 accepts any name, where UTF-8 would give up on a ZIP file with one foreign letter from Windows.
            ZipInputStream(open().buffered(BUFFER), Charsets.ISO_8859_1).use { zip ->
                while (true) {
                    val entry = zip.nextEntry ?: break
                    if (!entry.isDirectory) visit(readable(entry.name).replace('\\', '/').trimStart('/'), zip)
                }
            }
        } catch (_: EOFException) {
            throw IOException("The ZIP file is cut short")
        }
    }

    /** macOS writes names in UTF-8 without saying so. */
    private fun readable(name: String): String {
        if (name.any { it > '\u00ff' }) return name
        val text = String(name.toByteArray(Charsets.ISO_8859_1))
        return if ('\ufffd' in text) name else text
    }

    override fun entries(check: () -> Unit): List<ImportEntry> {
        val found = ArrayList<ImportEntry>()
        val scratch = ByteArray(BUFFER)
        walk { name, zip ->
            // The sizes sit after the data in streamed archives, so count what actually unpacks.
            var size = 0L
            while (true) {
                check()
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
class DiscSource(private val open: () -> FileInputStream) : ImportSource {
    private val files = HashMap<String, DiscReader.DiscFile>()

    private fun <T> withDisc(use: (DiscReader) -> T): T = open().use { use(DiscReader(it.channel)) }

    override fun entries(check: () -> Unit): List<ImportEntry> = withDisc { disc ->
        disc.files(check).map { file ->
            files[file.path] = file
            ImportEntry(file.path, file.size)
        }
    }

    override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = withDisc { disc ->
        for (file in wanted.map(files::getValue).sortedBy { it.extents.first().sector }) {
            disc.open(file).use { use(file.path, it) }
        }
    }
}
