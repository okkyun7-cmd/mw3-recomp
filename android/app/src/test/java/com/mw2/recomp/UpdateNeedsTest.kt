package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import javax.xml.parsers.DocumentBuilderFactory

/**
 * What each game's setup says of a title update package by its own number
 * (UpdateNeeds): the one the game needs, another number, or none needed at
 * all. Black Ops III's setup said "This title update does not apply to this
 * disc's default.xex" to players whose disc was right and whose update was
 * another (Discord C0116, C0119: "title 8" among them).
 */
class UpdateNeedsTest {
    private val mw2 = 0x41560817L
    private val mw3 = 0x415608CBL
    private val cod4 = 0x415607E6L
    private val aw = 0x41560914L
    private val bo3 = 0x4156091DL

    private val waw = 0x4156081CL
    private val bo1 = 0x41560855L
    private val ghosts = 0x415608FCL

    private fun message(title: Long, version: Int) = UpdateNeeds.message(title, "Title Update", version)


    // ---- Black Ops III: title update 5 --------------------------------------------

    @Test
    fun blackOpsThreeNeedsTitleUpdateFiveAndNamesItsFile() {
        val need = UpdateNeeds.need(bo3)!!
        assertEquals(5, need.number)
        assertEquals("tu00000005_00000000", need.files)
        assertTrue(UpdateNeeds.verdict(bo3, 5) is UpdateNeeds.Verdict.Fits)
        assertNull(message(bo3, 5))
    }

    @Test
    fun anotherNumberIsToldAsThatNumberWithTheOneNeeded() {
        // "title 8", and the numbers either side.
        for (found in listOf(0, 1, 4, 6, 8, 17)) {
            val verdict = UpdateNeeds.verdict(bo3, found)
            assertTrue("$found", verdict is UpdateNeeds.Verdict.Wrong)
            val said = message(bo3, found)!!
            assertEquals(R.string.dlc_check_wrong_update, said.id)
            assertEquals(listOf<Any>("Title Update", found, 5, "tu00000005_00000000"), said.args)
        }
    }

    @Test
    fun blackOpsThreeSaysNothingMoreAfterAFailureOfTheRightUpdate() {
        val hint = UpdateNeeds.hint(bo3)!!
        assertEquals(R.string.build_update_hint, hint.id)
        assertEquals(listOf<Any>(5, "tu00000005_00000000"), hint.args)
    }

    // ---- Advanced Warfare: title update 17 ----------------------------------------

    @Test
    fun advancedWarfareNamesItsUpdateButIsNeverRefusedByTheNumber() {
        val need = UpdateNeeds.need(aw)!!
        assertEquals(17, need.number)
        assertTrue(need.files.contains("tu00000010_00000000") && need.files.contains("tu00000015_00000000"))
        // Its two pressings have a package each, and a header's version has not been read from both: the patch decides.
        for (found in listOf(0, 5, 16, 17, 21)) {
            assertTrue("$found", UpdateNeeds.verdict(aw, found) is UpdateNeeds.Verdict.Unverified)
            assertNull(message(aw, found))
        }
        val hint = UpdateNeeds.hint(aw)!!
        assertEquals(R.string.build_update_hint, hint.id)
        assertEquals(17, hint.args[0])
    }

    // ---- the games that need none --------------------------------------------------

    @Test
    fun theGamesThatPlayTheDiscAsItIsNeedNoUpdateAndSayWhenOneIsAdded() {
        val none = buildList {
            add(mw2)
            add(mw3)
            add(cod4)
            add(waw)
            add(bo1)
            add(ghosts)
        }
        for (title in none) {
            assertNull("%08X".format(title), UpdateNeeds.need(title))
            assertTrue(UpdateNeeds.verdict(title, 5) is UpdateNeeds.Verdict.NotNeeded)
            val said = message(title, 5)!!
            assertEquals(R.string.dlc_check_unneeded_update, said.id)
            assertEquals(listOf<Any>("Title Update"), said.args)
            assertNull(UpdateNeeds.hint(title))
        }
    }

    @Test
    fun onlyTheTwoGamesThatPlayAnUpdateNeedOne() {
        assertNotNull(UpdateNeeds.need(aw))
        assertNotNull(UpdateNeeds.need(bo3))
        assertNull(UpdateNeeds.need(0x12345678L))
    }

    // ---- the sentences in every language -------------------------------------------

    @Test
    fun theSentencesAreInEveryLanguageWithTheSameFillIns() {
        val names = listOf(
            "dlc_check_wrong_update", "dlc_check_unneeded_update", "build_update_hint",
            "setup_disc_version_newer", "setup_disc_version_older",
        )
        val folders = File("src/main/res").listFiles { file -> file.name == "values" || file.name.startsWith("values-") }.orEmpty()
            .filter { File(it, "strings.xml").isFile }
        assertEquals("English and the thirteen translations", 14, folders.size)
        fun strings(folder: File): Map<String, String> {
            val document = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(File(folder, "strings.xml"))
            val list = document.getElementsByTagName("string")
            return (0 until list.length).associate { list.item(it).attributes.getNamedItem("name").nodeValue to list.item(it).textContent }
        }
        val fill = Regex("%\\d\\$[sd]")
        val english = strings(File("src/main/res/values"))
        for (folder in folders) {
            val have = strings(folder)
            for (name in names) {
                val text = have[name]
                assertNotNull("${folder.name} lacks $name", text)
                assertEquals(
                    "${folder.name} $name",
                    fill.findAll(english.getValue(name)).map { it.value }.toSortedSet(),
                    fill.findAll(text!!).map { it.value }.toSortedSet(),
                )
            }
        }
    }
}
