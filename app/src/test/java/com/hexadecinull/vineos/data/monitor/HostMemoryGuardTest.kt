package com.hexadecinull.vineos.data.monitor

import com.google.common.truth.Truth.assertThat
import org.junit.Test

class HostMemoryGuardTest {
    private val totalBytes = 10_000L
    private val running = listOf("inst-1")

    private fun input(
        availBytes: Long,
        totalMemBytes: Long = totalBytes,
        lowMemory: Boolean = false,
        thresholdBytes: Long = 500L,
        runningInstances: List<String> = running,
        trimSignal: TrimSignal = TrimSignal.NONE,
        nowMs: Long = 1_000L,
    ): HostMemoryInput =
        HostMemoryInput(
            availMemBytes = availBytes,
            totalMemBytes = totalMemBytes,
            lowMemory = lowMemory,
            thresholdBytes = thresholdBytes,
            runningInstances = runningInstances,
            trimSignal = trimSignal,
            nowMs = nowMs,
        )

    @Test
    fun `returns NONE and resets when no instances are running`() {
        val guard = HostMemoryGuard()

        assertThat(guard.evaluate(input(availBytes = 500L, lowMemory = true, nowMs = 1_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.CRITICAL, shouldNotify = true))

        assertThat(guard.evaluate(input(availBytes = 500L, lowMemory = true, runningInstances = emptyList(), nowMs = 2_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.NONE, shouldNotify = false))

        // After reset, next pressure event notifies immediately without waiting for cooldown.
        assertThat(guard.evaluate(input(availBytes = 1_500L, nowMs = 3_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.WARN, shouldNotify = true))
    }

    @Test
    fun `classifies NONE, WARN, and CRITICAL thresholds`() {
        val guard = HostMemoryGuard(cooldownMs = 0L)

        assertThat(guard.evaluate(input(availBytes = 3_000L, nowMs = 1_000L)).level)
            .isEqualTo(MemoryPressureLevel.NONE)
        assertThat(guard.evaluate(input(availBytes = 1_800L, nowMs = 2_000L)).level)
            .isEqualTo(MemoryPressureLevel.WARN)
        assertThat(guard.evaluate(input(availBytes = 1_000L, nowMs = 3_000L)).level)
            .isEqualTo(MemoryPressureLevel.CRITICAL)
    }

    @Test
    fun `system lowMemory, threshold, and trim signals trigger expected levels`() {
        val guard = HostMemoryGuard()

        assertThat(guard.evaluate(input(availBytes = 5_000L, trimSignal = TrimSignal.LOW, nowMs = 1_000L)).level)
            .isEqualTo(MemoryPressureLevel.WARN)

        guard.reset()
        assertThat(guard.evaluate(input(availBytes = 5_000L, trimSignal = TrimSignal.CRITICAL, nowMs = 1_000L)).level)
            .isEqualTo(MemoryPressureLevel.CRITICAL)

        guard.reset()
        assertThat(guard.evaluate(input(availBytes = 5_000L, lowMemory = true, nowMs = 1_000L)).level)
            .isEqualTo(MemoryPressureLevel.CRITICAL)

        guard.reset()
        assertThat(guard.evaluate(input(availBytes = 500L, thresholdBytes = 600L, nowMs = 1_000L)).level)
            .isEqualTo(MemoryPressureLevel.CRITICAL)
    }

    @Test
    fun `handles zero totalMemBytes without crashing`() {
        val guard = HostMemoryGuard()

        assertThat(guard.evaluate(input(availBytes = 100L, totalMemBytes = 0L, thresholdBytes = 0L, nowMs = 1_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.NONE, shouldNotify = false))
        assertThat(guard.evaluate(input(availBytes = 100L, totalMemBytes = 0L, lowMemory = true, nowMs = 2_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.CRITICAL, shouldNotify = true))
    }

    @Test
    fun `hysteresis prevents flapping around WARN and CRITICAL boundaries`() {
        val guard = HostMemoryGuard(cooldownMs = 0L)

        // Enter WARN at 18% (1800 / 10000).
        assertThat(guard.evaluate(input(availBytes = 1_800L, nowMs = 1_000L)).level)
            .isEqualTo(MemoryPressureLevel.WARN)
        // 20% is above enter (18%) but below exit (22%), so stay WARN.
        assertThat(guard.evaluate(input(availBytes = 2_000L, nowMs = 2_000L)).level)
            .isEqualTo(MemoryPressureLevel.WARN)
        // Above 22% exits WARN to NONE.
        assertThat(guard.evaluate(input(availBytes = 2_300L, nowMs = 3_000L)).level)
            .isEqualTo(MemoryPressureLevel.NONE)

        // Enter CRITICAL at 10%.
        assertThat(guard.evaluate(input(availBytes = 1_000L, nowMs = 4_000L)).level)
            .isEqualTo(MemoryPressureLevel.CRITICAL)
        // 12% is above critical enter (10%) but below critical exit (14%), so stay CRITICAL.
        assertThat(guard.evaluate(input(availBytes = 1_200L, nowMs = 5_000L)).level)
            .isEqualTo(MemoryPressureLevel.CRITICAL)
        // 16% is above critical exit (14%) and below warn exit (22%), so step down to WARN.
        assertThat(guard.evaluate(input(availBytes = 1_600L, nowMs = 6_000L)).level)
            .isEqualTo(MemoryPressureLevel.WARN)
        // 23% exits WARN to NONE.
        assertThat(guard.evaluate(input(availBytes = 2_300L, nowMs = 7_000L)).level)
            .isEqualTo(MemoryPressureLevel.NONE)
    }

    @Test
    fun `cooldown suppresses repeated alerts but allows escalation and post-cooldown notify`() {
        val guard = HostMemoryGuard(cooldownMs = 60_000L)

        // First WARN notifies.
        assertThat(guard.evaluate(input(availBytes = 1_700L, nowMs = 10_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.WARN, shouldNotify = true))
        // Repeated WARN within cooldown is suppressed.
        assertThat(guard.evaluate(input(availBytes = 1_700L, nowMs = 30_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.WARN, shouldNotify = false))
        // Escalation from WARN to CRITICAL notifies immediately even inside cooldown.
        assertThat(guard.evaluate(input(availBytes = 900L, nowMs = 35_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.CRITICAL, shouldNotify = true))
        // Repeated CRITICAL inside new cooldown is suppressed.
        assertThat(guard.evaluate(input(availBytes = 900L, nowMs = 94_999L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.CRITICAL, shouldNotify = false))
        // Once cooldown elapses, notify again.
        assertThat(guard.evaluate(input(availBytes = 900L, nowMs = 95_000L)))
            .isEqualTo(MemoryGuardDecision(MemoryPressureLevel.CRITICAL, shouldNotify = true))
    }

    @Test
    fun `backwards clock jump permits alerting again`() {
        val guard = HostMemoryGuard(cooldownMs = 60_000L)

        assertThat(guard.evaluate(input(availBytes = 1_700L, nowMs = 50_000L)).shouldNotify).isTrue()
        assertThat(guard.evaluate(input(availBytes = 1_700L, nowMs = 10_000L)).shouldNotify).isTrue()
    }
}
