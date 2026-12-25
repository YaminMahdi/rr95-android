package io.github.yaminmahdi.rr95

import java.io.IOException
import java.io.InputStream
import java.io.SequenceInputStream
import java.nio.ByteBuffer
import java.nio.channels.FileChannel
import java.util.Collections

/** Reads the files of an ISO 9660 disc image. */
class DiscReader(private val channel: FileChannel) {
    class Extent(val sector: Long, val size: Long)

    /** A file or folder, in one piece as a rule. */
    class DiscFile(val path: String, val extents: List<Extent>) {
        val size: Long get() = extents.sumOf { it.size }
    }

    private class Layout(val stride: Int, val offset: Int)

    // Plain sectors, then raw ones: mode 1 data follows a 16-byte header and mode 2 form 1 a 24-byte one.
    private val layout = listOf(Layout(SECTOR, 0), Layout(RAW_SECTOR, 16), Layout(RAW_SECTOR, 24)).firstOrNull {
        val id = ByteArray(5)
        readFully(VOLUME_SECTOR * it.stride + it.offset + 1, id, 0, id.size) && String(id, Charsets.US_ASCII) == "CD001"
    } ?: throw IOException("This is not a ZIP file or a CD image")

    private fun readFully(position: Long, into: ByteArray, offset: Int, count: Int): Boolean {
        val buffer = ByteBuffer.wrap(into, offset, count)
        while (buffer.hasRemaining()) {
            if (channel.read(buffer, position + buffer.position() - offset) < 0) return false
        }
        return true
    }

    private fun readSector(sector: Long, into: ByteArray) {
        if (!readFully(sector * layout.stride + layout.offset, into, 0, SECTOR)) throw IOException("The CD image is cut short")
    }

    private fun ByteArray.int32(at: Int): Long =
        (0..3).fold(0L) { value, i -> value or ((this[at + i].toLong() and 0xff) shl (8 * i)) }

    private fun ByteArray.extent(record: Int) = Extent(int32(record + 2), int32(record + 10))

    fun files(check: () -> Unit): List<DiscFile> {
        val volume = ByteArray(SECTOR)
        readSector(VOLUME_SECTOR, volume)
        val found = ArrayList<DiscFile>()
        val seen = HashSet<Long>()
        val pending = ArrayDeque(listOf(DiscFile("", listOf(volume.extent(ROOT_RECORD)))))
        val data = ByteArray(SECTOR)
        while (pending.isNotEmpty()) {
            val folder = pending.removeFirst()
            // The pieces so far of a file whose next record holds another one.
            var pieces = ArrayList<Extent>()
            for (sector in folder.extents.asSequence().flatMap { it.sector until it.sector + (it.size + SECTOR - 1) / SECTOR }) {
                // A damaged image can hold folders that lead back to each other or never end.
                if (!seen.add(sector)) break
                if (seen.size + found.size + pending.size > MAX_ITEMS) {
                    throw IOException("The CD image is damaged or holds too many files")
                }
                check()
                readSector(sector, data)
                var at = 0
                while (at < SECTOR) {
                    val length = data[at].toInt() and 0xff
                    if (length <= NAME || at + length > SECTOR) break
                    val nameLength = data[at + NAME - 1].toInt() and 0xff
                    // Records named 0 and 1 are the folder itself and its parent.
                    val special = nameLength == 1 && data[at + NAME] in 0..1
                    if (!special && NAME + nameLength <= length) {
                        val name = String(data, at + NAME, nameLength, Charsets.ISO_8859_1).substringBefore(';').trimEnd('.')
                        val path = if (folder.path.isEmpty()) name else "${folder.path}/$name"
                        val flags = data[at + 25].toInt()
                        pieces.add(data.extent(at))
                        if (flags and FLAG_MORE == 0) {
                            val item = DiscFile(path, pieces)
                            pieces = ArrayList()
                            if (flags and FLAG_FOLDER == 0) {
                                found.add(item)
                            } else if (path.count { it == '/' } < MAX_DEPTH) {
                                pending.add(item)
                            }
                        }
                    }
                    at += length
                }
            }
        }
        return found
    }

    fun open(file: DiscFile): InputStream = SequenceInputStream(Collections.enumeration(file.extents.map(::open)))

    private fun open(extent: Extent): InputStream = object : InputStream() {
        private val data = ByteArray(SECTOR)
        private var position = 0L

        override fun read(): Int {
            val one = ByteArray(1)
            return if (read(one, 0, 1) < 0) -1 else one[0].toInt() and 0xff
        }

        override fun read(into: ByteArray, offset: Int, length: Int): Int {
            if (length == 0) return 0
            if (position >= extent.size) return -1
            val within = (position % SECTOR).toInt()
            if (within == 0) readSector(extent.sector + position / SECTOR, data)
            val count = minOf(length.toLong(), (SECTOR - within).toLong(), extent.size - position).toInt()
            data.copyInto(into, offset, within, within + count)
            position += count
            return count
        }
    }

    private companion object {
        const val SECTOR = 2048
        const val RAW_SECTOR = 2352
        const val VOLUME_SECTOR = 16L
        const val ROOT_RECORD = 156
        const val NAME = 33
        const val FLAG_FOLDER = 2
        const val FLAG_MORE = 0x80
        const val MAX_DEPTH = 8
        const val MAX_ITEMS = 50_000
    }
}
