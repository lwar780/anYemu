package com.hexadecinull.vineos.bridge

import kotlin.math.sqrt

/**
 * Pure Kotlin detector for a Moto-style "chop-chop" double-shake gesture.
 *
 * Uses a low-pass gravity estimate (updated only when acceleration is not spiking) to isolate
 * dynamic linear acceleration from gravity, then requires at least [requiredReversals] strong
 * direction reversals above [thresholdMs2] within [windowMs]. After firing, ignores further
 * triggers for [cooldownMs].
 */
class ShakeDetector(
    private val thresholdMs2: Float = DEFAULT_THRESHOLD_MS2,
    private val windowMs: Long = DEFAULT_WINDOW_MS,
    private val requiredReversals: Int = DEFAULT_REQUIRED_REVERSALS,
    private val cooldownMs: Long = DEFAULT_COOLDOWN_MS,
    private val gravityAlpha: Float = DEFAULT_GRAVITY_ALPHA,
    private val reversalCosThreshold: Float = DEFAULT_REVERSAL_COS_THRESHOLD,
) {
    private var gravityInitialized = false
    private var gravityX = 0f
    private var gravityY = 0f
    private var gravityZ = 0f

    private var hasPeak = false
    private var peakDirX = 0f
    private var peakDirY = 0f
    private var peakDirZ = 0f
    private var firstPeakMs = 0L
    private var reversals = 0

    private var hasFired = false
    private var lastFireMs = 0L

    /**
     * Feeds a single accelerometer sample (m/s², timestamp in milliseconds).
     *
     * Returns `true` on the sample that completes a valid shake gesture.
     */
    fun feed(
        tMs: Long,
        x: Float,
        y: Float,
        z: Float,
    ): Boolean {
        val rawMag = sqrt(x * x + y * y + z * z)
        if (!gravityInitialized && rawMag <= GRAVITY_INIT_MAX_MS2) {
            gravityX = x
            gravityY = y
            gravityZ = z
            gravityInitialized = true
        }

        val lx = x - gravityX
        val ly = y - gravityY
        val lz = z - gravityZ
        val linearMag = sqrt(lx * lx + ly * ly + lz * lz)

        // Adapt gravity slowly during calm periods so tilts do not look like shakes,
        // without letting sharp chop peaks corrupt the baseline.
        if (gravityInitialized && linearMag < thresholdMs2 * 0.5f) {
            val oneMinusAlpha = 1f - gravityAlpha
            gravityX = gravityAlpha * gravityX + oneMinusAlpha * x
            gravityY = gravityAlpha * gravityY + oneMinusAlpha * y
            gravityZ = gravityAlpha * gravityZ + oneMinusAlpha * z
        }

        if (hasFired && tMs - lastFireMs < cooldownMs) {
            return false
        }

        if (hasPeak && tMs - firstPeakMs > windowMs) {
            hasPeak = false
            reversals = 0
        }

        if (linearMag < thresholdMs2) {
            return false
        }

        val dirX = lx / linearMag
        val dirY = ly / linearMag
        val dirZ = lz / linearMag

        if (!hasPeak) {
            hasPeak = true
            peakDirX = dirX
            peakDirY = dirY
            peakDirZ = dirZ
            firstPeakMs = tMs
            reversals = 0
            return false
        }

        val cosAngle = peakDirX * dirX + peakDirY * dirY + peakDirZ * dirZ
        if (cosAngle <= reversalCosThreshold) {
            reversals++
            peakDirX = dirX
            peakDirY = dirY
            peakDirZ = dirZ
            if (reversals >= requiredReversals) {
                hasFired = true
                lastFireMs = tMs
                hasPeak = false
                reversals = 0
                return true
            }
        }

        return false
    }

    /**
     * Clears gesture state, cooldown, and the learned gravity baseline.
     */
    fun reset() {
        gravityInitialized = false
        gravityX = 0f
        gravityY = 0f
        gravityZ = 0f
        hasPeak = false
        peakDirX = 0f
        peakDirY = 0f
        peakDirZ = 0f
        firstPeakMs = 0L
        reversals = 0
        hasFired = false
        lastFireMs = 0L
    }

    companion object {
        /** Minimum dynamic acceleration above gravity (~2.5 g) required for a peak. */
        const val DEFAULT_THRESHOLD_MS2 = 25.0f

        /** Maximum time span (ms) from the first peak to the final reversal. */
        const val DEFAULT_WINDOW_MS = 350L

        /** Minimum number of strong direction reversals required to fire. */
        const val DEFAULT_REQUIRED_REVERSALS = 2

        /** Minimum cooldown (ms) between consecutive shake triggers. */
        const val DEFAULT_COOLDOWN_MS = 1_200L

        /** Low-pass filter smoothing factor for the resting gravity estimate. */
        const val DEFAULT_GRAVITY_ALPHA = 0.9f

        /** Maximum dot-product cosine (~120° angle) to count two peaks as a reversal. */
        const val DEFAULT_REVERSAL_COS_THRESHOLD = -0.5f

        /** Upper magnitude bound (m/s²) to accept the initial calm gravity baseline. */
        private const val GRAVITY_INIT_MAX_MS2 = 15.0f
    }
}
