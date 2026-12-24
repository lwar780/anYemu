package com.hexadecinull.vineos.bridge

/**
 * Computes adaptive poll delays for [HostHardwareBridge] to balance responsiveness
 * with minimal battery usage when idle or backgrounded.
 */
class AdaptivePollScheduler(
    private val idleNoInstanceMs: Long = DEFAULT_IDLE_NO_INSTANCE_MS,
    private val activeBurstMs: Long = DEFAULT_ACTIVE_BURST_MS,
    private val activeNormalMs: Long = DEFAULT_ACTIVE_NORMAL_MS,
    private val foregroundMaxBackoffMs: Long = DEFAULT_FOREGROUND_MAX_BACKOFF_MS,
    private val backgroundMaxBackoffMs: Long = DEFAULT_BACKGROUND_MAX_BACKOFF_MS,
    private val backoffStepsMs: LongArray = DEFAULT_BACKOFF_STEPS_MS,
) {
    private var idleStreak = 0

    @Synchronized
    fun nextDelayMs(hasActiveInstances: Boolean, hadRequest: Boolean, stateChanged: Boolean, uiInForeground: Boolean): Long {
        if (!hasActiveInstances) {
            idleStreak = 0
            return idleNoInstanceMs
        }

        if (hadRequest) {
            idleStreak = 0
            return activeBurstMs
        }

        if (stateChanged) {
            idleStreak = 0
            return activeNormalMs
        }

        val stepIndex = idleStreak.coerceAtMost(backoffStepsMs.lastIndex)
        val rawDelay = backoffStepsMs[stepIndex]
        if (idleStreak < backoffStepsMs.lastIndex) {
            idleStreak++
        }
        val cap = if (uiInForeground) foregroundMaxBackoffMs else backgroundMaxBackoffMs
        return rawDelay.coerceAtMost(cap)
    }

    @Synchronized
    fun reset() {
        idleStreak = 0
    }

    companion object {
        const val DEFAULT_IDLE_NO_INSTANCE_MS = 10_000L
        const val DEFAULT_ACTIVE_BURST_MS = 500L
        const val DEFAULT_ACTIVE_NORMAL_MS = 1_000L
        const val DEFAULT_FOREGROUND_MAX_BACKOFF_MS = 2_000L
        const val DEFAULT_BACKGROUND_MAX_BACKOFF_MS = 5_000L
        val DEFAULT_BACKOFF_STEPS_MS = longArrayOf(1_000L, 2_000L, 4_000L, 5_000L)
    }
}
