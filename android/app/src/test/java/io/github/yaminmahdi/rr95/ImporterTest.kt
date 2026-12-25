package io.github.yaminmahdi.rr95

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.util.concurrent.CountDownLatch
import kotlin.concurrent.thread

class ImporterTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val own by lazy { folder.newFolder("own") }
    private val files by lazy { GameFiles(own) { null } }
    private val media by lazy { File(files.home, "rr95data") }

    private fun run(source: ImportSource, cancelled: () -> Boolean = { false }) =
        Importer(files).run(source, cancelled) { _, _ -> }

    private fun run(content: Map<String, ByteArray>) = run(FolderSource(FakeFolder(content)))

    private fun assertSame(expected: Map<String, ByteArray>, target: File) {
        val actual = contentOf(target)
        assertEquals(expected.keys.sorted(), actual.keys.sorted())
        for ((path, data) in expected) assertArrayEquals(path, data, actual[path])
    }

    /** Nothing may be left beside rr95's own folder and the finished import. */
    private fun assertTidy() = assertEquals(emptyList<String>(), own.list()!!.toList() - "rr95" - "roadrash")

    /** Reports [size] bytes for each file, and calls [reading] before each block that is read. */
    private class Watched(
        private val inner: ImportSource,
        private val size: Long? = null,
        private val reading: () -> Unit = {},
    ) : ImportSource {
        override fun entries(check: () -> Unit) = inner.entries(check).map { ImportEntry(it.path, size ?: it.size) }

        override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = inner.read(wanted) { path, content ->
            use(path, object : InputStream() {
                override fun read() = throw IOException()

                override fun read(into: ByteArray, offset: Int, length: Int): Int {
                    reading()
                    return content.read(into, offset, minOf(length, 8))
                }
            })
        }
    }

    @Test
    fun importsFromEveryKind() {
        for (prefix in listOf("", "Games/Road Rash/")) {
            val picked = gameFiles(prefix) + (prefix + "rr95data/NAMES.TXT" to content("names"))
            for ((kind, source) in sources(picked, folder.root)) {
                assertTrue(kind, run(source))
                assertSame(gameFiles(), files.imported)
                assertSame(mapOf("NAMES.TXT" to content("names")), media)
                assertEquals(files.imported, files.find())
                assertTidy()
            }
        }
    }

    @Test
    fun replacesTheWholeOldCopy() {
        run(gameFiles() + ("OLD.TXT" to content("old")))
        run(gameFiles())
        assertSame(gameFiles(), files.imported)
        assertTidy()
    }

    @Test
    fun findsThePreviousCopyAfterAnInterruptedSwap() {
        run(gameFiles())
        assertTrue(files.imported.renameTo(files.previous))
        assertEquals(files.previous, files.find())
        assertThrows(Importer.Problem::class.java) { run(emptyMap()) }
        assertSame(gameFiles(), files.imported)
        assertTidy()
    }

    @Test
    fun refusesToReplaceAMediaFolderWithAFile() {
        val previous = File(media, "UI").apply { mkdirs() }
        assertThrows(Importer.Problem::class.java) { run(mapOf("rr95data/UI" to content("file"))) }
        assertTrue(previous.isDirectory)
        assertTidy()
    }

    @Test
    fun staysInsideItsFolder() {
        val bad = listOf(
            "../evil", "../../evil", "DATA/../../../evil", "/evil", "..\\..\\evil", "DATA\\..\\..\\..\\evil",
            "rr95data/../../evil", "rr95data\\..\\..\\evil",
        )
        val archive = File(folder.root, "bad.zip").apply { writeBytes(zip(gameFiles() + bad.associateWith { content("evil") })) }
        assertTrue(run(openImportFile(archive)))
        // Only the absolute name is left, and it lands inside.
        assertSame(gameFiles() + ("evil" to content("evil")), files.imported)
        assertEquals(setOf("own", "bad.zip"), folder.root.list()!!.toSet())
        assertFalse(media.exists())
        assertTidy()
    }

    @Test
    fun namesTheMissingFile() {
        for (path in GameFiles.REQUIRED_FILES + GameFiles.REQUIRED_FOLDERS) {
            for (extra in listOf(emptyMap(), mapOf("rr95data/NAMES.TXT" to content("names")))) {
                val picked = gameFiles().filterKeys { !it.startsWith(path) } + extra
                val problem = assertThrows(Importer.Problem::class.java) { run(picked) }
                assertEquals("This copy of Road Rash has no $path.", problem.message)
                assertNull(files.find())
            }
        }
        assertFalse(media.exists())
        assertTidy()
    }

    @Test
    fun saysWhenThereIsNoGame() {
        val problem = assertThrows(Importer.Problem::class.java) { run(mapOf("a/b.txt" to content("b"))) }
        assertEquals("There is no Road Rash game in there.", problem.message)
    }

    @Test
    fun joinsFoldersThatDifferByCase() {
        val names = gameFiles().keys
        run(names.withIndex().associate { (i, name) -> (if (i % 2 == 0) name else name.lowercase()) to content(name) })
        assertEquals(names.map { it.lowercase() }.sorted(), contentOf(files.imported).keys.map { it.lowercase() }.sorted())
        assertEquals(files.imported, files.find())
        assertEquals(4, files.imported.list()!!.size)
    }

    @Test
    fun takesOneOfTwoNamesThatDifferByCase() {
        val double = gameFiles().toList() + ("data/global.rsc" to content("second")) + ("DATA/PALETTE.RAW" to content("second"))
        val archive = File(folder.root, "double.zip").apply { writeBytes(zipWithTwins(double)) }
        run(openImportFile(archive))
        assertEquals(gameFiles().size, contentOf(files.imported).size)
        val data = contentOf(files.imported).mapKeys { it.key.lowercase() }
        assertArrayEquals(content("second"), data["data/global.rsc"])
        assertArrayEquals(content("second"), data["data/palette.raw"])
    }

    /** Java will not write a name twice, so the twin gets its name afterwards. */
    private fun zipWithTwins(entries: List<Pair<String, ByteArray>>): ByteArray {
        val seen = HashSet<String>()
        val renamed = entries.map { (name, data) -> (if (seen.add(name)) name else name.dropLast(1) + "~") to data }
        val twin = renamed.first { it.first.endsWith("~") }.first
        val text = String(zip(renamed, stored = false), Charsets.ISO_8859_1)
        val name = entries.first { it.first.startsWith(twin.dropLast(1)) }.first
        return text.replace(twin, name).toByteArray(Charsets.ISO_8859_1)
    }

    @Test
    fun addsExtrasAlone() {
        assertFalse(run(mapOf("stuff/rr95data/3DO/MUSIC/A.WAV" to content("a"))))
        assertSame(mapOf("3DO/MUSIC/A.WAV" to content("a")), media)
        assertNull(files.find())
        assertTidy()
    }

    @Test
    fun addsExtrasToAnImportedGame() {
        run(gameFiles())
        assertTrue(run(mapOf("rr95data/NAMES.TXT" to content("names"))))
        assertSame(gameFiles(), files.imported)
        assertSame(mapOf("NAMES.TXT" to content("names")), media)
    }

    @Test
    fun mergesExtrasIntoFoldersOfAnotherCase() {
        File(media, "SOUNDFONTS/default").mkdirs()
        File(media, "SOUNDFONTS/default/GM.sf2").writeBytes(content("old"))
        run(mapOf("RR95DATA/Soundfonts/DEFAULT/gm.SF2" to content("new"), "RR95DATA/soundfonts/mine/b.sf2" to content("b")))
        assertSame(mapOf("SOUNDFONTS/default/GM.sf2" to content("new"), "SOUNDFONTS/mine/b.sf2" to content("b")), media)
    }

    @Test
    fun cancelsAtAnyPoint() {
        val port = mapOf("UI/paper.png" to content("port"))
        val picked = gameFiles().mapValues { content(it.key + " new") } + ("rr95data/UI/paper.png" to content("mine"))
        for (old in listOf(false, true)) {
            if (old) run(gameFiles())
            var steps = 1
            while (true) {
                File(media, "UI").mkdirs()
                File(media, "UI/paper.png").writeBytes(content("port"))
                var left = steps++
                val cancelled = { left-- <= 0 }
                try {
                    run(Watched(FolderSource(FakeFolder(picked))), cancelled)
                    break
                } catch (problem: Importer.Problem) {
                    assertEquals("Import cancelled.", problem.message)
                }
                assertEquals(if (old) files.imported else null, files.find())
                if (old) assertSame(gameFiles(), files.imported) else assertFalse(files.imported.exists())
                assertSame(port, media)
                assertTidy()
            }
            assertTrue(steps > 2 * picked.size)
            assertSame(gameFiles().mapValues { content(it.key + " new") }, files.imported)
            files.imported.deleteRecursively()
        }
    }

    @Test
    fun asksForSpaceBeforeCopying() {
        run(gameFiles())
        File(own, "roadrash.part/DATA").mkdirs()
        val problem = assertThrows(Importer.Problem::class.java) {
            run(Watched(FolderSource(FakeFolder(gameFiles())), size = 1L shl 56) { throw AssertionError("copied without room") })
        }
        assertTrue(problem.message!!, Regex("Road Rash needs \\d+ MB of free space\\.").matches(problem.message!!))
        assertSame(gameFiles(), files.imported)
        // What an earlier import left behind must not take up the room.
        assertTidy()
    }

    @Test
    fun keepsTheOldCopyWhenWritingFails() {
        run(gameFiles())
        // The staging folder turns into a file halfway, so that the next file cannot be written, as on a full disk.
        var blocks = 0
        val source = Watched(FolderSource(FakeFolder(gameFiles() + ("rr95data/NAMES.TXT" to content("names"))))) {
            if (++blocks == 20) File(own, "roadrash.part").apply { deleteRecursively() }.writeText("full")
        }
        assertThrows(IOException::class.java) { run(source) }
        assertSame(gameFiles(), files.imported)
        assertFalse(media.exists())
        assertTidy()
    }

    @Test
    fun keepsTheOldCopyWhenReadingFails() {
        run(gameFiles())
        var blocks = 0
        assertThrows(IOException::class.java) {
            run(Watched(FolderSource(FakeFolder(gameFiles()))) { if (++blocks == 20) throw IOException("unplugged") })
        }
        assertSame(gameFiles(), files.imported)
        assertTidy()
    }

    @Test
    fun keepsProgressWithinTheTotal() {
        // Some file providers do not know the size of a file.
        for (size in listOf<(ByteArray) -> Long>({ it.size.toLong() }, { if (it.size % 2 == 0) it.size.toLong() else 0 }, { 0 })) {
            var last = 0L
            Importer(files).run(FolderSource(FakeFolder(gameFiles(), size)), { false }) { done, total ->
                assertTrue("$done of $total after $last", done in last..total)
                last = done
            }
        }
    }

    @Test
    fun cancelsRightAfterListing() {
        var listed = false
        val inner = FolderSource(FakeFolder(gameFiles()))
        val source = object : ImportSource by inner {
            override fun entries(check: () -> Unit) = inner.entries {}.also { listed = true }
            override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = throw AssertionError("copied")
        }
        assertEquals("Import cancelled.", assertThrows(Importer.Problem::class.java) { run(source) { listed } }.message)
        assertEquals(0, own.list()!!.size)
    }

    @Test
    fun refusesAnImportThatDidNotCopyWhole() {
        run(gameFiles())
        val more = mapOf("DATA/MORE.RSC" to content("more"), "rr95data/NAMES.TXT" to content("names"))
        val inner = FolderSource(FakeFolder(gameFiles() + more))
        for ((lost, name) in listOf("DATA/MORE.RSC" to "DATA/MORE.RSC", "rr95data/NAMES.TXT" to "NAMES.TXT")) {
            val without = object : ImportSource by inner {
                override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = inner.read(wanted - lost, use)
            }
            val short = object : ImportSource by inner {
                override fun read(wanted: Set<String>, use: (String, InputStream) -> Unit) = inner.read(wanted) { path, content ->
                    use(path, if (path == lost) content.readBytes().copyOf(5).inputStream() else content)
                }
            }
            for (source in listOf(without, short)) {
                assertEquals("$name did not copy. Try again.", assertThrows(Importer.Problem::class.java) { run(source) }.message)
                assertSame(gameFiles(), files.imported)
                assertFalse(media.exists())
                assertTidy()
            }
        }
    }

    @Test(timeout = 30_000)
    fun aCancelledImportLeavesTheNextOneAlone() {
        // A closed screen's import may still be listing or copying when the next screen starts one.
        for (listing in listOf(true, false)) {
            val inside = CountDownLatch(1)
            val resume = CountDownLatch(1)
            val pause = {
                inside.countDown()
                resume.await()
            }
            val copying = Watched(FolderSource(FakeFolder(gameFiles()))) { if (!listing) pause() }
            val slow = object : ImportSource by copying {
                override fun entries(check: () -> Unit) = copying.entries(check).also { if (listing) pause() }
            }
            val first = thread { runCatching { run(slow) { resume.count == 0L } } }
            inside.await()
            var blocks = 0
            val second = thread {
                run(Watched(FolderSource(FakeFolder(gameFiles()))) {
                    if (++blocks == 20) {
                        resume.countDown()
                        first.join()
                    }
                })
            }
            second.join(500)
            resume.countDown()
            first.join()
            second.join()
            assertSame(gameFiles(), files.imported)
            assertTidy()
            files.imported.deleteRecursively()
        }
    }
}
