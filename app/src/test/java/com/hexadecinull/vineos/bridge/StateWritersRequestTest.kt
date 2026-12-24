package com.hexadecinull.vineos.bridge

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class StateWritersRequestTest {
    @get:Rule
    val tempFolder = TemporaryFolder()

    @Test
    fun listRequestFilesFiltersAndSortsDeterministically() {
        val runDir = tempFolder.newFolder("run")
        File(runDir, "torch.req").writeText("on")
        File(runDir, "custom.req").writeText("hello")
        File(runDir, ".hidden.req").writeText("ignored")
        File(runDir, "sensors.json").writeText("{}")
        File(runDir, "dir.req").mkdir()

        val names = StateWriters.listRequestFiles(runDir).map { it.name }
        assertEquals(listOf("custom.req", "torch.req"), names)
    }

    @Test
    fun consumeAllRequestFilesReadsAndDeletesAllReqFiles() {
        val runDir = tempFolder.newFolder("run")
        val vibrate = File(runDir, "vibrate.req").apply { writeText("  250 \n") }
        val custom = File(runDir, "custom.req").apply { writeText("ping") }
        val stateFile = File(runDir, "health.json").apply { writeText("{}") }

        val consumed = StateWriters.consumeAllRequestFiles(runDir)
        assertEquals(
            listOf("custom.req" to "ping", "vibrate.req" to "250"),
            consumed,
        )
        assertFalse(vibrate.exists())
        assertFalse(custom.exists())
        assertTrue(stateFile.exists())
    }
}
