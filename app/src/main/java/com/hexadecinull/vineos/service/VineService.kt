package com.hexadecinull.vineos.service

import android.Manifest
import android.app.Notification
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.IBinder
import android.os.PowerManager
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.ContextCompat
import com.hexadecinull.vineos.MainActivity
import com.hexadecinull.vineos.VineApplication
import com.hexadecinull.vineos.VineApplication.Companion.CHANNEL_VM_RUNNING
import com.hexadecinull.vineos.bridge.BridgeStateStore
import dagger.hilt.android.AndroidEntryPoint

@AndroidEntryPoint
class VineService : Service() {
    private val stateStore: BridgeStateStore by lazy { BridgeStateStore(filesDir) }
    private var wakeLock: PowerManager.WakeLock? = null
    private var explicitStop = false

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val action = intent?.action
        if (action == ACTION_STOP) {
            explicitStop = true
            stateStore.updateInstanceState(0)
            hardwareBridge()?.setInstanceRunning(false)
            releaseWakeLock()
            stopForeground(STOP_FOREGROUND_REMOVE)
            stopSelf()
            return START_NOT_STICKY
        }

        val persisted = stateStore.load()
        val runningCount =
            when {
                intent != null && intent.hasExtra(EXTRA_RUNNING) -> intent.getIntExtra(EXTRA_RUNNING, 0)
                persisted.instanceRunning -> persisted.runningCount
                else -> 0
            }

        // System restarted a sticky service after process kill, but no instance was actually running.
        if (intent == null && !persisted.instanceRunning) {
            Log.i(TAG, "Restarted with null intent and no persisted running instance; stopping")
            releaseWakeLock()
            hardwareBridge()?.setInstanceRunning(false)
            stopSelf()
            return START_NOT_STICKY
        }

        explicitStop = false
        val normalizedCount = runningCount.coerceAtLeast(1)
        stateStore.updateInstanceState(normalizedCount)

        startForeground(NOTIF_ID, buildNotification(this, runningCount))
        acquireWakeLock()
        hardwareBridge()?.setInstanceRunning(true)
        return START_STICKY
    }

    override fun onDestroy() {
        releaseWakeLock()
        if (!explicitStop) {
            // Normal stopService() path (e.g. VineVMManager when activeCount drops to 0).
            // Unexpected SIGKILL/LMK skips onDestroy(), leaving persisted state intact for START_STICKY restore.
            stateStore.updateInstanceState(0)
        }
        // Always stop the bridge/helper listeners and release any torch the guest owned.
        hardwareBridge()?.setInstanceRunning(false)
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun hardwareBridge() = (application as? VineApplication)?.hardwareBridge

    private fun acquireWakeLock() {
        val pm = getSystemService(PowerManager::class.java) ?: return
        val lock =
            wakeLock ?: pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, WAKELOCK_TAG).apply {
                setReferenceCounted(false)
            }.also { wakeLock = it }
        if (!lock.isHeld) {
            runCatching { lock.acquire() }
                .onFailure { Log.w(TAG, "Failed to acquire partial wake lock", it) }
        }
    }

    private fun releaseWakeLock() {
        val lock = wakeLock ?: return
        if (lock.isHeld) {
            runCatching { lock.release() }
                .onFailure { Log.w(TAG, "Failed to release partial wake lock", it) }
        }
    }

    companion object {
        private const val TAG = "VineService"
        private const val WAKELOCK_TAG = "vineos:hardware_bridge"
        const val ACTION_START = "com.hexadecinull.vineos.START_SERVICE"
        const val ACTION_STOP = "com.hexadecinull.vineos.STOP_SERVICE"
        const val EXTRA_RUNNING = "com.hexadecinull.vineos.extra.RUNNING"
        private const val NOTIF_ID = 1001

        fun buildNotification(context: Context, runningCount: Int): Notification {
            val contentText = when (runningCount) {
                0 -> "Starting an instance"
                1 -> "1 instance running"
                else -> "$runningCount instances running"
            }
            val openAppIntent = PendingIntent.getActivity(
                context,
                0,
                Intent(context, MainActivity::class.java),
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
            )
            return NotificationCompat.Builder(context, CHANNEL_VM_RUNNING)
                .setContentTitle("Wayondroid")
                .setContentText(contentText)
                .setSmallIcon(android.R.drawable.ic_menu_info_details)
                .setContentIntent(openAppIntent)
                .setOngoing(true)
                .setSilent(true)
                .build()
        }

        // Updates the running-count text of the notification while the service is already up
        fun postCount(context: Context, runningCount: Int) {
            BridgeStateStore(context.filesDir).updateInstanceState(runningCount)
            val granted =
                ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED
            if (granted) NotificationManagerCompat.from(context).notify(NOTIF_ID, buildNotification(context, runningCount))
        }
    }
}
