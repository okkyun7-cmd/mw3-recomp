package com.mw2.recomp

import android.content.Context
import android.util.Log
import java.io.File

/**
 * Installs optional bundled localization files from APK assets/korean/ into
 * the game folder on startup when present. No-op if assets/korean/ is absent.
 */
object KoreanPatch {
    private const val TAG = "KoreanPatch"
    private val KNOWN_FILES = arrayOf("mw2_korean.bin", "mw3_korean.bin", "code_post_gfx.ff")

    fun installBundled(context: Context, gameDirectory: String) {
        if (gameDirectory.isEmpty()) return
        val dir = File(gameDirectory)
        if (!dir.isDirectory && !dir.mkdirs()) return

        val assets = context.assets
        val expectedSizes = HashMap<String, Long>()
        try {
            assets.open("korean/manifest.txt").bufferedReader(Charsets.UTF_8).useLines { lines ->
                lines.forEach { raw ->
                    val line = raw.trim()
                    val eq = line.indexOf('=')
                    if (eq > 0) {
                        val name = line.substring(0, eq).trim()
                        val sz = line.substring(eq + 1).trim().toLongOrNull()
                        if (name.isNotEmpty() && sz != null && sz > 0L) {
                            expectedSizes[name] = sz
                        }
                    }
                }
            }
        } catch (_: Exception) {
            // No manifest.txt bundled; fall through to direct probe.
        }

        val names: List<String> = if (expectedSizes.isNotEmpty()) {
            expectedSizes.keys.toList()
        } else {
            KNOWN_FILES.toList()
        }

        for (name in names) {
            val dest = File(dir, name)
            val expected = expectedSizes[name]
            if (expected != null && dest.isFile && dest.length() == expected) {
                continue
            }
            try {
                assets.open("korean/$name").use { input ->
                    if (name == "code_post_gfx.ff" && dest.isFile) {
                        val backup = File(dir, "code_post_gfx.ff.us_bak")
                        if (!backup.exists() && (expected == null || dest.length() != expected)) {
                            try {
                                dest.copyTo(backup, overwrite = false)
                                Log.i(TAG, "Backed up original $name -> ${backup.name}")
                            } catch (e: Exception) {
                                Log.w(TAG, "Backup failed for $name: ${e.message}")
                            }
                        }
                    }
                    val tmp = File(dir, "$name.kor_tmp")
                    tmp.outputStream().use { out -> input.copyTo(out, 65536) }
                    if (dest.exists()) dest.delete()
                    if (!tmp.renameTo(dest)) {
                        tmp.copyTo(dest, overwrite = true)
                        tmp.delete()
                    }
                    Log.i(TAG, "Installed bundled korean/$name (${dest.length()} bytes) -> ${dest.absolutePath}")
                }
            } catch (_: java.io.FileNotFoundException) {
                // Asset not bundled in this APK; skip silently.
            } catch (e: Exception) {
                Log.e(TAG, "Failed to install bundled korean/$name: ${e.message}")
            }
        }
    }
}
