package com.hexadecinull.vineos.domain

import android.content.Context
import android.os.StatFs
import dagger.hilt.android.qualifiers.ApplicationContext
import java.io.File
import java.io.IOException
import java.security.MessageDigest
import java.util.zip.ZipFile
import javax.inject.Inject
import javax.inject.Singleton
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive

data class ProvisionProgress(val fraction: Float, val step: String)

data class VromManifest(
    val supportedAbis: List<String>,
    val sha256: Map<String, String>,
    val kind: String? = null,
    val systemSource: String? = null,
    val vendorSource: String? = null,
) {
    // Made from a picked system.img rather than a .vrom
    val isRawSystem: Boolean get() = kind == RawRomManifest.KIND

    // True when the ROM only has 32-bit ARM userspace
    val isArm32Only: Boolean get() = supportedAbis.isNotEmpty() &&
        supportedAbis.none { it == "arm64-v8a" } &&
        supportedAbis.any { it.startsWith("armeabi") }

    companion object {
        fun parse(text: String): VromManifest = runCatching {
            val root = Json.parseToJsonElement(text).jsonObject
            VromManifest(
                supportedAbis = root["supportedAbis"]?.jsonArray?.map { it.jsonPrimitive.content }.orEmpty(),
                sha256 = root["sha256"]?.jsonObject?.mapValues { it.value.jsonPrimitive.content }.orEmpty(),
                kind = root["kind"]?.jsonPrimitive?.contentOrNull,
                systemSource = root["systemSource"]?.jsonPrimitive?.contentOrNull,
                vendorSource = root["vendorSource"]?.jsonPrimitive?.contentOrNull,
            )
        }.getOrDefault(VromManifest(emptyList(), emptyMap()))
    }
}

// What an instance made from a raw system.img runs on, for the UI
data class RawImageOrigin(val system: String, val vendor: String)

// Unpacks a .vrom into a new instance directory, or links it to the images of a raw ROM. The guest's own kernel entry is skipped, guests run on the phone's kernel.
@Singleton
class InstanceProvisioner @Inject constructor(@ApplicationContext private val context: Context) {
    val instancesDir: File = File(context.filesDir, "instances").also { it.mkdirs() }

    fun instanceDir(instanceId: String): File = File(instancesDir, instanceId)

    fun freeBytes(): Long = runCatching { StatFs(instancesDir.path).availableBytes }.getOrDefault(0L)

    suspend fun create(vrom: File, instanceId: String, onProgress: (ProvisionProgress) -> Unit): Result<File> =
        withContext(Dispatchers.IO) {
            val dir = instanceDir(instanceId)
            try {
                if (RawRomStore.isRawRom(vrom.path)) {
                    if (dir.exists()) throw IOException("The instance folder already exists")
                    RawInstance.create(checkNotNull(vrom.parentFile), dir)
                    onProgress(ProvisionProgress(1f, "Linking the system image"))
                    return@withContext Result.success(dir)
                }
                ZipFile(vrom).use { zip ->
                    val manifestEntry = zip.getEntry(MANIFEST) ?: throw IOException("This ROM file has no manifest.json")
                    val manifestText = zip.getInputStream(manifestEntry).bufferedReader().use { it.readText() }
                    val manifest = VromManifest.parse(manifestText)

                    val wanted = PAYLOAD.mapNotNull { name -> zip.getEntry(name)?.let { name to it } }
                    if (wanted.none { it.first == "system.img" }) throw IOException("This ROM file has no system.img")
                    val total = wanted.sumOf { it.second.size.coerceAtLeast(0L) }
                    val free = StatFs(instancesDir.path).availableBytes
                    if (free < total + SAFETY_BYTES) {
                        throw IOException("Not enough free storage. The ROM needs ${total / MB} MB and only ${free / MB} MB are free.")
                    }
                    if (dir.exists()) throw IOException("The instance folder already exists")
                    if (!dir.mkdirs()) throw IOException("Could not create the instance folder")

                    File(dir, MANIFEST).writeText(manifestText)
                    var done = 0L
                    var lastReport = 0L
                    for ((name, entry) in wanted) {
                        val target = File(dir, name)
                        val tmp = File(dir, "$name.part")
                        val digest = MessageDigest.getInstance("SHA-256")
                        zip.getInputStream(entry).use { input ->
                            tmp.outputStream().buffered(BUFFER).use { out ->
                                val buf = ByteArray(BUFFER)
                                while (true) {
                                    val n = input.read(buf)
                                    if (n < 0) break
                                    digest.update(buf, 0, n)
                                    out.write(buf, 0, n)
                                    done += n
                                    if (done - lastReport >= REPORT_STEP || done == total) {
                                        lastReport = done
                                        onProgress(ProvisionProgress(if (total > 0) done.toFloat() / total else 1f, "Unpacking $name"))
                                        ensureActive()
                                    }
                                }
                            }
                        }
                        val expected = manifest.sha256[name]
                        val actual = digest.digest().joinToString("") { "%02x".format(it) }
                        if (expected != null && !actual.equals(expected, ignoreCase = true)) {
                            throw IOException("$name is damaged (checksum mismatch). Download the ROM again.")
                        }
                        if (!tmp.renameTo(target)) throw IOException("Could not finish writing $name")
                    }
                }
                Result.success(dir)
            } catch (e: Exception) {
                dir.deleteRecursively()
                if (e is kotlinx.coroutines.CancellationException) throw e
                Result.failure(e)
            }
        }

    fun readManifest(instanceDir: File): VromManifest {
        val f = File(instanceDir, MANIFEST)
        return if (f.isFile) VromManifest.parse(f.readText()) else VromManifest(emptyList(), emptyMap())
    }

    // Null for instances made from a .vrom
    suspend fun rawImageOrigin(instanceDir: File): RawImageOrigin? = withContext(Dispatchers.IO) {
        val manifest = readManifest(instanceDir).takeIf { it.isRawSystem } ?: return@withContext null
        RawImageOrigin(
            system = manifest.systemSource ?: "system.img",
            vendor = when {
                !File(instanceDir, "vendor.img").isFile -> "None, only what system.img contains"
                else -> {
                    val hash = manifest.sha256["vendor.img"]?.take(8)?.let { " (sha256 $it…)" }.orEmpty()
                    (manifest.vendorSource ?: "vendor.img of unknown origin") + hash
                }
            },
        )
    }

    // Points a stopped instance at a raw ROM's images. Everything else in its folder stays.
    suspend fun replaceSystemImage(instanceDir: File, systemImage: File, running: Boolean): Result<Unit> = withContext(Dispatchers.IO) {
        runCatching {
            RawInstance.replaceBlocker(instanceDir, running)?.let { throw IOException(it) }
            if (!RawRomStore.isRawRom(systemImage.path)) throw IOException("Only ROMs imported from a system.img can be used here")
            RawInstance.replaceSystem(instanceDir, checkNotNull(systemImage.parentFile))
        }
    }

    companion object {
        const val MANIFEST = "manifest.json"
        private val PAYLOAD = listOf("ramdisk.img", "vendor.img", "system.img")
        private const val BUFFER = 256 * 1024
        private const val REPORT_STEP = 4L * 1024 * 1024
        private const val MB = 1024L * 1024L
        private const val SAFETY_BYTES = 256L * MB
    }
}
