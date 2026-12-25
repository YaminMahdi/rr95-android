package com.mlab.road.rash

import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.view.View
import android.widget.Button
import android.widget.ProgressBar
import android.widget.TextView
import java.io.File
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

/** Starts the game, or asks for the player's Road Rash files first. */
class LauncherActivity : Activity() {
    private val files by lazy { GameFiles(this) }
    private val worker = Executors.newSingleThreadExecutor()
    private val cancelled = AtomicBoolean()
    private var importing = false

    private val status by lazy { findViewById<TextView>(R.id.status) }
    private val progress by lazy { findViewById<ProgressBar>(R.id.progress) }
    private val folder by lazy { findViewById<Button>(R.id.choose_folder) }
    private val file by lazy { findViewById<Button>(R.id.choose_file) }
    private val play by lazy { findViewById<Button>(R.id.play) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val data = files.find()
        if (data != null && intent.action != ACTION_MANAGE) {
            startGame(data)
            return
        }
        setContentView(R.layout.activity_launcher)
        findViewById<TextView>(R.id.shared_path).text = getString(R.string.shared_path, files.shared?.path.orEmpty())
        files.shared?.mkdirs()
        folder.setOnClickListener { pick(Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_FOLDER) }
        file.setOnClickListener {
            pick(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK_FILE)
        }
        play.setOnClickListener { if (importing) cancelled.set(true) else files.find()?.let(::startGame) }
        if (data == null && intent.action != ACTION_MANAGE && BundledGame.available(this)) {
            importBundled()
        } else {
            showState()
        }
    }

    override fun onResume() {
        super.onResume()
        // The files may have arrived over USB while this screen was in the background.
        if (!isFinishing && !importing) showState()
    }

    override fun onDestroy() {
        cancelled.set(true)
        worker.shutdown()
        super.onDestroy()
    }

    private fun startGame(data: File) {
        // Test switches such as --autopilot, from adb only and never in a release build.
        val arguments: Array<String>? = if (BuildConfig.DEBUG) intent.getStringArrayExtra("arguments") else null
        GameActivity.start(this, data, arguments ?: emptyArray())
        finish()
    }

    private fun showState(message: String? = null) {
        val ready = files.find() != null
        val missing = if (ready) null else files.missingFromShared()
        status.text = message ?: when {
            ready -> getString(R.string.files_ready)
            missing != null -> getString(R.string.files_missing, missing)
            else -> getString(R.string.files_needed)
        }
        progress.visibility = View.GONE
        folder.isEnabled = true
        file.isEnabled = true
        play.setText(R.string.play)
        play.visibility = if (ready) View.VISIBLE else View.GONE
        (if (ready) play else folder).requestFocus()
    }

    private fun pick(intent: Intent, request: Int) {
        try {
            @Suppress("DEPRECATION")
            startActivityForResult(intent, request)
        } catch (_: ActivityNotFoundException) {
            showState(getString(R.string.no_file_picker))
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(request: Int, result: Int, data: Intent?) {
        val uri = data?.data
        if (result != RESULT_OK || uri == null) return
        when (request) {
            PICK_FOLDER -> import(uri) { FolderSource(contentResolver, uri) }
            PICK_FILE -> import(uri) { openImportFile(contentResolver, uri) }
        }
    }

    private fun import(uri: Uri, open: () -> ImportSource) {
        importing = true
        cancelled.set(false)
        status.setText(R.string.reading_files)
        progress.visibility = View.VISIBLE
        progress.isIndeterminate = true
        folder.isEnabled = false
        file.isEnabled = false
        play.setText(R.string.cancel)
        play.visibility = View.VISIBLE
        worker.execute {
            var shown = -1
            val result = runCatching {
                PortFiles.unpack(this, files.home)
                Importer(files).run(open(), cancelled::get) { done, total ->
                    val percent = if (total > 0) (done * 100 / total).toInt() else 100
                    if (percent != shown) {
                        shown = percent
                        runOnUiThread { showProgress(percent) }
                    }
                }
            }
            runOnUiThread {
                importing = false
                if (isDestroyed) return@runOnUiThread
                result.onFailure { android.util.Log.w("rr95", "import of $uri failed", it) }
                showState(
                    result.fold(
                        { game -> if (game) null else getString(R.string.extras_ready) },
                        { it.message ?: getString(R.string.import_failed) },
                    ),
                )
            }
        }
    }

    /** First start of an APK with game files packed in: copy them in and go straight to the game. */
    private fun importBundled() {
        importing = true
        cancelled.set(false)
        status.setText(R.string.unpacking_files)
        progress.visibility = View.VISIBLE
        progress.isIndeterminate = true
        folder.isEnabled = false
        file.isEnabled = false
        play.setText(R.string.cancel)
        play.visibility = View.VISIBLE
        worker.execute {
            var shown = -1
            val result = runCatching {
                PortFiles.unpack(this, files.home)
                BundledGame.import(this, files, cancelled::get) { done, total ->
                    val percent = if (total > 0) (done * 100 / total).toInt() else 100
                    if (percent != shown) {
                        shown = percent
                        runOnUiThread { showProgress(percent) }
                    }
                }
            }
            runOnUiThread {
                importing = false
                if (isDestroyed) return@runOnUiThread
                result.onFailure { android.util.Log.w("rr95", "bundled game import failed", it) }
                val data = result.getOrNull()?.takeIf { it }?.let { files.find() }
                if (data != null) {
                    startGame(data)
                } else {
                    showState(if (cancelled.get()) null else result.exceptionOrNull()?.message)
                }
            }
        }
    }

    private fun showProgress(percent: Int) {
        if (!importing) return
        status.text = getString(R.string.copying_files, percent)
        progress.isIndeterminate = false
        progress.progress = percent
    }

    private companion object {
        const val ACTION_MANAGE = "com.mlab.road.rash.MANAGE_FILES"
        const val PICK_FOLDER = 1
        const val PICK_FILE = 2
    }
}
