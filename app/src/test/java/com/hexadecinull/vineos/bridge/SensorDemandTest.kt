package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class SensorDemandTest {
    private val tracked = intArrayOf(1, 4, 2, 5, 8, 11)

    @Test
    fun parseRejectsMissingAndMalformedInputs() {
        assertNull(SensorDemand.parse(""))
        assertNull(SensorDemand.parse("v2 123\n1 20000\n"))
        assertNull(SensorDemand.parse("v1 notanumber\n"))
    }

    @Test
    fun parseEmptyValidDemandRepresentsZeroListeners() {
        val demand = SensorDemand.parse("v1 987654321\n")
        assertNotNull(demand)
        assertEquals(987654321L, demand!!.timestampNs)
        assertTrue(demand.activePeriodsUs.isEmpty())
    }

    @Test
    fun parseClampsPeriodsAndTakesFastestDuplicate() {
        val demand =
            SensorDemand.parse(
                """
                v1 555
                1 1000
                1 50000
                4 20000
                11 5000000
                bad line
                -1 20000
                """.trimIndent(),
            )
        assertNotNull(demand)
        assertEquals(SensorDemand.MIN_PERIOD_US, demand!!.activePeriodsUs[1])
        assertEquals(20_000, demand.activePeriodsUs[4])
        assertEquals(SensorDemand.MAX_PERIOD_US, demand.activePeriodsUs[11])
        assertEquals(3, demand.activePeriodsUs.size)
    }

    @Test
    fun resolveRegistrationFallsBackWhenNoDemandFilesExist() {
        val plan = SensorDemand.resolveRegistration(listOf(null), tracked)
        assertFalse(plan.shmModeActive)
        assertEquals(tracked.size, plan.periodsUs.size)
        for (type in tracked) {
            assertEquals(SensorDemand.LEGACY_FALLBACK_PERIOD_US, plan.periodsUs[type])
        }
    }

    @Test
    fun resolveRegistrationReleasesAllWhenUpdatedGuestHasNoListeners() {
        val empty = SensorDemand.Demand(timestampNs = 10L, activePeriodsUs = emptyMap())
        val plan = SensorDemand.resolveRegistration(listOf(empty), tracked)
        assertTrue(plan.shmModeActive)
        assertTrue(plan.periodsUs.isEmpty())
    }

    @Test
    fun resolveRegistrationMergesFastestRateAcrossInstances() {
        val d1 = SensorDemand.Demand(timestampNs = 1L, activePeriodsUs = mapOf(1 to 50_000, 4 to 20_000))
        val d2 = SensorDemand.Demand(timestampNs = 2L, activePeriodsUs = mapOf(1 to 20_000, 11 to 40_000, 99 to 20_000))
        val plan = SensorDemand.resolveRegistration(listOf(d1, d2), tracked)
        assertTrue(plan.shmModeActive)
        assertEquals(mapOf(1 to 20_000, 4 to 20_000, 11 to 40_000), plan.periodsUs)
    }

    @Test
    fun resolveRegistrationHandlesMixedOldAndNewInstances() {
        val d1 = SensorDemand.Demand(timestampNs = 1L, activePeriodsUs = mapOf(1 to 20_000))
        val plan = SensorDemand.resolveRegistration(listOf(null, d1), tracked)
        assertTrue(plan.shmModeActive)
        assertEquals(20_000, plan.periodsUs[1])
        assertEquals(SensorDemand.LEGACY_FALLBACK_PERIOD_US, plan.periodsUs[4])
        assertEquals(SensorDemand.LEGACY_FALLBACK_PERIOD_US, plan.periodsUs[11])
    }

    @Test
    fun shouldReregisterDetectsTypeOrRateChanges() {
        assertFalse(SensorDemand.shouldReregister(mapOf(1 to 20_000), mapOf(1 to 20_000)))
        assertTrue(SensorDemand.shouldReregister(mapOf(1 to 20_000), mapOf(1 to 50_000)))
        assertTrue(SensorDemand.shouldReregister(mapOf(1 to 20_000), mapOf(1 to 20_000, 4 to 20_000)))
        assertTrue(SensorDemand.shouldReregister(mapOf(1 to 20_000), emptyMap()))
    }
}
