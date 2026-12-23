package com.hexadecinull.vineos

import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager
import android.os.Build
import dagger.hilt.android.HiltAndroidApp
import java.io.File

@HiltAndroidApp
class VineApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        createNotificationChannels()
        syncProfilesAsset()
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
        }
    }

    companion object {
        const val CHANNEL_VM_RUNNING = "vine_vm_running"
        const val CHANNEL_ROM_DOWNLOAD = "vine_rom_download"
    }
}
