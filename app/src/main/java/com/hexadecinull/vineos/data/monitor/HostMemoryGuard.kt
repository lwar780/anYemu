package com.hexadecinull.vineos.data.monitor

/**
 * Host memory pressure level reported by [HostMemoryGuard].
 */
enum class MemoryPressureLevel {
    NONE,
    WARN,
    CRITICAL,
}

/**
 * Android-free representation of `ComponentCallbacks2.onTrimMemory` severity.
 */
enum class TrimSignal {
    NONE,
    LOW,
    CRITICAL,
}

/**
 * Snapshot of host memory state fed into [HostMemoryGuard.evaluate].
 */
data class HostMemoryInput(
    val availMemBytes: Long,
    val totalMemBytes: Long,
    val lowMemory: Boolean,
    val thresholdBytes: Long,
    val runningInstances: List<String>,
    val trimSignal: TrimSignal = TrimSignal.NONE,
    val nowMs: Long,
)

/**
 * Result of evaluating host memory pressure.
 *
 * [level] reflects the current pressure state with hysteresis applied.
 * [shouldNotify] is true only when a user-facing prompt should be posted
 * (first alert, escalation, or after [HostMemoryGuard.cooldownMs] has elapsed).
 */
data class MemoryGuardDecision(
    val level: MemoryPressureLevel,
    val shouldNotify: Boolean,
)

/**
 * Pure-Kotlin memory pressure detector with hysteresis and alert cooldown.
 *
 * Never stops guests on its own; callers only use the decision to prompt the user.
 */
class HostMemoryGuard(
    private val warnEnterRatio: Double = DEFAULT_WARN_ENTER_RATIO,
    private val warnExitRatio: Double = DEFAULT_WARN_EXIT_RATIO,
    private val criticalEnterRatio: Double = DEFAULT_CRITICAL_ENTER_RATIO,
    private val criticalExitRatio: Double = DEFAULT_CRITICAL_EXIT_RATIO,
    val cooldownMs: Long = DEFAULT_COOLDOWN_MS,
) {
    init {
        require(criticalEnterRatio in 0.0..1.0) { "criticalEnterRatio must be in [0, 1]" }
        require(criticalExitRatio in criticalEnterRatio..1.0) { "criticalExitRatio must be >= criticalEnterRatio" }
        require(warnEnterRatio in criticalEnterRatio..1.0) { "warnEnterRatio must be >= criticalEnterRatio" }
        require(warnExitRatio in warnEnterRatio..1.0) { "warnExitRatio must be >= warnEnterRatio" }
        require(cooldownMs >= 0L) { "cooldownMs must be >= 0" }
    }

    private var currentLevel: MemoryPressureLevel = MemoryPressureLevel.NONE
    private var lastAlertLevel: MemoryPressureLevel = MemoryPressureLevel.NONE
    private var lastAlertMs: Long = 0L

    @Synchronized
    fun evaluate(input: HostMemoryInput): MemoryGuardDecision {
        if (input.runningInstances.isEmpty()) {
            reset()
            return MemoryGuardDecision(MemoryPressureLevel.NONE, shouldNotify = false)
        }

        val nextLevel = computeNextLevel(input)
        currentLevel = nextLevel

        if (nextLevel == MemoryPressureLevel.NONE) {
            return MemoryGuardDecision(MemoryPressureLevel.NONE, shouldNotify = false)
        }

        val escalating = nextLevel.ordinal > lastAlertLevel.ordinal
        val firstOrClockReset = lastAlertMs <= 0L || input.nowMs < lastAlertMs
        val cooldownElapsed = input.nowMs - lastAlertMs >= cooldownMs
        val shouldNotify = escalating || firstOrClockReset || cooldownElapsed

        if (shouldNotify) {
            lastAlertMs = input.nowMs
            lastAlertLevel = nextLevel
        }

        return MemoryGuardDecision(nextLevel, shouldNotify)
    }

    @Synchronized
    fun reset() {
        currentLevel = MemoryPressureLevel.NONE
        lastAlertLevel = MemoryPressureLevel.NONE
        lastAlertMs = 0L
    }

    private fun computeNextLevel(input: HostMemoryInput): MemoryPressureLevel {
        val hasTotal = input.totalMemBytes > 0L
        val availRatio =
            if (hasTotal) {
                (input.availMemBytes.toDouble() / input.totalMemBytes.toDouble()).coerceIn(0.0, 1.0)
            } else {
                1.0
            }

        val systemCritical =
            input.lowMemory ||
                input.trimSignal == TrimSignal.CRITICAL ||
                (input.thresholdBytes > 0L && input.availMemBytes <= input.thresholdBytes)

        val criticalRatioThreshold =
            if (currentLevel == MemoryPressureLevel.CRITICAL) criticalExitRatio else criticalEnterRatio
        val isCritical = systemCritical || (hasTotal && availRatio <= criticalRatioThreshold)
        if (isCritical) {
            return MemoryPressureLevel.CRITICAL
        }

        val warnRatioThreshold =
            if (currentLevel == MemoryPressureLevel.WARN || currentLevel == MemoryPressureLevel.CRITICAL) {
                warnExitRatio
            } else {
                warnEnterRatio
            }
        val isWarn = input.trimSignal == TrimSignal.LOW || (hasTotal && availRatio <= warnRatioThreshold)
        return if (isWarn) MemoryPressureLevel.WARN else MemoryPressureLevel.NONE
    }

    companion object {
        const val DEFAULT_WARN_ENTER_RATIO = 0.18
        const val DEFAULT_WARN_EXIT_RATIO = 0.22
        const val DEFAULT_CRITICAL_ENTER_RATIO = 0.10
        const val DEFAULT_CRITICAL_EXIT_RATIO = 0.14
        const val DEFAULT_COOLDOWN_MS = 120_000L
    }
}
