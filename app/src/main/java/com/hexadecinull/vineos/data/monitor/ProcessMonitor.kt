package com.hexadecinull.vineos.data.monitor

import android.os.Process
import java.io.File
import javax.inject.Inject
import javax.inject.Singleton

enum class ProcessRole {
    APP,
    HELPER,
    GUEST,
    OTHER
}

data class ProcessInfo(
    val pid: Int,
    val ppid: Int,
    val name: String,
    val cmdline: String,
    val state: String,
    val rssKb: Long,
    val threadCount: Int,
    val depth: Int,
    val role: ProcessRole,
    val isProtected: Boolean,
    val isOrphan: Boolean
)

data class ProcessSnapshot(
    val ownPid: Int,
    val ownUid: Int,
    val processes: List<ProcessInfo>,
    val timestampMs: Long
) {
    val orphanCount: Int get() = processes.count { it.isOrphan }
    val nonProtectedCount: Int get() = processes.count { !it.isProtected }
    val totalRssKb: Long get() = processes.sumOf { it.rssKb }
}

data class KillResult(
    val killed: List<Int>,
    val failed: List<Int>
)

@Singleton
class ProcessMonitor @Inject constructor() {

    private val procRoot: File = File("/proc")

    fun snapshot(): ProcessSnapshot =
        snapshotFrom(
            procRoot = procRoot,
            ownPid = Process.myPid(),
            ownUid = Process.myUid()
        )

    fun killProcess(pid: Int): Boolean =
        killProcessInternal(
            pid = pid,
            procRoot = procRoot,
            ownPid = Process.myPid(),
            ownUid = Process.myUid(),
            signalSender = { targetPid, signal -> Process.sendSignal(targetPid, signal) }
        )

    fun killOrphans(): KillResult =
        killOrphansInternal(
            procRoot = procRoot,
            ownPid = Process.myPid(),
            ownUid = Process.myUid(),
            signalSender = { targetPid, signal -> Process.sendSignal(targetPid, signal) }
        )

    fun killAllNonProtected(): KillResult =
        killAllNonProtectedInternal(
            procRoot = procRoot,
            ownPid = Process.myPid(),
            ownUid = Process.myUid(),
            signalSender = { targetPid, signal -> Process.sendSignal(targetPid, signal) }
        )

    internal data class RawProcess(
        val pid: Int,
        val ppid: Int,
        val uid: Int,
        val name: String,
        val cmdline: String,
        val state: String,
        val rssKb: Long,
        val threadCount: Int
    )

    companion object {
        internal const val SIGKILL = 9
        private const val DEFAULT_PAGE_SIZE_KB = 4L

        private val HELPER_SUBSTRINGS = listOf(
            "libvine_helper.so",
            "libbinderd.so",
            "libbinderd",
            "libvine_wl",
            "libvine_pulse",
            "libvine_kumquat",
            "vine_lmkd",
            "vine_apex_service",
            "vendor.vine.",
            "libvine_"
        )

        private val GUEST_SUBSTRINGS = listOf(
            "ueventd",
            "servicemanager",
            "netd",
            "surfaceflinger",
            "zygote",
            "system_server",
            "app_process",
            "logd",
            "vold",
            "bootanim"
        )

        internal fun snapshotFrom(
            procRoot: File,
            ownPid: Int,
            ownUid: Int,
            timestampMs: Long = System.currentTimeMillis()
        ): ProcessSnapshot {
            val entries = try {
                procRoot.listFiles() ?: emptyArray()
            } catch (_: Throwable) {
                emptyArray()
            }

            val rawByPid = LinkedHashMap<Int, RawProcess>()
            for (dir in entries) {
                val pid = dir.name.toIntOrNull() ?: continue
                if (pid <= 0) continue
                val raw = readProcess(dir, pid) ?: continue
                if (raw.uid != ownUid) continue
                rawByPid[pid] = raw
            }

            val depthCache = HashMap<Int, Int>(rawByPid.size)
            val baseRoleCache = HashMap<Int, ProcessRole>(rawByPid.size)
            val roleCache = HashMap<Int, ProcessRole>(rawByPid.size)

            val sortedPids = rawByPid.keys.sorted()
            for (pid in sortedPids) {
                val raw = rawByPid.getValue(pid)
                baseRoleCache[pid] = classifyBaseRole(pid, ownPid, raw.name, raw.cmdline)
            }

            val processes = sortedPids.map { pid ->
                val raw = rawByPid.getValue(pid)
                val isProtected = (pid == ownPid)
                val isOrphan = !isProtected && !reachesOwnPid(pid, ownPid, rawByPid)
                val depth = computeDepth(pid, ownPid, rawByPid, depthCache, HashSet())
                val role = resolveRole(pid, ownPid, rawByPid, baseRoleCache, roleCache, HashSet())
                ProcessInfo(
                    pid = raw.pid,
                    ppid = raw.ppid,
                    name = raw.name,
                    cmdline = raw.cmdline,
                    state = raw.state,
                    rssKb = raw.rssKb,
                    threadCount = raw.threadCount,
                    depth = depth,
                    role = role,
                    isProtected = isProtected,
                    isOrphan = isOrphan
                )
            }.sortedWith(
                compareBy<ProcessInfo>(
                    { sortBucket(it) },
                    { it.depth },
                    { it.pid }
                )
            )

            return ProcessSnapshot(
                ownPid = ownPid,
                ownUid = ownUid,
                processes = processes,
                timestampMs = timestampMs
            )
        }

        internal fun killProcessInternal(
            pid: Int,
            procRoot: File,
            ownPid: Int,
            ownUid: Int,
            signalSender: (Int, Int) -> Unit
        ): Boolean {
            if (pid <= 1 || pid == ownPid) return false
            val procDir = File(procRoot, pid.toString())
            val raw = readProcess(procDir, pid) ?: return false
            if (raw.uid != ownUid) return false
            return try {
                signalSender(pid, SIGKILL)
                true
            } catch (_: Throwable) {
                false
            }
        }

        internal fun killOrphansInternal(
            procRoot: File,
            ownPid: Int,
            ownUid: Int,
            signalSender: (Int, Int) -> Unit
        ): KillResult {
            val snap = snapshotFrom(procRoot, ownPid, ownUid)
            val targets = snap.processes
                .filter { it.isOrphan && !it.isProtected && it.pid > 1 && it.pid != ownPid }
                .sortedWith(compareByDescending<ProcessInfo> { it.depth }.thenByDescending { it.pid })
            return killTargets(targets, procRoot, ownPid, ownUid, signalSender)
        }

        internal fun killAllNonProtectedInternal(
            procRoot: File,
            ownPid: Int,
            ownUid: Int,
            signalSender: (Int, Int) -> Unit
        ): KillResult {
            val snap = snapshotFrom(procRoot, ownPid, ownUid)
            val targets = snap.processes
                .filter { !it.isProtected && it.pid > 1 && it.pid != ownPid }
                .sortedWith(compareByDescending<ProcessInfo> { it.depth }.thenByDescending { it.pid })
            return killTargets(targets, procRoot, ownPid, ownUid, signalSender)
        }

        private fun killTargets(
            targets: List<ProcessInfo>,
            procRoot: File,
            ownPid: Int,
            ownUid: Int,
            signalSender: (Int, Int) -> Unit
        ): KillResult {
            val killed = ArrayList<Int>(targets.size)
            val failed = ArrayList<Int>()
            for (info in targets) {
                if (killProcessInternal(info.pid, procRoot, ownPid, ownUid, signalSender)) {
                    killed.add(info.pid)
                } else {
                    failed.add(info.pid)
                }
            }
            return KillResult(killed = killed, failed = failed)
        }

        private fun sortBucket(info: ProcessInfo): Int = when {
            info.isOrphan -> 0
            info.role == ProcessRole.APP -> 1
            info.role == ProcessRole.HELPER || info.role == ProcessRole.GUEST -> 2
            else -> 3
        }

        private fun reachesOwnPid(
            startPid: Int,
            ownPid: Int,
            byPid: Map<Int, RawProcess>
        ): Boolean {
            if (startPid == ownPid) return true
            val visited = HashSet<Int>()
            var current = startPid
            while (true) {
                if (!visited.add(current)) return false
                val proc = byPid[current] ?: return false
                val parent = proc.ppid
                if (parent == ownPid) return true
                if (parent <= 1 || parent == current) return false
                if (parent !in byPid) return false
                current = parent
            }
        }

        private fun computeDepth(
            pid: Int,
            ownPid: Int,
            byPid: Map<Int, RawProcess>,
            cache: MutableMap<Int, Int>,
            visiting: MutableSet<Int>
        ): Int {
            cache[pid]?.let { return it }
            if (pid == ownPid) {
                cache[pid] = 0
                return 0
            }
            val proc = byPid[pid] ?: return 0
            val parent = proc.ppid
            if (parent == ownPid) {
                cache[pid] = 1
                return 1
            }
            if (parent <= 1 || parent == pid || parent !in byPid || !visiting.add(pid)) {
                cache[pid] = 0
                return 0
            }
            val depth = if (parent in visiting) {
                0
            } else {
                computeDepth(parent, ownPid, byPid, cache, visiting) + 1
            }
            visiting.remove(pid)
            cache[pid] = depth
            return depth
        }

        private fun classifyBaseRole(
            pid: Int,
            ownPid: Int,
            name: String,
            cmdline: String
        ): ProcessRole {
            if (pid == ownPid) return ProcessRole.APP
            val lowerName = name.lowercase()
            val lowerCmd = cmdline.lowercase()

            if (HELPER_SUBSTRINGS.any { lowerCmd.contains(it) || lowerName.contains(it) }) {
                return ProcessRole.HELPER
            }

            if (isInitProcess(lowerName, lowerCmd) ||
                GUEST_SUBSTRINGS.any { lowerCmd.contains(it) || lowerName.contains(it) }
            ) {
                return ProcessRole.GUEST
            }

            return ProcessRole.OTHER
        }

        private fun isInitProcess(lowerName: String, lowerCmd: String): Boolean {
            if (lowerName == "init") return true
            val firstToken = lowerCmd.trim().substringBefore(' ')
            val basename = firstToken.substringAfterLast('/')
            return basename == "init"
        }

        private fun resolveRole(
            pid: Int,
            ownPid: Int,
            byPid: Map<Int, RawProcess>,
            baseRoles: Map<Int, ProcessRole>,
            resolved: MutableMap<Int, ProcessRole>,
            visiting: MutableSet<Int>
        ): ProcessRole {
            resolved[pid]?.let { return it }
            val base = baseRoles[pid] ?: ProcessRole.OTHER
            if (base != ProcessRole.OTHER) {
                resolved[pid] = base
                return base
            }
            val parent = byPid[pid]?.ppid ?: -1
            if (parent == ownPid || parent <= 1 || parent == pid || parent !in byPid || !visiting.add(pid)) {
                resolved[pid] = ProcessRole.OTHER
                return ProcessRole.OTHER
            }
            val parentRole = if (parent in visiting) {
                ProcessRole.OTHER
            } else {
                resolveRole(parent, ownPid, byPid, baseRoles, resolved, visiting)
            }
            visiting.remove(pid)
            val result = if (parentRole == ProcessRole.HELPER || parentRole == ProcessRole.GUEST) {
                ProcessRole.GUEST
            } else {
                ProcessRole.OTHER
            }
            resolved[pid] = result
            return result
        }

        internal fun readProcess(procDir: File, pid: Int): RawProcess? {
            if (!procDir.isDirectory) return null

            val status = parseStatus(File(procDir, "status"))
            val stat = if (status == null || status.ppid == null || status.name == null || status.state == null || status.rssKb == null || status.threadCount == null) {
                parseStat(File(procDir, "stat"))
            } else {
                null
            }

            val uid = status?.uid ?: return null
            val ppid = status.ppid ?: stat?.ppid ?: -1
            val name = status.name?.takeIf { it.isNotBlank() }
                ?: stat?.comm?.takeIf { it.isNotBlank() }
                ?: pid.toString()
            val state = status.state?.takeIf { it.isNotBlank() }
                ?: stat?.state?.takeIf { it.isNotBlank() }
                ?: "?"
            val rssKb = status.rssKb ?: stat?.rssKb ?: 0L
            val threadCount = (status.threadCount ?: stat?.threadCount ?: 1).coerceAtLeast(1)
            val cmdline = readCmdline(File(procDir, "cmdline")).ifBlank { name }

            return RawProcess(
                pid = pid,
                ppid = ppid,
                uid = uid,
                name = name,
                cmdline = cmdline,
                state = state,
                rssKb = rssKb,
                threadCount = threadCount
            )
        }

        private data class StatusFields(
            val name: String? = null,
            val state: String? = null,
            val ppid: Int? = null,
            val uid: Int? = null,
            val rssKb: Long? = null,
            val threadCount: Int? = null
        )

        private data class StatFields(
            val comm: String? = null,
            val state: String? = null,
            val ppid: Int? = null,
            val threadCount: Int? = null,
            val rssKb: Long? = null
        )

        private fun parseStatus(statusFile: File): StatusFields? {
            val lines = try {
                if (!statusFile.isFile) return null
                statusFile.readLines()
            } catch (_: Throwable) {
                return null
            }

            var name: String? = null
            var state: String? = null
            var ppid: Int? = null
            var uid: Int? = null
            var rssKb: Long? = null
            var threadCount: Int? = null

            for (line in lines) {
                val colon = line.indexOf(':')
                if (colon <= 0) continue
                val key = line.substring(0, colon)
                val value = line.substring(colon + 1).trim()
                when (key) {
                    "Name" -> name = value
                    "State" -> state = value.firstWhitespaceToken()
                    "PPid" -> ppid = value.toIntOrNull()
                    "Uid" -> uid = value.firstWhitespaceToken()?.toIntOrNull()
                    "VmRSS" -> rssKb = value.firstWhitespaceToken()?.toLongOrNull()
                    "Threads" -> threadCount = value.firstWhitespaceToken()?.toIntOrNull()
                }
            }

            return StatusFields(
                name = name,
                state = state,
                ppid = ppid,
                uid = uid,
                rssKb = rssKb,
                threadCount = threadCount
            )
        }

        private fun parseStat(statFile: File): StatFields? {
            val text = try {
                if (!statFile.isFile) return null
                statFile.readText().trim()
            } catch (_: Throwable) {
                return null
            }
            if (text.isEmpty()) return null

            val open = text.indexOf('(')
            val close = text.lastIndexOf(')')
            if (open < 0 || close <= open) return null

            val comm = text.substring(open + 1, close)
            val rest = text.substring(close + 1).trim()
            if (rest.isEmpty()) return StatFields(comm = comm)

            val fields = rest.split(Regex("\\s+"))
            val state = fields.getOrNull(0)
            val ppid = fields.getOrNull(1)?.toIntOrNull()
            val threadCount = fields.getOrNull(17)?.toIntOrNull()
            val rssPages = fields.getOrNull(21)?.toLongOrNull()
            val rssKb = rssPages?.let { it * DEFAULT_PAGE_SIZE_KB }

            return StatFields(
                comm = comm,
                state = state,
                ppid = ppid,
                threadCount = threadCount,
                rssKb = rssKb
            )
        }

        private fun readCmdline(cmdlineFile: File): String {
            val bytes = try {
                if (!cmdlineFile.isFile) return ""
                cmdlineFile.readBytes()
            } catch (_: Throwable) {
                return ""
            }
            if (bytes.isEmpty()) return ""
            val decoded = String(bytes, Charsets.UTF_8)
                .replace('\u0000', ' ')
                .trim()
            return decoded.replace(Regex("\\s+"), " ")
        }

        private fun String.firstWhitespaceToken(): String? {
            val trimmed = trim()
            if (trimmed.isEmpty()) return null
            val end = trimmed.indexOfFirst { it.isWhitespace() }
            return if (end < 0) trimmed else trimmed.substring(0, end)
        }
    }
}
