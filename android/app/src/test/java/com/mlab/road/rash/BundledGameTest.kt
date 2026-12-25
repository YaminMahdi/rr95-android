package com.mlab.road.rash

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class BundledGameTest {
    private fun bundled(paths: Collection<String>) =
        BundledGame.hasGame(zip(paths.associateWith { content(it) }).inputStream())

    @Test
    fun findsAPackedGame() {
        assertTrue(bundled(listOf("AUDIO/MUSIC/THEME.WAV", "DATA/GLOBAL.RSC", "TEXT/ENU.DLL")))
        assertTrue(bundled(listOf("data/global.rsc")))
        assertTrue(bundled(listOf("TEXT/ENU.DLL")))
    }

    @Test
    fun ignoresAnEmptyOrUnrelatedArchive() {
        assertFalse(bundled(emptyList()))
        assertFalse(bundled(listOf("README.TXT", "SHADERS/MAIN.GLSL")))
        // A file named like a folder is not inside it.
        assertFalse(bundled(listOf("DATA")))
    }
}
