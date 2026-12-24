package com.hexadecinull.vineos.bridge

import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import android.os.Build
import org.json.JSONObject
import java.io.File

/**
 * Reads host battery telemetry from sticky [Intent.ACTION_BATTERY_CHANGED] and [BatteryManager]
 * and renders both the `rootless/run/health.json` state file and fake `power_supply` sysfs trees
 * under `rootless/battery/{battery,usb,wireless}/`.
 */
class BatteryBridge(
    private val context: Context,
) {
    private val batteryManager: BatteryManager? =
        context.getSystemService(BatteryManager::class.java)
    private val sysfsCache = HashMap<String, String>()

    data class Snapshot(
        val timestampMs: Long,
        val present: Boolean,
        val status: String,
        val statusCode: Int,
        val health: String,
        val healthCode: Int,
        val capacity: Int,
        val level: Int,
        val scale: Int,
        val tempTenthsC: Int,
        val voltageMv: Int,
        val voltageNowUv: Long,
        val currentNowUa: Int,
        val chargeCounterUah: Int,
        val technology: String,
        val pluggedMask: Int,
        val acOnline: Boolean,
        val usbOnline: Boolean,
        val wirelessOnline: Boolean,
        val dockOnline: Boolean,
    ) {
        fun toHealthJson(): JSONObject =
            JSONObject().apply {
                put("timestamp_ms", timestampMs)
                put("present", present)
                put("status", status)
                put("status_code", statusCode)
                put("health", health)
                put("health_code", healthCode)
                put("capacity", capacity)
                put("level", level)
                put("scale", scale)
                put("temp_tenths_c", tempTenthsC)
                put("voltage_mv", voltageMv)
                put("voltage_now_uv", voltageNowUv)
                put("current_now_ua", currentNowUa)
                put("charge_counter_uah", chargeCounterUah)
                put("technology", technology)
                put("plugged", pluggedMask)
                put("ac_online", acOnline)
                put("usb_online", usbOnline)
                put("wireless_online", wirelessOnline)
                put("dock_online", dockOnline)
            }
    }

    fun readSnapshot(nowMs: Long = System.currentTimeMillis()): Snapshot {
        val intent =
            runCatching {
                context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
            }.getOrNull()

        val present = intent?.getBooleanExtra(BatteryManager.EXTRA_PRESENT, true) ?: true
        val level = intent?.getIntExtra(BatteryManager.EXTRA_LEVEL, -1) ?: -1
        val scale = intent?.getIntExtra(BatteryManager.EXTRA_SCALE, 100)?.takeIf { it > 0 } ?: 100
        val bmCapacity = readIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
        val capacity =
            when {
                level >= 0 -> ((level * 100f) / scale).toInt().coerceIn(0, 100)
                bmCapacity != null -> bmCapacity.coerceIn(0, 100)
                else -> 100
            }

        val statusCode =
            intent?.getIntExtra(BatteryManager.EXTRA_STATUS, BatteryManager.BATTERY_STATUS_UNKNOWN)
                ?: BatteryManager.BATTERY_STATUS_UNKNOWN
        val healthCode =
            intent?.getIntExtra(BatteryManager.EXTRA_HEALTH, BatteryManager.BATTERY_HEALTH_UNKNOWN)
                ?: BatteryManager.BATTERY_HEALTH_UNKNOWN
        val pluggedMask = intent?.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) ?: 0

        val tempTenthsC = intent?.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, DEFAULT_TEMP_TENTHS_C)
            ?: DEFAULT_TEMP_TENTHS_C
        val voltageMv =
            intent
                ?.getIntExtra(BatteryManager.EXTRA_VOLTAGE, DEFAULT_VOLTAGE_MV)
                ?.takeIf { it > 0 }
                ?: DEFAULT_VOLTAGE_MV
        val voltageNowUv = voltageMv.toLong() * 1000L

        val currentNowUa = readIntProperty(BatteryManager.BATTERY_PROPERTY_CURRENT_NOW) ?: 0
        val chargeCounterUah = readIntProperty(BatteryManager.BATTERY_PROPERTY_CHARGE_COUNTER) ?: 0
        val technology =
            intent?.getStringExtra(BatteryManager.EXTRA_TECHNOLOGY)?.takeIf { it.isNotBlank() }
                ?: DEFAULT_TECHNOLOGY

        val acOnline = (pluggedMask and BatteryManager.BATTERY_PLUGGED_AC) != 0
        val usbOnline = (pluggedMask and BatteryManager.BATTERY_PLUGGED_USB) != 0
        val wirelessOnline = (pluggedMask and BatteryManager.BATTERY_PLUGGED_WIRELESS) != 0
        val dockOnline =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                (pluggedMask and BatteryManager.BATTERY_PLUGGED_DOCK) != 0
            } else {
                false
            }

        return Snapshot(
            timestampMs = nowMs,
            present = present,
            status = mapStatus(statusCode),
            statusCode = statusCode,
            health = mapHealth(healthCode),
            healthCode = healthCode,
            capacity = capacity,
            level = if (level >= 0) level else capacity,
            scale = scale,
            tempTenthsC = tempTenthsC,
            voltageMv = voltageMv,
            voltageNowUv = voltageNowUv,
            currentNowUa = currentNowUa,
            chargeCounterUah = chargeCounterUah,
            technology = technology,
            pluggedMask = pluggedMask,
            acOnline = acOnline,
            usbOnline = usbOnline,
            wirelessOnline = wirelessOnline,
            dockOnline = dockOnline,
        )
    }

    /**
     * Writes fake battery sysfs trees under `<rootlessDir>/battery/{battery,usb,wireless}/`.
     */
    fun writeSysfs(
        rootlessDir: File,
        snapshot: Snapshot,
    ) {
        val batteryRoot = File(rootlessDir, "battery")
        val batteryPresent = if (snapshot.present) "1" else "0"

        val batteryAttrs =
            linkedMapOf(
                "type" to "Battery",
                "present" to batteryPresent,
                "online" to batteryPresent,
                "status" to snapshot.status,
                "health" to snapshot.health,
                "capacity" to snapshot.capacity.toString(),
                "temp" to snapshot.tempTenthsC.toString(),
                "voltage_now" to snapshot.voltageNowUv.toString(),
                "current_now" to snapshot.currentNowUa.toString(),
                "charge_counter" to snapshot.chargeCounterUah.toString(),
                "technology" to snapshot.technology,
            )
        StateWriters.writePowerSupplyDir(
            dir = File(batteryRoot, "battery"),
            name = "battery",
            attributes = batteryAttrs,
            cache = sysfsCache,
        )

        val usbAttrs =
            linkedMapOf(
                "type" to "USB",
                "present" to if (snapshot.usbOnline || snapshot.acOnline) "1" else "0",
                "online" to if (snapshot.usbOnline || snapshot.acOnline) "1" else "0",
                "status" to snapshot.status,
                "health" to snapshot.health,
                "capacity" to snapshot.capacity.toString(),
                "temp" to snapshot.tempTenthsC.toString(),
                "voltage_now" to snapshot.voltageNowUv.toString(),
                "current_now" to snapshot.currentNowUa.toString(),
                "charge_counter" to snapshot.chargeCounterUah.toString(),
                "technology" to snapshot.technology,
            )
        StateWriters.writePowerSupplyDir(
            dir = File(batteryRoot, "usb"),
            name = "usb",
            attributes = usbAttrs,
            cache = sysfsCache,
        )

        val wirelessAttrs =
            linkedMapOf(
                "type" to "Wireless",
                "present" to if (snapshot.wirelessOnline) "1" else "0",
                "online" to if (snapshot.wirelessOnline) "1" else "0",
                "status" to snapshot.status,
                "health" to snapshot.health,
                "capacity" to snapshot.capacity.toString(),
                "temp" to snapshot.tempTenthsC.toString(),
                "voltage_now" to snapshot.voltageNowUv.toString(),
                "current_now" to snapshot.currentNowUa.toString(),
                "charge_counter" to snapshot.chargeCounterUah.toString(),
                "technology" to snapshot.technology,
            )
        StateWriters.writePowerSupplyDir(
            dir = File(batteryRoot, "wireless"),
            name = "wireless",
            attributes = wirelessAttrs,
            cache = sysfsCache,
        )
    }

    fun clearCache() {
        sysfsCache.clear()
    }

    private fun readIntProperty(id: Int): Int? {
        val manager = batteryManager ?: return null
        val value = runCatching { manager.getIntProperty(id) }.getOrNull() ?: return null
        if (value == Int.MIN_VALUE || value == Int.MAX_VALUE) return null
        return value
    }

    private fun mapStatus(code: Int): String =
        when (code) {
            BatteryManager.BATTERY_STATUS_CHARGING -> "Charging"
            BatteryManager.BATTERY_STATUS_DISCHARGING -> "Discharging"
            BatteryManager.BATTERY_STATUS_FULL -> "Full"
            BatteryManager.BATTERY_STATUS_NOT_CHARGING -> "Not charging"
            else -> "Unknown"
        }

    private fun mapHealth(code: Int): String =
        when (code) {
            BatteryManager.BATTERY_HEALTH_GOOD -> "Good"
            BatteryManager.BATTERY_HEALTH_OVERHEAT -> "Overheat"
            BatteryManager.BATTERY_HEALTH_DEAD -> "Dead"
            BatteryManager.BATTERY_HEALTH_OVER_VOLTAGE -> "Over voltage"
            BatteryManager.BATTERY_HEALTH_UNSPECIFIED_FAILURE -> "Unspecified failure"
            BatteryManager.BATTERY_HEALTH_COLD -> "Cold"
            else -> "Unknown"
        }

    companion object {
        private const val DEFAULT_TEMP_TENTHS_C = 250
        private const val DEFAULT_VOLTAGE_MV = 4000
        private const val DEFAULT_TECHNOLOGY = "Li-ion"
    }
}
