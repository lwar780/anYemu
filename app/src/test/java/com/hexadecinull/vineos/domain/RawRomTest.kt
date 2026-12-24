package com.hexadecinull.vineos.domain

import com.google.common.truth.Truth.assertThat
import java.io.ByteArrayInputStream
import java.io.File
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import java.security.MessageDigest
import org.junit.Assert.assertThrows
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class RawRomTest {

    @get:Rule
    val tmp = TemporaryFolder()

    private lateinit var roms: File
    private lateinit var instances: File
    private lateinit var store: RawRomStore
    private var free = Long.MAX_VALUE

    @Before
    fun setUp() {
        roms = tmp.newFolder("roms")
        instances = tmp.newFolder("instances")
        store = RawRomStore(roms, instances) { free }
    }

    private fun sha256(b: ByteArray) = MessageDigest.getInstance("SHA-256").digest(b).toHex()

    private fun ext4(blocks: Int = 8, seed: Int = 1, props: String = ""): ByteArray {
        val b = ByteArray(blocks * BLOCK) { (it * 31 + seed).toByte() }
        b[1080] = 0x53
        b[1081] = 0xEF.toByte()
        props.toByteArray().copyInto(b, 2 * BLOCK)
        return b
    }

    private fun erofs() = ByteArray(2 * BLOCK).also { ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(1024, 0xE0F5E1E2.toInt()) }

    private class Chunk(val type: Int, val blocks: Int, val payload: ByteArray = ByteArray(0))

    private fun sparse(totalBlocks: Int, vararg chunks: Chunk): ByteArray {
        val b = ByteBuffer.allocate(28 + chunks.sumOf { 12 + it.payload.size }).order(ByteOrder.LITTLE_ENDIAN)
        b.putInt(0xED26FF3A.toInt()).putShort(1).putShort(0).putShort(28).putShort(12)
        b.putInt(BLOCK).putInt(totalBlocks).putInt(chunks.size).putInt(0)
        for (c in chunks) b.putShort(c.type.toShort()).putShort(0).putInt(c.blocks).putInt(12 + c.payload.size).put(c.payload)
        return b.array()
    }

    private fun source(name: String, data: ByteArray, size: Long? = data.size.toLong()) =
        ImageSource(name, size) { ByteArrayInputStream(data) }

    // Validation and sparse detection

    @Test
    fun `detects ext4, EROFS and sparse by magic`() {
        assertThat(RawImages.detect(ext4())).isEqualTo(ImageFormat.EXT4)
        assertThat(RawImages.detect(erofs())).isEqualTo(ImageFormat.EROFS)
        assertThat(RawImages.detect(sparse(1))).isEqualTo(ImageFormat.SPARSE)
        assertThat(RawImages.detect(ByteArray(4096))).isNull()
        assertThat(RawImages.detect(byteArrayOf(1, 2))).isNull()
    }

    @Test
    fun `empty and foreign files are refused and leave nothing behind`() {
        assertThrows(IOException::class.java) { store.import("a", source("s.img", ByteArray(0)), null) }
        assertThrows(IOException::class.java) { store.import("a", source("s.img", ByteArray(0), size = null), null) }
        assertThrows(IOException::class.java) { store.import("a", source("s.img", "PK zip".toByteArray()), null) }
        assertThrows(IOException::class.java) { store.import("a", source("s.img", ext4()), source("v.img", ByteArray(9000))) }
        assertThat(roms.list()).isEmpty()
    }

    @Test
    fun `sparse image is expanded, with fill, holes and a checksum chunk`() {
        val data = ext4(blocks = 3)
        val fill = byteArrayOf(1, 2, 3, 4)
        val image = sparse(
            7,
            Chunk(0xCAC1, 3, data),
            Chunk(0xCAC2, 1, fill),
            Chunk(0xCAC3, 1),
            Chunk(0xCAC4, 0, ByteArray(4)),
            Chunk(0xCAC2, 1, ByteArray(4)),
            Chunk(0xCAC3, 1),
        )
        val expected = data + ByteArray(BLOCK) { fill[it % 4] } + ByteArray(3 * BLOCK)

        val rom = store.import("a", source("oneui.img", image), null)

        val stored = File(rom.dir, "system.img")
        assertThat(stored.readBytes()).isEqualTo(expected)
        assertThat(rom.manifest.sha256["system.img"]).isEqualTo(sha256(expected))
        assertThat(rom.manifest.sizes["system.img"]).isEqualTo(expected.size)
        assertThat(rom.manifest.systemFormat).isEqualTo("ext4")
    }

    @Test
    fun `broken sparse images are refused`() {
        val data = ext4(blocks = 2)
        val cut = sparse(2, Chunk(0xCAC1, 2, data)).copyOf(6000)
        val short = sparse(5, Chunk(0xCAC1, 2, data))
        val tooLong = sparse(1, Chunk(0xCAC1, 2, data))
        val noFilesystem = sparse(2, Chunk(0xCAC1, 2, ByteArray(2 * BLOCK)))
        for (image in listOf(cut, short, tooLong, noFilesystem)) {
            assertThrows(IOException::class.java) { store.import("a", source("s.img", image), null) }
        }
        assertThat(roms.list()).isEmpty()
    }

    @Test
    fun `a source shorter than announced is refused`() {
        assertThrows(IOException::class.java) { store.import("a", source("s.img", ext4(), size = 1_000_000L), null) }
        assertThat(roms.list()).isEmpty()
    }

    @Test
    fun `import is refused without enough space`() {
        free = 1000
        val e = assertThrows(IOException::class.java) { store.import("a", source("s.img", ext4()), null) }
        assertThat(e).hasMessageThat().contains("Not enough free storage")
    }

    // Manifest

    @Test
    fun `manifest carries the vrom fields and what build prop says`() {
        val props = "\nro.build.version.release=16\nro.build.version.sdk=36\nro.product.cpu.abilist=arm64-v8a,armeabi-v7a\n" +
            "ro.build.display.id=BP2A.1\n"
        val system = ext4(props = props)
        val vendor = ext4(seed = 9)
        val rom = store.import("a", source("system.img", system), source("gsi-vendor.img", vendor))
        val text = File(rom.dir, "manifest.json").readText()

        val read = RawRomManifest.parse(text)
        assertThat(read.androidVersion).isEqualTo("16")
        assertThat(read.apiLevel).isEqualTo(36)
        assertThat(read.displayName).isEqualTo("Android 16 (BP2A.1)")
        assertThat(read.has32BitSupport).isTrue()
        assertThat(read.vendorSource).isEqualTo("gsi-vendor.img")

        val asVrom = VromManifest.parse(text)
        assertThat(asVrom.isRawSystem).isTrue()
        assertThat(asVrom.supportedAbis).containsExactly("arm64-v8a", "armeabi-v7a").inOrder()
        assertThat(asVrom.sha256).containsExactly("system.img", sha256(system), "vendor.img", sha256(vendor))
    }

    @Test
    fun `unknown props fall back and are said to be unknown`() {
        val rom = store.import("a", source("OneUI8.img", ext4()), null)
        assertThat(rom.manifest.displayName).isEqualTo("OneUI8")
        assertThat(rom.manifest.androidVersion).isEqualTo("unknown")
        assertThat(rom.manifest.supportedAbis).containsExactly("arm64-v8a")
        assertThat(rom.manifest.description).contains("could not be read")
        assertThat(rom.manifest.description).contains("No vendor.img")
        assertThat(rom.manifest.hasVendor).isFalse()
    }

    @Test
    fun `props are found across every buffer boundary`() {
        val data = "junk\nro.build.version.sdk=36\nro.build.version.release=16\n".toByteArray() + ByteArray(300)
        for (split in 1 until data.size) {
            val scanner = PropScanner()
            scanner.feed(data.copyOfRange(0, split), split)
            scanner.feed(data.copyOfRange(split, data.size), data.size - split)
            scanner.flush()
            assertThat(scanner.props.sdk).isEqualTo(36)
            assertThat(scanner.props.release).isEqualTo("16")
        }
    }

    // Dedupe

    @Test
    fun `dedupe decision follows both hashes`() {
        val stored = listOf(StoredRawRom("one", 10, "aa", null), StoredRawRom("two", 10, "aa", "bb"))
        assertThat(DedupeDecision.decide("AA", null, stored)).isEqualTo(DedupeDecision.ReuseEntry("one"))
        assertThat(DedupeDecision.decide("aa", "bb", stored)).isEqualTo(DedupeDecision.ReuseEntry("two"))
        assertThat(DedupeDecision.decide("aa", "cc", stored)).isEqualTo(DedupeDecision.ShareSystem("one"))
        assertThat(DedupeDecision.decide("dd", "bb", stored)).isEqualTo(DedupeDecision.StoreNew)
        assertThat(DedupeDecision.worthHashing(11, stored)).isFalse()
        assertThat(DedupeDecision.worthHashing(10, stored)).isTrue()
        assertThat(DedupeDecision.worthHashing(null, stored)).isTrue()
        assertThat(DedupeDecision.worthHashing(null, emptyList())).isFalse()
    }

    @Test
    fun `importing the same image again stores nothing, raw or sparse`() {
        val image = ext4(blocks = 2)
        val first = store.import("a", source("s.img", image), null)
        free = 0
        val again = store.import("b", source("copy.img", image), null)
        val asSparse = store.import("c", source("sparse.img", sparse(2, Chunk(0xCAC1, 2, image))), null)
        assertThat(again.reused).isTrue()
        assertThat(again.id).isEqualTo(first.id)
        assertThat(asSparse.id).isEqualTo(first.id)
        assertThat(roms.list()).asList().containsExactly("a")
    }

    @Test
    fun `another vendor shares the stored system image and protects it`() {
        val image = ext4()
        store.import("a", source("s.img", image), null)
        val b = store.import("b", source("s.img", image), source("v.img", ext4(seed = 5)))
        assertThat(Files.isSymbolicLink(File(b.dir, "system.img").toPath())).isTrue()
        assertThat(store.delete("a")).contains("1 other ROM")
        assertThat(store.delete("b")).isNull()
        assertThat(File(roms, "a/system.img").readBytes()).isEqualTo(image)
        assertThat(store.delete("a")).isNull()
        assertThat(roms.list()).isEmpty()
    }

    // Lifetime of the shared file

    @Test
    fun `instance links to the image, and the ROM can only go after it`() {
        val rom = store.import("a", source("s.img", ext4()), source("v.img", ext4(seed = 2)))
        val instance = File(instances, "i1")
        RawInstance.create(rom.dir, instance)
        assertThat(Files.isSymbolicLink(File(instance, "system.img").toPath())).isTrue()
        assertThat(Files.isSymbolicLink(File(instance, "vendor.img").toPath())).isTrue()

        assertThat(store.delete("a")).contains("1 instance")
        assertThat(File(rom.dir, "system.img").isFile).isTrue()

        instance.deleteRecursively()
        assertThat(File(rom.dir, "system.img").isFile).isTrue()
        assertThat(File(rom.dir, "vendor.img").isFile).isTrue()
        assertThat(store.delete("a")).isNull()
        assertThat(rom.dir.exists()).isFalse()
    }

    @Test
    fun `verify notices a changed copy`() {
        val rom = store.import("a", source("s.img", ext4()), null)
        assertThat(store.verify(rom)).isTrue()
        File(rom.dir, "system.img").appendText("x")
        assertThat(store.verify(rom)).isFalse()
    }

    @Test
    fun `leftovers of an interrupted import are removed`() {
        File(roms, "a.importing").mkdirs()
        File(roms, "a.importing/system.img").writeText("partial")
        store.import("b", source("s.img", ext4()), null)
        store.removeUnfinished()
        assertThat(roms.list()).asList().containsExactly("b")
    }

    // Replacing

    private fun vromInstance(): File = File(instances, "i1").also {
        it.mkdirs()
        File(it, "ramdisk.img").writeText("ramdisk")
        File(it, "system.img").writeText("old system")
        File(it, "vendor.img").writeText("old vendor")
        File(it, "data.img").writeText("user data")
        File(it, "manifest.json").writeText(
            """{"kind":"waydroid","displayName":"Lineage","sha256":{"system.img":"11","vendor.img":"22","ramdisk.img":"33"}}""",
        )
    }

    @Test
    fun `replacing keeps data and the instance's vendor and updates the hash`() {
        val image = ext4()
        val rom = store.import("a", source("OneUI.img", image), null)
        val dir = vromInstance()
        assertThat(RawInstance.replaceBlocker(dir, running = false)).isNull()
        RawInstance.replaceSystem(dir, rom.dir)

        assertThat(File(dir, "system.img").readBytes()).isEqualTo(image)
        assertThat(File(dir, "data.img").readText()).isEqualTo("user data")
        assertThat(File(dir, "vendor.img").readText()).isEqualTo("old vendor")
        val manifest = VromManifest.parse(File(dir, "manifest.json").readText())
        assertThat(manifest.sha256["system.img"]).isEqualTo(sha256(image))
        assertThat(manifest.sha256["vendor.img"]).isEqualTo("22")
        assertThat(manifest.vendorSource).isEqualTo("Lineage (kept)")
        assertThat(dir.list()).asList().containsExactly("ramdisk.img", "system.img", "vendor.img", "data.img", "manifest.json")
    }

    @Test
    fun `replacing with a ROM that has a vendor image takes both`() {
        val rom = store.import("a", source("s.img", ext4()), source("v.img", ext4(seed = 4)))
        val dir = vromInstance()
        RawInstance.replaceSystem(dir, rom.dir)
        val manifest = VromManifest.parse(File(dir, "manifest.json").readText())
        assertThat(manifest.vendorSource).isEqualTo("v.img")
        assertThat(manifest.sha256["vendor.img"]).isEqualTo(rom.manifest.sha256["vendor.img"])
        assertThat(store.usersOf("a")).containsExactly(dir)
    }

    @Test
    fun `replacing is refused while running or when the engine would erase the data`() {
        val dir = vromInstance()
        assertThat(RawInstance.replaceBlocker(dir, running = true)).contains("Stop the instance")
        File(dir, "ramdisk.img").delete()
        assertThat(RawInstance.replaceBlocker(dir, running = false)).isNull()
        File(dir, "rootless/data").mkdirs()
        assertThat(RawInstance.replaceBlocker(dir, running = false)).contains("erases the guest's data")
    }

    private companion object {
        const val BLOCK = 4096
    }
}
