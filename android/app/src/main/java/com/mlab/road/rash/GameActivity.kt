package com.mlab.road.rash

import android.content.Context
import android.content.Intent
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Bundle
import android.os.Process
import android.system.Os
import android.view.Display
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import org.libsdl.app.SDLActivity
import java.io.File
import kotlin.math.abs

/** Runs the game. SDL loads libmain.so and calls its SDL_main on the game thread. */
class GameActivity : SDLActivity() {
    private val files by lazy { GameFiles(this) }
    private val broadcasts by lazy {
        (applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager)
            ?.createMulticastLock("rr95:races")?.apply { setReferenceCounted(false) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            window.attributes = window.attributes.apply {
                layoutInDisplayCutoutMode = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                } else {
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
                }
            }
        }
        requestFastestRefreshRate()
        super.onCreate(savedInstanceState)
        // With no libraries SDL is showing its error message, and there is no content to lay out yet.
        if (!mBrokenLibraries) hideSystemBars()
    }

    override fun loadLibraries() {
        // The native side reads these before anything else runs; see src/platform/program_folder.h.
        val home = files.home
        PortFiles.unpack(this, home)
        Os.setenv("RR95_HOME", home.path, true)
        Os.setenv("HOME", filesDir.path, true)
        Os.setenv("XDG_DOCUMENTS_DIR", home.path, true)
        Os.setenv("XDG_DATA_HOME", home.path, true)
        Os.setenv("XDG_CONFIG_HOME", home.path, true)
        Os.setenv("TMPDIR", cacheDir.path, true)
        super.loadLibraries()
    }

    override fun createSDLSurface(context: Context) = GameSurface(context)

    override fun getLibraries() = arrayOf("SDL3", "main")

    override fun getArguments(): Array<String> {
        val folder = intent.getStringExtra(EXTRA_DATA) ?: files.find()?.path ?: return emptyArray()
        val log = File(getExternalFilesDir(null) ?: filesDir, "rr95.log")
        return arrayOf("--data-dir", folder, "--log", log.path) + intent.getStringArrayExtra(EXTRA_ARGUMENTS).orEmpty()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus && !mBrokenLibraries) hideSystemBars()
    }

    /** The game has a new window; see ask_for_insets in platform_sdl3.c. */
    override fun onUnhandledMessage(command: Int, param: Any?): Boolean {
        if (command != COMMAND_USER) return super.onUnhandledMessage(command, param)
        window.decorView.requestApplyInsets()
        return true
    }

    /** One request to the online play room server; okplay_android.c calls it on its own threads. */
    @Suppress("unused")
    fun okplayPost(url: String, body: ByteArray): ByteArray = OkplayHttp.post(url, body)

    /** While races on this Wi-Fi are looked for or hosted, let their broadcasts in; also from okplay_android.c. */
    @Suppress("unused")
    fun okplayLanSearch(on: Boolean) {
        broadcasts?.run { if (on) acquire() else if (isHeld) release() }
    }

    override fun onDestroy() {
        super.onDestroy()
        // A second run in this process would start from the last one's globals.
        Process.killProcess(Process.myPid())
    }

    private fun hideSystemBars() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.run {
                systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
                hide(WindowInsets.Type.systemBars())
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
                View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE
        }
    }

    /** Races run at up to 120 FPS, so ask for the display mode closest to that at the current resolution. */
    private fun requestFastestRefreshRate() {
        val display: Display = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            display
        } else {
            @Suppress("DEPRECATION")
            windowManager.defaultDisplay
        } ?: return
        val current = display.mode
        val best = display.supportedModes
            .filter { it.physicalWidth == current.physicalWidth && it.physicalHeight == current.physicalHeight }
            .minByOrNull { abs(it.refreshRate - MAX_RATE) } ?: return
        window.attributes = window.attributes.apply { preferredDisplayModeId = best.modeId }
    }

    companion object {
        private const val MAX_RATE = 120f
        private const val EXTRA_DATA = "data"
        private const val EXTRA_ARGUMENTS = "arguments"

        fun start(context: Context, data: File, arguments: Array<String> = emptyArray()) {
            context.startActivity(
                Intent(context, GameActivity::class.java)
                    .putExtra(EXTRA_DATA, data.path)
                    .putExtra(EXTRA_ARGUMENTS, arguments),
            )
        }
    }
}
