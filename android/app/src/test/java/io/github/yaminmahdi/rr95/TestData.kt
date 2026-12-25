package io.github.yaminmahdi.rr95

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileInputStream
import java.io.InputStream
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/** Made-up content that differs from file to file and ends inside a sector. */
fun content(name: String, size: Int = 10 + name.length) =
    ByteArray(size) { (name.hashCode() + it * 31 + it / 2048).toByte() }

/** Every file rr95 asks for, and one in each folder it asks for, all with made-up content. */
fun gameFiles(prefix: String = ""): Map<String, ByteArray> =
    (GameFiles.REQUIRED_FILES + GameFiles.REQUIRED_FOLDERS.map { "$it/ONE.WAV" }).associate { "$prefix$it" to content(it) }

fun sources(files: Map<String, ByteArray>, folder: File): Map<String, ImportSource> = mapOf(
    "folder" to FolderSource(FakeFolder(files)),
    "zip" to openImportFile(File(folder, "game.zip").apply { writeBytes(zip(files)) }),
    "iso" to openImportFile(File(folder, "game.iso").apply { writeBytes(Iso(files).build()) }),
    "bin" to openImportFile(File(folder, "game.bin").apply { writeBytes(raw(Iso(files).build(), 1)) }),
)

fun openImportFile(file: File): ImportSource = openImportFile({ file.inputStream() }, { FileInputStream(file) })

/** The files below [folder] by relative path. */
fun contentOf(folder: File): Map<String, ByteArray> =
    folder.walk().filter(File::isFile).associate { it.relativeTo(folder).invariantSeparatorsPath to it.readBytes() }

fun zip(files: Map<String, ByteArray>, stored: Boolean = false): ByteArray = zip(files.toList(), stored)

fun zip(files: List<Pair<String, ByteArray>>, stored: Boolean): ByteArray {
    val bytes = ByteArrayOutputStream()
    ZipOutputStream(bytes, Charsets.ISO_8859_1).use { zip ->
        for ((name, data) in files) {
            val entry = ZipEntry(name)
            if (stored) {
                entry.method = ZipEntry.STORED
                entry.size = data.size.toLong()
                entry.crc = CRC32().apply { update(data) }.value
            }
            zip.putNextEntry(entry)
            zip.write(data)
            zip.closeEntry()
        }
    }
    return bytes.toByteArray()
}

/** A picked folder in memory; a path that ends in a slash is an empty folder. */
class FakeFolder(
    private val files: Map<String, ByteArray>,
    private val size: (ByteArray) -> Long = { it.size.toLong() },
) : PickedFolder {
    override val id = ""

    override fun list(id: String) = files.entries.filter { it.key.startsWith(id) && it.key != id }
        .groupBy { it.key.substring(id.length).substringBefore('/') }
        .map { (name, inside) ->
            val file = files[id + name]
            PickedFolder.Item(if (file == null) "$id$name/" else id + name, name, file == null, file?.let(size) ?: inside.size.toLong())
        }

    override fun open(id: String): InputStream = ByteArrayInputStream(files.getValue(id))
}

/** Builds a small ISO 9660 image. With [split], files and folders over one sector take two extents that do not touch. */
class Iso(private val files: Map<String, ByteArray>, private val split: Boolean = false) {
    private class Folder(val name: String, val parent: Folder?) {
        val folders = LinkedHashMap<String, Folder>()
        val files = LinkedHashMap<String, ByteArray>()
        var size = 0
        var extents = emptyList<Pair<Int, Int>>()
    }

    private val all = arrayListOf(Folder("", null))
    private var next = 18

    /** Where each folder starts, by path. */
    val sectors = HashMap<String, Int>()

    private fun place(size: Int): List<Pair<Int, Int>> {
        val parts = if (split && size > SECTOR) listOf(SECTOR, size - SECTOR) else listOf(size)
        return parts.map { part -> (next to part).also { next += (part + SECTOR - 1) / SECTOR + 1 } }
    }

    fun build(): ByteArray {
        for ((path, data) in files) {
            val names = path.split('/')
            val folder = names.dropLast(1).fold(all[0]) { parent, name ->
                parent.folders.getOrPut(name) { Folder(name, parent).also(all::add) }
            }
            folder.files[names.last()] = data
        }
        for (folder in all) {
            val lengths = folder.files.flatMap { file -> List(if (split && file.value.size > SECTOR) 2 else 1) { file.key } } +
                folder.folders.keys.flatMap { listOf(it, it) }
            // Room for the records and for what each sector leaves unused at its end.
            folder.size = SECTOR * (1 + lengths.sumOf { 34 + it.length } / (SECTOR - 256))
            folder.extents = place(folder.size)
            sectors[generateSequence(folder) { it.parent }.map { it.name }.toList().dropLast(1).reversed().joinToString("/")] =
                folder.extents[0].first
        }
        val places = all.map { folder -> folder.files.mapValues { place(it.value.size) } }
        val image = ByteArray(next * SECTOR)
        for ((folder, inside) in all.zip(places)) {
            val records = ArrayList<ByteArray>()
            records.add(record("\u0000", folder.extents[0], 2))
            records.add(record("\u0001", (folder.parent ?: folder).extents[0], 2))
            for ((name, extents) in inside) {
                records += records(name, extents, 0)
                var from = 0
                for ((sector, size) in extents) {
                    folder.files.getValue(name).copyInto(image, sector * SECTOR, from, from + size)
                    from += size
                }
            }
            for ((name, child) in folder.folders) records += records(name, child.extents, 2)
            write(image, folder, records)
        }
        image[16 * SECTOR] = 1
        "CD001".toByteArray().copyInto(image, 16 * SECTOR + 1)
        record("\u0000", all[0].extents[0], 2).copyInto(image, 16 * SECTOR + 156)
        image[17 * SECTOR] = -1
        "CD001".toByteArray().copyInto(image, 17 * SECTOR + 1)
        return image
    }

    private fun write(image: ByteArray, folder: Folder, records: List<ByteArray>) {
        val sectors = folder.extents.flatMap { (sector, size) -> (0 until size / SECTOR).map { sector + it } }
        var index = 0
        var at = 0
        for (record in records) {
            // A record never crosses into the next sector.
            if (at + record.size > SECTOR) {
                index++
                at = 0
            }
            record.copyInto(image, sectors[index] * SECTOR + at)
            at += record.size
        }
    }

    private fun records(name: String, extents: List<Pair<Int, Int>>, flags: Int) = extents.mapIndexed { i, extent ->
        record(name, extent, if (i < extents.lastIndex) flags or 0x80 else flags)
    }

    companion object {
        const val SECTOR = 2048

        fun record(name: String, extent: Pair<Int, Int>, flags: Int): ByteArray {
            val record = ByteArray((33 + name.length + 1) / 2 * 2)
            record[0] = record.size.toByte()
            for (i in 0..3) {
                record[2 + i] = (extent.first ushr 8 * i).toByte()
                record[9 - i] = record[2 + i]
                record[10 + i] = (extent.second ushr 8 * i).toByte()
                record[17 - i] = record[10 + i]
            }
            record[25] = flags.toByte()
            record[32] = name.length.toByte()
            name.toByteArray(Charsets.ISO_8859_1).copyInto(record, 33)
            return record
        }
    }
}

/** The same disc as raw 2352-byte sectors in [mode] 1, or 2 for mode 2 form 1. */
fun raw(iso: ByteArray, mode: Int): ByteArray {
    val offset = if (mode == 1) 16 else 24
    val image = ByteArray(iso.size / 2048 * 2352) { 0x55 }
    for (sector in 0 until iso.size / 2048) {
        val at = sector * 2352
        for (i in 0..11) image[at + i] = if (i == 0 || i == 11) 0 else -1
        image[at + 15] = mode.toByte()
        iso.copyInto(image, at + offset, sector * 2048, (sector + 1) * 2048)
    }
    return image
}
