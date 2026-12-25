package com.hexadecinull.vineos.domain

import java.io.File
import java.util.TimeZone
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive

enum class InstancePropSource {
    PROFILE,
    USER,
}

data class InstancePropValidation(
    val error: String? = null,
    val warning: String? = null,
) {
    val isValid: Boolean get() = error == null
}

data class InstancePropPreset(
    val id: String,
    val label: String,
    val description: String,
    val props: Map<String, String>,
)

data class AppliedPropsReport(
    val profileName: String? = null,
    val profileProps: Map<String, String> = emptyMap(),
    val userProps: Map<String, String> = emptyMap(),
)

object InstancePropValidator {
    val ALLOWED_PREFIXES: List<String> = listOf(
        "ro.",
        "persist.",
        "dalvik.vm.",
    )

    val FORBIDDEN_PREFIXES: List<String> = listOf(
        "vine.",
        "gsm.",
        "persist.vine.",
    )

    val DANGEROUS_KEYS: Map<String, String> = linkedMapOf(
        "ro.debuggable" to "Enables guest debugging; apps may refuse to run.",
        "ro.secure" to "Lowers guest security posture; apps may refuse to run.",
        "ro.adb.secure" to "Disables ADB authentication inside the guest.",
        "ro.build.selinux" to "Changes SELinux reporting; may trigger integrity checks.",
        "ro.boot.verifiedbootstate" to "Overrides verified boot state; may trigger integrity checks.",
        "ro.boot.flash.locked" to "Overrides bootloader lock state; may trigger integrity checks.",
        "ro.boot.veritymode" to "Overrides dm-verity mode reporting.",
        "ro.zygote" to "May prevent the guest from booting if unsupported.",
        "persist.sys.usb.config" to "Changes guest USB gadget configuration.",
        "persist.sys.strictmode.disable" to "Changes StrictMode enforcement across guest apps.",
    )

    fun isForbidden(key: String): Boolean =
        FORBIDDEN_PREFIXES.any { key.startsWith(it) }

    fun warningFor(key: String): String? =
        DANGEROUS_KEYS[key]

    fun validateKey(key: String): InstancePropValidation {
        if (key.isEmpty()) {
            return InstancePropValidation(error = "Key cannot be empty.")
        }
        if (key.any { it.isWhitespace() }) {
            return InstancePropValidation(error = "Key cannot contain spaces or newlines.")
        }
        if ('=' in key) {
            return InstancePropValidation(error = "Key cannot contain '='.")
        }
        if (key.any { it.code < 0x20 || it.code == 0x7F }) {
            return InstancePropValidation(error = "Key contains control characters.")
        }
        if (isForbidden(key)) {
            return InstancePropValidation(error = "Reserved for host bridge (vine.*, gsm.*, persist.vine.*).")
        }
        val matchedPrefix = ALLOWED_PREFIXES.firstOrNull { key.startsWith(it) }
        if (matchedPrefix == null) {
            return InstancePropValidation(error = "Key must start with ro., persist., or dalvik.vm.")
        }
        if (key.length == matchedPrefix.length) {
            return InstancePropValidation(error = "Key must include a name after '$matchedPrefix'.")
        }
        return InstancePropValidation(warning = warningFor(key))
    }

    fun validateValue(value: String): InstancePropValidation {
        if (value.contains('\n') || value.contains('\r')) {
            return InstancePropValidation(error = "Value cannot contain newlines.")
        }
        if (value.contains('\u0000')) {
            return InstancePropValidation(error = "Value cannot contain null characters.")
        }
        return InstancePropValidation()
    }

    fun validate(key: String, value: String): InstancePropValidation {
        val keyResult = validateKey(key)
        if (!keyResult.isValid) return keyResult
        val valueResult = validateValue(value)
        if (!valueResult.isValid) return valueResult
        return keyResult
    }
}

object InstancePropPresets {
    val DEVICE_IDENTITY_KEYS = listOf(
        "ro.product.model",
        "ro.product.brand",
        "ro.product.manufacturer",
        "ro.product.device",
    )

    val deviceIdentities: List<InstancePropPreset> = listOf(
        InstancePropPreset(
            id = "pixel_9_pro",
            label = "Pixel 9 Pro",
            description = "Google caiman",
            props = linkedMapOf(
                "ro.product.brand" to "google",
                "ro.product.manufacturer" to "Google",
                "ro.product.model" to "Pixel 9 Pro",
                "ro.product.device" to "caiman",
            ),
        ),
        InstancePropPreset(
            id = "galaxy_s24_ultra",
            label = "Galaxy S24 Ultra",
            description = "Samsung e3q",
            props = linkedMapOf(
                "ro.product.brand" to "samsung",
                "ro.product.manufacturer" to "samsung",
                "ro.product.model" to "SM-S928B",
                "ro.product.device" to "e3q",
            ),
        ),
        InstancePropPreset(
            id = "generic_tablet",
            label = "Generic Tablet",
            description = "VineOS tablet",
            props = linkedMapOf(
                "ro.product.brand" to "generic",
                "ro.product.manufacturer" to "VineOS",
                "ro.product.model" to "VineOS Tablet",
                "ro.product.device" to "vine_tablet",
            ),
        ),
    )

    val locales: List<InstancePropPreset> = listOf(
        "en-US" to "English (US)",
        "en-GB" to "English (UK)",
        "ja-JP" to "Japanese",
        "de-DE" to "German",
        "fr-FR" to "French",
        "zh-CN" to "Chinese (Simplified)",
    ).map { (code, name) ->
        InstancePropPreset(
            id = "locale_$code",
            label = code,
            description = name,
            props = linkedMapOf("ro.product.locale" to code),
        )
    }

    fun timezones(): List<InstancePropPreset> {
        val hostTz = TimeZone.getDefault().id
        val ids = (listOf(hostTz) + listOf("UTC", "America/New_York", "Europe/London", "Asia/Tokyo"))
            .distinct()
        return ids.map { tz ->
            InstancePropPreset(
                id = "tz_$tz",
                label = if (tz == hostTz) "$tz (Host)" else tz,
                description = "persist.sys.timezone",
                props = linkedMapOf("persist.sys.timezone" to tz),
            )
        }
    }

    val screenDpis: List<InstancePropPreset> = listOf(240, 320, 420, 480).map { dpi ->
        InstancePropPreset(
            id = "dpi_$dpi",
            label = "$dpi dpi",
            description = "ro.sf.lcd_density",
            props = linkedMapOf("ro.sf.lcd_density" to dpi.toString()),
        )
    }

    /**
     * Defaults the runtime applies on every boot from the host OS (shown in
     * the props editor): locale and timezone from the host, and the first-boot
     * setup wizard skipped (device_provisioned=1, user_setup_complete=1).
     */
    const val HOST_DEFAULTS_NOTE: String =
        "On every boot: first-boot setup wizard is skipped " +
            "(device_provisioned=1, user_setup_complete=1) and the timezone and " +
            "locale follow the host OS."

    fun hostDefaults(): List<InstancePropPreset> {
        val hostTz = TimeZone.getDefault().id
        val hostLocale = java.util.Locale.getDefault().toLanguageTag()
        return listOf(
            InstancePropPreset(
                id = "host_locale",
                label = "$hostLocale (Host)",
                description = "Host language: persist.sys.locale + system_locales",
                props = linkedMapOf(
                    "persist.sys.locale" to hostLocale,
                    "ro.product.locale" to hostLocale,
                ),
            ),
            InstancePropPreset(
                id = "host_timezone",
                label = "$hostTz (Host)",
                description = "Host timezone: persist.sys.timezone",
                props = linkedMapOf("persist.sys.timezone" to hostTz),
            ),
        )
    }
}

object InstancePropsStore {
    const val PROPS_FILE = "props.json"
    const val APPLIED_REPORT_FILE = "debug/applied-props.json"

    private val prettyJson = Json {
        prettyPrint = true
        ignoreUnknownKeys = true
    }

    fun propsFile(storagePath: String): File = File(storagePath, PROPS_FILE)

    fun appliedReportFile(storagePath: String): File = File(storagePath, APPLIED_REPORT_FILE)

    fun readUserProps(storagePath: String): LinkedHashMap<String, String> {
        val file = propsFile(storagePath)
        if (!file.isFile) return LinkedHashMap()
        return runCatching {
            val root = prettyJson.parseToJsonElement(file.readText()).jsonObject
            parseStringMap(root)
        }.getOrElse { LinkedHashMap() }
    }

    fun writeUserProps(storagePath: String, props: Map<String, String>) {
        val dir = File(storagePath)
        if (!dir.exists()) return
        val file = File(dir, PROPS_FILE)
        val filtered = LinkedHashMap<String, String>()
        for ((k, v) in props) {
            if (InstancePropValidator.validate(k, v).isValid) {
                filtered[k] = v
            }
        }
        if (filtered.isEmpty()) {
            if (file.exists()) file.delete()
            return
        }
        val content = prettyJson.encodeToString(filtered)
        val tmp = File(dir, "$PROPS_FILE.tmp")
        tmp.writeText(content)
        if (!tmp.renameTo(file)) {
            file.writeText(content)
            tmp.delete()
        }
    }

    fun readAppliedReport(storagePath: String): AppliedPropsReport {
        val file = appliedReportFile(storagePath)
        if (!file.isFile) return AppliedPropsReport()
        return runCatching {
            val root = prettyJson.parseToJsonElement(file.readText()).jsonObject
            val profileName = runCatching { root["profileName"]?.jsonPrimitive?.content }.getOrNull()
            val profileProps = (root["profile"] as? JsonObject)?.let(::parseStringMap).orEmpty()
            val userProps = (root["user"] as? JsonObject)?.let(::parseStringMap).orEmpty()
            AppliedPropsReport(
                profileName = profileName,
                profileProps = profileProps,
                userProps = userProps,
            )
        }.getOrElse { AppliedPropsReport() }
    }

    private fun parseStringMap(obj: JsonObject): LinkedHashMap<String, String> {
        val out = LinkedHashMap<String, String>()
        for ((k, v) in obj) {
            val s = runCatching { v.jsonPrimitive.content }.getOrNull() ?: continue
            out[k] = s
        }
        return out
    }
}
