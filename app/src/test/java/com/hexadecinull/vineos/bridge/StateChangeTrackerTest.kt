package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class StateChangeTrackerTest {
    @Test
    fun writesOnFirstSeenAndSkipsUnchangedWithinHeartbeat() {
        val tracker = StateChangeTracker(heartbeatMs = 30_000L)
        assertTrue(tracker.shouldWrite("a:sensors.json", "{x:1}", 1_000L))
        tracker.markWritten("a:sensors.json", "{x:1}", 1_000L)

        assertFalse(tracker.shouldWrite("a:sensors.json", "{x:1}", 5_000L))
        assertFalse(tracker.shouldWrite("a:sensors.json", "{x:1}", 30_999L))
        assertTrue(tracker.shouldWrite("a:sensors.json", "{x:1}", 31_000L))
    }

    @Test
    fun writesImmediatelyWhenFingerprintChanges() {
        val tracker = StateChangeTracker(heartbeatMs = 30_000L)
        tracker.markWritten("a:location.json", "{lat:1}", 1_000L)
        assertTrue(tracker.shouldWrite("a:location.json", "{lat:2}", 1_100L))
    }

    @Test
    fun writesOnBackwardsClockJump() {
        val tracker = StateChangeTracker(heartbeatMs = 30_000L)
        tracker.markWritten("a:health.json", "{cap:50}", 10_000L)
        assertTrue(tracker.shouldWrite("a:health.json", "{cap:50}", 9_000L))
    }

    @Test
    fun clearForcesRewrite() {
        val tracker = StateChangeTracker(heartbeatMs = 30_000L)
        tracker.markWritten("a:nfc.json", "{enabled:true}", 1_000L)
        assertFalse(tracker.shouldWrite("a:nfc.json", "{enabled:true}", 2_000L))
        tracker.clear()
        assertTrue(tracker.shouldWrite("a:nfc.json", "{enabled:true}", 2_000L))
    }
}
