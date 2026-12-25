package io.github.yaminmahdi.rr95

import android.content.Context
import java.io.File
import java.util.zip.ZipInputStream

/** Unpacks the menu art, fonts and sound bank from the APK, once after each install or update. */
object PortFiles {
    private const val ASSET = "rr95data.zip"

    @Synchronized
    fun unpack(context: Context, home: File) {
        val stamp = File(home, "rr95data.stamp")
        val version = context.packageManager.getPackageInfo(context.packageName, 0).lastUpdateTime.toString()
        if (stamp.isFile && stamp.readText() == version) return
        home.mkdirs()
        val root = home.canonicalFile
        ZipInputStream(context.assets.open(ASSET).buffered()).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
                val target = File(root, entry.name).canonicalFile
                check(target.startsWith(root)) { "unsafe path in $ASSET" }
                if (entry.isDirectory) {
                    target.mkdirs()
                } else {
                    target.parentFile?.mkdirs()
                    target.outputStream().use { zip.copyTo(it) }
                }
            }
        }
        stamp.writeText(version)
    }
}
