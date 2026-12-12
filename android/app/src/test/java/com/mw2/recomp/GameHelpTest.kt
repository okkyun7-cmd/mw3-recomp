package com.mw2.recomp

import android.content.Context
import android.graphics.Rect
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout
import android.widget.ScrollView
import android.widget.TextView
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/**
 * The "Before you play" panel on a short screen (the Skyth K56, landscape, 720 dp tall: the fixed
 * panel ran past the bottom, so its OK and Don't show again buttons could not be touched, Back was
 * the only way out and the panel came back at every start). The buttons are inside a ScrollView, so
 * that scrolling to the end of the panel brings them on the screen, whatever its height. The screen
 * here is mdpi, one pixel to a dp, and 300 dp tall: shorter than the panel's text, as any phone is
 * once the font is large.
 */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w800dp-h300dp-land-mdpi")
class GameHelpTest {
    private val context: Context get() = RuntimeEnvironment.getApplication()
    private val store get() = context.getSharedPreferences("mw2", Context.MODE_PRIVATE)

    @Before
    fun anEmptyFile() {
        store.edit().clear().commit()
    }

    private fun open(height: Int): Triple<FrameLayout, GameHelp, Prefs> {
        val prefs = Prefs(context)
        val host = FrameLayout(context)
        val help = GameHelp(context, host, prefs) {}
        help.openUnlessSeen()
        host.measure(
            View.MeasureSpec.makeMeasureSpec(800, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY),
        )
        host.layout(0, 0, 800, height)
        return Triple(host, help, prefs)
    }

    private fun descendants(view: View): Sequence<View> =
        sequenceOf(view) + if (view is ViewGroup) (0 until view.childCount).asSequence().flatMap { descendants(view.getChildAt(it)) } else emptySequence()

    private fun button(host: View, text: Int): TextView {
        val label = context.getString(text)
        return descendants(host).filterIsInstance<TextView>().first { it.text.toString() == label }
    }

    private fun scrollOf(host: View): ScrollView = descendants(host).filterIsInstance<ScrollView>().single()

    @Test
    fun bothButtonsAreInsideTheScrollingPanel() {
        val (host, _, _) = open(300)
        val scroll = scrollOf(host)
        for (text in listOf(R.string.game_help_ok, R.string.dont_show_again)) {
            var parent = button(host, text).parent
            while (parent != null && parent !== scroll) parent = parent.parent
            assertNotNull("the button is inside the ScrollView", parent)
        }
    }

    @Test
    fun theScrollingViewFitsTheScreenWhereThePanelDoesNot() {
        val (host, _, _) = open(300)
        val scroll = scrollOf(host)
        val content = scroll.getChildAt(0)
        assertTrue("the view is no taller than the screen (${scroll.height})", scroll.height <= 300)
        assertTrue("the panel (${content.height}) is taller than the screen, as on the K56", content.height > 300)
    }

    @Test
    fun scrollingToTheEndBringsBothButtonsOnTheScreen() {
        val (host, _, _) = open(300)
        val scroll = scrollOf(host)
        val content = scroll.getChildAt(0)
        scroll.scrollTo(0, content.height - scroll.height)
        for (text in listOf(R.string.game_help_ok, R.string.dont_show_again)) {
            val button = button(host, text)
            val rect = Rect(0, 0, button.width, button.height)
            scroll.offsetDescendantRectToMyCoords(button, rect)
            assertTrue("${button.text} starts on the screen", rect.top - scroll.scrollY >= 0)
            assertTrue("${button.text} ends on the screen", rect.bottom - scroll.scrollY <= scroll.height)
        }
    }

    @Test
    fun aTallScreenNeedsNoScrolling() {
        val (host, _, _) = open(2000)
        val scroll = scrollOf(host)
        assertEquals("the whole panel is shown", scroll.getChildAt(0).height, scroll.height)
    }

    @Test
    fun theButtonsStillCloseIt() {
        val (host, help, prefs) = open(300)
        button(host, R.string.game_help_ok).performClick()
        assertFalse(help.isOpen)
        assertFalse(prefs.seenGameHelp)

        help.openUnlessSeen()
        assertTrue(help.isOpen)
        button(host, R.string.dont_show_again).performClick()
        assertFalse(help.isOpen)
        assertTrue(prefs.seenGameHelp)
    }
}
