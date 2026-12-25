package com.hexadecinull.vineos.bridge

import android.Manifest
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Process
import android.system.Os
import android.system.OsConstants
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import com.hexadecinull.vineos.MainActivity
import com.hexadecinull.vineos.R
import com.hexadecinull.vineos.VineApplication
import java.io.File
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * Samples host `/proc` CPU and memory usage for processes running under this app's UID
 * (including rootless guest processes) and publishes a concise, silent ongoing summary
 * notification plus throttled silent spike alerts.
 */
class HostStatsNotifier(
    context: Context,
    private val notificationManager: NotificationManager? = context.getSystemService(NotificationManager::class.java),
) {
    private val appContext: Context = context.applicationContext
    private val myUid: Int = Process.myUid()
    private val clockTicksPerSec: Long =
        runCatching { Os.sysconf(OsConstants._SC_CLK_TCK) }.getOrNull()?.takeIf { it > 0L } ?: DEFAULT_CLK_TCK
    private val pageSizeBytes: Long =
        runCatching { Os.sysconf(OsConstants._SC_PAGESIZE) }.getOrNull()?.takeIf { it > 0L } ?: DEFAULT_PAGE_SIZE_BYTES
    private val totalDeviceRamBytes: Long = readMemTotalBytes()

    private var prevProcTicks: Map<Int, Long> = emptyMap()
    private var lastSampleMs: Long = 0L
    private var consecutiveHighTotalWindows: Int = 0
    private val lastSpikeAlertMs: MutableMap<String, Long> = HashMap()

    /**
     * Called periodically from [HostHardwareBridge.tick]. Throttled internally to
     * [SAMPLE_INTERVAL_MS]. Removes the ongoing notification when [rootlessDirs] is empty.
     */
    @Synchronized
    fun update(
        rootlessDirs: List<File>,
        nowMs: Long = System.currentTimeMillis(),
    ) {
        if (rootlessDirs.isEmpty()) {
            clear()
            return
        }

        if (lastSampleMs > 0L && nowMs >= lastSampleMs && nowMs - lastSampleMs < SAMPLE_INTERVAL_MS) {
            return
        }

        val snapshot = sampleAppProcesses()

        // Establish baseline on the first sample (or after a backwards clock jump).
        if (lastSampleMs <= 0L || nowMs <= lastSampleMs || prevProcTicks.isEmpty()) {
            prevProcTicks = snapshot.procTicks
            lastSampleMs = nowMs
            consecutiveHighTotalWindows = 0
            return
        }

        val elapsedSec = (nowMs - lastSampleMs).coerceAtLeast(1L) / 1000.0
        val cpuByName = HashMap<String, Double>()

        for ((pid, curTicks) in snapshot.procTicks) {
            val prevTicks = prevProcTicks[pid] ?: continue
            val deltaTicks = curTicks - prevTicks
            if (deltaTicks < 0L) continue

            val procPct = (deltaTicks.toDouble() / clockTicksPerSec) / elapsedSec * 100.0
            val name = snapshot.procNames[pid] ?: "pid_$pid"
            cpuByName[name] = (cpuByName[name] ?: 0.0) + procPct
        }

        prevProcTicks = snapshot.procTicks
        lastSampleMs = nowMs

        val sortedProcs = cpuByName.entries.sortedByDescending { it.value }
        val totalCpuPct = sortedProcs.sumOf { it.value }
        val topProcs =
            sortedProcs
                .filter { it.value.roundToInt() > 0 }
                .take(TOP_PROC_COUNT)

        val instanceIds = rootlessDirs.mapNotNull { it.parentFile?.name }
        val instanceLabel = InstanceNames.label(instanceIds)
        val memLabel = if (snapshot.isPss) "PSS" else "RSS (sum)"
        val ramText = formatRam(snapshot.totalMemoryBytes, totalDeviceRamBytes)
        val topSummary = topProcs.joinToString(" · ") { "${it.key} ${it.value.roundToInt()}" }
        val summaryLine =
            if (topSummary.isNotEmpty()) {
                "$instanceLabel: CPU ${totalCpuPct.roundToInt()}% ($topSummary) · $memLabel $ramText"
            } else {
                "$instanceLabel: CPU ${totalCpuPct.roundToInt()}% · $memLabel $ramText"
            }

        memoryTickListener?.invoke(instanceIds, nowMs)

        if (canPostNotifications()) {
            postOngoingNotification(summaryLine)
            checkAndPostSpikeAlerts(
                instanceLabel = instanceLabel,
                sortedProcs = sortedProcs,
                totalCpuPct = totalCpuPct,
                topSummary = topSummary,
                nowMs = nowMs,
            )
        }
    }

    /**
     * Cancels the ongoing stats notification and resets sampling state.
     */
    @Synchronized
    fun clear() {
        prevProcTicks = emptyMap()
        lastSampleMs = 0L
        consecutiveHighTotalWindows = 0
        memoryTickListener?.invoke(emptyList(), System.currentTimeMillis())
        notificationManager?.let { nm ->
            runCatching { nm.cancel(ONGOING_NOTIFICATION_ID) }
        }
    }

    private fun checkAndPostSpikeAlerts(
        instanceLabel: String,
        sortedProcs: List<Map.Entry<String, Double>>,
        totalCpuPct: Double,
        topSummary: String,
        nowMs: Long,
    ) {
        for (entry in sortedProcs) {
            if (entry.value <= SPIKE_SINGLE_PROC_PERCENT) break
            if (!shouldAlert(entry.key, nowMs)) continue

            val procPct = entry.value.roundToInt()
            val totalPct = totalCpuPct.roundToInt()
            val title = "High CPU: ${entry.key} ($procPct%)"
            val body = "$instanceLabel: ${entry.key} spiked to $procPct% of one core (total $totalPct%). Tap to open."
            postSpikeNotification(entry.key, title, body)
        }

        if (totalCpuPct > SPIKE_TOTAL_PERCENT) {
            consecutiveHighTotalWindows++
            if (consecutiveHighTotalWindows >= SPIKE_TOTAL_CONSECUTIVE_WINDOWS && shouldAlert(TOTAL_ALERT_KEY, nowMs)) {
                val totalPct = totalCpuPct.roundToInt()
                val title = "High guest CPU: $totalPct%"
                val body =
                    if (topSummary.isNotEmpty()) {
                        "$instanceLabel: $topSummary. Tap to open."
                    } else {
                        "$instanceLabel: sustained CPU load above ${SPIKE_TOTAL_PERCENT.roundToInt()}%. Tap to open."
                    }
                postSpikeNotification(TOTAL_ALERT_KEY, title, body)
            }
        } else {
            consecutiveHighTotalWindows = 0
        }

        if (lastSpikeAlertMs.size > MAX_ALERT_CACHE_SIZE) {
            lastSpikeAlertMs.entries.removeAll { (_, ts) -> nowMs - ts >= SPIKE_ALERT_COOLDOWN_MS }
        }
    }

    private fun shouldAlert(
        key: String,
        nowMs: Long,
    ): Boolean {
        val last = lastSpikeAlertMs[key] ?: 0L
        if (last > 0L && nowMs >= last && nowMs - last < SPIKE_ALERT_COOLDOWN_MS) {
            return false
        }
        lastSpikeAlertMs[key] = nowMs
        return true
    }

    private fun postOngoingNotification(summaryLine: String) {
        val nm = notificationManager ?: return
        val notification =
            NotificationCompat
                .Builder(appContext, VineApplication.CHANNEL_STATS)
                .setSmallIcon(R.mipmap.ic_launcher)
                .setContentTitle("Guest stats")
                .setContentText(summaryLine)
                .setStyle(NotificationCompat.BigTextStyle().bigText(summaryLine))
                .setContentIntent(createOpenAppPendingIntent(ONGOING_NOTIFICATION_ID))
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setSilent(true)
                .setShowWhen(false)
                .setPriority(NotificationCompat.PRIORITY_LOW)
                .build()

        runCatching { nm.notify(ONGOING_NOTIFICATION_ID, notification) }
    }

    private fun postSpikeNotification(
        alertKey: String,
        title: String,
        body: String,
    ) {
        val nm = notificationManager ?: return
        val notificationId = SPIKE_NOTIFICATION_ID_BASE + ((alertKey.hashCode() and 0x7FFFFFFF) % SPIKE_NOTIFICATION_SLOTS)
        val notification =
            NotificationCompat
                .Builder(appContext, VineApplication.CHANNEL_STATS_ALERTS)
                .setSmallIcon(R.mipmap.ic_launcher)
                .setContentTitle(title)
                .setContentText(body)
                .setStyle(NotificationCompat.BigTextStyle().bigText(body))
                .setContentIntent(createOpenAppPendingIntent(notificationId))
                .setAutoCancel(true)
                .setSilent(true)
                .setOnlyAlertOnce(true)
                .setPriority(NotificationCompat.PRIORITY_DEFAULT)
                .build()

        runCatching { nm.notify(notificationId, notification) }
    }

    private fun createOpenAppPendingIntent(requestCode: Int): PendingIntent {
        val intent =
            Intent(appContext, MainActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
            }
        return PendingIntent.getActivity(
            appContext,
            requestCode,
            intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
    }

    private fun canPostNotifications(): Boolean {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            return ContextCompat.checkSelfPermission(
                appContext,
                Manifest.permission.POST_NOTIFICATIONS,
            ) == PackageManager.PERMISSION_GRANTED
        }
        return true
    }

    private fun sampleAppProcesses(): ProcSnapshot {
        val procTicks = HashMap<Int, Long>()
        val procNames = HashMap<Int, String>()
        var totalMemoryBytes = 0L
        var allPss = true

        val entries = File("/proc").listFiles() ?: return ProcSnapshot(procTicks, procNames, 0L, isPss = false)
        for (entry in entries) {
            val pid = parseNumericPid(entry.name) ?: continue
            val stUid = runCatching { Os.stat(entry.absolutePath).st_uid }.getOrNull() ?: continue
            if (stUid != myUid) continue

            val statInfo = readProcStat(File(entry, "stat")) ?: continue
            procTicks[pid] = statInfo.cpuTicks
            procNames[pid] = readProcDisplayName(File(entry, "cmdline"), statInfo.comm)
            val pssBytes = readProcPssBytes(File(entry, "smaps_rollup"))
            if (pssBytes != null) {
                totalMemoryBytes += pssBytes
            } else {
                allPss = false
                totalMemoryBytes += readProcRssBytes(File(entry, "statm"))
            }
        }

        return ProcSnapshot(procTicks, procNames, totalMemoryBytes, isPss = allPss && procTicks.isNotEmpty())
    }

    private fun readProcStat(statFile: File): ProcStatInfo? {
        val content = runCatching { statFile.readText() }.getOrNull() ?: return null
        val openParen = content.indexOf('(')
        val closeParen = content.lastIndexOf(')')
        if (openParen < 0 || closeParen <= openParen || closeParen + 2 >= content.length) return null

        val comm = content.substring(openParen + 1, closeParen).trim()
        val tail = content.substring(closeParen + 2).trim().split(WHITESPACE_REGEX)
        // After ')', index 0 is field 3 (state), so utime (14) is index 11 and stime (15) is index 12.
        if (tail.size <= 12) return null

        val utime = tail[11].toLongOrNull() ?: return null
        val stime = tail[12].toLongOrNull() ?: return null
        return ProcStatInfo(comm = comm, cpuTicks = utime + stime)
    }

    private fun readProcDisplayName(
        cmdlineFile: File,
        fallbackComm: String,
    ): String {
        val raw =
            runCatching { cmdlineFile.readText() }
                .getOrNull()
                ?.split('\u0000')
                ?.firstOrNull { it.isNotBlank() }
                ?.trim()
        val base =
            if (!raw.isNullOrEmpty()) {
                raw.substringAfterLast('/').ifBlank { raw }
            } else {
                fallbackComm
            }
        val clean = base.ifBlank { "proc" }
        return if (clean.length > MAX_PROC_NAME_LENGTH) clean.take(MAX_PROC_NAME_LENGTH) else clean
    }

    private fun readProcPssBytes(smapsRollupFile: File): Long? {
        val line =
            runCatching {
                smapsRollupFile.useLines { lines -> lines.firstOrNull { it.startsWith("Pss:") } }
            }.getOrNull() ?: return null
        val parts = line.trim().split(WHITESPACE_REGEX)
        val kb = parts.getOrNull(1)?.toLongOrNull() ?: return null
        return if (kb >= 0L) kb * 1024L else null
    }

    private fun readProcRssBytes(statmFile: File): Long {
        val content = runCatching { statmFile.readText() }.getOrNull()?.trim() ?: return 0L
        val parts = content.split(WHITESPACE_REGEX)
        if (parts.size < 2) return 0L
        val rssPages = parts[1].toLongOrNull() ?: return 0L
        return if (rssPages > 0L) rssPages * pageSizeBytes else 0L
    }

    private fun readMemTotalBytes(): Long {
        val meminfo = File("/proc/meminfo")
        val line =
            runCatching {
                meminfo.useLines { lines -> lines.firstOrNull { it.startsWith("MemTotal:") } }
            }.getOrNull() ?: return 0L
        val parts = line.trim().split(WHITESPACE_REGEX)
        val kb = parts.getOrNull(1)?.toLongOrNull() ?: return 0L
        return kb * 1024L
    }

    private fun formatRam(
        usedBytes: Long,
        totalBytes: Long,
    ): String {
        val usedGb = usedBytes.toDouble() / BYTES_PER_GB
        val usedText = String.format(Locale.US, "%.1f", usedGb)
        if (totalBytes <= 0L) {
            return "$usedText GB"
        }
        val totalGb = totalBytes.toDouble() / BYTES_PER_GB
        val roundedTotal = totalGb.roundToInt()
        val totalText =
            if (abs(totalGb - roundedTotal) < 0.05) {
                roundedTotal.toString()
            } else {
                String.format(Locale.US, "%.1f", totalGb)
            }
        return "$usedText/$totalText GB"
    }

    private fun parseNumericPid(name: String): Int? {
        if (name.isEmpty()) return null
        for (ch in name) {
            if (ch !in '0'..'9') return null
        }
        return name.toIntOrNull()
    }

    private data class ProcStatInfo(
        val comm: String,
        val cpuTicks: Long,
    )

    private data class ProcSnapshot(
        val procTicks: Map<Int, Long>,
        val procNames: Map<Int, String>,
        val totalMemoryBytes: Long,
        val isPss: Boolean,
    )

    companion object {
        @Volatile
        var memoryTickListener: ((runningInstanceIds: List<String>, nowMs: Long) -> Unit)? = null

        private const val SAMPLE_INTERVAL_MS = 6_000L
        private const val SPIKE_SINGLE_PROC_PERCENT = 50.0
        private const val SPIKE_TOTAL_PERCENT = 80.0
        private const val SPIKE_TOTAL_CONSECUTIVE_WINDOWS = 2
        private const val SPIKE_ALERT_COOLDOWN_MS = 60_000L
        private const val TOTAL_ALERT_KEY = "__total__"
        private const val TOP_PROC_COUNT = 3
        private const val MAX_PROC_NAME_LENGTH = 24
        private const val MAX_ALERT_CACHE_SIZE = 64

        private const val ONGOING_NOTIFICATION_ID = 4200
        private const val SPIKE_NOTIFICATION_ID_BASE = 4201
        private const val SPIKE_NOTIFICATION_SLOTS = 50

        private const val DEFAULT_CLK_TCK = 100L
        private const val DEFAULT_PAGE_SIZE_BYTES = 4096L
        private const val BYTES_PER_GB = 1024.0 * 1024.0 * 1024.0
        private val WHITESPACE_REGEX = Regex("\\s+")
    }
}
