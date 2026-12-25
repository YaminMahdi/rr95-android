package io.github.yaminmahdi.rr95

import android.content.Context
import java.io.File

/** Where rr95 keeps its own files and the player's Road Rash files on this device. */
class GameFiles(private val storage: File, private val external: () -> File?) {
    constructor(context: Context) : this(context.filesDir, { context.getExternalFilesDir(null) })

    /** rr95's folder: settings, saves and the unpacked rr95data. */
    val home: File get() = File(storage, "rr95")

    /** The player's Road Rash files, imported into private storage, which is faster than shared storage. */
    val imported: File get() = File(storage, "roadrash")

    /** The last good copy if Android interrupted the swap of two imports. */
    val previous: File get() = File(storage, "roadrash.old")

    /** A folder reachable over USB, for copying the files with a computer instead of importing them. */
    val shared: File? get() = external()?.let { File(it, "RoadRash") }

    /** The folder to play from, or null while the game files are missing. */
    fun find(): File? = listOfNotNull(imported, previous, shared).firstOrNull { missingFrom(it) == null }

    /** The first thing still missing from a folder the player has started to copy over USB, or null. */
    fun missingFromShared(): String? = shared?.takeIf { !it.list().isNullOrEmpty() }?.let(::missingFrom)

    companion object {
        /** What rr95 itself checks before it starts; see required_files in src/app/game_folder.c. */
        val REQUIRED_FILES = listOf(
            "TEXT/ENU.DLL", "TEXT/BADLOC.DLL", "TEXT/FUTB.DLL", "TEXT/FUTD.DLL", "TEXT/FUTR.DLL",
            "DATA/GLOBAL.RSC", "DATA/FAMILIES.RSC", "DATA/BIKESPEC.RSC", "DATA/PALETTE.RAW",
            "IMAGES/SPLASH.RRI", "IMAGES/MAIN.RRI", "IMAGES/MATTE.BOB",
        )
        val REQUIRED_FOLDERS = listOf("AUDIO/MUSIC", "AUDIO/EFFECTS")

        /** The first required path [folder] lacks, or null when the game can start from it. */
        fun missingFrom(folder: File): String? =
            REQUIRED_FILES.firstOrNull { resolve(folder, it)?.isFile != true }
                ?: REQUIRED_FOLDERS.firstOrNull { resolve(folder, it)?.isDirectory != true }

        /** Finds [path] under [folder] without regard to case, as the game does. */
        private fun resolve(folder: File, path: String): File? = target(folder, path).takeIf(File::exists)

        /** Where to write [path] under [folder]: over what is already there under that name in any case. */
        fun target(folder: File, path: String): File =
            path.split('/').fold(folder) { parent, name ->
                File(parent, name).takeIf(File::exists)
                    ?: parent.listFiles()?.firstOrNull { it.name.equals(name, ignoreCase = true) }
                    ?: File(parent, name)
            }
    }
}
