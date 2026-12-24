package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class BridgeStateStoreTest {
    @get:Rule
    val tempFolder = TemporaryFolder()

    @Test
    fun missingFileReturnsDefaults() {
        val store = BridgeStateStore(tempFolder.root)
        val state = store.load()
        assertFalse(state.instanceRunning)
        assertEquals(0, state.runningCount)
        assertFalse(state.torchOwnedOn)
    }

    @Test
    fun persistsAndRestoresInstanceAndTorchState() {
        val store1 = BridgeStateStore(tempFolder.root)
        store1.updateInstanceState(2)
        store1.setTorchOwnedOn(true)

        val store2 = BridgeStateStore(tempFolder.root)
        val loaded = store2.load()
        assertTrue(loaded.instanceRunning)
        assertEquals(2, loaded.runningCount)
        assertTrue(loaded.torchOwnedOn)
    }

    @Test
    fun updatingCountToZeroClearsInstanceRunningButPreservesTorchFlagUntilCleared() {
        val store = BridgeStateStore(tempFolder.root)
        store.updateInstanceState(1)
        store.setTorchOwnedOn(true)

        store.updateInstanceState(0)
        val afterStop = store.load()
        assertFalse(afterStop.instanceRunning)
        assertEquals(0, afterStop.runningCount)
        assertTrue(afterStop.torchOwnedOn)

        store.setTorchOwnedOn(false)
        assertFalse(store.load().torchOwnedOn)
    }

    @Test
    fun corruptFileFallsBackToDefaults() {
        val file = tempFolder.newFile(BridgeStateStore.DEFAULT_FILE_NAME)
        file.writeText("instance_running=notabool\nrunning_count=abc\ntorch_owned_on=nope\n")

        val store = BridgeStateStore(tempFolder.root)
        val loaded = store.load()
        assertFalse(loaded.instanceRunning)
        assertEquals(0, loaded.runningCount)
        assertFalse(loaded.torchOwnedOn)
    }
}
