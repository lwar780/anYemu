package com.hexadecinull.vineos.domain

import java.io.DataInputStream
import java.io.EOFException
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import java.security.MessageDigest
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive

private const val SYSTEM_IMG = "system.img"
private const val VENDOR_IMG = "vendor.img"
private const val MANIFEST_JSON = "manifest.json"

enum class ImageFormat { EXT4, EROFS, SPARSE }

// Header of an Android sparse image (what `img2simg` writes)
data class SparseHeader(val headerSize: Int, val chunkHeaderSize: Int, val blockSize: Int, val totalBlocks: Long, val totalChunks: Long) {
    val rawSize: Long get() = totalBlocks * blockSize

    companion object {
        fun parse(header: ByteArray): SparseHeader {
            if (header.size < 28) throw IOException("The sparse image header is cut short")
            val b = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
            val major = b.getShort(4).toInt()
            val result = SparseHeader(
                headerSize = b.getShort(8).toInt() and 0xFFFF,
                chunkHeaderSize = b.getShort(10).toInt() and 0xFFFF,
                blockSize = b.getInt(12),
                totalBlocks = b.getInt(16).toLong() and 0xFFFFFFFFL,
                totalChunks = b.getInt(20).toLong() and 0xFFFFFFFFL,
            )
            val validLayout = major == 1 && result.headerSize >= 28 && result.chunkHeaderSize >= 12
            val validBlocks = result.blockSize in 4..MAX_BLOCK && result.blockSize % 4 == 0 && result.totalBlocks > 0
            if (!validLayout || !validBlocks) throw IOException("The sparse image header is damaged or of an unknown version")
            return result
        }

        private const val MAX_BLOCK = 16 * 1024 * 1024
    }
}

object RawImages {
    const val HEADER_BYTES = 4096
    private const val SPARSE_MAGIC = 0xED26FF3A.toInt()
    private const val EROFS_MAGIC = 0xE0F5E1E2.toInt()
    private const val EXT4_MAGIC = 0xEF53

    fun detect(header: ByteArray): ImageFormat? {
        val b = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
        return when {
            header.size >= 4 && b.getInt(0) == SPARSE_MAGIC -> ImageFormat.SPARSE
            header.size >= 1028 && b.getInt(1024) == EROFS_MAGIC -> ImageFormat.EROFS
            header.size >= 1082 && (b.getShort(1080).toInt() and 0xFFFF) == EXT4_MAGIC -> ImageFormat.EXT4
            else -> null
        }
    }

    // size is null when the document provider does not report one
    fun validate(name: String, size: Long?, header: ByteArray): ImageFormat {
        if (size == 0L || header.isEmpty()) throw IOException("$name is empty")
        return detect(header) ?: throw IOException("$name is not an ext4, EROFS or Android sparse image")
    }

    fun readHeader(input: InputStream): ByteArray {
        val buf = ByteArray(HEADER_BYTES)
        var n = 0
        while (n < buf.size) {
            val r = input.read(buf, n, buf.size - n)
            if (r < 0) break
            n += r
        }
        return buf.copyOf(n)
    }
}

data class ImageProps(
    val release: String? = null,
    val sdk: Int? = null,
    val abis: List<String> = emptyList(),
    val displayId: String? = null,
)

// Finds build.prop lines in an image's bytes as they stream past. Works where the file is stored uncompressed, always so on ext4.
class PropScanner {
    private var carry = ByteArray(0)
    private val found = HashMap<String, String>()

    val props: ImageProps
        get() = ImageProps(
            release = found["release"],
            sdk = found["sdk"]?.toInt(),
            abis = found["abis"]?.split(',')?.filter { it.isNotEmpty() }.orEmpty(),
            displayId = found["displayId"],
        )

    fun feed(buf: ByteArray, len: Int) {
        if (found.size == KEYS.size) return
        val work = carry.copyOf(carry.size + len)
        System.arraycopy(buf, 0, work, carry.size, len)
        // A line that could continue in the next buffer waits for it
        scan(work, (work.size - MAX_LINE).coerceAtLeast(0))
        carry = work.copyOfRange((work.size - MAX_LINE - 1).coerceAtLeast(0), work.size)
    }

    // Call where the data stops being contiguous, and at the end
    fun flush() {
        scan(carry, carry.size)
        carry = ByteArray(0)
    }

    private fun scan(work: ByteArray, end: Int) {
        for (i in 0 until end) {
            if (work[i] != R || i + 2 >= work.size || work[i + 1] != O || work[i + 2] != DOT) continue
            if (i > 0 && work[i - 1] != NEWLINE && work[i - 1] != ZERO) continue
            match(work, i)
        }
    }

    private fun match(work: ByteArray, start: Int) {
        val limit = minOf(work.size, start + MAX_LINE)
        var stop = start
        while (stop < limit && work[stop] != NEWLINE && work[stop] != ZERO) stop++
        val line = String(work, start, stop - start, Charsets.ISO_8859_1)
        val key = line.substringBefore('=', "")
        val value = line.substringAfter('=', "").trim()
        for ((id, rule) in KEYS) {
            if (key in rule.names && id !in found && rule.value.matches(value)) found[id] = value
        }
    }

    private class Rule(val names: Set<String>, val value: Regex)

    private companion object {
        const val MAX_LINE = 200
        const val R = 'r'.code.toByte()
        const val O = 'o'.code.toByte()
        const val DOT = '.'.code.toByte()
        const val NEWLINE = '\n'.code.toByte()
        const val ZERO: Byte = 0
        val KEYS = mapOf(
            "release" to Rule(setOf("ro.build.version.release", "ro.system.build.version.release"), Regex("[0-9A-Za-z.]{1,16}")),
            "sdk" to Rule(setOf("ro.build.version.sdk", "ro.system.build.version.sdk"), Regex("[0-9]{1,3}")),
            "abis" to Rule(setOf("ro.product.cpu.abilist", "ro.system.product.cpu.abilist"), Regex("[a-z0-9_,-]{3,80}")),
            "displayId" to Rule(setOf("ro.build.display.id", "ro.system.build.display.id"), Regex("[ -~]{1,100}")),
        )
    }
}

data class ImageInfo(val size: Long, val sha256: String, val format: ImageFormat, val props: ImageProps)

// Streams a raw or sparse image, expanding a sparse one on the way so the sparse form never lands on disk.
// `out` is null to only hash. The native expander (sparse_image.cpp) is file to file and has no JNI entry, hence this one.
class ImageReader(private val name: String, private val out: RandomAccessFile?, private val onBytes: (Long) -> Unit = {}) {
    private val digest = MessageDigest.getInstance("SHA-256")
    private val scanner = PropScanner()
    private val head = ByteArray(RawImages.HEADER_BYTES)
    private var written = 0L
    private var format: ImageFormat? = null
    private val buf = ByteArray(BUFFER)

    fun read(source: InputStream): ImageInfo {
        val input = source.buffered(BUFFER)
        input.mark(RawImages.HEADER_BYTES)
        val header = RawImages.readHeader(input)
        input.reset()
        if (RawImages.validate(name, null, header) == ImageFormat.SPARSE) {
            try {
                expand(DataInputStream(input), SparseHeader.parse(header))
            } catch (_: EOFException) {
                throw IOException("$name is cut short")
            }
        } else {
            while (true) {
                val n = input.read(buf)
                if (n < 0) break
                emit(buf, n)
            }
        }
        scanner.flush()
        out?.setLength(written)
        out?.fd?.sync()
        return ImageInfo(written, digest.digest().toHex(), format ?: checkHead(), scanner.props)
    }

    private fun expand(input: DataInputStream, sparse: SparseHeader) {
        input.skipFully(sparse.headerSize)
        val chunk = ByteArray(sparse.chunkHeaderSize)
        var blocks = 0L
        for (i in 0 until sparse.totalChunks) {
            input.readFully(chunk)
            val h = ByteBuffer.wrap(chunk).order(ByteOrder.LITTLE_ENDIAN)
            val count = h.getInt(4).toLong() and 0xFFFFFFFFL
            val payload = (h.getInt(8).toLong() and 0xFFFFFFFFL) - sparse.chunkHeaderSize
            val bytes = count * sparse.blockSize
            val type = h.getShort(0).toInt() and 0xFFFF
            val expected = when (type) {
                CHUNK_RAW -> bytes
                CHUNK_FILL, CHUNK_CRC -> 4L
                CHUNK_SKIP -> 0L
                else -> throw IOException("$name has an unknown sparse chunk type")
            }
            if (type != CHUNK_CRC) blocks += count
            if (payload != expected || blocks > sparse.totalBlocks) throw IOException("$name has a damaged sparse chunk")
            when (type) {
                CHUNK_RAW -> {
                    var left = bytes
                    while (left > 0) {
                        val n = minOf(left, buf.size.toLong()).toInt()
                        input.readFully(buf, 0, n)
                        emit(buf, n)
                        left -= n
                    }
                }
                CHUNK_FILL -> {
                    val pattern = ByteArray(4).also { input.readFully(it) }
                    if (pattern.all { it == 0.toByte() }) emitHole(bytes) else emitFill(pattern, bytes)
                }
                CHUNK_SKIP -> emitHole(bytes)
                CHUNK_CRC -> input.readInt()
            }
        }
        if (blocks != sparse.totalBlocks) throw IOException("$name is cut short")
    }

    private fun emitFill(pattern: ByteArray, bytes: Long) {
        for (i in buf.indices) buf[i] = pattern[i % 4]
        repeatBuffer(bytes) { emit(buf, it) }
    }

    // Zeros count for the hash but stay a hole in the file
    private fun emitHole(bytes: Long) {
        scanner.flush()
        buf.fill(0)
        repeatBuffer(bytes) { account(buf, it) }
        out?.seek(written)
    }

    private inline fun repeatBuffer(bytes: Long, block: (Int) -> Unit) {
        var left = bytes
        while (left > 0) {
            val n = minOf(left, buf.size.toLong()).toInt()
            block(n)
            left -= n
        }
    }

    private fun emit(data: ByteArray, len: Int) {
        scanner.feed(data, len)
        // Before the write, so a file that isn't a filesystem is turned down without filling the disk
        account(data, len)
        out?.write(data, 0, len)
    }

    private fun account(data: ByteArray, len: Int) {
        if (written < head.size) System.arraycopy(data, 0, head, written.toInt(), minOf(len, head.size - written.toInt()))
        digest.update(data, 0, len)
        written += len
        if (format == null && written >= head.size) format = checkHead()
        onBytes(written)
    }

    private fun checkHead(): ImageFormat = RawImages.detect(head)?.takeIf { it != ImageFormat.SPARSE }
        ?: throw IOException("$name does not contain an ext4 or EROFS filesystem (a super.img has to be unpacked first)")

    private fun DataInputStream.skipFully(count: Int) = readFully(ByteArray(count))

    companion object {
        private const val BUFFER = 256 * 1024
        private const val CHUNK_RAW = 0xCAC1
        private const val CHUNK_FILL = 0xCAC2
        private const val CHUNK_SKIP = 0xCAC3
        private const val CHUNK_CRC = 0xCAC4
    }
}

fun ByteArray.toHex(): String = joinToString("") { "%02x".format(it) }

// manifest.json of a ROM made from raw images: the .vrom fields, plus sizes and where vendor.img came from
@Serializable
data class RawRomManifest(
    val kind: String = KIND,
    val displayName: String,
    val androidVersion: String,
    val apiLevel: Int,
    val description: String,
    val supportedAbis: List<String>,
    val has32BitSupport: Boolean,
    val sha256: Map<String, String>,
    val sizes: Map<String, Long>,
    val systemFormat: String,
    val systemSource: String,
    val vendorSource: String? = null,
) {
    val hasVendor: Boolean get() = VENDOR_IMG in sha256

    fun toJson(): String = JSON.encodeToString(this)

    companion object {
        const val KIND = "raw-system"
        private val JSON = Json {
            encodeDefaults = true
            explicitNulls = false
            ignoreUnknownKeys = true
            prettyPrint = true
        }

        fun parse(text: String): RawRomManifest = JSON.decodeFromString(text)

        fun build(system: ImageInfo, systemSource: String, vendor: ImageInfo?, vendorSource: String?): RawRomManifest {
            val props = system.props
            val stem = systemSource.removeSuffix(".img").removeSuffix(".simg")
            val android = props.release?.let { "Android $it" } ?: "Unknown Android"
            val abis = props.abis.ifEmpty { listOf("arm64-v8a") }
            val notes = buildList {
                add("Imported from $systemSource.")
                add(if (vendor != null) "Uses the vendor.img imported from $vendorSource." else "No vendor.img was imported with it.")
                if (props.sdk == null) add("Its Android version could not be read.")
                if (props.abis.isEmpty()) add("Its ABIs could not be read, arm64-v8a is assumed.")
                if (system.format == ImageFormat.EROFS || vendor?.format == ImageFormat.EROFS) {
                    add("Contains an EROFS image. The rootless engine only reads ext4, so it can't start this.")
                }
            }
            return RawRomManifest(
                displayName = if (stem.isBlank() || stem == "system") "$android (${props.displayId ?: "system.img"})" else stem,
                androidVersion = props.release ?: "unknown",
                apiLevel = props.sdk ?: 0,
                description = notes.joinToString(" "),
                supportedAbis = abis,
                has32BitSupport = abis.any { it.startsWith("armeabi") },
                sha256 = buildMap {
                    put(SYSTEM_IMG, system.sha256)
                    vendor?.let { put(VENDOR_IMG, it.sha256) }
                },
                sizes = buildMap {
                    put(SYSTEM_IMG, system.size)
                    vendor?.let { put(VENDOR_IMG, it.size) }
                },
                systemFormat = system.format.name.lowercase(),
                systemSource = systemSource,
                vendorSource = vendorSource.takeIf { vendor != null },
            )
        }

        // The manifest of an instance after its system image became this ROM's. Without a vendor.img in the ROM the instance keeps its own.
        fun mergeInto(instanceManifest: String?, rom: RawRomManifest, instanceHasVendor: Boolean): String {
            val old = instanceManifest?.let { runCatching { JSON.parseToJsonElement(it).jsonObject }.getOrNull() } ?: JsonObject(emptyMap())
            val new = JSON.parseToJsonElement(rom.toJson()).jsonObject
            val merged = (old - "sizes" + new).toMutableMap()
            if (!rom.hasVendor) {
                val oldHashes = old["sha256"] as? JsonObject
                val kept = oldHashes?.get(VENDOR_IMG)?.takeIf { instanceHasVendor }
                if (kept != null) merged["sha256"] = JsonObject(new.getValue("sha256").jsonObject + (VENDOR_IMG to kept))
                if (instanceHasVendor) {
                    val from = old["displayName"]?.jsonPrimitive?.content ?: "the previous ROM"
                    merged["vendorSource"] = old["vendorSource"] ?: JsonPrimitive("$from (kept)")
                } else {
                    merged.remove("vendorSource")
                }
            }
            return JSON.encodeToString(JsonObject.serializer(), JsonObject(merged))
        }
    }
}

data class StoredRawRom(val romId: String, val systemSize: Long, val systemSha256: String, val vendorSha256: String?)

sealed interface DedupeDecision {
    // The same images are already a ROM: nothing is stored
    data class ReuseEntry(val romId: String) : DedupeDecision

    // The same system.img with another vendor.img: a new entry that links to the stored system.img
    data class ShareSystem(val romId: String) : DedupeDecision

    data object StoreNew : DedupeDecision

    companion object {
        fun decide(systemSha256: String, vendorSha256: String?, stored: List<StoredRawRom>): DedupeDecision {
            val same = stored.filter { it.systemSha256.equals(systemSha256, ignoreCase = true) }
            val exact = same.find { it.vendorSha256.equals(vendorSha256, ignoreCase = true) }
            return when {
                exact != null -> ReuseEntry(exact.romId)
                same.isNotEmpty() -> ShareSystem(same.first().romId)
                else -> StoreNew
            }
        }

        // Hashing the source first costs a full read, so it only happens when a stored image could be the same one
        fun worthHashing(rawSize: Long?, stored: List<StoredRawRom>): Boolean = stored.any { rawSize == null || it.systemSize == rawSize }
    }
}

class ImageSource(val name: String, val size: Long?, val open: () -> InputStream)

data class StoredRom(val id: String, val dir: File, val manifest: RawRomManifest, val reused: Boolean)

// Raw ROMs live unpacked in files/roms/<id>/. Instances link to those images, so one system.img serves the ROM and all its instances.
class RawRomStore(private val romsDir: File, private val instancesDir: File, private val freeBytes: () -> Long) {
    // An import the app died in would otherwise keep gigabytes nobody sees
    fun removeUnfinished() {
        romsDir.listFiles { f -> f.isDirectory && f.name.endsWith(PART) }?.forEach { it.deleteRecursively() }
    }

    fun import(
        id: String,
        system: ImageSource,
        vendor: ImageSource?,
        onProgress: (ProvisionProgress) -> Unit = {},
        checkCancelled: () -> Unit = {},
    ): StoredRom {
        val systemSize = expandedSize(system)
        val vendorSize = vendor?.let { expandedSize(it) }
        val total = (systemSize ?: 0L) + (vendorSize ?: 0L)

        fun read(source: ImageSource, target: File?, step: String, before: Long): ImageInfo {
            var lastReport = -REPORT_STEP
            val onBytes = { n: Long ->
                if (n - lastReport >= REPORT_STEP) {
                    lastReport = n
                    checkCancelled()
                    onProgress(ProvisionProgress(if (total > 0) ((before + n).toFloat() / total).coerceAtMost(1f) else 0f, step))
                }
            }
            val info = source.open().use { input ->
                if (target == null) {
                    ImageReader(source.name, null, onBytes).read(input)
                } else {
                    RandomAccessFile(target, "rw").use { ImageReader(source.name, it, onBytes).read(input) }
                }
            }
            val expected = if (source === system) systemSize else vendorSize
            if (expected != null && info.size != expected) throw IOException("${source.name} is cut short")
            return info
        }

        val stored = stored()
        var decision: DedupeDecision = DedupeDecision.StoreNew
        var systemInfo: ImageInfo? = null
        if (DedupeDecision.worthHashing(systemSize, stored)) {
            systemInfo = read(system, null, "Comparing with imported images", 0L)
            val vendorInfo = vendor?.let { read(it, null, "Comparing with imported images", systemInfo.size) }
            decision = DedupeDecision.decide(systemInfo.sha256, vendorInfo?.sha256, stored)
        }
        (decision as? DedupeDecision.ReuseEntry)?.let {
            val dir = File(romsDir, it.romId)
            return StoredRom(it.romId, dir, readManifest(dir), reused = true)
        }

        val shared = decision as? DedupeDecision.ShareSystem
        val needed = (if (shared == null) systemSize ?: 0L else 0L) + (vendorSize ?: 0L)
        val free = freeBytes()
        if (free < needed + SAFETY_BYTES) {
            throw IOException("Not enough free storage. The import needs ${needed / MB} MB and only ${free / MB} MB are free.")
        }

        val stage = File(romsDir, "$id$PART")
        val dir = File(romsDir, id)
        try {
            if (!stage.mkdirs()) throw IOException("Could not create the ROM folder")
            val stagedSystem = File(stage, SYSTEM_IMG)
            val info = if (shared != null) {
                Files.createSymbolicLink(stagedSystem.toPath(), File(romsDir, "${shared.romId}/$SYSTEM_IMG").canonicalFile.toPath())
                systemInfo!!
            } else {
                read(system, stagedSystem, "Importing ${system.name}", 0L)
            }
            val vendorInfo = vendor?.let { read(it, File(stage, VENDOR_IMG), "Importing ${it.name}", info.size) }
            val manifest = RawRomManifest.build(info, system.name, vendorInfo, vendor?.name)
            File(stage, MANIFEST_JSON).writeText(manifest.toJson())
            if (!stage.renameTo(dir)) throw IOException("Could not save the ROM")
            return StoredRom(id, dir, manifest, reused = false)
        } catch (e: Throwable) {
            stage.deleteRecursively()
            throw e
        }
    }

    // Reads the stored files back, for before the originals get deleted
    fun verify(rom: StoredRom, onProgress: (ProvisionProgress) -> Unit = {}, checkCancelled: () -> Unit = {}): Boolean =
        rom.manifest.sha256.all { (name, expected) ->
            val file = File(rom.dir, name)
            val digest = MessageDigest.getInstance("SHA-256")
            val buf = ByteArray(1024 * 1024)
            var done = 0L
            var lastReport = 0L
            file.inputStream().use { input ->
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    digest.update(buf, 0, n)
                    done += n
                    if (done - lastReport >= REPORT_STEP) {
                        lastReport = done
                        checkCancelled()
                        onProgress(ProvisionProgress(done.toFloat() / file.length(), "Checking the stored $name"))
                    }
                }
            }
            digest.digest().toHex().equals(expected, ignoreCase = true)
        }

    fun readManifest(romDir: File): RawRomManifest = RawRomManifest.parse(File(romDir, MANIFEST_JSON).readText())

    // Folders of instances and other ROMs whose images are links into this ROM
    fun usersOf(romId: String): List<File> {
        val target = File(romsDir, romId).canonicalFile
        return (instancesDir.listFiles().orEmpty().toList() + romsDir.listFiles().orEmpty()).filter { dir ->
            listOf(SYSTEM_IMG, VENDOR_IMG).map { File(dir, it) }.any { image ->
                Files.isSymbolicLink(image.toPath()) && image.canonicalFile.parentFile == target
            }
        }
    }

    // Null once deleted, otherwise why not
    fun delete(romId: String): String? {
        val users = usersOf(romId)
        if (users.isNotEmpty()) {
            val instances = users.count { it.parentFile == instancesDir }
            val roms = users.size - instances
            val who = listOfNotNull(
                instances.takeIf { it > 0 }?.let { if (it == 1) "1 instance" else "$it instances" },
                roms.takeIf { it > 0 }?.let { if (it == 1) "1 other ROM" else "$it other ROMs" },
            ).joinToString(" and ")
            return "Not deleted: $who still use this ROM's image file. Delete them or give them another system image first."
        }
        val dir = File(romsDir, romId)
        return if (!dir.exists() || dir.deleteRecursively()) null else "Could not delete the ROM's files"
    }

    private fun stored(): List<StoredRawRom> {
        val dirs = romsDir.listFiles { f -> f.isDirectory && !f.name.endsWith(PART) }.orEmpty()
        return dirs.mapNotNull { dir ->
            val manifest = runCatching { readManifest(dir) }.getOrNull() ?: return@mapNotNull null
            val image = File(dir, SYSTEM_IMG).takeIf { it.isFile } ?: return@mapNotNull null
            StoredRawRom(dir.name, image.length(), manifest.sha256[SYSTEM_IMG] ?: return@mapNotNull null, manifest.sha256[VENDOR_IMG])
        }
    }

    private fun expandedSize(source: ImageSource): Long? {
        val header = source.open().use { RawImages.readHeader(it) }
        val format = RawImages.validate(source.name, source.size, header)
        return if (format == ImageFormat.SPARSE) SparseHeader.parse(header).rawSize else source.size
    }

    companion object {
        private const val PART = ".importing"
        private const val REPORT_STEP = 4L * 1024 * 1024
        private const val MB = 1024L * 1024L
        private const val SAFETY_BYTES = 256L * MB

        fun isRawRom(localPath: String?): Boolean = localPath?.endsWith("/$SYSTEM_IMG") == true
    }
}

// The instance side of a raw ROM: links instead of copies
object RawInstance {
    fun create(romDir: File, instanceDir: File) {
        if (!instanceDir.mkdirs()) throw IOException("Could not create the instance folder")
        for (name in listOf(SYSTEM_IMG, VENDOR_IMG)) {
            val image = File(romDir, name)
            if (image.isFile) Files.createSymbolicLink(File(instanceDir, name).toPath(), image.canonicalFile.toPath())
        }
        if (!File(instanceDir, SYSTEM_IMG).isFile) throw IOException("The ROM's system.img is missing")
        File(romDir, MANIFEST_JSON).copyTo(File(instanceDir, MANIFEST_JSON))
    }

    // Why the image can't be replaced now, or null
    fun replaceBlocker(instanceDir: File, running: Boolean): String? = when {
        running -> "Stop the instance before replacing its system image."
        // extract_rootfs() in rootless_prep.cpp deletes rootless/data when the images change
        !File(instanceDir, "ramdisk.img").exists() && File(instanceDir, "rootless/data").exists() ->
            "This instance has already been started without root. That engine erases the guest's data when the system image changes, " +
                "so the image was not replaced."
        else -> null
    }

    fun replaceSystem(instanceDir: File, romDir: File) {
        val rom = RawRomManifest.parse(File(romDir, MANIFEST_JSON).readText())
        val images = if (rom.hasVendor) listOf(SYSTEM_IMG, VENDOR_IMG) else listOf(SYSTEM_IMG)
        images.forEach { if (!File(romDir, it).isFile) throw IOException("The ROM's $it is missing") }
        val manifest = File(instanceDir, MANIFEST_JSON)
        val merged = RawRomManifest.mergeInto(
            manifest.takeIf { it.isFile }?.readText(),
            rom,
            instanceHasVendor = File(instanceDir, VENDOR_IMG).isFile,
        )

        val changed = images + MANIFEST_JSON
        fun new(name: String) = File(instanceDir, "$name.new")
        fun old(name: String) = File(instanceDir, "$name.old")
        val swapped = mutableListOf<String>()
        try {
            changed.forEach { Files.deleteIfExists(new(it).toPath()) }
            images.forEach { Files.createSymbolicLink(new(it).toPath(), File(romDir, it).canonicalFile.toPath()) }
            new(MANIFEST_JSON).writeText(merged)
            for (name in changed) {
                val current = File(instanceDir, name)
                Files.deleteIfExists(old(name).toPath())
                swapped += name
                if (current.exists() && !current.renameTo(old(name))) throw IOException("Could not replace $name")
                if (!new(name).renameTo(current)) throw IOException("Could not replace $name")
            }
        } catch (e: Exception) {
            for (name in swapped) {
                val current = File(instanceDir, name)
                if (old(name).exists()) {
                    old(name).renameTo(current)
                } else if (!new(name).exists()) {
                    current.delete()
                }
            }
            changed.forEach { Files.deleteIfExists(new(it).toPath()) }
            throw e
        }
        changed.forEach { Files.deleteIfExists(old(it).toPath()) }
    }
}
