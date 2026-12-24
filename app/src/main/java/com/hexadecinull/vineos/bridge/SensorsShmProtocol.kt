package com.hexadecinull.vineos.bridge

import java.io.Closeable
import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.channels.FileChannel

/**
 * Fixed-size shared-memory layout and checksum-protected seqlock writer for high-rate
 * host->guest sensor updates (`sensors.shm`).
 *
 * Every field offset and checksum formula matches `app/src/main/cpp/sensors_hal/sensors_shm.h`.
 */
object SensorsShmProtocol {
    const val FILE_NAME = "sensors.shm"
    const val MAGIC = 0x534E5356 // "VSNS" little-endian
    const val VERSION = 2
    const val HEADER_SIZE = 40
    const val SLOT_STRIDE = 56
    const val SLOT_PAYLOAD_SIZE = 48
    const val SLOT_COUNT = 6
    const val TOTAL_SIZE = HEADER_SIZE + SLOT_COUNT * SLOT_STRIDE
    const val MAX_VALUES = 5

    const val OFFSET_MAGIC = 0
    const val OFFSET_VERSION = 4
    const val OFFSET_SEQ = 8
    const val OFFSET_SLOT_COUNT = 12
    const val OFFSET_TIMESTAMP_NS = 16
    const val OFFSET_SLOT_STRIDE = 24
    const val OFFSET_FLAGS = 28
    const val OFFSET_HEADER_CHECKSUM = 32
    const val OFFSET_HEADER_RESERVED = 36

    const val SLOT_OFFSET_CHECKSUM = 48
    const val SLOT_OFFSET_RESERVED = 52

    const val HEADER_FLAG_AVAILABLE = 1
    const val SLOT_FLAG_PRESENT = 1
    const val SLOT_FLAG_HAS_SAMPLE = 2

    private const val FNV_OFFSET_BASIS = 0x811C9DC5.toInt()
    private const val FNV_PRIME = 16777619

    data class SlotState(
        val type: Int = 0,
        val present: Boolean = false,
        val hasSample: Boolean = false,
        val accuracy: Int = 0,
        val timestampNs: Long = 0L,
        val values: FloatArray = FloatArray(0),
        val sampleSeq: Int = 0,
    )

    fun slotOffset(slotIndex: Int): Int = HEADER_SIZE + slotIndex * SLOT_STRIDE

    fun fnv1aUpdate(
        hash: Int,
        buf: ByteBuffer,
        offset: Int,
        length: Int,
    ): Int {
        var h = hash
        for (i in offset until offset + length) {
            h = (h xor (buf.get(i).toInt() and 0xFF)) * FNV_PRIME
        }
        return h
    }

    /**
     * Computes FNV-1a 32-bit checksum over a slot's payload bytes `[slotOffset..slotOffset+47]`.
     */
    fun computeSlotChecksum(
        buf: ByteBuffer,
        slotOffset: Int,
    ): Int = fnv1aUpdate(FNV_OFFSET_BASIS, buf, slotOffset, SLOT_PAYLOAD_SIZE)

    /**
     * Computes FNV-1a 32-bit checksum over the header metadata (excluding `seq`, `checksum`,
     * and `reserved`) followed by every slot's payload bytes `[0..47]`.
     */
    fun computeHeaderChecksum(
        buf: ByteBuffer,
        slotCount: Int = SLOT_COUNT,
    ): Int {
        var h = FNV_OFFSET_BASIS
        // magic + version: [0..7]
        h = fnv1aUpdate(h, buf, OFFSET_MAGIC, 8)
        // slot_count + timestamp_ns + slot_stride + flags: [12..31]
        h = fnv1aUpdate(h, buf, OFFSET_SLOT_COUNT, 20)
        val count = minOf(slotCount, SLOT_COUNT)
        for (i in 0 until count) {
            h = fnv1aUpdate(h, buf, slotOffset(i), SLOT_PAYLOAD_SIZE)
        }
        return h
    }

    fun encodeFull(
        target: ByteBuffer,
        seq: Int,
        timestampNs: Long,
        available: Boolean,
        slots: List<SlotState>,
    ) {
        require(target.capacity() >= TOTAL_SIZE) { "buffer too small: ${target.capacity()}" }
        target.order(ByteOrder.LITTLE_ENDIAN)
        target.clear()
        for (i in 0 until TOTAL_SIZE) {
            target.put(i, 0)
        }
        target.putInt(OFFSET_MAGIC, MAGIC)
        target.putInt(OFFSET_VERSION, VERSION)
        target.putInt(OFFSET_SEQ, seq)
        target.putInt(OFFSET_SLOT_COUNT, SLOT_COUNT)
        target.putLong(OFFSET_TIMESTAMP_NS, timestampNs)
        target.putInt(OFFSET_SLOT_STRIDE, SLOT_STRIDE)
        target.putInt(OFFSET_FLAGS, if (available) HEADER_FLAG_AVAILABLE else 0)
        target.putInt(OFFSET_HEADER_RESERVED, 0)

        val count = minOf(slots.size, SLOT_COUNT)
        for (i in 0 until count) {
            encodeSlot(target, i, slots[i])
        }
        // Compute checksums for any unused zeroed slots so every slot in [0..SLOT_COUNT) verifies.
        for (i in count until SLOT_COUNT) {
            val base = slotOffset(i)
            target.putInt(base + SLOT_OFFSET_CHECKSUM, computeSlotChecksum(target, base))
            target.putInt(base + SLOT_OFFSET_RESERVED, 0)
        }
        target.putInt(OFFSET_HEADER_CHECKSUM, computeHeaderChecksum(target, SLOT_COUNT))
        target.position(0)
        target.limit(TOTAL_SIZE)
    }

    fun encodeSlot(
        target: ByteBuffer,
        slotIndex: Int,
        slot: SlotState,
    ) {
        require(slotIndex in 0 until SLOT_COUNT) { "invalid slotIndex: $slotIndex" }
        val base = slotOffset(slotIndex)
        var flags = 0
        if (slot.present) flags = flags or SLOT_FLAG_PRESENT
        if (slot.hasSample && slot.values.isNotEmpty()) flags = flags or SLOT_FLAG_HAS_SAMPLE
        val valueCount = if (slot.hasSample) minOf(slot.values.size, MAX_VALUES) else 0

        target.order(ByteOrder.LITTLE_ENDIAN)
        target.putInt(base + 0, slot.type)
        target.putInt(base + 4, slot.accuracy)
        target.putInt(base + 8, flags)
        target.putInt(base + 12, valueCount)
        target.putLong(base + 16, slot.timestampNs)
        for (i in 0 until MAX_VALUES) {
            val v = if (i < valueCount && slot.values[i].isFinite()) slot.values[i] else 0f
            target.putFloat(base + 24 + i * 4, v)
        }
        target.putInt(base + 44, slot.sampleSeq)
        target.putInt(base + SLOT_OFFSET_CHECKSUM, computeSlotChecksum(target, base))
        target.putInt(base + SLOT_OFFSET_RESERVED, 0)
    }
}

/**
 * Writes fixed-size checksum-protected seqlock updates to `<runDir>/sensors.shm`.
 *
 * Uses positioned [FileChannel.write] calls together with per-slot and whole-snapshot FNV-1a
 * checksums so a guest mmap reader can never accept a torn snapshot even when host page-cache
 * stores are reordered relative to the sequence counter.
 */
class SensorsShmWriter(
    val file: File,
) : Closeable {
    private var raf: RandomAccessFile? = null
    private var channel: FileChannel? = null
    private var seq = 0
    private var initialized = false

    private val fullBuf: ByteBuffer = ByteBuffer.allocate(SensorsShmProtocol.TOTAL_SIZE).order(ByteOrder.LITTLE_ENDIAN)
    private val seqBuf: ByteBuffer = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN)
    private val hdrMetaBuf: ByteBuffer = ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN)
    private val slotBuf: ByteBuffer = ByteBuffer.allocate(SensorsShmProtocol.SLOT_STRIDE).order(ByteOrder.LITTLE_ENDIAN)

    @Synchronized
    fun writeFull(
        timestampNs: Long,
        available: Boolean,
        slots: List<SensorsShmProtocol.SlotState>,
    ): Boolean {
        return try {
            val ch = ensureOpen() ?: return false
            val oddSeq = nextOddSeq()
            val evenSeq = oddSeq + 1

            SensorsShmProtocol.encodeFull(fullBuf, oddSeq, timestampNs, available, slots)
            writeFully(ch, fullBuf, 0L)

            writeSeq(ch, evenSeq)
            fullBuf.putInt(SensorsShmProtocol.OFFSET_SEQ, evenSeq)
            seq = evenSeq
            initialized = true
            true
        } catch (_: Throwable) {
            resetLocked()
            false
        }
    }

    @Synchronized
    fun writeSlot(
        slotIndex: Int,
        timestampNs: Long,
        slot: SensorsShmProtocol.SlotState,
    ): Boolean {
        if (!initialized || slotIndex !in 0 until SensorsShmProtocol.SLOT_COUNT) return false
        return try {
            val ch = ensureOpen() ?: return false
            val oddSeq = nextOddSeq()
            val evenSeq = oddSeq + 1

            writeSeq(ch, oddSeq)

            // Update shadow buffer so header checksum reflects the new timestamp + slot.
            fullBuf.putInt(SensorsShmProtocol.OFFSET_SEQ, oddSeq)
            fullBuf.putLong(SensorsShmProtocol.OFFSET_TIMESTAMP_NS, timestampNs)
            SensorsShmProtocol.encodeSlot(fullBuf, slotIndex, slot)
            val headerChecksum = SensorsShmProtocol.computeHeaderChecksum(fullBuf, SensorsShmProtocol.SLOT_COUNT)
            fullBuf.putInt(SensorsShmProtocol.OFFSET_HEADER_CHECKSUM, headerChecksum)

            // Write updated slot bytes [0..SLOT_STRIDE)
            val base = SensorsShmProtocol.slotOffset(slotIndex)
            slotBuf.clear()
            for (i in 0 until SensorsShmProtocol.SLOT_STRIDE) {
                slotBuf.put(i, fullBuf.get(base + i))
            }
            slotBuf.position(0)
            slotBuf.limit(SensorsShmProtocol.SLOT_STRIDE)
            writeFully(ch, slotBuf, base.toLong())

            // Write header timestamp_ns..checksum [16..35]
            hdrMetaBuf.clear()
            for (i in 0 until 20) {
                hdrMetaBuf.put(i, fullBuf.get(SensorsShmProtocol.OFFSET_TIMESTAMP_NS + i))
            }
            hdrMetaBuf.position(0)
            hdrMetaBuf.limit(20)
            writeFully(ch, hdrMetaBuf, SensorsShmProtocol.OFFSET_TIMESTAMP_NS.toLong())

            writeSeq(ch, evenSeq)
            fullBuf.putInt(SensorsShmProtocol.OFFSET_SEQ, evenSeq)
            seq = evenSeq
            true
        } catch (_: Throwable) {
            resetLocked()
            false
        }
    }

    @Synchronized
    override fun close() {
        resetLocked()
    }

    private fun nextOddSeq(): Int = if ((seq and 1) == 0) seq + 1 else seq + 2

    private fun ensureOpen(): FileChannel? {
        val existing = channel
        if (existing != null && existing.isOpen && file.exists()) {
            return existing
        }
        resetLocked()
        val parent = file.parentFile
        if (parent != null && !parent.exists() && !parent.mkdirs()) return null
        val opened = RandomAccessFile(file, "rw")
        if (opened.length() < SensorsShmProtocol.TOTAL_SIZE.toLong()) {
            opened.setLength(SensorsShmProtocol.TOTAL_SIZE.toLong())
        }
        raf = opened
        channel = opened.channel
        initialized = false
        return channel
    }

    private fun writeSeq(
        ch: FileChannel,
        value: Int,
    ) {
        seqBuf.clear()
        seqBuf.putInt(0, value)
        seqBuf.position(0)
        seqBuf.limit(4)
        writeFully(ch, seqBuf, SensorsShmProtocol.OFFSET_SEQ.toLong())
    }

    private fun writeFully(
        ch: FileChannel,
        buf: ByteBuffer,
        offset: Long,
    ) {
        var pos = offset
        while (buf.hasRemaining()) {
            val n = ch.write(buf, pos)
            if (n <= 0) throw IllegalStateException("short write to ${file.path}")
            pos += n
        }
    }

    private fun resetLocked() {
        runCatching { channel?.close() }
        runCatching { raf?.close() }
        channel = null
        raf = null
        initialized = false
    }
}
