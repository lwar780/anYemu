package com.hexadecinull.vineos

import android.app.Activity
import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager
import android.os.Build
import android.os.Bundle
import com.hexadecinull.vineos.bridge.HostHardwareBridge
import dagger.hilt.android.HiltAndroidApp
import java.io.File

@HiltAndroidApp
class VineApplication : Application() {
    val hardwareBridge: HostHardwareBridge by lazy { HostHardwareBridge(this) }

    override fun onCreate() {
        super.onCreate()
        createNotificationChannels()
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
        hardwareBridge.stop()
        super.onTerminate()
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
        }
    }

    companion object {
        const val CHANNEL_VM_RUNNING = "vine_vm_running"
        const val CHANNEL_ROM_DOWNLOAD = "vine_rom_download"
        const val CHANNEL_HARDWARE_ALERTS = "vine_hardware_alerts"
        const val CHANNEL_STATS = "vine_stats"
        const val CHANNEL_STATS_ALERTS = "vine_stats_alerts"
    }
}
