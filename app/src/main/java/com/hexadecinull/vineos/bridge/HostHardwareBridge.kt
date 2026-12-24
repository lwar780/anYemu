package com.hexadecinull.vineos.bridge

import android.Manifest
import android.app.Activity
import android.app.NotificationManager
import android.app.PendingIntent
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.net.Uri
import android.nfc.NfcAdapter
import android.os.Build
import android.os.Bundle
import android.os.FileObserver
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.os.SystemClock
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.provider.Settings
import android.telephony.TelephonyManager
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import com.hexadecinull.vineos.R
import com.hexadecinull.vineos.VineApplication
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.lang.ref.WeakReference
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicInteger

/**
 * Lifecycle-safe host hardware bridge started from [VineApplication].
 *
 * Polls once per second on a dedicated [HandlerThread] and only writes state when at least one
 * active instance directory (`filesDir/instances/<id>/rootless`) exists.
 *
 * State files written atomically into `<instance>/rootless/run/`:
 * - `health.json` (plus fake sysfs under `<instance>/rootless/battery/{battery,usb,wireless}/`)
 * - `location.json`
 * - `sensors.json`
 * - `telephony.json`
 * - `bluetooth.json`
 * - `nfc.json`
 *
 * Request files consumed atomically from `<instance>/rootless/run/`:
 * - `vibrate.req`
 * - `dial.req`
 * - `bluetooth.req`
 * - `nfc.req`
 * - `torch.req` (`on`, `on <level>` or `off`)
 */
class HostHardwareBridge(
    context: Context,
) {
    private val appContext: Context = context.applicationContext
    private val batteryBridge = BatteryBridge(appContext)
    private val mainHandler = Handler(Looper.getMainLooper())

    @Volatile private var torchOn = false

    private val sensorManager: SensorManager? = appContext.getSystemService(SensorManager::class.java)
    private val locationManager: LocationManager? = appContext.getSystemService(LocationManager::class.java)
    private val telephonyManager: TelephonyManager? = appContext.getSystemService(TelephonyManager::class.java)
    private val bluetoothManager: BluetoothManager? = appContext.getSystemService(BluetoothManager::class.java)
    private val notificationManager: NotificationManager? = appContext.getSystemService(NotificationManager::class.java)
    private val stateStore = BridgeStateStore(appContext.filesDir)
    private val pollScheduler = AdaptivePollScheduler()
    private val stateChangeTracker = StateChangeTracker(STATE_HEARTBEAT_MS)
    private val statsNotifier = HostStatsNotifier(appContext, notificationManager)
    private val shakeDetector = ShakeDetector()
    private val nfcAdapter: NfcAdapter? = runCatching { NfcAdapter.getDefaultAdapter(appContext) }.getOrNull()

    private val notificationSeq = AtomicInteger(DIAL_NOTIFICATION_ID_BASE)

    @Volatile
    private var running = false

    @Volatile
    private var handlerThread: HandlerThread? = null

    @Volatile
    private var workerHandler: Handler? = null

    @Volatile
    private var foregroundActivityRef: WeakReference<Activity>? = null
    @Volatile
    private var uiInForeground = false

    @Volatile
    private var instanceRunningHint = false

    @Volatile
    private var pendingNfcScan = false

    @Volatile
    private var sensorsRegistered = false

    @Volatile
    private var shakeSensorRegistered = false

    @Volatile
    private var locationRegistered = false

    @Volatile
    private var activeLocationProvider: String = ""

    @Volatile
    private var latestLocation: Location? = null

    private data class SensorReading(
        val type: Int,
        val name: String,
        val values: FloatArray,
        val accuracy: Int,
        val timestampNs: Long,
    )

    private val sensorReadings = ConcurrentHashMap<Int, SensorReading>()
    private val availableSensorNames = ConcurrentHashMap<Int, String>()
    private val sensorSampleSeqs = ConcurrentHashMap<Int, AtomicInteger>()
    private val sensorShmWriters = ConcurrentHashMap<String, SensorsShmWriter>()
    private val demandObservers = ConcurrentHashMap<String, FileObserver>()
    private val tickLock = Any()
    @Volatile
    private var registeredSensorPeriods: Map<Int, Int> = emptyMap()
    @Volatile
    private var sensorAvailabilityDirty = true
    @Volatile
    private var instanceShmModes: Map<String, Boolean> = emptyMap()
    @Volatile
    private var lastBtAction: String = ""

    @Volatile
    private var lastBtActionStatus: String = "idle"

    @Volatile
    private var nfcReaderMode: String = "idle"

    @Volatile
    private var nfcReaderActive = false

    @Volatile
    private var lastNfcAction: String = ""

    @Volatile
    private var lastNfcActionStatus: String = "idle"

    @Volatile
    private var lastNfcTagUid: String = ""

    private val sensorListener =
        object : SensorEventListener {
            override fun onSensorChanged(event: SensorEvent) {
                val sensor = event.sensor ?: return
                val reading =
                    SensorReading(
                        type = sensor.type,
                        name = sensorTypeKey(sensor.type),
                        values = event.values.copyOf(),
                        accuracy = event.accuracy,
                        timestampNs = event.timestamp,
                    )
                sensorReadings[sensor.type] = reading
                val seq = sensorSampleSeqs.computeIfAbsent(sensor.type) { AtomicInteger(0) }.incrementAndGet()
                val slotIndex = TRACKED_SENSOR_TYPES.indexOf(sensor.type)
                if (slotIndex >= 0 && sensorShmWriters.isNotEmpty()) {
                    val slot =
                        SensorsShmProtocol.SlotState(
                            type = sensor.type,
                            present = availableSensorNames.containsKey(sensor.type),
                            hasSample = true,
                            accuracy = reading.accuracy,
                            timestampNs = reading.timestampNs,
                            values = reading.values,
                            sampleSeq = seq,
                        )
                    val nowBootNs = SystemClock.elapsedRealtimeNanos()
                    for (writer in sensorShmWriters.values) {
                        writer.writeSlot(slotIndex, nowBootNs, slot)
                    }
                }
            }
            override fun onAccuracyChanged(
                sensor: Sensor?,
                accuracy: Int,
            ) {
                if (sensor == null) return
                val existing = sensorReadings[sensor.type] ?: return
                sensorReadings[sensor.type] = existing.copy(accuracy = accuracy)
            }
        }

    private val shakeSensorListener =
        object : SensorEventListener {
            override fun onSensorChanged(event: SensorEvent) {
                if (!running) return
                val sensor = event.sensor ?: return
                if (sensor.type != Sensor.TYPE_ACCELEROMETER) return
                val values = event.values
                if (values.size < 3) return
                val eventTimeMs = event.timestamp / 1_000_000L
                if (shakeDetector.feed(eventTimeMs, values[0], values[1], values[2])) {
                    onShakeDetected()
                }
            }

            override fun onAccuracyChanged(
                sensor: Sensor?,
                accuracy: Int,
            ) {
                // Not needed for shake gesture detection.
            }
        }

    private val locationListener =
        object : LocationListener {
            override fun onLocationChanged(location: Location) {
                latestLocation = location
            }

            @Deprecated("Deprecated in Android API")
            override fun onStatusChanged(
                provider: String?,
                status: Int,
                extras: Bundle?,
            ) {
                // No-op; required for older API levels.
            }

            override fun onProviderEnabled(provider: String) {
                // Handled on next poll tick.
            }

            override fun onProviderDisabled(provider: String) {
                if (provider == activeLocationProvider) {
                    activeLocationProvider = ""
                }
            }
        }

    private val pollRunnable =
        object : Runnable {
            override fun run() {
                if (!running) return
                val nextDelayMs =
                    runCatching { tick() }
                        .onFailure { Log.w(TAG, "Hardware bridge tick failed", it) }
                        .getOrDefault(AdaptivePollScheduler.DEFAULT_ACTIVE_NORMAL_MS)
                val handler = workerHandler
                if (running && handler != null) {
                    handler.removeCallbacks(this)
                    handler.postDelayed(this, nextDelayMs)
                }
            }
        }

    /**
     * Tracks the currently resumed activity so NFC reader mode and Bluetooth enable prompts
     * can safely attach to an activity when one is in the foreground.
     */
    fun setForegroundActivity(activity: Activity?) {
        val prev = foregroundActivityRef?.get()
        if (activity == null) {
            uiInForeground = false
            if (prev != null && nfcReaderActive) {
                disableNfcReaderMode(prev)
            }
            foregroundActivityRef = null
        } else {
            uiInForeground = true
            foregroundActivityRef = WeakReference(activity)
            // If an NFC scan request arrived while paused/backgrounded, fulfill it on resume.
            if (pendingNfcScan && !activity.isFinishing && !activity.isDestroyed) {
                val enabled = runCatching { nfcAdapter?.isEnabled == true }.getOrDefault(false)
                if (enabled) {
                    pendingNfcScan = false
                    enableNfcReaderMode(activity)
                }
            }
            // Drain any *.req files that arrived while paused and return to fast polling.
            pollScheduler.reset()
            requestImmediateTick()
        }
    }

    /**
     * Hints whether a VM instance is currently running (typically driven by [com.hexadecinull.vineos.service.VineService]).
     * Ensures the bridge is started while running and releases any stale torch when stopped.
     */
    fun setInstanceRunning(isRunning: Boolean) {
        instanceRunningHint = isRunning
        if (isRunning) {
            start()
            pollScheduler.reset()
            requestImmediateTick()
        } else {
            releaseTorchIfOn("instance_stopped")
            statsNotifier.clear()
            pollScheduler.reset()
            requestImmediateTick()
        }
    }

    /**
     * Schedules an immediate tick on the worker thread without waiting for the current backoff delay.
     */
    fun requestImmediateTick() {
        val handler = workerHandler ?: return
        if (!running) return
        pollScheduler.reset()
        handler.removeCallbacks(pollRunnable)
        handler.post(pollRunnable)
    }

    /**
     * Starts the background polling thread. Idempotent and safe to call after [stop].
     */
    @Synchronized
    fun start() {
        if (running) return
        val persisted = stateStore.load()
        torchOn = persisted.torchOwnedOn
        if (persisted.torchOwnedOn && StateWriters.findActiveRootlessDirs(appContext.filesDir).isEmpty()) {
            releaseTorchIfOn("stale_on_start")
        }
        val thread = HandlerThread("HostHardwareBridge").apply { start() }
        val handler = Handler(thread.looper)
        handlerThread = thread
        workerHandler = handler
        pollScheduler.reset()
        running = true
        handler.post(pollRunnable)
        Log.i(TAG, "HostHardwareBridge started")
    }

    /**
     * Stops polling, unregisters sensors/location/NFC listeners, and quits the worker thread cleanly.
     */
    @Synchronized
    fun stop() {
        if (!running) return
        running = false

        val handler = workerHandler
        val thread = handlerThread
        workerHandler = null
        handlerThread = null

        handler?.removeCallbacksAndMessages(null)
        // Wait for any in-flight tick() or observer callback to finish, and prevent
        // new ones from mutating resources during teardown.
        synchronized(tickLock) {
            unregisterSensors()
            unregisterShakeSensor()
            releaseSensorResources()
            unregisterLocation()
            foregroundActivityRef?.get()?.let { activity ->
                if (nfcReaderActive) {
                    disableNfcReaderMode(activity)
                }
            }
            batteryBridge.clearCache()
            stateChangeTracker.clear()
            statsNotifier.clear()
            pendingNfcScan = false
            // Never leave the flashlight burning after the guest that lit it is gone.
            releaseTorchIfOn("bridge_stop")
        }
        runCatching { thread?.quitSafely() }
        Log.i(TAG, "HostHardwareBridge stopped")
    }

    /**
     * Clears any leftover `sensors.demand` file for an instance being stopped so a subsequent
     * restart cannot keep host sensor listeners registered for a stopped guest.
     */
    fun clearSensorDemand(rootlessDir: File) {
        SensorDemand.clearFile(File(rootlessDir, "run"))
    }

    private fun tick(): Long {
        synchronized(tickLock) {
            if (!running) {
                return pollScheduler.nextDelayMs(
                    hasActiveInstances = false,
                    hadRequest = false,
                    stateChanged = false,
                    uiInForeground = uiInForeground,
                )
            }
        val rootlessDirs = StateWriters.findActiveRootlessDirs(appContext.filesDir)
        if (rootlessDirs.isEmpty()) {
            // Release listeners and any stale torch when no instance is active to conserve battery.
            if (sensorsRegistered) unregisterSensors()
            if (shakeSensorRegistered) unregisterShakeSensor()
            releaseSensorResources()
            if (locationRegistered) unregisterLocation()
            stateChangeTracker.clear()
            statsNotifier.clear()
            releaseTorchIfOn("no_active_instance")
            return pollScheduler.nextDelayMs(
                hasActiveInstances = false,
                hadRequest = false,
                stateChanged = false,
                uiInForeground = uiInForeground,
            )
        }

        val nowBootNs = SystemClock.elapsedRealtimeNanos()
        ensureSensorAvailabilityLoaded()
        reconcileSensorObservers(rootlessDirs)
        reconcileSensorRegistration(rootlessDirs, nowBootNs)
        syncSensorShmWriters(rootlessDirs, nowBootNs)
        ensureShakeSensorRegistered()
        ensureLocationRegistered()
        val nowMs = System.currentTimeMillis()
        runCatching { statsNotifier.update(rootlessDirs, nowMs) }
        val batterySnapshot = batteryBridge.readSnapshot(nowMs)
        val healthJson = batterySnapshot.toHealthJson()
        val locationJson = buildLocationJson(nowMs)
        val sensorsJson = buildSensorsJson(nowMs)
        val telephonyJson = buildTelephonyJson(nowMs)
        val bluetoothJson = buildBluetoothJson(nowMs)
        val nfcJson = buildNfcJson(nowMs)

        val healthFingerprint = fingerprintWithoutTimestamp(healthJson)
        val locationFingerprint = fingerprintWithoutTimestamp(locationJson)
        val sensorsFingerprint = fingerprintWithoutTimestamp(sensorsJson)
        val telephonyFingerprint = fingerprintWithoutTimestamp(telephonyJson)
        val bluetoothFingerprint = fingerprintWithoutTimestamp(bluetoothJson)
        val nfcFingerprint = fingerprintWithoutTimestamp(nfcJson)

        var anyStateChanged = false
        var totalRequestsProcessed = 0

        for (rootlessDir in rootlessDirs) {
            val runDir = File(rootlessDir, "run")
            if (!runDir.exists() && !runDir.mkdirs()) continue
            val keyPrefix = rootlessDir.absolutePath

            if (writeJsonIfChanged("$keyPrefix:health.json", File(runDir, "health.json"), healthJson, healthFingerprint, nowMs)) {
                anyStateChanged = true
            }
            batteryBridge.writeSysfs(rootlessDir, batterySnapshot)
            if (writeJsonIfChanged("$keyPrefix:location.json", File(runDir, "location.json"), locationJson, locationFingerprint, nowMs)) {
                anyStateChanged = true
            }
            val isInstanceShm = instanceShmModes[runDir.absolutePath] == true
            val effectiveSensorsFingerprint =
                if (isInstanceShm) {
                    "shm:${availableSensorNames.entries.sortedBy { it.key }.joinToString(",") { "${it.key}=${it.value}" }}"
                } else {
                    sensorsFingerprint
                }
            if (writeJsonIfChanged("$keyPrefix:sensors.json", File(runDir, "sensors.json"), sensorsJson, effectiveSensorsFingerprint, nowMs)) {
                anyStateChanged = true
            }
            if (writeJsonIfChanged("$keyPrefix:telephony.json", File(runDir, "telephony.json"), telephonyJson, telephonyFingerprint, nowMs)) {
                anyStateChanged = true
            }
            if (writeJsonIfChanged("$keyPrefix:bluetooth.json", File(runDir, "bluetooth.json"), bluetoothJson, bluetoothFingerprint, nowMs)) {
                anyStateChanged = true
            }
            if (writeJsonIfChanged("$keyPrefix:nfc.json", File(runDir, "nfc.json"), nfcJson, nfcFingerprint, nowMs)) {
                anyStateChanged = true
            }

            totalRequestsProcessed += processRequests(runDir)
        }

            return pollScheduler.nextDelayMs(
                hasActiveInstances = true,
                hadRequest = totalRequestsProcessed > 0,
                stateChanged = anyStateChanged,
                uiInForeground = uiInForeground,
            )
        }
    }
    private fun writeJsonIfChanged(
        cacheKey: String,
        target: File,
        json: JSONObject,
        fingerprint: String,
        nowMs: Long,
    ): Boolean {
        if (!stateChangeTracker.shouldWrite(cacheKey, fingerprint, nowMs)) {
            return false
        }
        val wrote = StateWriters.writeAtomicJson(target, json)
        if (wrote) {
            stateChangeTracker.markWritten(cacheKey, fingerprint, nowMs)
        }
        return wrote
    }

    private fun fingerprintWithoutTimestamp(json: JSONObject): String {
        val copy = JSONObject(json.toString())
        copy.remove("timestamp_ms")
        return copy.toString()
    }

    // -------------------------------------------------------------------------
    // Sensors
    // -------------------------------------------------------------------------

    private fun ensureSensorAvailabilityLoaded() {
        val manager = sensorManager ?: return
        if (availableSensorNames.isNotEmpty() && !sensorAvailabilityDirty) return
        val next = LinkedHashMap<Int, String>()
        for (type in TRACKED_SENSOR_TYPES) {
            val sensor = runCatching { manager.getDefaultSensor(type) }.getOrNull() ?: continue
            next[type] = sensor.name ?: sensorTypeKey(type)
        }
        if (availableSensorNames != next) {
            availableSensorNames.clear()
            availableSensorNames.putAll(next)
        }
        sensorAvailabilityDirty = false
    }

    private fun reconcileSensorObservers(rootlessDirs: List<File>) {
        val activeRunPaths = HashSet<String>()
        for (rootlessDir in rootlessDirs) {
            val runDir = File(rootlessDir, "run")
            if (!runDir.exists() && !runDir.mkdirs()) continue
            val path = runDir.absolutePath
            activeRunPaths.add(path)
            if (demandObservers.containsKey(path)) continue
            val mask =
                FileObserver.CREATE or
                    FileObserver.CLOSE_WRITE or
                    FileObserver.MOVED_TO or
                    FileObserver.DELETE
            @Suppress("DEPRECATION")
            val observer =
                object : FileObserver(path, mask) {
                    override fun onEvent(
                        event: Int,
                        relativePath: String?,
                    ) {
                        if (relativePath == SensorDemand.FILE_NAME) {
                            workerHandler?.post {
                                synchronized(tickLock) {
                                    if (!running) return@post
                                    val dirs = StateWriters.findActiveRootlessDirs(appContext.filesDir)
                                    reconcileSensorRegistration(dirs, SystemClock.elapsedRealtimeNanos())
                                }
                            }
                        }
                    }
                }
            runCatching { observer.startWatching() }
            demandObservers[path] = observer
        }
        val stale = demandObservers.keys.filter { !activeRunPaths.contains(it) }
        for (path in stale) {
            runCatching { demandObservers.remove(path)?.stopWatching() }
            SensorDemand.clearFile(File(path))
        }
    }

    private fun reconcileSensorRegistration(
        rootlessDirs: List<File>,
        nowBootNs: Long,
    ) {
        val manager = sensorManager ?: return
        val handler = workerHandler ?: return
        val demands =
            rootlessDirs.map { rootlessDir ->
                SensorDemand.readFile(File(rootlessDir, "run"))
            }
        val plan =
            SensorDemand.resolveRegistration(
                demands = demands,
                trackedTypes = TRACKED_SENSOR_TYPES,
                legacyPeriodUs = SensorDemand.LEGACY_FALLBACK_PERIOD_US,
                nowBootNs = nowBootNs,
            )
        val modes = LinkedHashMap<String, Boolean>(rootlessDirs.size)
        for (i in rootlessDirs.indices) {
            val runPath = File(rootlessDirs[i], "run").absolutePath
            modes[runPath] = plan.instanceShmModes.getOrElse(i) { false }
        }
        instanceShmModes = modes
        if (!SensorDemand.shouldReregister(registeredSensorPeriods, plan.periodsUs)) {
            return
        }

        unregisterSensors()
        if (plan.periodsUs.isEmpty()) {
            return
        }

        val registered = LinkedHashMap<Int, Int>()
        for ((type, periodUs) in plan.periodsUs) {
            val sensor = runCatching { manager.getDefaultSensor(type) }.getOrNull() ?: continue
            val ok =
                runCatching {
                    manager.registerListener(
                        sensorListener,
                        sensor,
                        periodUs,
                        0,
                        handler,
                    )
                }.getOrDefault(false)
            if (ok) {
                availableSensorNames[type] = sensor.name ?: sensorTypeKey(type)
                registered[type] = periodUs
            }
        }
        registeredSensorPeriods = registered
        sensorsRegistered = registered.isNotEmpty()
    }

    private fun syncSensorShmWriters(
        rootlessDirs: List<File>,
        nowBootNs: Long,
    ) {
        val activeKeys = HashSet<String>()
        val slots = buildSensorShmSlots()
        val available = sensorManager != null
        for (rootlessDir in rootlessDirs) {
            val runDir = File(rootlessDir, "run")
            if (!runDir.exists() && !runDir.mkdirs()) continue
            val key = runDir.absolutePath
            activeKeys.add(key)
            val writer =
                sensorShmWriters.computeIfAbsent(key) {
                    SensorsShmWriter(File(runDir, SensorsShmProtocol.FILE_NAME))
                }
            writer.writeFull(nowBootNs, available, slots)
        }
        val stale = sensorShmWriters.keys.filter { !activeKeys.contains(it) }
        for (key in stale) {
            sensorShmWriters.remove(key)?.close()
        }
    }

    private fun buildSensorShmSlots(): List<SensorsShmProtocol.SlotState> {
        val slots = ArrayList<SensorsShmProtocol.SlotState>(TRACKED_SENSOR_TYPES.size)
        for (type in TRACKED_SENSOR_TYPES) {
            val reading = sensorReadings[type]
            val present = availableSensorNames.containsKey(type)
            val seq = sensorSampleSeqs[type]?.get() ?: 0
            slots.add(
                SensorsShmProtocol.SlotState(
                    type = type,
                    present = present,
                    hasSample = reading != null,
                    accuracy = reading?.accuracy ?: 0,
                    timestampNs = reading?.timestampNs ?: 0L,
                    values = reading?.values ?: FloatArray(0),
                    sampleSeq = seq,
                ),
            )
        }
        return slots
    }

    private fun unregisterSensors() {
        val manager = sensorManager
        if (manager != null) {
            runCatching { manager.unregisterListener(sensorListener) }
        }
        registeredSensorPeriods = emptyMap()
        sensorsRegistered = false
    }

    private fun ensureShakeSensorRegistered() {
        if (shakeSensorRegistered) return
        val manager = sensorManager ?: return
        val handler = workerHandler ?: return
        val accelerometer = runCatching { manager.getDefaultSensor(Sensor.TYPE_ACCELEROMETER) }.getOrNull() ?: return
        val ok =
            runCatching {
                manager.registerListener(
                    shakeSensorListener,
                    accelerometer,
                    SensorManager.SENSOR_DELAY_UI,
                    handler,
                )
            }.getOrDefault(false)
        if (ok) {
            shakeSensorRegistered = true
        }
    }

    private fun unregisterShakeSensor() {
        val manager = sensorManager
        if (manager != null && shakeSensorRegistered) {
            runCatching { manager.unregisterListener(shakeSensorListener) }
        }
        shakeSensorRegistered = false
        shakeDetector.reset()
    }

    private fun onShakeDetected() {
        synchronized(tickLock) {
            if (!running) return
            val rootlessDirs = StateWriters.findActiveRootlessDirs(appContext.filesDir)
            if (rootlessDirs.isEmpty()) return
            val targetOn = !torchOn
            runCatching { handleTorchRequest(if (targetOn) "on" else "off") }
                .onFailure { Log.w(TAG, "shake torch toggle failed", it) }
            val eventJson =
                JSONObject()
                    .put("event", "shake_torch")
                    .put("on", torchOn)
                    .put("ts", System.currentTimeMillis())
            for (rootlessDir in rootlessDirs) {
                val runDir = File(rootlessDir, "run")
                StateWriters.writeAtomicJson(File(runDir, "gesture.json"), eventJson)
            }
        }
    }

    private fun releaseSensorResources() {
        for (observer in demandObservers.values) {
            runCatching { observer.stopWatching() }
        }
        demandObservers.clear()
        for (writer in sensorShmWriters.values) {
            runCatching { writer.close() }
        }
        sensorShmWriters.clear()
        instanceShmModes = emptyMap()
        sensorAvailabilityDirty = true
    }

    private fun buildSensorsJson(nowMs: Long): JSONObject {
        val root =
            JSONObject().apply {
                put("timestamp_ms", nowMs)
                put("available", sensorManager != null)
            }
        val sensorsObj = JSONObject()
        for (type in TRACKED_SENSOR_TYPES) {
            val key = sensorTypeKey(type)
            val reading = sensorReadings[type]
            val sensorName = availableSensorNames[type]
            val entry =
                JSONObject().apply {
                    put("present", sensorName != null)
                    if (sensorName != null) put("name", sensorName)
                    if (reading != null) {
                        val arr = JSONArray()
                        for (v in reading.values) {
                            arr.put(if (v.isFinite()) v.toDouble() else 0.0)
                        }
                        put("values", arr)
                        put("accuracy", reading.accuracy)
                        put("timestamp_ns", reading.timestampNs)
                    } else {
                        put("values", JSONArray())
                    }
                }
            sensorsObj.put(key, entry)
        }
        root.put("sensors", sensorsObj)
        return root
    }

    private fun sensorTypeKey(type: Int): String =
        when (type) {
            Sensor.TYPE_ACCELEROMETER -> "accelerometer"
            Sensor.TYPE_GYROSCOPE -> "gyroscope"
            Sensor.TYPE_MAGNETIC_FIELD -> "magnetic_field"
            Sensor.TYPE_LIGHT -> "light"
            Sensor.TYPE_PROXIMITY -> "proximity"
            Sensor.TYPE_ROTATION_VECTOR -> "rotation_vector"
            else -> "sensor_$type"
        }

    // -------------------------------------------------------------------------
    // Location
    // -------------------------------------------------------------------------

    private fun hasLocationPermission(): Boolean =
        ContextCompat.checkSelfPermission(
            appContext,
            Manifest.permission.ACCESS_FINE_LOCATION,
        ) == PackageManager.PERMISSION_GRANTED ||
            ContextCompat.checkSelfPermission(
                appContext,
                Manifest.permission.ACCESS_COARSE_LOCATION,
            ) == PackageManager.PERMISSION_GRANTED

    private fun ensureLocationRegistered() {
        val manager = locationManager
        if (manager == null || !hasLocationPermission()) {
            if (locationRegistered) unregisterLocation()
            return
        }
        if (locationRegistered && activeLocationProvider.isNotEmpty()) return

        val handler = workerHandler ?: return
        val preferredProviders = buildPreferredLocationProviders()
        val chosen =
            preferredProviders.firstOrNull { provider ->
                runCatching { manager.isProviderEnabled(provider) }.getOrDefault(false)
            } ?: return

        try {
            if (latestLocation == null) {
                latestLocation =
                    preferredProviders.firstNotNullOfOrNull { provider ->
                        runCatching { manager.getLastKnownLocation(provider) }.getOrNull()
                    }
            }
            manager.requestLocationUpdates(
                chosen,
                LOCATION_MIN_TIME_MS,
                LOCATION_MIN_DISTANCE_M,
                locationListener,
                handler.looper,
            )
            activeLocationProvider = chosen
            locationRegistered = true
        } catch (_: SecurityException) {
            locationRegistered = false
            activeLocationProvider = ""
        } catch (_: IllegalArgumentException) {
            locationRegistered = false
            activeLocationProvider = ""
        } catch (_: Exception) {
            locationRegistered = false
            activeLocationProvider = ""
        }
    }

    private fun unregisterLocation() {
        val manager = locationManager ?: return
        runCatching { manager.removeUpdates(locationListener) }
        locationRegistered = false
        activeLocationProvider = ""
    }

    private fun buildPreferredLocationProviders(): List<String> =
        buildList {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                add(LocationManager.FUSED_PROVIDER)
            }
            add(LocationManager.GPS_PROVIDER)
            add(LocationManager.NETWORK_PROVIDER)
        }

    private fun buildLocationJson(nowMs: Long): JSONObject {
        val granted = hasLocationPermission()
        val manager = locationManager
        if (manager == null) {
            return JSONObject().apply {
                put("timestamp_ms", nowMs)
                put("enabled", false)
                put("permission_granted", granted)
                put("has_fix", false)
                put("provider", "")
                put("reason", "unavailable")
            }
        }
        if (!granted) {
            return JSONObject().apply {
                put("timestamp_ms", nowMs)
                put("enabled", false)
                put("permission_granted", false)
                put("has_fix", false)
                put("provider", "")
                put("reason", "permission_missing")
            }
        }

        val loc = latestLocation
        val enabled =
            locationRegistered ||
                buildPreferredLocationProviders().any { provider ->
                    runCatching { manager.isProviderEnabled(provider) }.getOrDefault(false)
                }

        return JSONObject().apply {
            put("timestamp_ms", nowMs)
            put("enabled", enabled)
            put("permission_granted", true)
            put("provider", loc?.provider ?: activeLocationProvider)
            put("has_fix", loc != null)
            if (loc != null) {
                put("latitude", loc.latitude)
                put("longitude", loc.longitude)
                put("altitude", loc.altitude)
                put("accuracy", loc.accuracy.toDouble())
                put("bearing", loc.bearing.toDouble())
                put("speed", loc.speed.toDouble())
                put("time_ms", loc.time)
            }
        }
    }

    // -------------------------------------------------------------------------
    // Telephony (no phone number / IMEI / subscriber ID attempts)
    // -------------------------------------------------------------------------

    private fun buildTelephonyJson(nowMs: Long): JSONObject {
        val hasTelephony =
            appContext.packageManager.hasSystemFeature(PackageManager.FEATURE_TELEPHONY)
        val tm = telephonyManager
        if (tm == null) {
            return JSONObject().apply {
                put("timestamp_ms", nowMs)
                put("present", hasTelephony)
                put("sim_state", TelephonyManager.SIM_STATE_UNKNOWN)
                put("sim_state_name", "UNKNOWN")
                put("call_state", -1)
                put("call_state_name", "unknown")
            }
        }

        val simState =
            runCatching { tm.simState }.getOrDefault(TelephonyManager.SIM_STATE_UNKNOWN)
        val callState =
            try {
                @Suppress("DEPRECATION")
                tm.callState
            } catch (_: SecurityException) {
                -1
            } catch (_: Exception) {
                -1
            }
        val networkType =
            try {
                tm.dataNetworkType
            } catch (_: SecurityException) {
                -1
            } catch (_: Exception) {
                -1
            }

        return JSONObject().apply {
            put("timestamp_ms", nowMs)
            put("present", hasTelephony)
            put("sim_state", simState)
            put("sim_state_name", mapSimState(simState))
            put("network_operator_name", runCatching { tm.networkOperatorName }.getOrDefault(""))
            put("network_operator_numeric", runCatching { tm.networkOperator }.getOrDefault(""))
            put("sim_operator_name", runCatching { tm.simOperatorName }.getOrDefault(""))
            put("sim_operator_numeric", runCatching { tm.simOperator }.getOrDefault(""))
            put("network_country_iso", runCatching { tm.networkCountryIso }.getOrDefault(""))
            put("sim_country_iso", runCatching { tm.simCountryIso }.getOrDefault(""))
            put("phone_type", runCatching { tm.phoneType }.getOrDefault(TelephonyManager.PHONE_TYPE_NONE))
            put("is_network_roaming", runCatching { tm.isNetworkRoaming }.getOrDefault(false))
            put("network_type", networkType)
            put("call_state", callState)
            put("call_state_name", mapCallState(callState))
        }
    }

    private fun mapSimState(state: Int): String =
        when (state) {
            TelephonyManager.SIM_STATE_ABSENT -> "ABSENT"
            TelephonyManager.SIM_STATE_PIN_REQUIRED -> "PIN_REQUIRED"
            TelephonyManager.SIM_STATE_PUK_REQUIRED -> "PUK_REQUIRED"
            TelephonyManager.SIM_STATE_NETWORK_LOCKED -> "NETWORK_LOCKED"
            TelephonyManager.SIM_STATE_READY -> "READY"
            TelephonyManager.SIM_STATE_NOT_READY -> "NOT_READY"
            TelephonyManager.SIM_STATE_PERM_DISABLED -> "PERM_DISABLED"
            TelephonyManager.SIM_STATE_CARD_IO_ERROR -> "CARD_IO_ERROR"
            TelephonyManager.SIM_STATE_CARD_RESTRICTED -> "CARD_RESTRICTED"
            else -> "UNKNOWN"
        }

    private fun mapCallState(state: Int): String =
        when (state) {
            TelephonyManager.CALL_STATE_IDLE -> "idle"
            TelephonyManager.CALL_STATE_RINGING -> "ringing"
            TelephonyManager.CALL_STATE_OFFHOOK -> "offhook"
            else -> "unknown"
        }

    // -------------------------------------------------------------------------
    // Bluetooth
    // -------------------------------------------------------------------------

    private fun hasBluetoothConnectPermission(): Boolean =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            ContextCompat.checkSelfPermission(
                appContext,
                Manifest.permission.BLUETOOTH_CONNECT,
            ) == PackageManager.PERMISSION_GRANTED
        } else {
            true
        }

    private fun hasBluetoothScanPermission(): Boolean =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            ContextCompat.checkSelfPermission(
                appContext,
                Manifest.permission.BLUETOOTH_SCAN,
            ) == PackageManager.PERMISSION_GRANTED
        } else {
            true
        }

    private fun buildBluetoothJson(nowMs: Long): JSONObject {
        val adapter = runCatching { bluetoothManager?.adapter }.getOrNull()
        val connectGranted = hasBluetoothConnectPermission()
        if (adapter == null) {
            return JSONObject().apply {
                put("timestamp_ms", nowMs)
                put("present", false)
                put("enabled", false)
                put("state", "unavailable")
                put("permission_granted", connectGranted)
                put("last_action", lastBtAction)
                put("last_action_status", lastBtActionStatus)
            }
        }

        val enabled =
            try {
                adapter.isEnabled
            } catch (_: SecurityException) {
                false
            }
        val stateCode =
            try {
                adapter.state
            } catch (_: SecurityException) {
                BluetoothAdapter.STATE_OFF
            }
        val name =
            if (connectGranted) {
                try {
                    adapter.name.orEmpty()
                } catch (_: SecurityException) {
                    ""
                }
            } else {
                ""
            }
        val address =
            if (connectGranted) {
                try {
                    adapter.address.orEmpty()
                } catch (_: SecurityException) {
                    ""
                }
            } else {
                ""
            }
        val discovering =
            if (hasBluetoothScanPermission()) {
                try {
                    adapter.isDiscovering
                } catch (_: SecurityException) {
                    false
                }
            } else {
                false
            }

        val bondedArray = JSONArray()
        if (connectGranted) {
            try {
                adapter.bondedDevices?.forEach { device ->
                    bondedArray.put(
                        JSONObject().apply {
                            put("name", runCatching { device.name.orEmpty() }.getOrDefault(""))
                            put("address", runCatching { device.address.orEmpty() }.getOrDefault(""))
                            put("type", runCatching { device.type }.getOrDefault(0))
                        },
                    )
                }
            } catch (_: SecurityException) {
                // Permission revoked mid-call; leave array empty.
            }
        }

        return JSONObject().apply {
            put("timestamp_ms", nowMs)
            put("present", true)
            put("enabled", enabled)
            put("state", mapBluetoothState(stateCode))
            put("state_code", stateCode)
            put("permission_granted", connectGranted)
            put("scan_permission_granted", hasBluetoothScanPermission())
            put("name", name)
            put("address", address)
            put("discovering", discovering)
            put("bonded_devices", bondedArray)
            put("last_action", lastBtAction)
            put("last_action_status", lastBtActionStatus)
        }
    }

    private fun mapBluetoothState(state: Int): String =
        when (state) {
            BluetoothAdapter.STATE_ON -> "on"
            BluetoothAdapter.STATE_TURNING_ON -> "turning_on"
            BluetoothAdapter.STATE_TURNING_OFF -> "turning_off"
            BluetoothAdapter.STATE_OFF -> "off"
            else -> "unknown"
        }

    // -------------------------------------------------------------------------
    // NFC
    // -------------------------------------------------------------------------

    private fun buildNfcJson(nowMs: Long): JSONObject {
        val adapter = nfcAdapter
        if (adapter == null) {
            return JSONObject().apply {
                put("timestamp_ms", nowMs)
                put("present", false)
                put("enabled", false)
                put("reader_mode", "unavailable")
                put("last_action", lastNfcAction)
                put("last_action_status", lastNfcActionStatus)
            }
        }

        val enabled = runCatching { adapter.isEnabled }.getOrDefault(false)
        return JSONObject().apply {
            put("timestamp_ms", nowMs)
            put("present", true)
            put("enabled", enabled)
            put("reader_mode", nfcReaderMode)
            put("last_action", lastNfcAction)
            put("last_action_status", lastNfcActionStatus)
            if (lastNfcTagUid.isNotEmpty()) {
                put("last_tag_uid", lastNfcTagUid)
            }
        }
    }

    private fun enableNfcReaderMode(activity: Activity) {
        val adapter = nfcAdapter ?: return
        mainHandler.post {
            if (activity.isFinishing || activity.isDestroyed) {
                nfcReaderActive = false
                nfcReaderMode = "needs_foreground"
                lastNfcActionStatus = "needs_foreground_activity"
                return@post
            }
            val flags =
                NfcAdapter.FLAG_READER_NFC_A or
                    NfcAdapter.FLAG_READER_NFC_B or
                    NfcAdapter.FLAG_READER_NFC_F or
                    NfcAdapter.FLAG_READER_NFC_V
            val ok =
                runCatching {
                    adapter.enableReaderMode(
                        activity,
                        { tag ->
                            val id = tag?.id ?: return@enableReaderMode
                            lastNfcTagUid = id.joinToString(separator = "") { "%02X".format(it) }
                        },
                        flags,
                        null,
                    )
                }.isSuccess
            if (ok) {
                nfcReaderActive = true
                nfcReaderMode = "registered"
                lastNfcActionStatus = "reader_mode_enabled"
            } else {
                nfcReaderActive = false
                nfcReaderMode = "needs_foreground"
                lastNfcActionStatus = "reader_mode_failed"
            }
        }
    }

    private fun disableNfcReaderMode(activity: Activity) {
        val adapter = nfcAdapter ?: return
        mainHandler.post {
            runCatching { adapter.disableReaderMode(activity) }
            nfcReaderActive = false
            nfcReaderMode = "idle"
        }
    }

    // -------------------------------------------------------------------------
    // Request polling & atomic consumption
    // -------------------------------------------------------------------------

    private fun processRequests(runDir: File): Int {
        val consumed = StateWriters.consumeAllRequestFiles(runDir)
        for ((fileName, payload) in consumed) {
            when (fileName) {
                "vibrate.req" ->
                    runCatching { handleVibrateRequest(payload) }
                        .onFailure { Log.w(TAG, "vibrate.req handling failed", it) }
                "dial.req" ->
                    runCatching { handleDialRequest(payload) }
                        .onFailure { Log.w(TAG, "dial.req handling failed", it) }
                "bluetooth.req" ->
                    runCatching { handleBluetoothRequest(payload) }
                        .onFailure { Log.w(TAG, "bluetooth.req handling failed", it) }
                "nfc.req" ->
                    runCatching { handleNfcRequest(payload) }
                        .onFailure { Log.w(TAG, "nfc.req handling failed", it) }
                "torch.req" ->
                    runCatching { handleTorchRequest(payload) }
                        .onFailure { Log.w(TAG, "torch.req handling failed", it) }
                else -> Log.i(TAG, "Consumed unhandled request file: $fileName")
            }
        }
        return consumed.size
    }

    private fun releaseTorchIfOn(reason: String) {
        val shouldRelease = torchOn || stateStore.load().torchOwnedOn
        if (!shouldRelease) return
        Log.i(TAG, "Releasing torch ($reason)")
        runCatching { handleTorchRequest("off") }
            .onFailure { Log.w(TAG, "Failed to release torch ($reason)", it) }
        torchOn = false
        stateStore.setTorchOwnedOn(false)
    }

    private fun handleTorchRequest(payload: String) {
        val manager = appContext.getSystemService(CameraManager::class.java) ?: return
        val words = payload.trim().lowercase().split(Regex("\\s+"))
        val on = when (words.first()) {
            "on" -> true
            "off" -> false
            else -> return
        }
        val withFlash = manager.cameraIdList.filter {
            manager.getCameraCharacteristics(it).get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true
        }
        // Prefer the rear flash: some phones also expose a front one.
        val id = withFlash.firstOrNull {
            manager.getCameraCharacteristics(it).get(CameraCharacteristics.LENS_FACING) ==
                CameraCharacteristics.LENS_FACING_BACK
        } ?: withFlash.firstOrNull() ?: return
        val level = words.getOrNull(1)?.toIntOrNull()
        val maxLevel = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            manager.getCameraCharacteristics(id)
                .get(CameraCharacteristics.FLASH_INFO_STRENGTH_MAXIMUM_LEVEL) ?: 1
        } else {
            1
        }
        if (on && level != null && maxLevel > 1 && Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            manager.turnOnTorchWithStrengthLevel(id, level.coerceIn(1, maxLevel))
        } else {
            manager.setTorchMode(id, on)
        }
        torchOn = on
        stateStore.setTorchOwnedOn(on)
    }

    private fun getVibrator(): Vibrator? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            appContext.getSystemService(VibratorManager::class.java)?.defaultVibrator
        } else {
            @Suppress("DEPRECATION")
            appContext.getSystemService(Vibrator::class.java)
        }

    private fun handleVibrateRequest(payload: String) {
        val vibrator = getVibrator() ?: return
        if (!runCatching { vibrator.hasVibrator() }.getOrDefault(false)) return

        val trimmed = payload.trim()
        if (trimmed.isEmpty()) return
        if (trimmed.equals("cancel", ignoreCase = true) || trimmed.equals("stop", ignoreCase = true)) {
            runCatching { vibrator.cancel() }
            return
        }

        val hasAmplitude = runCatching { vibrator.hasAmplitudeControl() }.getOrDefault(false)
        val json = runCatching { if (trimmed.startsWith("{")) JSONObject(trimmed) else null }.getOrNull()

        if (json != null && json.has("pattern")) {
            val arr = json.optJSONArray("pattern") ?: return
            if (arr.length() == 0) return
            val timings = LongArray(arr.length()) { idx -> arr.optLong(idx, 0L).coerceIn(0L, MAX_VIBRATE_MS) }
            val effect = VibrationEffect.createWaveform(timings, -1)
            runCatching { vibrator.vibrate(effect) }
            return
        }

        val durationMs =
            when {
                json != null -> json.optLong("duration_ms", json.optLong("duration", DEFAULT_VIBRATE_MS))
                else -> trimmed.toLongOrNull() ?: DEFAULT_VIBRATE_MS
            }.coerceIn(1L, MAX_VIBRATE_MS)

        val requestedAmplitude =
            json?.optInt("amplitude", VibrationEffect.DEFAULT_AMPLITUDE)
                ?: VibrationEffect.DEFAULT_AMPLITUDE
        val amplitude =
            if (hasAmplitude && requestedAmplitude in 1..255) {
                requestedAmplitude
            } else {
                VibrationEffect.DEFAULT_AMPLITUDE
            }

        val effect = VibrationEffect.createOneShot(durationMs, amplitude)
        runCatching { vibrator.vibrate(effect) }
    }

    private fun handleDialRequest(payload: String) {
        val trimmed = payload.trim()
        if (trimmed.isEmpty()) return
        val rawNumber =
            if (trimmed.startsWith("{")) {
                val json = runCatching { JSONObject(trimmed) }.getOrNull() ?: return
                json.optString("number", json.optString("uri", "")).trim()
            } else {
                trimmed
            }
        if (rawNumber.isEmpty()) return

        val telUri =
            if (rawNumber.startsWith("tel:", ignoreCase = true)) {
                Uri.parse(rawNumber)
            } else {
                Uri.fromParts("tel", rawNumber, null)
            }
        val dialIntent =
            Intent(Intent.ACTION_DIAL, telUri).apply {
                addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            }

        val launched = runCatching { appContext.startActivity(dialIntent) }.isSuccess
        if (!launched) {
            postDialNotification(rawNumber, dialIntent)
        }
    }

    private fun postDialNotification(
        number: String,
        dialIntent: Intent,
    ) {
        val nm = notificationManager ?: return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            val granted =
                ContextCompat.checkSelfPermission(
                    appContext,
                    Manifest.permission.POST_NOTIFICATIONS,
                ) == PackageManager.PERMISSION_GRANTED
            if (!granted) return
        }

        val pendingIntent =
            PendingIntent.getActivity(
                appContext,
                notificationSeq.get(),
                dialIntent,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
            )
        val notification =
            NotificationCompat
                .Builder(appContext, VineApplication.CHANNEL_HARDWARE_ALERTS)
                .setSmallIcon(R.mipmap.ic_launcher)
                .setContentTitle("Dial request")
                .setContentText("Tap to dial $number")
                .setContentIntent(pendingIntent)
                .setAutoCancel(true)
                .build()

        runCatching { nm.notify(notificationSeq.incrementAndGet(), notification) }
    }

    private fun handleBluetoothRequest(payload: String) {
        val action = extractAction(payload)
        lastBtAction = action
        val adapter = runCatching { bluetoothManager?.adapter }.getOrNull()
        if (adapter == null) {
            lastBtActionStatus = "unavailable"
            return
        }

        when (action) {
            "enable" -> {
                val alreadyOn =
                    try {
                        adapter.isEnabled
                    } catch (_: SecurityException) {
                        false
                    }
                if (alreadyOn) {
                    lastBtActionStatus = "already_enabled"
                    return
                }
                val enableIntent =
                    Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE).apply {
                        addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    }
                val launched = runCatching { appContext.startActivity(enableIntent) }.isSuccess
                if (launched) {
                    lastBtActionStatus = "requested_enable"
                } else {
                    openBluetoothSettings()
                }
            }
            "disable" -> {
                // Direct BluetoothAdapter.disable() is disallowed for non-system apps on Android 13+.
                openBluetoothSettings()
            }
            "scan" -> {
                if (!hasBluetoothScanPermission()) {
                    lastBtActionStatus = "permission_missing"
                    return
                }
                val started =
                    try {
                        adapter.startDiscovery()
                    } catch (_: SecurityException) {
                        false
                    }
                lastBtActionStatus = if (started) "scan_started" else "scan_failed"
            }
            "stop_scan", "cancel_scan" -> {
                if (!hasBluetoothScanPermission()) {
                    lastBtActionStatus = "permission_missing"
                    return
                }
                runCatching { adapter.cancelDiscovery() }
                lastBtActionStatus = "scan_stopped"
            }
            else -> {
                lastBtActionStatus = "unknown_action"
            }
        }
    }

    private fun openBluetoothSettings() {
        val settingsIntent =
            Intent(Settings.ACTION_BLUETOOTH_SETTINGS).apply {
                addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            }
        val opened = runCatching { appContext.startActivity(settingsIntent) }.isSuccess
        lastBtActionStatus = if (opened) "opened_settings" else "settings_failed"
    }

    private fun handleNfcRequest(payload: String) {
        val action = extractAction(payload)
        lastNfcAction = action
        val adapter = nfcAdapter
        if (adapter == null) {
            nfcReaderMode = "unavailable"
            lastNfcActionStatus = "unavailable"
            return
        }

        val enabled = runCatching { adapter.isEnabled }.getOrDefault(false)
        when (action) {
            "scan" -> {
                if (!enabled) {
                    nfcReaderMode = "disabled"
                    lastNfcActionStatus = "nfc_disabled"
                    return
                }
                val activity = foregroundActivityRef?.get()
                if (activity != null && !activity.isFinishing && !activity.isDestroyed) {
                    pendingNfcScan = false
                    enableNfcReaderMode(activity)
                } else {
                    // Defer until an Activity resumes so requests arriving while paused still fire.
                    pendingNfcScan = true
                    nfcReaderMode = "needs_foreground"
                    lastNfcActionStatus = "needs_foreground_activity"
                }
            }
            "stop" -> {
                pendingNfcScan = false
                val activity = foregroundActivityRef?.get()
                if (activity != null && nfcReaderActive) {
                    disableNfcReaderMode(activity)
                } else {
                    nfcReaderActive = false
                    nfcReaderMode = "idle"
                }
                lastNfcActionStatus = "stopped"
            }
            "write" -> {
                // Full NDEF pairing/write protocol requires an active foreground Activity and discovered tag.
                nfcReaderMode = "needs_foreground"
                lastNfcActionStatus = "write_requires_foreground_activity"
            }
            else -> {
                lastNfcActionStatus = "unknown_action"
            }
        }
    }

    private fun extractAction(payload: String): String {
        val trimmed = payload.trim()
        if (trimmed.isEmpty()) return ""
        return if (trimmed.startsWith("{")) {
            val json = runCatching { JSONObject(trimmed) }.getOrNull()
            json?.optString("action", "")?.trim()?.lowercase().orEmpty()
        } else {
            trimmed.lowercase()
        }
    }

    companion object {
        private const val TAG = "HostHardwareBridge"
        private const val STATE_HEARTBEAT_MS = StateChangeTracker.DEFAULT_HEARTBEAT_MS
        private const val LOCATION_MIN_TIME_MS = 1000L
        private const val LOCATION_MIN_DISTANCE_M = 0f
        private const val DEFAULT_VIBRATE_MS = 100L
        private const val MAX_VIBRATE_MS = 5000L
        private const val DIAL_NOTIFICATION_ID_BASE = 4100

        private val TRACKED_SENSOR_TYPES =
            intArrayOf(
                Sensor.TYPE_ACCELEROMETER,
                Sensor.TYPE_GYROSCOPE,
                Sensor.TYPE_MAGNETIC_FIELD,
                Sensor.TYPE_LIGHT,
                Sensor.TYPE_PROXIMITY,
                Sensor.TYPE_ROTATION_VECTOR,
            )
    }
}
