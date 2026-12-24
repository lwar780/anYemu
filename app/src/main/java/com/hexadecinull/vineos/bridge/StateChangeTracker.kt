package com.hexadecinull.vineos.bridge

/**
 * Tracks the last emitted fingerprint per state file key so unchanged payloads are not
 * rewritten on every tick, while still guaranteeing a periodic heartbeat refresh.
 */
class StateChangeTracker(private val heartbeatMs: Long = DEFAULT_HEARTBEAT_MS) {
    private data class Entry(val fingerprint: String, val lastWrittenMs: Long)

    private val entries = HashMap<String, Entry>()

    @Synchronized
    fun shouldWrite(key: String, fingerprint: String, nowMs: Long): Boolean {
        val prev = entries[key] ?: return true
        if (prev.fingerprint != fingerprint) return true
        // Force a refresh on backwards clock jump or once the heartbeat window has elapsed.
        if (nowMs < prev.lastWrittenMs) return true
        return (nowMs - prev.lastWrittenMs) >= heartbeatMs
    }

    @Synchronized
    fun markWritten(key: String, fingerprint: String, nowMs: Long) {
        entries[key] = Entry(fingerprint = fingerprint, lastWrittenMs = nowMs)
    }

    @Synchronized
    fun clear() {
        entries.clear()
    }

    companion object {
        const val DEFAULT_HEARTBEAT_MS = 30_000L
    }
}
