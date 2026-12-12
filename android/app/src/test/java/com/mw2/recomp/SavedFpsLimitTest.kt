package com.mw2.recomp

import android.content.Context
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config

/**
 * The frame-rate limit a run is started with (Prefs.fpsLimit and
 * fpsFollowsDevice, which GameActivity hands the runtime as MW2_FPS_LIMIT and
 * MW2_FPS_AUTO), by what the preference file holds. A limit is the player's
 * only beside the mark that the cap follows the screen, which the app writes
 * with every limit it saves: one found without the mark is an old default,
 * dropped once (Prefs.forgetOldDefault). A file written by hand with a limit
 * and the mark false is that case: the run starts at the screen's rate and
 * says "FPS limit auto". The screen here is Robolectric's, 60 Hz.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class SavedFpsLimitTest {
    private val context: Context get() = RuntimeEnvironment.getApplication()
    private val store get() = context.getSharedPreferences("mw2", Context.MODE_PRIVATE)

    @Before
    fun anEmptyFile() {
        store.edit().clear().commit()
    }

    @Test
    fun aLimitThePlayerChoosesIsTheRuns() {
        Prefs(context).fpsLimit = 30
        assertEquals(30, store.getInt("fpsLimit", 0))
        assertTrue(store.getBoolean("fpsCapFollowsScreen", false))
        val next = Prefs(context)
        assertEquals(30, next.fpsLimit)
        assertFalse(next.fpsFollowsDevice)
        // Auto again: the screen's rate, the runtime's to lower.
        next.followDeviceFps()
        val auto = Prefs(context)
        assertEquals(60, auto.fpsLimit)
        assertTrue(auto.fpsFollowsDevice)
    }

    @Test
    fun aLimitSavedBesideTheMarkIsKept() {
        store.edit().putBoolean("fpsCapFollowsScreen", true).putInt("fpsLimit", 30).commit()
        val prefs = Prefs(context)
        assertEquals(30, prefs.fpsLimit)
        assertFalse(prefs.fpsFollowsDevice)
        assertEquals(30, store.getInt("fpsLimit", 0))
    }

    @Test
    fun aLimitSavedWithoutTheMarkIsAnOldDefaultAndGoesOnce() {
        for (mark in listOf(false, null)) {
            val edit = store.edit().clear().putInt("fpsLimit", 30)
            if (mark != null) edit.putBoolean("fpsCapFollowsScreen", mark)
            edit.commit()
            val prefs = Prefs(context)
            assertTrue("the mark $mark", prefs.fpsFollowsDevice)
            assertEquals("the mark $mark", 60, prefs.fpsLimit)
            assertFalse(store.contains("fpsLimit"))
            assertTrue(store.getBoolean("fpsCapFollowsScreen", false))
            // Once: a limit chosen after that stays.
            prefs.fpsLimit = 30
            assertEquals(30, Prefs(context).fpsLimit)
            assertFalse(Prefs(context).fpsFollowsDevice)
        }
    }
}
