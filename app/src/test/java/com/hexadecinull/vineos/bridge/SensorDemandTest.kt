package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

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
    fun isFreshEnforcesHeartbeatWindowAndRejectsFutureOrNonPositiveTimestamps() {
        val maxAge = 10_000_000_000L
        val now = 50_000_000_000L
        assertTrue(SensorDemand.isFresh(SensorDemand.Demand(now, emptyMap()), now, maxAge))
        assertTrue(SensorDemand.isFresh(SensorDemand.Demand(now - maxAge, emptyMap()), now, maxAge))
        assertFalse(SensorDemand.isFresh(SensorDemand.Demand(now - maxAge - 1L, emptyMap()), now, maxAge))
        assertFalse(SensorDemand.isFresh(SensorDemand.Demand(now + 1L, emptyMap()), now, maxAge))
        assertFalse(SensorDemand.isFresh(SensorDemand.Demand(0L, emptyMap()), now, maxAge))
        assertFalse(SensorDemand.isFresh(SensorDemand.Demand(-100L, emptyMap()), now, maxAge))
    }

    @Test
    fun clearFileDeletesExistingDemandFile() {
        val dir = Files.createTempDirectory("vine_sensor_demand_test").toFile()
        try {
            assertFalse(SensorDemand.clearFile(dir))
            val demandFile = File(dir, SensorDemand.FILE_NAME)
            demandFile.writeText("v1 12345\n1 20000\n", Charsets.UTF_8)
            assertTrue(demandFile.isFile)
            assertTrue(SensorDemand.clearFile(dir))
            assertFalse(demandFile.exists())
            assertFalse(SensorDemand.clearFile(dir))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun resolveRegistrationFallsBackWhenNoDemandFilesExist() {
        val plan = SensorDemand.resolveRegistration(listOf(null), tracked)
        assertFalse(plan.shmModeActive)
        assertEquals(listOf(false), plan.instanceShmModes)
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
        assertEquals(listOf(true), plan.instanceShmModes)
        assertTrue(plan.periodsUs.isEmpty())
    }

    @Test
    fun resolveRegistrationIgnoresExpiredDemandWithoutLegacyFallback() {
        val now = 20_000_000_000L
        val stale = SensorDemand.Demand(timestampNs = 5_000_000_000L, activePeriodsUs = mapOf(1 to 20_000, 4 to 20_000))
        val plan =
            SensorDemand.resolveRegistration(
                demands = listOf(stale),
                trackedTypes = tracked,
                nowBootNs = now,
                maxAgeNs = 10_000_000_000L,
            )
        assertTrue(plan.shmModeActive)
        assertEquals(listOf(true), plan.instanceShmModes)
        assertTrue(plan.periodsUs.isEmpty())
    }

    @Test
    fun resolveRegistrationMergesFreshDemandAndIgnoresExpiredSibling() {
        val now = 20_000_000_000L
        val stale = SensorDemand.Demand(timestampNs = 1_000_000_000L, activePeriodsUs = mapOf(4 to 20_000))
        val fresh = SensorDemand.Demand(timestampNs = 18_000_000_000L, activePeriodsUs = mapOf(1 to 40_000))
        val plan =
            SensorDemand.resolveRegistration(
                demands = listOf(stale, fresh),
                trackedTypes = tracked,
                nowBootNs = now,
                maxAgeNs = 10_000_000_000L,
            )
        assertEquals(listOf(true, true), plan.instanceShmModes)
        assertEquals(mapOf(1 to 40_000), plan.periodsUs)
    }

    @Test
    fun resolveRegistrationMergesFastestRateAcrossInstances() {
        val d1 = SensorDemand.Demand(timestampNs = 1L, activePeriodsUs = mapOf(1 to 50_000, 4 to 20_000))
        val d2 = SensorDemand.Demand(timestampNs = 2L, activePeriodsUs = mapOf(1 to 20_000, 11 to 40_000, 99 to 20_000))
        val plan = SensorDemand.resolveRegistration(listOf(d1, d2), tracked)
        assertTrue(plan.shmModeActive)
        assertEquals(listOf(true, true), plan.instanceShmModes)
        assertEquals(mapOf(1 to 20_000, 4 to 20_000, 11 to 40_000), plan.periodsUs)
    }

    @Test
    fun resolveRegistrationHandlesMixedOldAndNewInstancesPerInstance() {
        val d1 = SensorDemand.Demand(timestampNs = 1L, activePeriodsUs = mapOf(1 to 20_000))
        val plan = SensorDemand.resolveRegistration(listOf(null, d1), tracked)
        assertTrue(plan.shmModeActive)
        assertEquals(listOf(false, true), plan.instanceShmModes)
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
