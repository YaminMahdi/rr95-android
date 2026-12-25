package io.github.yaminmahdi.rr95

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.util.Random

class DiscReaderTest {
    @get:Rule
    val folder = TemporaryFolder()

    private fun image(bytes: ByteArray): File = File(folder.root, "disc.iso").apply { writeBytes(bytes) }

    /** Lists and reads the whole disc the way the importer does. */
    private fun read(file: File): Map<String, ByteArray> {
        val source = DiscSource { FileInputStream(file) }
        val found = LinkedHashMap<String, ByteArray>()
        source.read(source.entries {}.map { it.path }.toSet()) { path, content -> found[path] = content.readBytes() }
        return found
    }

    private fun read(bytes: ByteArray) = read(image(bytes))

    private fun assertSame(expected: Map<String, ByteArray>, actual: Map<String, ByteArray>) {
        assertEquals(expected.keys.sorted(), actual.keys.sorted())
        for ((path, data) in expected) assertArrayEquals(path, data, actual[path])
    }

    private val nested = mapOf(
        "TOP.TXT" to content("top"), "A/ONE.BIN" to content("one", 5000), "A/B/TWO.BIN" to content("two", 2048),
        "A/B/C/THREE.BIN" to content("three", 1), "A/B/C/EMPTY.BIN" to ByteArray(0),
    )

    @Test
    fun readsNestedFolders() = assertSame(nested, read(Iso(nested).build()))

    @Test
    fun readsRawSectors() {
        for (mode in 1..2) assertSame(nested, read(raw(Iso(nested).build(), mode)))
    }

    @Test
    fun dropsVersionsAndKeepsCase() {
        val data = content("x")
        val names = listOf("TEXT/ENU.DLL;1", "text/lower.dll;1", "Data/Mixed.Rsc", "README.;1", "NOTES;12")
        assertEquals(
            listOf("Data/Mixed.Rsc", "NOTES", "README", "TEXT/ENU.DLL", "text/lower.dll"),
            read(Iso(names.associateWith { data }).build()).keys.sorted(),
        )
    }

    @Test
    fun readsFoldersOfSeveralSectors() {
        val files = (1..300).associate { "MANY/FILE$it.DAT" to content("file$it") }
        assertSame(files, read(Iso(files).build()))
    }

    @Test
    fun joinsExtents() {
        val files = (1..300).associate { "MANY/FILE$it.DAT" to content("file$it") } +
            ("BIG.DAT" to content("big", 9000)) + ("LAST.DAT" to content("last"))
        assertSame(files, read(Iso(files, split = true).build()))
    }

    @Test
    fun namesWhatIsNotADisc() {
        for (bytes in listOf(ByteArray(0), ByteArray(4), ByteArray(100_000), ByteArray(100_000).also(Random(1)::nextBytes))) {
            val problem = assertThrows(IOException::class.java) { read(bytes) }
            assertEquals("This is not a ZIP file or a CD image", problem.message)
        }
    }

    @Test(timeout = 60_000)
    fun reportsImagesCutShort() {
        val whole = Iso(nested).build()
        // The last two sectors belong to no file, and what follows the data of a raw sector is not needed.
        val last = whole.size / 2048 - 3
        for (bytes in listOf(whole, raw(whole, 1))) {
            val sector = bytes.size / (whole.size / 2048)
            for (size in 17 * sector until last * sector + 2048 step 1111) {
                assertThrows("cut at $size", IOException::class.java) { read(bytes.copyOf(size)) }
            }
        }
    }

    @Test(timeout = 60_000)
    fun survivesDamagedFolders() {
        val iso = Iso(nested)
        val whole = iso.build()
        for (seed in 1L..400L) {
            val random = Random(seed)
            val bytes = whole.copyOf()
            for (sector in iso.sectors.values + 16) {
                repeat(1 + random.nextInt(40)) { bytes[sector * 2048 + 6 + random.nextInt(300)] = random.nextInt().toByte() }
            }
            try {
                read(bytes)
            } catch (_: IOException) {
                // A damaged image may fail, but only like this.
            }
        }
    }

    @Test
    fun ignoresARecordCutOffByItsSector() {
        val iso = Iso(nested)
        val bytes = iso.build()
        val at = iso.sectors.getValue("A/B/C") * 2048
        // Blank records up to one that fills the last 33 bytes, too short for the name it claims.
        bytes.fill(0, at, at + 2048)
        var next = 0
        while (next < 2048 - 33) {
            val length = if (2048 - 33 - next >= 200) 100 else 2048 - 33 - next
            bytes[at + next] = length.toByte()
            next += length
        }
        bytes[at + 2048 - 33] = 33
        bytes[at + 2048 - 1] = 1
        assertTrue("TOP.TXT" in read(bytes))
    }

    @Test(timeout = 20_000)
    fun stopsAtFoldersThatHoldThemselves() {
        val iso = Iso(nested)
        val bytes = iso.build()
        val c = iso.sectors.getValue("A/B/C") * 2048
        bytes.fill(0, c + 68, c + 2048)
        Iso.record("LOOP", iso.sectors.getValue("") to 2048, 2).copyInto(bytes, c + 68)
        Iso.record("SELF", iso.sectors.getValue("A/B/C") to 2048, 2).copyInto(bytes, c + 68 + 38)
        assertEquals(setOf("TOP.TXT", "A/ONE.BIN", "A/B/TWO.BIN"), read(bytes).keys)
    }

    /** A disc of [sectors] sectors that holds [records] in each one from the root folder in sector 18 on. */
    private fun flood(sectors: Int, rootSize: Int, records: (sector: Int) -> List<ByteArray>): File {
        val start = Iso(emptyMap()).build().copyOf(18 * 2048)
        Iso.record("\u0000", 18 to rootSize, 2).copyInto(start, 16 * 2048 + 156)
        val file = image(start)
        FileOutputStream(file, true).buffered(1 shl 20).use { disc ->
            for (sector in 18 until sectors) {
                val data = ByteArray(2048)
                records(sector).fold(0) { at, record -> at + record.size.also { record.copyInto(data, at) } }
                disc.write(data)
            }
        }
        return file
    }

    @Test(timeout = 20_000)
    fun givesUpOnFoldersThatOverlap() {
        // A thousand folders that each run on to the end of the disc.
        val sectors = 30_000
        val file = flood(sectors, 2048) { at ->
            if (at < 1000) List(40) { Iso.record("D$it", at + 1 + it to (sectors - at - 1 - it) * 2048, 2) } else emptyList()
        }
        assertThrows(IOException::class.java) { read(file) }
    }

    @Test(timeout = 20_000)
    fun givesUpOnEndlessFiles() {
        val sectors = 12_000
        val file = flood(sectors, (sectors - 18) * 2048) { List(50) { Iso.record("F$it", 18 to 1, 0) } }
        assertThrows(IOException::class.java) { read(file) }
    }

    @Test(timeout = 20_000)
    fun stopsAtEndlessDepth() {
        val name = "D".repeat(200)
        val file = flood(12_000, 2048) { at -> listOf(Iso.record(name, (at + 1).coerceAtMost(11_999) to 2048, 2)) }
        assertTrue(read(file).isEmpty())
    }
}
