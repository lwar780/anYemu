package com.hexadecinull.vineos

import android.Manifest
import android.app.Activity
import android.app.ActivityManager
import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.ComponentCallbacks2
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import com.hexadecinull.vineos.bridge.HostHardwareBridge
import com.hexadecinull.vineos.bridge.HostStatsNotifier
import com.hexadecinull.vineos.bridge.InstanceNames
import com.hexadecinull.vineos.bridge.StateWriters
import com.hexadecinull.vineos.data.monitor.HostMemoryGuard
import com.hexadecinull.vineos.data.monitor.HostMemoryInput
import com.hexadecinull.vineos.data.monitor.MemoryPressureLevel
import com.hexadecinull.vineos.data.monitor.TrimSignal
import com.hexadecinull.vineos.data.repository.InstanceRepository
import com.hexadecinull.vineos.domain.VineVMManager
import com.hexadecinull.vineos.ui.navigation.Screen
import dagger.hilt.android.HiltAndroidApp
import java.io.File
import javax.inject.Inject
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch

@HiltAndroidApp
class VineApplication : Application() {
    @Inject lateinit var vmManager: VineVMManager
    @Inject lateinit var instanceRepo: InstanceRepository

    val hardwareBridge: HostHardwareBridge by lazy { HostHardwareBridge(this) }
    private val memoryGuard = HostMemoryGuard()
    private val appScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    private val stopInstanceReceiver =
        object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) {
                if (intent.action != ACTION_STOP_INSTANCE) return
                val instanceId = intent.getStringExtra(EXTRA_INSTANCE_ID) ?: return
                getSystemService(NotificationManager::class.java)?.cancel(MEMORY_ALERT_NOTIFICATION_ID)
                appScope.launch {
                    val instance = instanceRepo.getById(instanceId)
                    if (instance != null) {
                        vmManager.stopInstance(instance)
                    } else {
                        vmManager.killInstance(instanceId)
                    }
                }
            }
        }

    override fun onCreate() {
        super.onCreate()
        createNotificationChannels()
        ContextCompat.registerReceiver(
            this,
            stopInstanceReceiver,
            IntentFilter(ACTION_STOP_INSTANCE),
            ContextCompat.RECEIVER_NOT_EXPORTED,
        )
        HostStatsNotifier.memoryTickListener = { runningInstanceIds, nowMs ->
            checkHostMemory(runningInstanceIds, TrimSignal.NONE, nowMs)
        }
        syncProfilesAsset()
        syncPatchPacksAssets()
        registerActivityLifecycleCallbacks(
            object : ActivityLifecycleCallbacks {
                override fun onActivityCreated(
                    activity: Activity,
                    savedInstanceState: Bundle?,
                ) = Unit

                override fun onActivityStarted(activity: Activity) = Unit

                override fun onActivityResumed(activity: Activity) {
                    hardwareBridge.setForegroundActivity(activity)
                }

                override fun onActivityPaused(activity: Activity) {
                    hardwareBridge.setForegroundActivity(null)
                }

                override fun onActivityStopped(activity: Activity) = Unit

                override fun onActivitySaveInstanceState(
                    activity: Activity,
                    outState: Bundle,
                ) = Unit

                override fun onActivityDestroyed(activity: Activity) = Unit
            },
        )
        hardwareBridge.start()
    }

    override fun onTerminate() {
        HostStatsNotifier.memoryTickListener = null
        runCatching { unregisterReceiver(stopInstanceReceiver) }
        hardwareBridge.stop()
        super.onTerminate()
    }

    @Suppress("DEPRECATION")
    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        val signal =
            when (level) {
                ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL,
                ComponentCallbacks2.TRIM_MEMORY_COMPLETE,
                -> TrimSignal.CRITICAL
                ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW,
                ComponentCallbacks2.TRIM_MEMORY_MODERATE,
                -> TrimSignal.LOW
                else -> TrimSignal.NONE
            }
        if (signal == TrimSignal.NONE) return
        val runningIds = StateWriters.findActiveRootlessDirs(filesDir).mapNotNull { it.parentFile?.name }
        checkHostMemory(runningIds, signal, System.currentTimeMillis())
    }

    private fun checkHostMemory(
        runningInstanceIds: List<String>,
        trimSignal: TrimSignal,
        nowMs: Long,
    ) {
        val am = getSystemService(ActivityManager::class.java) ?: return
        val memInfo = ActivityManager.MemoryInfo()
        am.getMemoryInfo(memInfo)

        val decision =
            memoryGuard.evaluate(
                HostMemoryInput(
                    availMemBytes = memInfo.availMem,
                    totalMemBytes = memInfo.totalMem,
                    lowMemory = memInfo.lowMemory,
                    thresholdBytes = memInfo.threshold,
                    runningInstances = runningInstanceIds,
                    trimSignal = trimSignal,
                    nowMs = nowMs,
                ),
            )
        val nm = getSystemService(NotificationManager::class.java) ?: return
        if (decision.level == MemoryPressureLevel.NONE) {
            nm.cancel(MEMORY_ALERT_NOTIFICATION_ID)
            return
        }
        if (!decision.shouldNotify || !canPostNotifications()) return
        postMemoryAlertNotification(nm, decision.level, runningInstanceIds, memInfo.availMem, memInfo.totalMem)
    }

    private fun postMemoryAlertNotification(
        nm: NotificationManager,
        level: MemoryPressureLevel,
        runningInstanceIds: List<String>,
        availMemBytes: Long,
        totalMemBytes: Long,
    ) {
        val targetId = runningInstanceIds.firstOrNull() ?: return
        val targetName = InstanceNames.label(listOf(targetId))
        val freeMb = (availMemBytes / BYTES_PER_MB).coerceAtLeast(0L)
        val totalMb = (totalMemBytes / BYTES_PER_MB).coerceAtLeast(0L)
        val title =
            if (level == MemoryPressureLevel.CRITICAL) {
                "Critically low memory"
            } else {
                "Low memory warning"
            }
        val memText = if (totalMb > 0L) "$freeMb MB of $totalMb MB free" else "$freeMb MB free"
        val body =
            if (runningInstanceIds.size > 1) {
                "$memText. $targetName and ${runningInstanceIds.size - 1} other running. Stop $targetName or open Monitor to avoid a silent kill."
            } else {
                "$memText while $targetName is running. Stop it or open Monitor to avoid a silent kill."
            }

        val stopIntent =
            Intent(ACTION_STOP_INSTANCE).apply {
                setPackage(packageName)
                putExtra(EXTRA_INSTANCE_ID, targetId)
            }
        val stopPendingIntent =
            PendingIntent.getBroadcast(
                this,
                MEMORY_ALERT_NOTIFICATION_ID + 1,
                stopIntent,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
            )

        val monitorIntent =
            Intent(this, MainActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
                putExtra(EXTRA_NAV_ROUTE, Screen.Monitor.route)
            }
        val monitorPendingIntent =
            PendingIntent.getActivity(
                this,
                MEMORY_ALERT_NOTIFICATION_ID + 2,
                monitorIntent,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
            )

        val priority =
            if (level == MemoryPressureLevel.CRITICAL) {
                NotificationCompat.PRIORITY_HIGH
            } else {
                NotificationCompat.PRIORITY_DEFAULT
            }

        val notification =
            NotificationCompat
                .Builder(this, CHANNEL_MEMORY_ALERTS)
                .setSmallIcon(R.mipmap.ic_launcher)
                .setContentTitle(title)
                .setContentText(body)
                .setStyle(NotificationCompat.BigTextStyle().bigText(body))
                .setContentIntent(monitorPendingIntent)
                .setAutoCancel(true)
                .setOnlyAlertOnce(level != MemoryPressureLevel.CRITICAL)
                .setPriority(priority)
                .addAction(0, "Stop $targetName", stopPendingIntent)
                .addAction(0, "Open Monitor", monitorPendingIntent)
                .build()

        runCatching { nm.notify(MEMORY_ALERT_NOTIFICATION_ID, notification) }
    }

    private fun canPostNotifications(): Boolean {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            return ContextCompat.checkSelfPermission(
                this,
                Manifest.permission.POST_NOTIFICATIONS,
            ) == PackageManager.PERMISSION_GRANTED
        }
        return true
    }

    // Keep strategies/rom-profiles.json available to the native rootless
    // runtime without rebuilding it whenever a ROM profile changes.
    private fun syncProfilesAsset() {
        runCatching {
            val bytes = assets.open("rom-profiles.json").use { it.readBytes() }
            val out = File(filesDir, "rom-profiles.json")
            if (!out.exists() || !out.readBytes().contentEquals(bytes)) out.writeBytes(bytes)
        }
    }

    // Extract bundled strategy patch packs to files/bundled-patch-packs.
    // User-updatable overrides live separately in files/patch-packs (docs/patch-packs.md).
    private fun syncPatchPacksAssets() {
        runCatching {
            val dir = File(filesDir, "bundled-patch-packs")
            dir.mkdirs()
            val names = assets.list("patch-packs")?.filter { it.endsWith(".json") } ?: emptyList()
            val keep = names.toSet()
            dir.listFiles()?.forEach {
                if (it.isFile && it.name.endsWith(".json") && it.name !in keep) it.delete()
            }
            for (name in names) {
                val bytes = assets.open("patch-packs/$name").use { it.readBytes() }
                val out = File(dir, name)
                if (!out.exists() || !out.readBytes().contentEquals(bytes)) out.writeBytes(bytes)
            }
        }
    }

    private fun createNotificationChannels() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(NotificationManager::class.java)
            nm.createNotificationChannel(
                NotificationChannel(
                    CHANNEL_VM_RUNNING,
                    "Running VMs",
                    NotificationManager.IMPORTANCE_LOW,
                ).apply {
                    description = "Shown while a Wayondroid virtual machine is active"
                    setShowBadge(false)
                },
            )
            nm.createNotificationChannel(
                NotificationChannel(
                    CHANNEL_ROM_DOWNLOAD,
                    "ROM Downloads",
                    NotificationManager.IMPORTANCE_LOW,
                ).apply {
                    description = "Progress notifications for ROM image downloads"
                    setShowBadge(false)
                },
            )
            nm.createNotificationChannel(
                NotificationChannel(
                    CHANNEL_HARDWARE_ALERTS,
                    "Hardware Bridge Actions",
                    NotificationManager.IMPORTANCE_DEFAULT,
                ).apply {
                    description = "Notifications for host hardware bridge requests such as dial fallback"
                    setShowBadge(true)
                },
            )
            nm.createNotificationChannel(
                NotificationChannel(
                    CHANNEL_STATS,
                    "Guest Resource Stats",
                    NotificationManager.IMPORTANCE_LOW,
                ).apply {
                    description = "Ongoing CPU and memory summary while a guest instance is running"
                    setShowBadge(false)
                    setSound(null, null)
                    enableVibration(false)
                },
            )
            nm.createNotificationChannel(
                NotificationChannel(
                    CHANNEL_STATS_ALERTS,
                    "Guest CPU Spike Alerts",
                    NotificationManager.IMPORTANCE_DEFAULT,
                ).apply {
                    description = "Silent alerts when a guest process spikes CPU usage"
                    setShowBadge(true)
                    setSound(null, null)
                    enableVibration(false)
                },
            )
            nm.createNotificationChannel(
                NotificationChannel(
                    CHANNEL_MEMORY_ALERTS,
                    "Low Memory Alerts",
                    NotificationManager.IMPORTANCE_DEFAULT,
                ).apply {
                    description = "Prompts when host memory is low while a guest instance is running"
                    setShowBadge(true)
                },
            )
        }
    }

    companion object {
        const val CHANNEL_VM_RUNNING = "vine_vm_running"
        const val CHANNEL_ROM_DOWNLOAD = "vine_rom_download"
        const val CHANNEL_HARDWARE_ALERTS = "vine_hardware_alerts"
        const val CHANNEL_STATS = "vine_stats"
        const val CHANNEL_STATS_ALERTS = "vine_stats_alerts"
        const val CHANNEL_MEMORY_ALERTS = "vine_memory_alerts"
        const val ACTION_STOP_INSTANCE = "com.hexadecinull.vineos.ACTION_STOP_INSTANCE"
        const val EXTRA_INSTANCE_ID = "com.hexadecinull.vineos.extra.INSTANCE_ID"
        const val EXTRA_NAV_ROUTE = "com.hexadecinull.vineos.extra.NAV_ROUTE"
        private const val MEMORY_ALERT_NOTIFICATION_ID = 4300
        private const val BYTES_PER_MB = 1024L * 1024L
    }
}
