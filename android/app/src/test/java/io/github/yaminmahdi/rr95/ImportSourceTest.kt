package io.github.yaminmahdi.rr95

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException
import java.util.Random

class ImportSourceTest {
    @get:Rule
    val folder = TemporaryFolder()

    private fun file(bytes: ByteArray): File = File(folder.root, "picked").apply { writeBytes(bytes) }

    private fun paths(source: ImportSource) = source.entries {}.map { it.path }

    @Test
    fun readsTheSameFromEveryKind() {
        val files = gameFiles("Rash/") + ("Rash/BIG.BIN" to content("big", 70_000))
        for ((kind, source) in sources(files, folder.root)) {
            assertEquals(kind, files.mapValues { it.value.size.toLong() }, source.entries {}.associate { it.path to it.size })
            val wanted = files.keys - "Rash/TEXT/ENU.DLL"
            val read = HashMap<String, ByteArray>()
            source.read(wanted) { path, content -> read[path] = content.readBytes() }
            assertEquals(kind, wanted, read.keys)
            for (path in wanted) assertArrayEquals("$kind $path", files[path], read[path])
        }
    }

    @Test
    fun namesAFileOfAnotherKind() {
        for (bytes in listOf(ByteArray(0), ByteArray(1), "FILE \"rash.bin\" BINARY".toByteArray())) {
            val problem = assertThrows(IOException::class.java) { paths(openImportFile(file(bytes))) }
            assertEquals("This is not a ZIP file or a CD image", problem.message)
        }
    }

    @Test
    fun readsStoredZips() {
        val files = gameFiles()
        assertEquals(files.keys, paths(openImportFile(file(zip(files, stored = true)))).toSet())
    }

    @Test
    fun turnsBackslashesAndSkipsFolders() {
        val files = mapOf("Rash\\DATA\\A.RSC" to content("a"), "Rash\\TEXT\\" to ByteArray(0), "Rash/" to ByteArray(0))
        assertEquals(listOf("Rash/DATA/A.RSC"), paths(openImportFile(file(zip(files)))).filterNot { it.endsWith("/") })
    }

    @Test
    fun readsNamesInAnyEncoding() {
        // "Course é/A" as Windows writes it, then in UTF-8 without the flag that says so, as macOS writes it.
        val windows = "Course \u00e9/A"
        val mac = String("Course \u00e9/B".toByteArray(), Charsets.ISO_8859_1)
        val source = openImportFile(file(zip(mapOf(windows to content("a"), mac to content("b")))))
        assertEquals(listOf(windows, "Course \u00e9/B"), paths(source))
    }

    @Test
    fun reportsAZipCutShort() {
        val bytes = zip(mapOf("A.BIN" to ByteArray(50_000).also(Random(1)::nextBytes)))
        for (size in listOf(60, 1000, 49_000)) {
            val problem = assertThrows(IOException::class.java) { paths(openImportFile(file(bytes.copyOf(size)))) }
            assertEquals("The ZIP file is cut short", problem.message)
        }
    }

    @Test(timeout = 60_000)
    fun survivesDamagedZips() {
        val whole = zip(gameFiles())
        for (seed in 1L..300L) {
            val random = Random(seed)
            val bytes = whole.copyOf()
            repeat(1 + random.nextInt(20)) { bytes[4 + random.nextInt(bytes.size - 4)] = random.nextInt().toByte() }
            try {
                paths(openImportFile(file(bytes)))
            } catch (_: IOException) {
                // A damaged ZIP may fail, but only like this.
            }
        }
    }

    @Test
    fun stopsListingWhenCancelled() {
        class Stop : IOException()
        for ((kind, source) in sources(gameFiles(), folder.root)) {
            var checks = 0
            assertThrows(kind, Stop::class.java) { source.entries { if (++checks == 3) throw Stop() } }
            assertEquals(kind, 3, checks)
        }
    }

    @Test
    fun refusesAFolderWithTooManyFiles() {
        val source = FolderSource(object : PickedFolder {
            override val id = "x"
            override fun list(id: String) = List(1000) { PickedFolder.Item(id + it, "$it", it == 0, 1) }
            override fun open(id: String) = throw IOException()
        })
        assertTrue(source.entries {}.size < 20_000)
        val wide = FolderSource(object : PickedFolder {
            override val id = "x"
            override fun list(id: String) = List(1000) { PickedFolder.Item(id + it, "$it", it < 500, 1) }
            override fun open(id: String) = throw IOException()
        })
        assertThrows(IOException::class.java) { wide.entries {} }
    }
}
