package com.mw2.recomp

import com.mw2.recomp.ConsoleBox.Chip
import com.mw2.recomp.ConsoleBox.Game
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The Console box's entries per title (ConsoleBox.kt): the ones a Windows run
 * of every title saw take effect. The table is in docs/android.md, "The
 * Console box"; a change here is a change of what a title was seen to do.
 */
class ConsoleBoxTest {
    private val cheats = setOf(Chip.GOD, Chip.ALL_WEAPONS, Chip.FLY)

    private fun chips(game: Game, multiplayer: Boolean = false) = ConsoleBox.chips(game, multiplayer)

    @Test
    fun theFieldOfViewIsOfferedInEveryTitleAndModeButBlackOpsThree() {
        // Black Ops III's picture did not move for cg_fov 85 in a Windows run of Zombies.
        for (game in Game.entries) for (multiplayer in listOf(false, true)) {
            val offered = chips(game, multiplayer).containsAll(listOf(Chip.FOV_WIDE, Chip.FOV_DEFAULT))
            assertEquals("$game $multiplayer", game != Game.BO3, offered)
        }
    }

    @Test
    fun blackOpsThreeAndAdvancedWarfareAndGhostsAndModernWarfareThreeHaveNoCheatEntries() {
        // The reports of C0301 and seven more: God mode and All weapons that do nothing.
        for (game in listOf(Game.BO3, Game.AW, Game.GHOSTS, Game.MW3)) for (multiplayer in listOf(false, true)) {
            assertTrue("$game $multiplayer", chips(game, multiplayer).none { it in cheats })
            // Black Ops III has no example line at all: it takes neither the cheats nor cg_fov.
            val line = if (game == Game.BO3) 0 else R.string.console_hint_no_cheats
            assertEquals("$game $multiplayer", line, ConsoleBox.hint(game, multiplayer))
        }
    }

    @Test
    fun modernWarfareTwoAndBlackOpsHaveCheatsInTheCampaignAndNotInTheMultiplayer() {
        // MW2's multiplayer answers "Unknown cmd god"; Black Ops' says "Cheats are not enabled on this server".
        for (game in listOf(Game.MW2, Game.BO1)) {
            assertTrue("$game", chips(game, false).containsAll(cheats))
            assertEquals(R.string.console_hint, ConsoleBox.hint(game, false))
            assertTrue("$game", chips(game, true).none { it in cheats })
            assertEquals(R.string.console_hint_no_cheats, ConsoleBox.hint(game, true))
        }
    }

    @Test
    fun callOfDutyFourAndWorldAtWarHaveCheatsInBothExecutables() {
        for (game in listOf(Game.COD4, Game.WAW)) for (multiplayer in listOf(false, true)) {
            assertTrue("$game $multiplayer", chips(game, multiplayer).containsAll(cheats))
            assertEquals(R.string.console_hint, ConsoleBox.hint(game, multiplayer))
        }
    }

    @Test
    fun theFpsCounterIsLeftOutWhereItDrewNothing() {
        for (game in listOf(Game.WAW, Game.MW3, Game.AW, Game.GHOSTS)) for (multiplayer in listOf(false, true)) {
            assertFalse("$game $multiplayer", Chip.SHOW_FPS in chips(game, multiplayer))
        }
        for (game in listOf(Game.MW2, Game.COD4, Game.BO1, Game.BO3)) for (multiplayer in listOf(false, true)) {
            assertTrue("$game $multiplayer", Chip.SHOW_FPS in chips(game, multiplayer))
        }
    }

    @Test
    fun fullBrightAndHideGunAreLeftOutWhereTheyDidNothingOrEndedTheGame() {
        // Black Ops' multiplayer: "r_fullbright is cheat protected" and "cg_drawGun is cheat protected" are fatal Com_Errors.
        assertFalse(Chip.FULL_BRIGHT in chips(Game.BO1, true))
        assertFalse(Chip.HIDE_GUN in chips(Game.BO1, true))
        // Black Ops' campaign and Zombies: it turns the whole scene black (Windows and the Thor), so it is not offered either.
        assertFalse(Chip.FULL_BRIGHT in chips(Game.BO1, false))
        assertTrue(Chip.HIDE_GUN in chips(Game.BO1, false))
        // Advanced Warfare and Ghosts: r_fullbright changed nothing. Ghosts and Black Ops III: no gun-hiding seen.
        for (multiplayer in listOf(false, true)) {
            assertFalse(Chip.FULL_BRIGHT in chips(Game.AW, multiplayer))
            assertFalse(Chip.FULL_BRIGHT in chips(Game.GHOSTS, multiplayer))
            assertFalse(Chip.FULL_BRIGHT in chips(Game.BO3, multiplayer))
            assertFalse(Chip.HIDE_GUN in chips(Game.GHOSTS, multiplayer))
            assertFalse(Chip.HIDE_GUN in chips(Game.BO3, multiplayer))
            assertTrue(Chip.HIDE_GUN in chips(Game.AW, multiplayer))
            for (game in listOf(Game.MW2, Game.MW3, Game.COD4, Game.WAW)) {
                assertTrue("$game $multiplayer", Chip.FULL_BRIGHT in chips(game, multiplayer))
                assertTrue("$game $multiplayer", Chip.HIDE_GUN in chips(game, multiplayer))
            }
        }
    }

    @Test
    fun theEntriesThatStayKeepTheirOrderAndTheirCommands() {
        assertEquals(listOf("cg_drawFPS 1"), chips(Game.BO3).map { it.command })
        assertEquals(
            listOf("cg_fov 85", "cg_fov 65", "cg_drawFPS 1", "god", "give all", "ufo", "r_fullbright 1", "cg_drawGun 0"),
            chips(Game.COD4).map { it.command },
        )
        assertEquals(listOf("cg_fov 85", "cg_fov 65", "r_fullbright 1", "cg_drawGun 0"), chips(Game.MW3).map { it.command })
    }


    @Test
    fun theLineWithoutCheatsNamesNoneInAnyLanguage() {
        // The example line of a title with no cheat entries must not suggest the commands it left out, in the 13 languages.
        val res = File("src/main/res")
        val folders = res.listFiles { f -> f.isDirectory && f.name.startsWith("values") }.orEmpty()
        val line = Regex("""<string name="console_hint_no_cheats">([^<]*)</string>""")
        var seen = 0
        for (folder in folders) {
            val text = File(folder, "strings.xml").takeIf { it.isFile }?.readText() ?: continue
            val found = line.find(text)
            assertTrue("${folder.name} has no console_hint_no_cheats", found != null)
            val hint = found!!.groupValues[1]
            assertFalse("${folder.name}: $hint", hint.contains("god") || hint.contains("give"))
            assertTrue("${folder.name}: $hint", hint.contains("cg_fov 85"))
            assertFalse("${folder.name}: $hint", hint.contains("cg_drawFPS"))
            seen++
        }
        assertEquals(14, seen)
    }
}
