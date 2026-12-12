package com.mw2.recomp

/**
 * What the Console box (GameActivity.showConsoleDialog, "[CMD]" in the
 * performance card) offers in a title: only the entries seen to take effect
 * in a level started the way a player starts it. The box used to give every
 * title the same eight; Black Ops III and Advanced Warfare ignored God mode
 * and All weapons (eight players asked why "the cmd commands don't work",
 * Discord C0301 and others). What each title was seen to do is in
 * docs/android.md, "The Console box": a Windows run of every title, each
 * entry sent through the console switch (`MW2_INPUT_LIVE`) in a level begun
 * with `map` or the title's own menus, judged by the picture, the on-screen
 * text and the log.
 *
 * Only a hidden entry changes: a player can still type any command into the
 * box, and the entries that stay do what they did. The box never turns
 * cheats on: every cheat entry that is shown worked with cheats as the title
 * leaves them, and where a title refuses (Black Ops' multiplayer: "Cheats are
 * not enabled on this server") that is a System Link match, which no cheat
 * belongs in.
 */
internal object ConsoleBox {
    /** The titles by what their executables register, not by the app's flavour (Ghosts is Advanced Warfare's engine and is not the same here). */
    enum class Game { MW2, MW3, COD4, AW, GHOSTS, BO3, WAW, BO1 }

    enum class Chip(val command: String, val label: Int) {
        FOV_WIDE("cg_fov 85", R.string.console_fov_wide),
        FOV_DEFAULT("cg_fov 65", R.string.console_fov_default),
        SHOW_FPS("cg_drawFPS 1", R.string.console_show_fps),
        GOD("god", R.string.console_god),
        ALL_WEAPONS("give all", R.string.console_all_weapons),
        FLY("ufo", R.string.console_ufo),
        FULL_BRIGHT("r_fullbright 1", R.string.console_full_bright),
        HIDE_GUN("cg_drawGun 0", R.string.console_hide_gun),
    }


    /**
     * `god`, `give` and `ufo`: seen to work in Modern Warfare 2's campaign,
     * Call of Duty 4 (both), World at War (campaign, Zombies, multiplayer) and
     * Black Ops' campaign and Zombies. Not in Modern Warfare 2's multiplayer
     * ("Unknown cmd god"), Black Ops' multiplayer ("Cheats are not enabled on
     * this server"), nor in Modern Warfare 3, Advanced Warfare and Ghosts,
     * where they did nothing at all (Ghosts too after `sv_cheats 1`). Black Ops
     * III registers `god` and `demigod` on the client alone (BO3-BRINGUP.md:
     * `god` changes nothing).
     */
    private fun hasCheatCommands(game: Game, multiplayer: Boolean): Boolean = when (game) {
        Game.MW2, Game.BO1 -> !multiplayer
        Game.COD4, Game.WAW -> true
        Game.MW3, Game.AW, Game.GHOSTS, Game.BO3 -> false
    }

    /**
     * `cg_drawFPS 1` drew the counter in Modern Warfare 2, Call of Duty 4,
     * Black Ops (every mode) and Black Ops III's Zombies ("60fps" over the
     * picture). It drew nothing in World at War (campaign, Zombies,
     * multiplayer), Modern Warfare 3 (both), Advanced Warfare's multiplayer
     * or Ghosts' campaign. `cg_fov` changed the view in every title but Black
     * Ops III, where the picture did not move (`chips`).
     */
    private fun hasFpsCounter(game: Game): Boolean = when (game) {
        Game.MW2, Game.COD4, Game.BO1, Game.BO3 -> true
        Game.WAW, Game.MW3, Game.AW, Game.GHOSTS -> false
    }

    /**
     * `r_fullbright 1` changed the picture in Modern Warfare 2 and 3, Call of
     * Duty 4 and World at War. Advanced Warfare's multiplayer and Ghosts'
     * campaign did not change. In Black Ops (campaign and Zombies, Windows and
     * the Thor) it turns the whole 3D scene black, only the HUD stays, so it
     * is no entry a player wants; in Black Ops' multiplayer the dvar is cheat
     * protected and setting it is a fatal `Com_Error` that ends the game.
     * Black Ops III's is the same fatal "dvar cheat protected" (typed in its
     * Zombies on the Thor).
     */
    private fun hasFullBright(game: Game): Boolean = when (game) {
        Game.MW2, Game.MW3, Game.COD4, Game.WAW -> true
        Game.BO1, Game.AW, Game.GHOSTS, Game.BO3 -> false
    }

    /**
     * `cg_drawGun 0` took the weapon off the screen in every title measured
     * but Black Ops' multiplayer and Black Ops III's Zombies, where it is a
     * fatal "cheat protected" `Com_Error` that ends the game. Ghosts' first
     * level has no weapon to hide.
     */
    private fun hasHideGun(game: Game, multiplayer: Boolean): Boolean = when (game) {
        Game.MW2, Game.MW3, Game.COD4, Game.WAW, Game.AW -> true
        Game.BO1 -> !multiplayer
        Game.GHOSTS, Game.BO3 -> false
    }

    fun chips(game: Game, multiplayer: Boolean): List<Chip> = Chip.entries.filter { chip ->
        when (chip) {
            Chip.GOD, Chip.ALL_WEAPONS, Chip.FLY -> hasCheatCommands(game, multiplayer)
            Chip.SHOW_FPS -> hasFpsCounter(game)
            Chip.FULL_BRIGHT -> hasFullBright(game)
            Chip.HIDE_GUN -> hasHideGun(game, multiplayer)
            Chip.FOV_WIDE, Chip.FOV_DEFAULT -> game != Game.BO3
        }
    }

    /**
     * The box's example line: the one that names `god` and `give all` only where those are entries. Black Ops III
     * takes neither those nor `cg_fov` (no cheat entries, no field of view entries), so it has no example: 0.
     */
    fun hint(game: Game, multiplayer: Boolean): Int = when {
        game == Game.BO3 -> 0
        hasCheatCommands(game, multiplayer) -> R.string.console_hint
        else -> R.string.console_hint_no_cheats
    }

    /** This app's title. */
    fun game(): Game = when {
        Title.isBo3 -> Game.BO3
        Title.isMw3 -> Game.MW3
        Title.isCod4 -> Game.COD4
        Title.isWaw -> Game.WAW
        Title.isBo1 -> Game.BO1
        Title.isGhosts -> Game.GHOSTS
        Title.isAw -> Game.AW
        else -> Game.MW2
    }
}
