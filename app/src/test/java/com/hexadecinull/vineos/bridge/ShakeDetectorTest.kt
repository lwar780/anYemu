package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ShakeDetectorTest {
    @Test
    fun firesOnChopChopSequence() {
        val detector = ShakeDetector()

        // Calm resting baseline with gravity along Z.
        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(40L, 0f, 0f, 9.81f))

        // Chop +X, reverse -X (1st reversal), reverse +X (2nd reversal) within 350 ms.
        assertFalse(detector.feed(100L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(200L, -30f, 0f, 9.81f))
        assertTrue(detector.feed(300L, 30f, 0f, 9.81f))
    }

    @Test
    fun doesNotFireOnWalkOrStepNoise() {
        val detector = ShakeDetector()

        // Resting baseline.
        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))

        // 20 steps of alternating moderate acceleration (~0.5g dynamic).
        for (i in 1..20) {
            val sign = if (i % 2 == 0) 1f else -1f
            val t = i * 250L
            assertFalse(
                "Walk noise should not trigger shake at t=$t",
                detector.feed(t, sign * 4.5f, sign * 2.5f, 9.81f + sign * 5.0f),
            )
        }
    }

    @Test
    fun doesNotFireOnSlowTilt() {
        val detector = ShakeDetector()

        // Rotate phone slowly from flat (+Z gravity) to upright (+Y gravity).
        for (step in 0..20) {
            val frac = step / 20f
            val y = 9.81f * frac
            val z = 9.81f * (1f - frac)
            assertFalse(detector.feed(step * 100L, 0f, y, z))
        }
    }

    @Test
    fun doesNotFireOnSingleDirectionMovement() {
        val detector = ShakeDetector()

        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(80L, 32f, 0f, 9.81f))
        assertFalse(detector.feed(140L, 35f, 0f, 9.81f))
        assertFalse(detector.feed(200L, 28f, 0f, 9.81f))
    }

    @Test
    fun doesNotFireWhenWindowExpires() {
        val detector = ShakeDetector()

        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(100L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(200L, -30f, 0f, 9.81f))
        // Exceeds default 350 ms window from first peak at t=100.
        assertFalse(detector.feed(500L, 30f, 0f, 9.81f))
    }

    @Test
    fun doesNotFireTwiceWithinCooldown() {
        val detector = ShakeDetector()

        // First chop-chop triggers at t=300.
        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(100L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(200L, -30f, 0f, 9.81f))
        assertTrue(detector.feed(300L, 30f, 0f, 9.81f))

        // Second chop-chop inside 1200 ms cooldown does not trigger.
        assertFalse(detector.feed(600L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(700L, -30f, 0f, 9.81f))
        assertFalse(detector.feed(800L, 30f, 0f, 9.81f))

        // Third chop-chop after cooldown expires triggers again.
        assertFalse(detector.feed(1_600L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(1_700L, -30f, 0f, 9.81f))
        assertTrue(detector.feed(1_800L, 30f, 0f, 9.81f))
    }

    @Test
    fun resetClearsPendingGestureAndCooldown() {
        val detector = ShakeDetector()

        // Fire once at t=300.
        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(100L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(200L, -30f, 0f, 9.81f))
        assertTrue(detector.feed(300L, 30f, 0f, 9.81f))

        // Reset should allow immediate re-trigger even at small timestamps.
        detector.reset()
        assertFalse(detector.feed(0L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(80L, 0f, 30f, 9.81f))
        assertFalse(detector.feed(160L, 0f, -30f, 9.81f))
        assertTrue(detector.feed(240L, 0f, 30f, 9.81f))

        // Reset should also discard a half-completed reversal sequence.
        detector.reset()
        assertFalse(detector.feed(1_000L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(1_080L, 30f, 0f, 9.81f))
        assertFalse(detector.feed(1_160L, -30f, 0f, 9.81f))
        detector.reset()
        assertFalse(detector.feed(1_200L, 0f, 0f, 9.81f))
        assertFalse(detector.feed(1_240L, 30f, 0f, 9.81f))
    }
}
