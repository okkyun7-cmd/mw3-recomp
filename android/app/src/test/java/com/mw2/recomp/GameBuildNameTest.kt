package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Test

/**
 * What the build's progress line calls the library a step is at. A title
 * update that makes both executables another has a campaign library as well
 * as a multiplayer one; the first phone run of such an update's build read
 * "multiplayer with your title update" for the campaign's too.
 */
class GameBuildNameTest {
    @Test
    fun theUpdatesCampaignIsNotCalledTheMultiplayer() =
        assertEquals(R.string.build_name_update_campaign, GameBuildService.buildName(fromUpdate = true, multiplayer = false, updateCampaign = true))

    @Test
    fun theUpdatesMultiplayerKeepsItsName() =
        assertEquals(R.string.build_name_update, GameBuildService.buildName(fromUpdate = true, multiplayer = false, updateCampaign = false))

    @Test
    fun theDiscsTitlesKeepTheirNames() {
        assertEquals(R.string.build_name_multiplayer, GameBuildService.buildName(fromUpdate = false, multiplayer = true, updateCampaign = false))
        assertEquals(R.string.build_name_campaign, GameBuildService.buildName(fromUpdate = false, multiplayer = false, updateCampaign = false))
    }
}
