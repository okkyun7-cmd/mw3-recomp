package com.mw2.recomp

import android.content.Context
import java.io.File

/**
 * The disc's two executables: the campaign's (with Special Ops) and the
 * multiplayer's. Each is recompiled into a native library of its own, and an
 * app carries one of them or, for Modern Warfare 3, both (build.gradle.kts,
 * LIBRARY_SP and LIBRARY_MP). Both export the same JNI names, so a process
 * loads exactly one: the launcher's the first the app carries, the run's the
 * one the player chose.
 */
enum class Title(val library: String, val executable: String) {
    CAMPAIGN(BuildConfig.LIBRARY_SP, "default.xex"),
    // Black Ops III's second executable is the zombies' (its first is the
    // multiplayer: this console's game has no campaign).
    MULTIPLAYER(BuildConfig.LIBRARY_MP, if (BuildConfig.APPLICATION_ID.startsWith("com.bo3.")) "default_zm.xex" else "default_mp.xex");

    /**
     * The library a run of this title loads: the title update's while a
     * player's own update is in use (TitleUpdate), and the game code's
     * library goes by the same name. The multiplayer's is the update's in
     * every game that has one; the campaign's only where the update makes
     * that executable too (TitleUpdate.LIBRARY_SP), the others keep the disc's.
     */
    val runLibrary: String
        get() = when {
            !TitleUpdate.inUse -> library
            this == MULTIPLAYER -> TitleUpdate.LIBRARY
            else -> TitleUpdate.LIBRARY_SP.ifEmpty { library }
        }

    /** Whether this app carries the title at all. */
    val carried: Boolean
        get() = library.isNotEmpty()

    /**
     * Whether a run of this title reaches other players (Settings, NETWORK):
     * every game's multiplayer, and both of Black Ops III's executables,
     * whose first is the multiplayer and whose second, the zombies', is
     * played by up to four.
     */
    val networked: Boolean
        get() = this == MULTIPLAYER || isBo3

    /** Whether its executable is in the game folder. */
    fun installed(gameDirectory: String): Boolean =
        carried && gameDirectory.isNotEmpty() && File(gameDirectory, executable).isFile

    /**
     * What sets this title's shader and pipeline caches apart from the other's
     * in an app that carries both: each run warms what its cache recorded, and
     * the campaign's shaders are no use to a multiplayer match. An app of one
     * title keeps the names it always had.
     */
    val cacheSuffix: String
        get() = if (this == MULTIPLAYER && both) "_mp" else ""

    /**
     * The folder the title's saves/ is in: the one the game folder is in, as
     * it always was. The multiplayer of the app that carries both has mp/
     * there instead. The two were apps of their own before, each with its
     * profile and its rank, and stay apart; and what the old multiplayer app
     * kept is this folder's contents unchanged (OldMultiplayerApp).
     */
    fun home(gameDirectory: File): File {
        val beside = gameDirectory.absoluteFile.parentFile ?: gameDirectory
        return if (this == MULTIPLAYER && both) File(beside, "mp") else beside
    }

    companion object {
        /** The titles this app carries, the campaign first. */
        val carried: List<Title> = entries.filter { it.carried }

        /** The one app with the whole game. */
        val both: Boolean = carried.size > 1

        /** com.mw3.recomp* is Modern Warfare 3; everything else here is MW2, */
        val isMw3: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.mw3.")

        /**
         * but for com.cod4.recomp*, Call of Duty 4, which goes the way of
         * Modern Warfare 2's one app wherever this does not say otherwise:
         * the disc's version alone, and a system link for its multiplayer.
         */
        val isCod4: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.cod4.")

        /**
         * com.ghosts.recomp*, Call of Duty: Ghosts: the engine Advanced
         * Warfare's is a later build of, two discs as well, so it is [isAw]
         * too and goes that game's way wherever this does not say otherwise
         * (docs/GHOSTS-BRINGUP.md).
         */
        val isGhosts: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.ghosts.")

        /** com.aw.recomp*, Call of Duty: Advanced Warfare, which goes the same way. */
        val isAw: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.aw.") || isGhosts

        /**
         * com.bo3.recomp*, Call of Duty: Black Ops III, the same way again,
         * with its multiplayer where the others have a campaign and its
         * zombies where they have a multiplayer.
         */
        val isBo3: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.bo3.")

        /**
         * com.waw.recomp*, Call of Duty: World at War, which goes Call of
         * Duty 4's way: the disc's version alone; its campaign's executable
         * has Nazi Zombies too, which the launcher starts (MainActivity,
         * the Zombies entry; docs/WAW-BRINGUP.md).
         */
        val isWaw: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.waw.")

        /**
         * com.bo1.recomp*, Call of Duty: Black Ops, which goes the same way:
         * the disc's version alone; its campaign's executable has Zombies
         * too (docs/BO1-BRINGUP.md).
         */
        val isBo1: Boolean = BuildConfig.APPLICATION_ID.startsWith("com.bo1.")

        /** The title's number, which a disc's executables carry: what tells this game's disc from another's (DiscImage.kind). */
        val titleId: Long = when {
            isBo3 -> 0x4156091DL
            isGhosts -> 0x415608FCL
            isAw -> 0x41560914L
            isCod4 -> 0x415607E6L
            isWaw -> 0x4156081CL
            isBo1 -> 0x41560855L
            isMw3 -> 0x415608CBL
            else -> 0x41560817L
        }

        /** The install disc's content packages, by their files' names; none for a game of one disc. */
        val installDiscPackages: List<String> = when {
            isGhosts -> listOf("8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141")
            isAw -> listOf("41560914051BF3C0", "4156091407406280")
            else -> emptyList()
        }

        /**
         * Advanced Warfare is two discs: whether the install disc's
         * content packages, which the game mounts as a console does from its
         * hard disk, are still to come: neither copied beside the game folder
         * (runtime/install/install.cpp) nor read from the install disc's
         * image [installDisc] where it lies (Prefs.installDiscImage,
         * runtime/kernel/content.cpp).
         */
        fun installDiscMissing(gameDirectory: String, installDisc: String): Boolean {
            if (!isAw || gameDirectory.isEmpty() || installDisc.isNotEmpty()) return false
            val packages = File(File(gameDirectory).absoluteFile.parentFile, "dlc")
            return !installDiscPackages.all { File(packages, it).isFile }
        }

        /**
         * Whether this app's multiplayer has bots (runtime/bots.cpp): the
         * disc executables of both Modern Warfare games and of Call of Duty 4
         * have, Modern Warfare 2's title update 6 has not.
         */
        val hasBots: Boolean = MULTIPLAYER.carried && BuildConfig.MW2_TU == "tu0" && !isBo3

        /** Modern Warfare 2, either version of it. */
        val isMw2: Boolean = !isMw3 && !isCod4 && !isAw && !isBo3 && !isWaw && !isBo1

        /**
         * The apps whose campaign executable has co-operative modes that go
         * online, with Xbox LIVE menus of their own: that run is given the
         * network the multiplayer is (GameActivity, MW2_NETWORK).
         */
        val coopOnline: Boolean = isWaw || isBo1

        /**
         * Detail at distance (MW2_LOD_BIAS): the hook is in Modern Warfare
         * 2's disc executables alone (runtime/model_detail.cpp).
         */
        val hasDetailBias: Boolean = isMw2 && BuildConfig.MW2_TU == "tu0"

        /**
         * The titles whose depth of field the app can turn off (MW2_DOF):
         * those that have the dvar the switch says (`r_dof_enable`) and where
         * it was seen to take the blur away. Advanced Warfare blurs what is
         * near the player when a sight is aimed through (its hybrid sight in
         * a bots match on Windows, docs/AW-BRINGUP.md).
         */
        val hasDepthOfFieldSwitch: Boolean = isAw || isBo1

        /**
         * The Lowest graphics preset (GraphicsPresets.LOWEST), which turns
         * off what was measured to cost the graphics chip in the title it
         * is offered in. Not every title with the depth of field's switch
         * has it.
         */
        val hasLowestPreset: Boolean = isBo1

        /**
         * Picture shape, 4:3 (PictureShape, MW2_PICTURE_43): the titles whose
         * 4:3 mode was seen to lay its menus and HUD out and draw its view
         * unbroken (docs/gameplay.md#picture-shape).
         */
        val hasPictureShape: Boolean = true

        /** The title an executable's name on the disc belongs to, if this app carries it. */
        fun forExecutable(name: String): Title? = carried.firstOrNull { it.executable == name }
    }
}

/**
 * Modern Warfare 3's multiplayer as the app of its own it used to be
 * (com.mw3.recomp.mp): its profile and rank are in that app's saves folder,
 * which is exactly what the multiplayer of this app keeps in mp/saves
 * (Title.home).
 *
 * Best effort, and said so: from Android 11 on an app cannot read another
 * app's folder under Android/data whatever permission it holds, so on most
 * phones this finds nothing and setup\setup.ps1 moves the folder over adb
 * instead. Where the system does allow it, the first start does it here.
 */
object OldMultiplayerApp {
    private const val SAVES = "/sdcard/Android/data/com.mw3.recomp.mp/files/saves"

    /** Copies the old app's saves in, once: never over saves already here. */
    fun adoptSaves(gameDirectory: File) {
        if (!Title.both || !Title.isMw3) return
        val home = Title.MULTIPLAYER.home(gameDirectory)
        val saves = File(home, "saves")
        val old = File(SAVES)
        try {
            if (saves.exists() || !old.isDirectory || old.list() == null) return
            // Under another name until it is whole: a copy cut short must not
            // be taken for the player's saves the next time.
            val partial = File(home, "saves.part")
            partial.deleteRecursively()
            if (old.copyRecursively(partial)) partial.renameTo(saves) else partial.deleteRecursively()
        } catch (_: Throwable) {
            // Not readable after all: the multiplayer starts a fresh profile.
        }
    }
}

/**
 * What the next run is to start: which title, the launch data the other
 * title left for it (the console's XamLoaderSetLaunchData, as hexadecimal),
 * empty for a start from the launcher, and the Special Ops level of a map
 * pack to start in (Dlc.levels), empty for the game's menu.
 *
 * It is a file rather than a preference or an intent extra because it crosses
 * processes at the moment one of them is dying. SharedPreferences are read
 * once per process, so a run's process still alive from the last run would
 * see the title it was started with; and Android restores a GameActivity
 * whose process died with the intent it first had, not the newest one.
 */
class RunRequest(val title: Title, val launchData: String, val level: String = "") {

    /** Written whole or not at all: through a temporary name. */
    fun write(context: Context) {
        val partial = File(context.filesDir, "$FILE.part")
        partial.writeText("${title.name}\n$launchData\n$level\n")
        partial.renameTo(file(context))
    }

    companion object {
        private const val FILE = "run_request.txt"

        private fun file(context: Context) = File(context.filesDir, FILE)

        /** The last request, or the app's first title when there has been none. */
        fun read(context: Context): RunRequest {
            val lines = try {
                file(context).readLines()
            } catch (_: Throwable) {
                emptyList()
            }
            val title = Title.carried.firstOrNull { it.name == lines.getOrNull(0) } ?: Title.carried.first()
            return RunRequest(title, lines.getOrNull(1).orEmpty(), lines.getOrNull(2).orEmpty())
        }
    }
}
