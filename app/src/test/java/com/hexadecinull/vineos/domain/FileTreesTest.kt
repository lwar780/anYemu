package com.hexadecinull.vineos.domain

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.nio.file.Files

class FileTreesTest {
    @get:Rule val tmp = TemporaryFolder()

    @Test
    fun deletesTreeButNotLinkTargets() {
        val outside = tmp.newFolder("outside")
        val kept = File(outside, "keep").apply { writeText("x") }
        val root = tmp.newFolder("rootfs")
        File(root, "system/bin").mkdirs()
        File(root, "system/bin/sh").writeText("x")
        Files.createSymbolicLink(File(root, "link").toPath(), outside.toPath())
        deleteTreeNoFollow(root)
        assertFalse(root.exists())
        assertTrue(kept.exists())
    }
}
