package com.hexadecinull.vineos.data.repository

import android.content.Context
import com.hexadecinull.vineos.data.models.ROMImage
import dagger.hilt.android.qualifiers.ApplicationContext
import java.io.BufferedOutputStream
import java.io.File
import java.io.FileOutputStream
import java.security.MessageDigest
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream
import javax.inject.Inject
import javax.inject.Singleton
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import okhttp3.OkHttpClient
import okhttp3.Request
import org.json.JSONArray
import org.json.JSONObject

/** One-tap installer for the official Waydroid LineageOS arm64 images. */
@Singleton
class CatalogRepository @Inject constructor(
    @ApplicationContext private val context: Context,
    private val romRepo: ROMRepository,
    private val httpClient: OkHttpClient,
) {
    data class OtaImage(val url: String, val sha256: String, val filename: String, val sizeBytes: Long)

    private data class Extracted(val file: File, val name: String, val size: Long, val crc: Long, val sha256: String)

    suspend fun quickRunLineage(onProgress: (String, Float?) -> Unit): Result<ROMImage> = withContext(Dispatchers.IO) {
        runCatching {
            val workDir = File(context.cacheDir, "catalog-work").apply {
                deleteRecursively()
                mkdirs()
            }
            try {
                onProgress("Checking official Waydroid OTA…", null)
                val systemImg = fetchLatest(SYSTEM_OTA_URL)
                val vendorImg = fetchLatest(VENDOR_OTA_URL)
                val free = context.filesDir.usableSpace
                val needed = (systemImg.sizeBytes + vendorImg.sizeBytes) * 3L + 512L * 1024 * 1024
                if (free > 0 && free < needed) {
                    error("Not enough free storage (need about ${needed / (1024 * 1024)} MB, have ${free / (1024 * 1024)} MB)")
                }

                val systemZip = File(workDir, "system.zip")
                val vendorZip = File(workDir, "vendor.zip")
                onProgress("Downloading LineageOS 20 system image…", 0f)
                download(systemImg, systemZip) { frac -> onProgress("Downloading LineageOS 20 system image…", frac * 0.55f) }
                verifySha256(systemZip, systemImg.sha256)
                onProgress("Downloading LineageOS 20 vendor image…", 0.55f)
                download(vendorImg, vendorZip) { frac -> onProgress("Downloading LineageOS 20 vendor image…", 0.55f + frac * 0.1f) }
                verifySha256(vendorZip, vendorImg.sha256)
                systemZip.delete()

                onProgress("Extracting system image…", 0.68f)
                val system = extractImage(systemZip, File(workDir, "system.img"))
                systemZip.delete()
                onProgress("Extracting vendor image…", 0.78f)
                val vendor = extractImage(vendorZip, File(workDir, "vendor.img"))
                vendorZip.delete()

                onProgress("Packing .vrom for in-app boot…", 0.84f)
                val vrom = File(workDir, "lineage-20-waydroid-arm64.vrom")
                packVrom(vrom, listOf(system, vendor))

                onProgress("Installing ROM…", 0.96f)
                romRepo.importLocalRom(vrom).getOrThrow()
            } finally {
                workDir.deleteRecursively()
            }
        }.also { result ->
            result.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        }
    }

    private fun fetchLatest(url: String): OtaImage {
        val request = Request.Builder().url(url).build()
        val body = httpClient.newCall(request).execute().use { response ->
            if (!response.isSuccessful) error("OTA manifest HTTP ${response.code}")
            response.body.string()
        }
        val array: JSONArray = JSONObject(body).getJSONArray("response")
        var best: JSONObject? = null
        for (i in 0 until array.length()) {
            val item = array.getJSONObject(i)
            if (best == null || item.optLong("datetime") > best.optLong("datetime")) best = item
        }
        val item = best ?: error("OTA manifest is empty")
        return OtaImage(
            url = item.getString("url"),
            sha256 = item.getString("id"),
            filename = item.getString("filename"),
            sizeBytes = item.optLong("size"),
        )
    }

    private fun download(image: OtaImage, dest: File, onProgress: (Float) -> Unit) {
        val request = Request.Builder().url(image.url).build()
        httpClient.newCall(request).execute().use { response ->
            if (!response.isSuccessful) error("Download HTTP ${response.code}")
            val total = response.body.contentLength().takeIf { it > 0 } ?: image.sizeBytes
            var downloaded = 0L
            var lastPercent = -1
            response.body.byteStream().use { input ->
                dest.outputStream().buffered(1 shl 16).use { output ->
                    val buf = ByteArray(1 shl 16)
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        output.write(buf, 0, n)
                        downloaded += n
                        if (total > 0) {
                            val percent = ((downloaded * 100) / total).toInt()
                            if (percent != lastPercent) {
                                lastPercent = percent
                                onProgress(downloaded.toFloat() / total)
                            }
                        }
                    }
                }
            }
        }
    }

    private fun verifySha256(file: File, expected: String) {
        val actual = sha256(file)
        if (!actual.equals(expected, ignoreCase = true)) {
            file.delete()
            error("Checksum mismatch for ${file.name}")
        }
    }

    private fun extractImage(zip: File, target: File): Extracted {
        val wanted = target.name
        ZipInputStream(zip.inputStream().buffered(1 shl 16)).use { input ->
            var entry = input.nextEntry
            while (entry != null && entry.name.substringAfterLast('/') != wanted) entry = input.nextEntry
            if (entry == null) error("$wanted not found in ${zip.name}")
            val digest = MessageDigest.getInstance("SHA-256")
            val crc = CRC32()
            var total = 0L
            target.outputStream().buffered(1 shl 16).use { output ->
                val buf = ByteArray(1 shl 16)
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    output.write(buf, 0, n)
                    digest.update(buf, 0, n)
                    crc.update(buf, 0, n)
                    total += n
                }
            }
            return Extracted(
                file = target,
                name = wanted,
                size = total,
                crc = crc.value,
                sha256 = digest.digest().joinToString("") { "%02x".format(it) },
            )
        }
    }

    private fun packVrom(out: File, images: List<Extracted>) {
        val manifest = JSONObject()
            .put("kind", "waydroid")
            .put("displayName", "LineageOS 20 (Waydroid arm64)")
            .put("androidVersion", "13")
            .put("apiLevel", 33)
            .put("description", "Official Waydroid OTA image, installed from the Try UI catalog")
            .put("supportedAbis", JSONArray(listOf("arm64-v8a")))
            .put("sha256", JSONObject().also { hashes ->
                images.forEach { hashes.put(it.name, it.sha256) }
            })
            .toString(2).toByteArray()
        val manifestEntry = ZipEntry("manifest.json").apply {
            method = ZipEntry.STORED
            size = manifest.size.toLong()
            compressedSize = manifest.size.toLong()
            crc = CRC32().apply { update(manifest) }.value
        }
        ZipOutputStream(BufferedOutputStream(FileOutputStream(out), 1 shl 16)).use { zip ->
            zip.putNextEntry(manifestEntry)
            zip.write(manifest)
            zip.closeEntry()
            for (image in images) {
                val entry = ZipEntry(image.name).apply {
                    method = ZipEntry.STORED
                    size = image.size
                    compressedSize = image.size
                    crc = image.crc
                }
                zip.putNextEntry(entry)
                image.file.inputStream().buffered(1 shl 16).use { input ->
                    val buf = ByteArray(1 shl 16)
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        zip.write(buf, 0, n)
                    }
                }
                zip.closeEntry()
            }
        }
    }

    private fun sha256(file: File): String {
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().buffered(1 shl 16).use { input ->
            val buf = ByteArray(1 shl 16)
            while (true) {
                val n = input.read(buf)
                if (n < 0) break
                digest.update(buf, 0, n)
            }
        }
        return digest.digest().joinToString("") { "%02x".format(it) }
    }

    companion object {
        const val SYSTEM_OTA_URL = "https://ota.waydro.id/system/lineage/waydroid_arm64_only/VANILLA.json"
        const val VENDOR_OTA_URL = "https://ota.waydro.id/vendor/waydroid_arm64_only/MAINLINE.json"
    }
}
