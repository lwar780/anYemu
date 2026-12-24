package com.hexadecinull.vineos.bridge

import java.io.File
import java.io.StringReader
import java.io.StringWriter
import java.util.Properties

/**
 * Crash-safe, file-backed store for bridge and foreground-service state that must survive
 * process restarts without requiring Android SharedPreferences or test infrastructure.
 */
class BridgeStateStore(filesDir: File, fileName: String = DEFAULT_FILE_NAME) {
    private val stateFile = File(filesDir, fileName)

    data class BridgeState(val instanceRunning: Boolean = false, val runningCount: Int = 0, val torchOwnedOn: Boolean = false)

    @Synchronized
    fun load(): BridgeState {
        if (!stateFile.isFile) return BridgeState()
        return runCatching {
            val props = Properties()
            props.load(StringReader(stateFile.readText(Charsets.UTF_8)))
            val runningCount = props.getProperty(KEY_RUNNING_COUNT)?.toIntOrNull()?.coerceAtLeast(0) ?: 0
            val instanceRunning = props.getProperty(KEY_INSTANCE_RUNNING)?.toBooleanStrictOrNull() ?: (runningCount > 0)
            val torchOwnedOn = props.getProperty(KEY_TORCH_OWNED_ON)?.toBooleanStrictOrNull() ?: false
            BridgeState(
                instanceRunning = instanceRunning && runningCount > 0,
                runningCount = if (instanceRunning) runningCount else 0,
                torchOwnedOn = torchOwnedOn,
            )
        }.getOrDefault(BridgeState())
    }

    @Synchronized
    fun save(state: BridgeState): Boolean {
        val normalizedCount = if (state.instanceRunning) state.runningCount.coerceAtLeast(1) else 0
        val props = Properties().apply {
            setProperty(KEY_INSTANCE_RUNNING, state.instanceRunning.toString())
            setProperty(KEY_RUNNING_COUNT, normalizedCount.toString())
            setProperty(KEY_TORCH_OWNED_ON, state.torchOwnedOn.toString())
        }
        val writer = StringWriter()
        props.store(writer, "VineOS bridge state")
        return StateWriters.writeAtomicText(stateFile, writer.toString())
    }

    @Synchronized
    fun updateInstanceState(runningCount: Int): BridgeState {
        val current = load()
        val safeCount = runningCount.coerceAtLeast(0)
        val updated = current.copy(
            instanceRunning = safeCount > 0,
            runningCount = safeCount,
        )
        save(updated)
        return updated
    }

    @Synchronized
    fun setTorchOwnedOn(on: Boolean): BridgeState {
        val current = load()
        if (current.torchOwnedOn == on) return current
        val updated = current.copy(torchOwnedOn = on)
        save(updated)
        return updated
    }

    @Synchronized
    fun clear(): Boolean = if (stateFile.exists()) {
        stateFile.delete()
    } else {
        true
    }

    companion object {
        const val DEFAULT_FILE_NAME = "bridge_state.properties"
        private const val KEY_INSTANCE_RUNNING = "instance_running"
        private const val KEY_RUNNING_COUNT = "running_count"
        private const val KEY_TORCH_OWNED_ON = "torch_owned_on"
    }
}
