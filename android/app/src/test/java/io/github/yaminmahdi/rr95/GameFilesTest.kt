package io.github.yaminmahdi.rr95

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class GameFilesTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val files by lazy { GameFiles(File(folder.root, "own")) { File(folder.root, "usb") } }

    private fun write(target: File, content: Map<String, ByteArray>) {
        for ((path, data) in content) File(target, path).apply { parentFile!!.mkdirs() }.writeBytes(data)
    }

    @Test
    fun mirrorsTheListInTheGame() {
        val source = generateSequence(File("").absoluteFile) { it.parentFile }
            .map { File(it, "src/app/game_folder.c") }.first(File::isFile).readText()
        fun list(name: String) = Regex("\"([^\"]+)\"").findAll(source.substringAfter("$name[] = {").substringBefore("};"))
            .map { it.groupValues[1].replace("\\\\", "/") }.toList()
        assertEquals(list("required_files"), GameFiles.REQUIRED_FILES)
        assertEquals(list("required_folders"), GameFiles.REQUIRED_FOLDERS)
    }

    @Test
    fun findsFilesInAnyCase() {
        assertNull(files.find())
        write(files.shared!!, gameFiles().mapKeys { it.key.lowercase() })
        assertEquals(files.shared, files.find())
        write(files.imported, gameFiles())
        assertEquals(files.imported, files.find())
    }

    @Test
    fun namesWhatIsStillMissing() {
        assertNull(files.missingFromShared())
        write(files.shared!!, gameFiles() - "DATA/PALETTE.RAW")
        assertEquals("DATA/PALETTE.RAW", files.missingFromShared())
        // A folder with the name of a file does not count.
        File(files.shared, "DATA/PALETTE.RAW").mkdirs()
        assertEquals("DATA/PALETTE.RAW", files.missingFromShared())
        assertNull(files.find())
    }
}
