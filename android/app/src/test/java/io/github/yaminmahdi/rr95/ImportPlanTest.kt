package io.github.yaminmahdi.rr95

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class ImportPlanTest {
    private fun plan(paths: Collection<String>) = ImportPlan.of(paths.map { ImportEntry(it, 10) })

    private val game = gameFiles().keys

    @Test
    fun takesAGameAtTheRoot() {
        val plan = plan(game)
        assertEquals(game.associateWith { it }, plan.game)
        assertEquals(10L * game.size, plan.bytes)
        assertNull(plan.missing)
    }

    @Test
    fun takesANestedGameAndNothingBesideIt() {
        val plan = plan(game.map { "My Games/Road Rash/$it" } + "My Games/other.txt")
        assertEquals(game.associateBy { "My Games/Road Rash/$it" }, plan.game)
    }

    @Test
    fun ignoresCase() {
        val plan = plan(game.map { "rash/" + it.lowercase() })
        assertEquals(game.map { it.lowercase() }.toSet(), plan.game.values.toSet())
    }

    @Test
    fun keepsNamesWholeBelowLettersThatGrowInLowerCase() {
        // The Turkish word for Downloads; its first letter is two characters long in lower case.
        val plan = plan(game.map { "\u0130ndirilenler/$it" } + "\u0130ndirilenler/rr95data/NAMES.TXT")
        assertEquals(game, plan.game.values.toSet())
        assertEquals(listOf("NAMES.TXT"), plan.extras.values.toList())
    }

    @Test
    fun prefersACompleteGameOverACloserOne() {
        val plan = plan(game.drop(3).map { "a/$it" } + "a/${game.first()}" + game.map { "old/backup/$it" })
        assertNull(plan.missing)
        assertEquals(game.map { "old/backup/$it" }.toSet(), plan.game.keys)
    }

    @Test
    fun namesTheMissingFile() {
        for (path in GameFiles.REQUIRED_FILES) {
            val plan = plan(game.map { "Rash/$it" } - "Rash/$path")
            assertEquals(path, plan.missing)
            assertTrue(plan.game.isEmpty())
        }
    }

    @Test
    fun namesTheMissingFolder() {
        for (path in GameFiles.REQUIRED_FOLDERS) assertEquals(path, plan(game.filterNot { it.startsWith(path) }).missing)
    }

    @Test
    fun findsNothingInOtherFiles() {
        for (paths in listOf(emptyList(), listOf("a.txt", "b/c.txt", "TEXT/README.TXT"))) {
            val plan = plan(paths)
            assertTrue(plan.game.isEmpty() && plan.extras.isEmpty())
            assertNull(plan.missing)
            assertEquals(0, plan.bytes)
        }
    }

    @Test
    fun dropsNamesThatLeaveTheFolder() {
        val bad = listOf("../evil", "DATA/../../evil", "/evil", "DATA//evil", "./evil", "DATA/", "..", "rr95data/../../evil")
        val plan = plan(game + bad)
        assertEquals(game, plan.game.keys)
        assertTrue(plan.extras.isEmpty())
    }

    @Test
    fun takesOneOfTwoNamesThatDifferByCase() {
        val plan = plan(game + "data/global.rsc" + "Data/Global.rsc")
        assertEquals(game.size, plan.game.size)
        assertEquals(10L * game.size, plan.bytes)
    }

    @Test
    fun takesExtrasAlone() {
        val plan = plan(listOf("stuff/RR95DATA/3DO/MUSIC/a.wav", "stuff/rr95data/NAMES.TXT", "stuff/readme.txt"))
        assertTrue(plan.game.isEmpty())
        assertNull(plan.missing)
        assertEquals(setOf("3DO/MUSIC/a.wav", "NAMES.TXT"), plan.extras.values.toSet())
        assertEquals(20, plan.bytes)
    }

    @Test
    fun keepsExtrasOutOfTheGame() {
        val plan = plan(game + "rr95data/NAMES.TXT")
        assertEquals(game, plan.game.keys)
        assertEquals(mapOf("rr95data/NAMES.TXT" to "NAMES.TXT"), plan.extras)
        assertEquals(10L * (game.size + 1), plan.bytes)
    }

    @Test
    fun doesNotTakeExtrasForAPartialGame() {
        val plan = plan(GameFiles.REQUIRED_FILES.take(2).map { "rr95data/$it" })
        assertNull(plan.missing)
        assertEquals(2, plan.extras.size)
    }
}
