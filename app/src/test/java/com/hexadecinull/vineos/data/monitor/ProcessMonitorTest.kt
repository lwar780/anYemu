package com.hexadecinull.vineos.data.monitor

import com.google.common.truth.Truth.assertThat
import java.io.File
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class ProcessMonitorTest {

    @get:Rule
    val tempFolder = TemporaryFolder()

    private val ownPid = 1000
    private val ownUid = 10234

    private fun writeProc(
        procRoot: File,
        pid: Int,
        ppid: Int,
        uid: Int = ownUid,
        name: String,
        state: String = "S (sleeping)",
        rssKb: Long? = 1024L,
        threads: Int? = 2,
        cmdline: String? = null,
        statContent: String? = null
    ) {
        val dir = File(procRoot, pid.toString()).apply { mkdirs() }
        val status = buildString {
            appendLine("Name:\t$name")
            appendLine("State:\t$state")
            appendLine("PPid:\t$ppid")
            appendLine("Uid:\t$uid\t$uid\t$uid\t$uid")
            if (rssKb != null) appendLine("VmRSS:\t$rssKb kB")
            if (threads != null) appendLine("Threads:\t$threads")
        }
        File(dir, "status").writeText(status)
        if (cmdline != null) {
            File(dir, "cmdline").writeBytes(cmdline.toByteArray(Charsets.UTF_8))
        }
        if (statContent != null) {
            File(dir, "stat").writeText(statContent)
        }
    }

    @Test
    fun `enumerates only own uid and ignores non-numeric dirs`() {
        val procRoot = tempFolder.newFolder("proc")
        File(procRoot, "self").mkdirs()
        File(procRoot, "net").mkdirs()
        File(procRoot, "9999").mkdirs() // missing status file

        writeProc(procRoot, pid = ownPid, ppid = 500, uid = ownUid, name = "vineos")
        writeProc(procRoot, pid = 1001, ppid = ownPid, uid = ownUid, name = "libvine_helper.so")
        writeProc(procRoot, pid = 2000, ppid = 1, uid = 0, name = "init")

        val snap = ProcessMonitor.snapshotFrom(procRoot, ownPid, ownUid)
        assertThat(snap.processes.map { it.pid }).containsExactly(ownPid, 1001)
    }

    @Test
    fun `parses cmdline nul bytes and falls back to stat for missing status fields`() {
        val procRoot = tempFolder.newFolder("proc")
        // Build a stat line with 24+ fields; comm has spaces and parens.
        // After ") ": [0]=state [1]=ppid ... [17]=num_threads ... [21]=rss(pages)
        val after = MutableList(24) { "0" }.also {
            it[0] = "R"
            it[1] = ownPid.toString()
            it[17] = "5"
            it[21] = "250" // 250 * 4KB = 1000KB
        }.joinToString(" ")
        writeProc(
            procRoot = procRoot,
            pid = 1005,
            ppid = ownPid,
            name = "myworker",
            rssKb = null,
            threads = null,
            cmdline = "/data/app/libvine_helper.so\u0000--mode\u0000rootless\u0000",
            statContent = "1005 (my (worker)) $after"
        )

        val snap = ProcessMonitor.snapshotFrom(procRoot, ownPid, ownUid)
        val info = snap.processes.single()
        assertThat(info.cmdline).isEqualTo("/data/app/libvine_helper.so --mode rootless")
        assertThat(info.rssKb).isEqualTo(1000L)
        assertThat(info.threadCount).isEqualTo(5)
        assertThat(info.role).isEqualTo(ProcessRole.HELPER)
    }

    @Test
    fun `classifies active tree, orphan tree, roles, depths, and sort order`() {
        val procRoot = tempFolder.newFolder("proc")

        // Own app process
        writeProc(procRoot, pid = ownPid, ppid = 500, name = "com.hexadecinull.vineos")

        // Active descendant tree under ownPid (NOT orphan)
        writeProc(procRoot, pid = 1100, ppid = ownPid, name = "libvine_helper.so")
        writeProc(procRoot, pid = 1101, ppid = 1100, name = "libvine_wl")
        writeProc(procRoot, pid = 1102, ppid = 1100, name = "init", cmdline = "/system/bin/init\u0000second_stage")
        writeProc(procRoot, pid = 1103, ppid = 1102, name = "custom_guest_daemon")
        writeProc(procRoot, pid = 1150, ppid = ownPid, name = "affinity_worker")

        // Orphan detached tree (ppid == 1)
        writeProc(procRoot, pid = 2100, ppid = 1, name = "libvine_helper.so")
        writeProc(procRoot, pid = 2101, ppid = 2100, name = "surfaceflinger")
        writeProc(procRoot, pid = 2102, ppid = 2101, name = "stale_child")

        // Orphan with dead/missing parent
        writeProc(procRoot, pid = 3000, ppid = 98765, name = "stray_proc")

        val snap = ProcessMonitor.snapshotFrom(procRoot, ownPid, ownUid)
        val byPid = snap.processes.associateBy { it.pid }

        // Protected
        assertThat(byPid.getValue(ownPid).isProtected).isTrue()
        assertThat(snap.processes.count { it.isProtected }).isEqualTo(1)

        // Roles
        assertThat(byPid.getValue(ownPid).role).isEqualTo(ProcessRole.APP)
        assertThat(byPid.getValue(1100).role).isEqualTo(ProcessRole.HELPER)
        assertThat(byPid.getValue(1101).role).isEqualTo(ProcessRole.HELPER)
        assertThat(byPid.getValue(1102).role).isEqualTo(ProcessRole.GUEST)
        assertThat(byPid.getValue(1103).role).isEqualTo(ProcessRole.GUEST)
        assertThat(byPid.getValue(1150).role).isEqualTo(ProcessRole.OTHER)
        assertThat(byPid.getValue(2100).role).isEqualTo(ProcessRole.HELPER)
        assertThat(byPid.getValue(2101).role).isEqualTo(ProcessRole.GUEST)
        assertThat(byPid.getValue(2102).role).isEqualTo(ProcessRole.GUEST)
        assertThat(byPid.getValue(3000).role).isEqualTo(ProcessRole.OTHER)

        // Orphans
        assertThat(byPid.getValue(ownPid).isOrphan).isFalse()
        assertThat(byPid.getValue(1100).isOrphan).isFalse()
        assertThat(byPid.getValue(1101).isOrphan).isFalse()
        assertThat(byPid.getValue(1102).isOrphan).isFalse()
        assertThat(byPid.getValue(1103).isOrphan).isFalse()
        assertThat(byPid.getValue(1150).isOrphan).isFalse()
        assertThat(byPid.getValue(2100).isOrphan).isTrue()
        assertThat(byPid.getValue(2101).isOrphan).isTrue()
        assertThat(byPid.getValue(2102).isOrphan).isTrue()
        assertThat(byPid.getValue(3000).isOrphan).isTrue()

        // Depths
        assertThat(byPid.getValue(ownPid).depth).isEqualTo(0)
        assertThat(byPid.getValue(1100).depth).isEqualTo(1)
        assertThat(byPid.getValue(1101).depth).isEqualTo(2)
        assertThat(byPid.getValue(1102).depth).isEqualTo(2)
        assertThat(byPid.getValue(1103).depth).isEqualTo(3)
        assertThat(byPid.getValue(2100).depth).isEqualTo(0)
        assertThat(byPid.getValue(2101).depth).isEqualTo(1)
        assertThat(byPid.getValue(2102).depth).isEqualTo(2)

        // Sort order: orphans first, then app, then helper/guest, then other
        val orderedPids = snap.processes.map { it.pid }
        assertThat(orderedPids).isEqualTo(
            listOf(
                // orphans (depth asc, pid asc)
                2100, 3000, 2101, 2102,
                // app
                ownPid,
                // active helper/guest (depth asc, pid asc)
                1100, 1101, 1102, 1103,
                // active other
                1150
            )
        )
    }

    @Test
    fun `handles parent cycles safely and marks cyclic processes as orphan`() {
        val procRoot = tempFolder.newFolder("proc")
        writeProc(procRoot, pid = ownPid, ppid = 500, name = "vineos")
        writeProc(procRoot, pid = 4001, ppid = 4002, name = "cycle_a")
        writeProc(procRoot, pid = 4002, ppid = 4001, name = "cycle_b")

        val snap = ProcessMonitor.snapshotFrom(procRoot, ownPid, ownUid)
        val byPid = snap.processes.associateBy { it.pid }
        assertThat(byPid.getValue(4001).isOrphan).isTrue()
        assertThat(byPid.getValue(4002).isOrphan).isTrue()
    }

    @Test
    fun `killProcess protects invalid, own, missing, and foreign uid pids`() {
        val procRoot = tempFolder.newFolder("proc")
        writeProc(procRoot, pid = ownPid, ppid = 500, name = "vineos")
        writeProc(procRoot, pid = 1001, ppid = ownPid, uid = 0, name = "root_proc")
        writeProc(procRoot, pid = 1002, ppid = ownPid, uid = ownUid, name = "child")

        val signals = mutableListOf<Pair<Int, Int>>()
        val sender: (Int, Int) -> Unit = { p, s -> signals.add(p to s) }

        assertThat(ProcessMonitor.killProcessInternal(0, procRoot, ownPid, ownUid, sender)).isFalse()
        assertThat(ProcessMonitor.killProcessInternal(1, procRoot, ownPid, ownUid, sender)).isFalse()
        assertThat(ProcessMonitor.killProcessInternal(ownPid, procRoot, ownPid, ownUid, sender)).isFalse()
        assertThat(ProcessMonitor.killProcessInternal(9999, procRoot, ownPid, ownUid, sender)).isFalse()
        assertThat(ProcessMonitor.killProcessInternal(1001, procRoot, ownPid, ownUid, sender)).isFalse()
        assertThat(signals).isEmpty()

        assertThat(ProcessMonitor.killProcessInternal(1002, procRoot, ownPid, ownUid, sender)).isTrue()
        assertThat(signals).containsExactly(1002 to ProcessMonitor.SIGKILL)

        val throwingSender: (Int, Int) -> Unit = { _, _ -> throw SecurityException("denied") }
        assertThat(ProcessMonitor.killProcessInternal(1002, procRoot, ownPid, ownUid, throwingSender)).isFalse()
    }

    @Test
    fun `killOrphans and killAllNonProtected kill deepest children first and spare ownPid`() {
        val procRoot = tempFolder.newFolder("proc")
        writeProc(procRoot, pid = ownPid, ppid = 500, name = "vineos")
        writeProc(procRoot, pid = 1100, ppid = ownPid, name = "libvine_helper.so")
        writeProc(procRoot, pid = 1101, ppid = 1100, name = "init")

        writeProc(procRoot, pid = 2100, ppid = 1, name = "libvine_helper.so")
        writeProc(procRoot, pid = 2101, ppid = 2100, name = "surfaceflinger")
        writeProc(procRoot, pid = 2102, ppid = 2101, name = "stale_leaf")

        val orphanSignals = mutableListOf<Int>()
        val orphanResult = ProcessMonitor.killOrphansInternal(
            procRoot = procRoot,
            ownPid = ownPid,
            ownUid = ownUid,
            signalSender = { p, s ->
                assertThat(s).isEqualTo(ProcessMonitor.SIGKILL)
                orphanSignals.add(p)
            }
        )
        assertThat(orphanResult.killed).containsExactly(2102, 2101, 2100).inOrder()
        assertThat(orphanResult.failed).isEmpty()
        assertThat(orphanSignals).containsExactly(2102, 2101, 2100).inOrder()

        val allSignals = mutableListOf<Int>()
        val allResult = ProcessMonitor.killAllNonProtectedInternal(
            procRoot = procRoot,
            ownPid = ownPid,
            ownUid = ownUid,
            signalSender = { p, s ->
                assertThat(s).isEqualTo(ProcessMonitor.SIGKILL)
                if (p == 1100) throw RuntimeException("fail")
                allSignals.add(p)
            }
        )
        assertThat(allSignals).doesNotContain(ownPid)
        assertThat(allResult.killed).containsExactly(2102, 1101, 2101, 2100).inOrder()
        assertThat(allResult.failed).containsExactly(1100)
    }
}
