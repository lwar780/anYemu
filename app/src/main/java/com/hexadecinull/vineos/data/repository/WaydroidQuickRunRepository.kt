package com.hexadecinull.vineos.data.repository

import android.content.Context
import android.os.StatFs
import com.hexadecinull.vineos.data.models.AbiCompat
import com.hexadecinull.vineos.data.models.ROMImage
import dagger.hilt.android.qualifiers.ApplicationContext
import java.io.File
import java.io.IOException
import java.security.MessageDigest
import java.time.Instant
import java.time.ZoneOffset
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream
import javax.inject.Inject
import javax.inject.Singleton
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.withContext
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import org.json.JSONArray
import org.json.JSONObject

enum class QuickRunPhase {
    IDLE,
    FETCHING_METADATA,
    DOWNLOADING_SYSTEM,
    DOWNLOADING_VENDOR,
    EXTRACTING_SYSTEM,
    EXTRACTING_VENDOR,
    PACKING,
    IMPORTING,
    DONE,
    CANCELLED,
    FAILED,
}

data class QuickRunState(
    val phase: QuickRunPhase = QuickRunPhase.IDLE,
    val progress: Float = 0f,
    val bytesDownloaded: Long = 0L,
    val totalBytes: Long = 0L,
    val message: String = "",
    val error: String? = null,
    val importedRom: ROMImage? = null,
) {
    val isRunning: Boolean
        get() = when (phase) {
            QuickRunPhase.IDLE,
            QuickRunPhase.DONE,
            QuickRunPhase.CANCELLED,
            QuickRunPhase.FAILED,
            -> false
            else -> true
        }
}

@Singleton
class WaydroidQuickRunRepository @Inject constructor(
    @ApplicationContext private val context: Context,
    private val httpClient: OkHttpClient,
    private val romRepository: ROMRepository,
) {
    private val _state = MutableStateFlow(QuickRunState())
    val state: StateFlow<QuickRunState> = _state.asStateFlow()

    fun reset() {
        if (!_state.value.isRunning) _state.value = QuickRunState()
    }

    // Downloads Waydroid's official arm64 system and vendor zips, verifies their hashes, extracts the images, packs a ZIP_STORED .vrom, and imports it as a local ROM
    suspend fun installOfficialWaydroid(): Result<ROMImage> = withContext(Dispatchers.IO) {
        if (_state.value.isRunning) {
            return@withContext Result.failure(IllegalStateException("An install is already running"))
        }
        val tempDir = File(context.cacheDir, "waydroid-quickrun")
        try {
            tempDir.deleteRecursively()
            if (!tempDir.mkdirs()) error("Could not create a temporary folder for the download")

            _state.value = QuickRunState(
                phase = QuickRunPhase.FETCHING_METADATA,
                message = "Fetching official Waydroid OTA metadata…",
            )
            val systemMeta = fetchLatest(SYSTEM_OTA_URL)
            val vendorMeta = fetchLatest(VENDOR_OTA_URL)
            val totalDownload = systemMeta.size.coerceAtLeast(0L) + vendorMeta.size.coerceAtLeast(0L)
            ensureFreeSpace(tempDir, totalDownload, "the downloads")

            val systemZip = File(tempDir, "system.zip")
            val vendorZip = File(tempDir, "vendor.zip")
            val systemImg = File(tempDir, SYSTEM_IMAGE)
            val vendorImg = File(tempDir, VENDOR_IMAGE)
            val vromFile = File(tempDir, "waydroid-lineage20.vrom")

            downloadToFile(
                meta = systemMeta,
                dest = systemZip,
                totalBytes = totalDownload,
                baseBytes = 0L,
                phase = QuickRunPhase.DOWNLOADING_SYSTEM,
            )
            downloadToFile(
                meta = vendorMeta,
                dest = vendorZip,
                totalBytes = totalDownload,
                baseBytes = systemMeta.size.coerceAtLeast(0L),
                phase = QuickRunPhase.DOWNLOADING_VENDOR,
            )

            val systemSize = imageEntrySize(systemZip, SYSTEM_IMAGE)
            val vendorSize = imageEntrySize(vendorZip, VENDOR_IMAGE)
            val unpacked = systemSize + vendorSize
            // Extracting needs both images on disk; packing needs a second copy for the .vrom after the zips are deleted
            val remainingPeak = maxOf(unpacked, (unpacked * 2 - totalDownload).coerceAtLeast(0L))
            ensureFreeSpace(tempDir, remainingPeak, "extracting and packing the images")

            val systemInfo = extractImage(systemZip, systemImg, SYSTEM_IMAGE, QuickRunPhase.EXTRACTING_SYSTEM)
            systemZip.delete()
            val vendorInfo = extractImage(vendorZip, vendorImg, VENDOR_IMAGE, QuickRunPhase.EXTRACTING_VENDOR)
            vendorZip.delete()

            packVrom(
                vromFile = vromFile,
                systemMeta = systemMeta,
                systemImg = systemImg,
                vendorImg = vendorImg,
                systemInfo = systemInfo,
                vendorInfo = vendorInfo,
            )
            systemImg.delete()
            vendorImg.delete()

            _state.value = _state.value.copy(
                phase = QuickRunPhase.IMPORTING,
                progress = 0f,
                bytesDownloaded = 0L,
                totalBytes = 0L,
                message = "Adding the ROM to your library…",
                error = null,
            )
            val rom = romRepository.importLocalRom(vromFile).getOrElse { throw it }
            _state.value = _state.value.copy(
                phase = QuickRunPhase.DONE,
                progress = 1f,
                message = "Installed ${rom.displayName}",
                importedRom = rom,
            )
            Result.success(rom)
        } catch (e: CancellationException) {
            _state.value = _state.value.copy(
                phase = QuickRunPhase.CANCELLED,
                message = "Install cancelled",
                error = null,
            )
            throw e
        } catch (e: Exception) {
            val message = e.message ?: "Could not install the Waydroid image"
            _state.value = _state.value.copy(
                phase = QuickRunPhase.FAILED,
                error = message,
                message = message,
            )
            Result.failure(e)
        } finally {
            tempDir.deleteRecursively()
        }
    }

    private suspend fun fetchLatest(url: String): OtaFile {
        val request = Request.Builder().url(url).build()
        return executeRequest(request) { response ->
            if (!response.isSuccessful) error("Could not fetch Waydroid metadata: HTTP ${response.code}")
            parseOtaFile(response.body.string(), url)
        }
    }

    private fun parseOtaFile(body: String, sourceUrl: String): OtaFile {
        val response = JSONObject(body).optJSONArray("response")
            ?: error("Waydroid metadata from $sourceUrl has no response list")
        var latest: OtaFile? = null
        for (i in 0 until response.length()) {
            val item = response.optJSONObject(i) ?: continue
            val file = OtaFile(
                filename = item.optString("filename"),
                url = item.optString("url"),
                sha256 = item.optString("id"),
                size = item.optLong("size", 0L),
                datetime = item.optLong("datetime", 0L),
            )
            if (file.url.isBlank() || file.sha256.isBlank()) continue
            if (latest == null || file.datetime > latest.datetime) latest = file
        }
        return latest ?: error("Waydroid metadata from $sourceUrl lists no usable image")
    }

    private suspend fun downloadToFile(
        meta: OtaFile,
        dest: File,
        totalBytes: Long,
        baseBytes: Long,
        phase: QuickRunPhase,
    ) {
        val label = if (phase == QuickRunPhase.DOWNLOADING_SYSTEM) "system image" else "vendor image"
        _state.value = _state.value.copy(
            phase = phase,
            progress = if (totalBytes > 0) baseBytes.toFloat() / totalBytes.toFloat() else 0f,
            bytesDownloaded = baseBytes,
            totalBytes = totalBytes,
            message = "Downloading $label…",
            error = null,
        )
        val digest = MessageDigest.getInstance("SHA-256")
        val coroutineContext = currentCoroutineContext()
        var downloaded = 0L
        val request = Request.Builder().url(meta.url).build()
        executeRequest(request) { response ->
            if (!response.isSuccessful) error("Downloading the $label failed: HTTP ${response.code}")
            val body = response.body
            val fallbackLength = body.contentLength().takeIf { it > 0 } ?: meta.size
            val overallTotal = if (totalBytes > 0) totalBytes else baseBytes + fallbackLength
            dest.outputStream().buffered(BUFFER_SIZE).use { out ->
                body.byteStream().buffered(BUFFER_SIZE).use { input ->
                    val buf = ByteArray(BUFFER_SIZE)
                    var lastReport = 0L
                    while (true) {
                        coroutineContext.ensureActive()
                        val read = input.read(buf)
                        if (read == -1) break
                        out.write(buf, 0, read)
                        digest.update(buf, 0, read)
                        downloaded += read
                        val now = System.currentTimeMillis()
                        if (now - lastReport >= PROGRESS_INTERVAL_MS) {
                            lastReport = now
                            reportDownload(phase, baseBytes + downloaded, overallTotal, label)
                        }
                    }
                }
            }
            reportDownload(phase, baseBytes + downloaded, overallTotal, label)
        }
        val actual = digest.digest().joinToString("") { "%02x".format(it) }
        if (!actual.equals(meta.sha256, ignoreCase = true)) {
            dest.delete()
            error("SHA-256 verification failed for ${meta.filename.ifBlank { label }}")
        }
    }

    private fun reportDownload(phase: QuickRunPhase, bytes: Long, total: Long, label: String) {
        val progress = if (total > 0) (bytes.toFloat() / total.toFloat()).coerceIn(0f, 1f) else 0f
        val suffix = if (total > 0) "${bytes / MB} / ${total / MB} MB" else "${bytes / MB} MB"
        _state.value = _state.value.copy(
            phase = phase,
            progress = progress,
            bytesDownloaded = bytes,
            totalBytes = total,
            message = "Downloading $label: $suffix",
        )
    }

    private fun imageEntrySize(zipFile: File, entryName: String): Long =
        ZipFile(zipFile).use { zip -> findImageEntry(zip, entryName).size.coerceAtLeast(0L) }

    private fun findImageEntry(zip: ZipFile, entryName: String): ZipEntry {
        val exact = zip.getEntry(entryName)?.takeIf { !it.isDirectory }
        if (exact != null) return exact
        val entries = zip.entries()
        while (entries.hasMoreElements()) {
            val entry = entries.nextElement()
            if (!entry.isDirectory && entry.name.endsWith("/$entryName")) return entry
        }
        error("The Waydroid archive does not contain $entryName")
    }

    private suspend fun extractImage(
        zipFile: File,
        outputFile: File,
        entryName: String,
        phase: QuickRunPhase,
    ): ImageInfo {
        _state.value = _state.value.copy(
            phase = phase,
            progress = 0f,
            bytesDownloaded = 0L,
            totalBytes = 0L,
            message = "Extracting $entryName…",
            error = null,
        )
        val digest = MessageDigest.getInstance("SHA-256")
        val crc = CRC32()
        val coroutineContext = currentCoroutineContext()
        var written = 0L
        ZipFile(zipFile).use { zip ->
            val entry = findImageEntry(zip, entryName)
            val total = entry.size.coerceAtLeast(0L)
            zip.getInputStream(entry).use { input ->
                outputFile.outputStream().buffered(BUFFER_SIZE).use { out ->
                    val buf = ByteArray(BUFFER_SIZE)
                    var lastReport = 0L
                    while (true) {
                        coroutineContext.ensureActive()
                        val read = input.read(buf)
                        if (read == -1) break
                        out.write(buf, 0, read)
                        digest.update(buf, 0, read)
                        crc.update(buf, 0, read)
                        written += read
                        val now = System.currentTimeMillis()
                        if (now - lastReport >= PROGRESS_INTERVAL_MS) {
                            lastReport = now
                            reportExtract(phase, entryName, written, total)
                        }
                    }
                }
            }
        }
        reportExtract(phase, entryName, written, written)
        return ImageInfo(
            sha256 = digest.digest().joinToString("") { "%02x".format(it) },
            size = written,
            crc = crc.value,
        )
    }

    private fun reportExtract(phase: QuickRunPhase, entryName: String, written: Long, total: Long) {
        val progress = if (total > 0) (written.toFloat() / total.toFloat()).coerceIn(0f, 1f) else 0f
        val suffix = if (total > 0) "${written / MB} / ${total / MB} MB" else "${written / MB} MB"
        _state.value = _state.value.copy(
            phase = phase,
            progress = progress,
            bytesDownloaded = written,
            totalBytes = total,
            message = "Extracting $entryName: $suffix",
        )
    }

    private suspend fun packVrom(
        vromFile: File,
        systemMeta: OtaFile,
        systemImg: File,
        vendorImg: File,
        systemInfo: ImageInfo,
        vendorInfo: ImageInfo,
    ) {
        _state.value = _state.value.copy(
            phase = QuickRunPhase.PACKING,
            progress = 0f,
            bytesDownloaded = 0L,
            totalBytes = 0L,
            message = "Packing the .vrom…",
            error = null,
        )
        val manifestBytes = buildManifest(systemMeta, systemInfo, vendorInfo).toByteArray(Charsets.UTF_8)
        val manifestCrc = CRC32().apply { update(manifestBytes) }.value
        val totalPayload = manifestBytes.size.toLong() + systemInfo.size + vendorInfo.size
        val zip = ZipOutputStream(vromFile.outputStream().buffered(BUFFER_SIZE))
        try {
            zip.putNextEntry(storedEntry("manifest.json", manifestBytes.size.toLong(), manifestCrc))
            zip.write(manifestBytes)
            zip.closeEntry()
            val packed = manifestBytes.size.toLong() + writeStoredFile(
                zip = zip,
                entryName = SYSTEM_IMAGE,
                source = systemImg,
                info = systemInfo,
                packedBefore = manifestBytes.size.toLong(),
                totalBytes = totalPayload,
            )
            writeStoredFile(
                zip = zip,
                entryName = VENDOR_IMAGE,
                source = vendorImg,
                info = vendorInfo,
                packedBefore = packed + manifestBytes.size.toLong(),
                totalBytes = totalPayload,
            )
            zip.finish()
        } finally {
            zip.close()
        }
        _state.value = _state.value.copy(
            phase = QuickRunPhase.PACKING,
            progress = 1f,
            bytesDownloaded = totalPayload,
            totalBytes = totalPayload,
            message = "Packed the .vrom",
        )
    }

    private suspend fun writeStoredFile(
        zip: ZipOutputStream,
        entryName: String,
        source: File,
        info: ImageInfo,
        packedBefore: Long,
        totalBytes: Long,
    ): Long {
        if (source.length() != info.size) error("$entryName changed while packing")
        zip.putNextEntry(storedEntry(entryName, info.size, info.crc))
        val coroutineContext = currentCoroutineContext()
        var written = 0L
        var lastReport = 0L
        source.inputStream().buffered(BUFFER_SIZE).use { input ->
            val buf = ByteArray(BUFFER_SIZE)
            while (true) {
                coroutineContext.ensureActive()
                val read = input.read(buf)
                if (read == -1) break
                zip.write(buf, 0, read)
                written += read
                val now = System.currentTimeMillis()
                if (now - lastReport >= PROGRESS_INTERVAL_MS) {
                    lastReport = now
                    reportPack(entryName, packedBefore + written, totalBytes)
                }
            }
        }
        zip.closeEntry()
        if (written != info.size) error("$entryName changed while packing")
        return packedBefore + written
    }

    private fun reportPack(entryName: String, packed: Long, total: Long) {
        val progress = if (total > 0) (packed.toFloat() / total.toFloat()).coerceIn(0f, 1f) else 0f
        _state.value = _state.value.copy(
            phase = QuickRunPhase.PACKING,
            progress = progress,
            bytesDownloaded = packed,
            totalBytes = total,
            message = "Packing .vrom ($entryName): ${packed / MB} / ${total / MB} MB",
        )
    }

    private fun storedEntry(name: String, size: Long, crc: Long): ZipEntry = ZipEntry(name).apply {
        method = ZipEntry.STORED
        setSize(size)
        setCompressedSize(size)
        setCrc(crc)
    }

    private fun buildManifest(systemMeta: OtaFile, systemInfo: ImageInfo, vendorInfo: ImageInfo): String {
        val hashes = JSONObject().apply {
            put(SYSTEM_IMAGE, systemInfo.sha256)
            put(VENDOR_IMAGE, vendorInfo.sha256)
        }
        return JSONObject().apply {
            put("kind", "waydroid")
            put("displayName", ROM_DISPLAY_NAME)
            put("androidVersion", ROM_ANDROID_VERSION)
            put("apiLevel", ROM_API_LEVEL)
            put("description", ROM_DESCRIPTION)
            put("supportedAbis", JSONArray().put(AbiCompat.ARM64_V8A))
            put("has32BitSupport", false)
            put("releaseDate", formatDate(systemMeta.datetime))
            put("sha256", hashes)
        }.toString(2) + "\n"
    }

    private fun formatDate(epochSeconds: Long): String {
        if (epochSeconds <= 0L) return ""
        return runCatching {
            Instant.ofEpochSecond(epochSeconds).atZone(ZoneOffset.UTC).toLocalDate().toString()
        }.getOrDefault("")
    }

    private fun ensureFreeSpace(dir: File, requiredBytes: Long, what: String) {
        if (requiredBytes <= 0L) return
        val free = runCatching { StatFs(dir.absolutePath).availableBytes }.getOrDefault(Long.MAX_VALUE)
        if (free < requiredBytes + MIN_FREE_BYTES) {
            error(
                "Not enough free storage for $what: need about ${(requiredBytes + MIN_FREE_BYTES) / MB} MB, " +
                    "${free / MB} MB available.",
            )
        }
    }

    private suspend fun <T> executeRequest(request: Request, block: suspend (Response) -> T): T {
        val call = httpClient.newCall(request)
        val job = currentCoroutineContext()[Job]
        val handle = job?.invokeOnCompletion { cause ->
            if (cause is CancellationException) call.cancel()
        }
        try {
            val response = call.execute()
            try {
                return block(response)
            } finally {
                response.close()
            }
        } catch (e: IOException) {
            currentCoroutineContext().ensureActive()
            throw e
        } finally {
            handle?.dispose()
        }
    }

    private data class OtaFile(
        val filename: String,
        val url: String,
        val sha256: String,
        val size: Long,
        val datetime: Long,
    )

    private data class ImageInfo(
        val sha256: String,
        val size: Long,
        val crc: Long,
    )

    companion object {
        private const val SYSTEM_OTA_URL = "https://ota.waydro.id/system/lineage/waydroid_arm64_only/VANILLA.json"
        private const val VENDOR_OTA_URL = "https://ota.waydro.id/vendor/waydroid_arm64_only/MAINLINE.json"
        private const val ROM_DISPLAY_NAME = "Waydroid LineageOS 20"
        private const val ROM_ANDROID_VERSION = "13"
        private const val ROM_API_LEVEL = 33
        private const val ROM_DESCRIPTION = "Official Waydroid LineageOS 20 arm64-only image (system and vendor)"
        private const val SYSTEM_IMAGE = "system.img"
        private const val VENDOR_IMAGE = "vendor.img"
        private const val BUFFER_SIZE = 256 * 1024
        private const val PROGRESS_INTERVAL_MS = 250L
        private const val MB = 1024L * 1024L
        private const val MIN_FREE_BYTES = 256L * MB
    }
}
