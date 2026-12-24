package com.hexadecinull.vineos.bridge

import java.io.File

/**
 * Pure parser and policy helpers for the guest->host sensor demand file (`sensors.demand`).
 *
 * Format written atomically by the guest sensors HAL:
 * ```
 * v1 <boottime_ns>
 * <sensor_type> <period_us>
 * ...
 * ```
 *
 * Returning `null` from [parse] means the file is absent or unreadable/invalid, so the host
 * falls back to legacy registration for that instance. A valid `v1` file with zero entries means
 * an updated guest HAL is running with no active listeners.
 */
object SensorDemand {
    const val FILE_NAME = "sensors.demand"
    const val HEADER_PREFIX = "v1 "
    const val MIN_PERIOD_US = 20_000
    const val MAX_PERIOD_US = 1_000_000
    const val LEGACY_FALLBACK_PERIOD_US = 200_000
    const val DEFAULT_MAX_AGE_NS = 10_000_000_000L

    data class Demand(
        val timestampNs: Long,
        val activePeriodsUs: Map<Int, Int>,
    )

    data class RegistrationPlan(
        val shmModeActive: Boolean,
        val periodsUs: Map<Int, Int>,
        val instanceShmModes: List<Boolean> = emptyList(),
    )

    fun parse(text: String): Demand? {
        val lines = text.lineSequence()
            .map { it.trim() }
            .filter { it.isNotEmpty() }
            .toList()
        if (lines.isEmpty()) return null

        val header = lines[0]
        if (!header.startsWith(HEADER_PREFIX)) return null
        val timestampNs = header.removePrefix(HEADER_PREFIX).trim().toLongOrNull() ?: return null

        val active = LinkedHashMap<Int, Int>()
        for (i in 1 until lines.size) {
            val parts = lines[i].split(WHITESPACE_REGEX)
            if (parts.size != 2) continue
            val type = parts[0].toIntOrNull() ?: continue
            val rawPeriodUs = parts[1].toIntOrNull() ?: continue
            if (type <= 0) continue
            val clamped = normalizePeriodUs(rawPeriodUs)
            val prev = active[type]
            active[type] = if (prev == null) clamped else minOf(prev, clamped)
        }
        return Demand(timestampNs = timestampNs, activePeriodsUs = active)
    }

    fun readFile(runDir: File): Demand? {
        val file = File(runDir, FILE_NAME)
        if (!file.isFile) return null
        return runCatching { parse(file.readText(Charsets.UTF_8)) }.getOrNull()
    }

    fun clearFile(runDir: File): Boolean {
        val file = File(runDir, FILE_NAME)
        if (!file.exists()) return false
        return runCatching { file.delete() }.getOrDefault(false)
    }

    /**
     * Returns true if [demand]'s CLOCK_BOOTTIME heartbeat is within [maxAgeNs] of [nowBootNs]
     * and not in the future (which would indicate a previous boot or corrupt timestamp).
     */
    fun isFresh(
        demand: Demand,
        nowBootNs: Long,
        maxAgeNs: Long = DEFAULT_MAX_AGE_NS,
    ): Boolean {
        if (demand.timestampNs <= 0L) return false
        val ageNs = nowBootNs - demand.timestampNs
        return ageNs in 0L..maxAgeNs
    }

    fun usesShmMode(demand: Demand?): Boolean = demand != null

    fun normalizePeriodUs(
        periodUs: Int,
        minPeriodUs: Int = MIN_PERIOD_US,
        maxPeriodUs: Int = MAX_PERIOD_US,
    ): Int = periodUs.coerceIn(minPeriodUs, maxPeriodUs)

    /**
     * Resolves the sensor listener registration map across all active instances.
     *
     * - If NO instance has a valid `sensors.demand` file, falls back to legacy mode:
     *   registers all [trackedTypes] at [legacyPeriodUs].
     * - If ALL instances have a valid `sensors.demand` file, registers only the union of
     *   requested sensor types at the fastest (minimum) requested period across instances.
     *   When no guest app is listening, returns an empty map so all listeners are released.
     * - If mixed (some updated, some legacy), ensures every tracked sensor is at least
     *   registered at [legacyPeriodUs] and upgrades any demanded sensor to its faster rate.
     * - If [nowBootNs] is provided, any demand whose heartbeat is expired or from another boot
     *   is ignored for sensor registration (treated as zero active listeners, NOT as legacy).
     */
    fun resolveRegistration(
        demands: List<Demand?>,
        trackedTypes: IntArray,
        legacyPeriodUs: Int = LEGACY_FALLBACK_PERIOD_US,
        nowBootNs: Long? = null,
        maxAgeNs: Long = DEFAULT_MAX_AGE_NS,
    ): RegistrationPlan {
        if (demands.isEmpty()) {
            return RegistrationPlan(
                shmModeActive = false,
                periodsUs = emptyMap(),
                instanceShmModes = emptyList(),
            )
        }

        val trackedSet = trackedTypes.toHashSet()
        val anyValidDemand = demands.any { it != null }
        val anyLegacyInstance = demands.any { it == null }
        val instanceShmModes = demands.map { usesShmMode(it) }

        val merged = LinkedHashMap<Int, Int>()
        if (anyLegacyInstance) {
            for (type in trackedTypes) {
                merged[type] = legacyPeriodUs
            }
        }
        for (demand in demands) {
            if (demand == null) continue
            if (nowBootNs != null && !isFresh(demand, nowBootNs, maxAgeNs)) continue
            for ((type, periodUs) in demand.activePeriodsUs) {
                if (!trackedSet.contains(type)) continue
                val normalized = normalizePeriodUs(periodUs)
                val prev = merged[type]
                merged[type] = if (prev == null) normalized else minOf(prev, normalized)
            }
        }

        return RegistrationPlan(
            shmModeActive = anyValidDemand,
            periodsUs = merged,
            instanceShmModes = instanceShmModes,
        )
    }

    fun shouldReregister(
        current: Map<Int, Int>,
        desired: Map<Int, Int>,
    ): Boolean = current != desired

    private val WHITESPACE_REGEX = Regex("\\s+")
}
