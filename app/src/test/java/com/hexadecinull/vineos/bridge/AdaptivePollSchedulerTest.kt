package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertEquals
import org.junit.Test

class AdaptivePollSchedulerTest {
    @Test
    fun noActiveInstancesUsesIdleIntervalAndResetsBackoff() {
        val scheduler = AdaptivePollScheduler()
        assertEquals(
            AdaptivePollScheduler.DEFAULT_ACTIVE_NORMAL_MS,
            scheduler.nextDelayMs(hasActiveInstances = true, hadRequest = false, stateChanged = false, uiInForeground = false),
        )
        assertEquals(
            2_000L,
            scheduler.nextDelayMs(hasActiveInstances = true, hadRequest = false, stateChanged = false, uiInForeground = false),
        )
        assertEquals(
            AdaptivePollScheduler.DEFAULT_IDLE_NO_INSTANCE_MS,
            scheduler.nextDelayMs(hasActiveInstances = false, hadRequest = false, stateChanged = false, uiInForeground = false),
        )
        assertEquals(
            1_000L,
            scheduler.nextDelayMs(hasActiveInstances = true, hadRequest = false, stateChanged = false, uiInForeground = false),
        )
    }

    @Test
    fun backsOffInBackgroundUpToCap() {
        val scheduler = AdaptivePollScheduler()
        assertEquals(1_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(2_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(4_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(5_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(5_000L, scheduler.nextDelayMs(true, false, false, false))
    }

    @Test
    fun capsBackoffLowerInForeground() {
        val scheduler = AdaptivePollScheduler()
        assertEquals(1_000L, scheduler.nextDelayMs(true, false, false, true))
        assertEquals(2_000L, scheduler.nextDelayMs(true, false, false, true))
        assertEquals(2_000L, scheduler.nextDelayMs(true, false, false, true))
    }

    @Test
    fun requestUsesBurstAndResetsBackoff() {
        val scheduler = AdaptivePollScheduler()
        assertEquals(1_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(2_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(
            AdaptivePollScheduler.DEFAULT_ACTIVE_BURST_MS,
            scheduler.nextDelayMs(true, hadRequest = true, stateChanged = false, uiInForeground = false),
        )
        assertEquals(1_000L, scheduler.nextDelayMs(true, false, false, false))
    }

    @Test
    fun stateChangeUsesNormalAndResetsBackoff() {
        val scheduler = AdaptivePollScheduler()
        assertEquals(1_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(2_000L, scheduler.nextDelayMs(true, false, false, false))
        assertEquals(
            AdaptivePollScheduler.DEFAULT_ACTIVE_NORMAL_MS,
            scheduler.nextDelayMs(true, hadRequest = false, stateChanged = true, uiInForeground = false),
        )
        assertEquals(1_000L, scheduler.nextDelayMs(true, false, false, false))
    }
}
