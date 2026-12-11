package com.mw2.recomp

import android.content.Context
import android.util.Log
import java.io.File

/**
 * Installs optional bundled localization files (assets/korean/) into the game
 * folder and optional bundled prebuilt game libraries (assets/game-code/) into
 * filesDir/game-code/ when present. No-op when those asset folders are absent.
 */
object KoreanPatch {
    private const val TAG = "KoreanPatch"
    private val KNOWN_FILES = arrayOf("mw2_korean.bin", "mw3_korean.bin", "code_post_gfx.ff")

    private fun readManifest(context: Context, assetPath: String): Map<String, Long> {
        val out = LinkedHashMap<String, Long>()
        try {
            context.assets.open(assetPath).bufferedReader(Charsets.UTF_8).useLines { lines ->
                lines.forEach { raw ->
                    val line = raw.trim()
                    val eq = line.indexOf('=')
                    if (eq > 0) {
                        val name = line.substring(0, eq).trim()
                        val sz = line.substring(eq + 1).trim().toLongOrNull()
                        if (name.isNotEmpty() && sz != null && sz > 0L) {
                            out[name] = sz
                        }
                    }
                }
            }
        } catch (_: Exception) {
        }
        return out
    }

    fun installBundledGameCode(context: Context) {
        val manifest = readManifest(context, "game-code/manifest.txt")
        if (manifest.isEmpty()) return
        val dir = File(context.filesDir, "game-code")
        if (!dir.isDirectory && !dir.mkdirs()) return

        for ((name, expected) in manifest) {
            val dest = File(dir, name)
            if (dest.isFile && dest.length() == expected) continue
            try {
                context.assets.open("game-code/$name").use { input ->
                    val tmp = File(dir, "$name.tmp")
                    tmp.outputStream().use { out -> input.copyTo(out, 262144) }
                    if (dest.exists()) dest.delete()
                    if (!tmp.renameTo(dest)) {
                        tmp.copyTo(dest, overwrite = true)
                        tmp.delete()
                    }
                    Log.i(TAG, "Installed bundled game-code/$name (${dest.length()} bytes)")
                }
            } catch (e: Exception) {
                Log.e(TAG, "Failed to install bundled game-code/$name: ${e.message}")
            }
        }
    }

    fun installBundled(context: Context, gameDirectory: String) {
        if (gameDirectory.isEmpty()) return
        val dir = File(gameDirectory)
        if (!dir.isDirectory && !dir.mkdirs()) return

        val expectedSizes = readManifest(context, "korean/manifest.txt")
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
                context.assets.open("korean/$name").use { input ->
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
