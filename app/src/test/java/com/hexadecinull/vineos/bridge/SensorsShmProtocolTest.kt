package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files

class SensorsShmProtocolTest {
    @Test
    fun encodeFullMatchesNativeHeaderAndSlotOffsets() {
        assertEquals(2, SensorsShmProtocol.VERSION)
        assertEquals(40, SensorsShmProtocol.HEADER_SIZE)
        assertEquals(56, SensorsShmProtocol.SLOT_STRIDE)
        assertEquals(48, SensorsShmProtocol.SLOT_PAYLOAD_SIZE)
        assertEquals(40 + 6 * 56, SensorsShmProtocol.TOTAL_SIZE)

        val buf = ByteBuffer.allocate(SensorsShmProtocol.TOTAL_SIZE).order(ByteOrder.LITTLE_ENDIAN)
        val slots =
            listOf(
                SensorsShmProtocol.SlotState(
                    type = 1,
                    present = true,
                    hasSample = true,
                    accuracy = 3,
                    timestampNs = 900_000_000L,
                    values = floatArrayOf(1.5f, -2.5f, 9.8f),
                    sampleSeq = 7,
                ),
                SensorsShmProtocol.SlotState(
                    type = 11,
                    present = true,
                    hasSample = true,
                    accuracy = 2,
                    timestampNs = 905_000_000L,
                    values = floatArrayOf(0.1f, 0.2f, 0.3f, 0.9f, 0.05f),
                    sampleSeq = 8,
                ),
            )

        SensorsShmProtocol.encodeFull(buf, seq = 4, timestampNs = 1_000_000_000L, available = true, slots = slots)

        assertEquals(SensorsShmProtocol.MAGIC, buf.getInt(0))
        assertEquals(SensorsShmProtocol.VERSION, buf.getInt(4))
        assertEquals(4, buf.getInt(8))
        assertEquals(SensorsShmProtocol.SLOT_COUNT, buf.getInt(12))
        assertEquals(1_000_000_000L, buf.getLong(16))
        assertEquals(SensorsShmProtocol.SLOT_STRIDE, buf.getInt(24))
        assertEquals(SensorsShmProtocol.HEADER_FLAG_AVAILABLE, buf.getInt(28))
        assertEquals(
            SensorsShmProtocol.computeHeaderChecksum(buf, SensorsShmProtocol.SLOT_COUNT),
            buf.getInt(SensorsShmProtocol.OFFSET_HEADER_CHECKSUM),
        )
        assertEquals(0, buf.getInt(SensorsShmProtocol.OFFSET_HEADER_RESERVED))

        // Slot 0: accelerometer
        val s0 = SensorsShmProtocol.slotOffset(0)
        assertEquals(40, s0)
        assertEquals(1, buf.getInt(s0 + 0))
        assertEquals(3, buf.getInt(s0 + 4))
        assertEquals(SensorsShmProtocol.SLOT_FLAG_PRESENT or SensorsShmProtocol.SLOT_FLAG_HAS_SAMPLE, buf.getInt(s0 + 8))
        assertEquals(3, buf.getInt(s0 + 12))
        assertEquals(900_000_000L, buf.getLong(s0 + 16))
        assertEquals(1.5f, buf.getFloat(s0 + 24), 0.0001f)
        assertEquals(-2.5f, buf.getFloat(s0 + 28), 0.0001f)
        assertEquals(9.8f, buf.getFloat(s0 + 32), 0.0001f)
        assertEquals(7, buf.getInt(s0 + 44))
        assertEquals(
            SensorsShmProtocol.computeSlotChecksum(buf, s0),
            buf.getInt(s0 + SensorsShmProtocol.SLOT_OFFSET_CHECKSUM),
        )
        assertEquals(0, buf.getInt(s0 + SensorsShmProtocol.SLOT_OFFSET_RESERVED))

        // Slot 1: rotation_vector
        val s1 = SensorsShmProtocol.slotOffset(1)
        assertEquals(96, s1)
        assertEquals(11, buf.getInt(s1 + 0))
        assertEquals(5, buf.getInt(s1 + 12))
        assertEquals(0.9f, buf.getFloat(s1 + 36), 0.0001f)
        assertEquals(0.05f, buf.getFloat(s1 + 40), 0.0001f)
        assertEquals(8, buf.getInt(s1 + 44))
        assertEquals(
            SensorsShmProtocol.computeSlotChecksum(buf, s1),
            buf.getInt(s1 + SensorsShmProtocol.SLOT_OFFSET_CHECKSUM),
        )
    }

    @Test
    fun writerProducesEvenSequenceAndValidChecksumsAfterFullAndSlotWrites() {
        val dir = Files.createTempDirectory("vine_sensors_shm_test").toFile()
        val file = File(dir, SensorsShmProtocol.FILE_NAME)
        val writer = SensorsShmWriter(file)
        try {
            val initial =
                listOf(
                    SensorsShmProtocol.SlotState(
                        type = 1,
                        present = true,
                        hasSample = false,
                    ),
                )
            assertTrue(writer.writeFull(100_000_000L, available = true, slots = initial))
            val bytesAfterFull = file.readBytes()
            assertEquals(SensorsShmProtocol.TOTAL_SIZE, bytesAfterFull.size)
            val b1 = ByteBuffer.wrap(bytesAfterFull).order(ByteOrder.LITTLE_ENDIAN)
            assertEquals(2, b1.getInt(SensorsShmProtocol.OFFSET_SEQ))
            assertEquals(SensorsShmProtocol.MAGIC, b1.getInt(SensorsShmProtocol.OFFSET_MAGIC))
            assertEquals(SensorsShmProtocol.VERSION, b1.getInt(SensorsShmProtocol.OFFSET_VERSION))
            assertEquals(
                SensorsShmProtocol.computeHeaderChecksum(b1, SensorsShmProtocol.SLOT_COUNT),
                b1.getInt(SensorsShmProtocol.OFFSET_HEADER_CHECKSUM),
            )
            for (i in 0 until SensorsShmProtocol.SLOT_COUNT) {
                val off = SensorsShmProtocol.slotOffset(i)
                assertEquals(
                    SensorsShmProtocol.computeSlotChecksum(b1, off),
                    b1.getInt(off + SensorsShmProtocol.SLOT_OFFSET_CHECKSUM),
                )
            }

            val update =
                SensorsShmProtocol.SlotState(
                    type = 1,
                    present = true,
                    hasSample = true,
                    accuracy = 3,
                    timestampNs = 120_000_000L,
                    values = floatArrayOf(0.25f, 0.5f, 9.75f),
                    sampleSeq = 1,
                )
            assertTrue(writer.writeSlot(0, 125_000_000L, update))
            val b2 = ByteBuffer.wrap(file.readBytes()).order(ByteOrder.LITTLE_ENDIAN)
            assertEquals(4, b2.getInt(SensorsShmProtocol.OFFSET_SEQ))
            assertEquals(125_000_000L, b2.getLong(SensorsShmProtocol.OFFSET_TIMESTAMP_NS))
            assertEquals(120_000_000L, b2.getLong(SensorsShmProtocol.slotOffset(0) + 16))
            assertEquals(9.75f, b2.getFloat(SensorsShmProtocol.slotOffset(0) + 32), 0.0001f)
            assertEquals(1, b2.getInt(SensorsShmProtocol.slotOffset(0) + 44))
            assertEquals(
                SensorsShmProtocol.computeSlotChecksum(b2, SensorsShmProtocol.slotOffset(0)),
                b2.getInt(SensorsShmProtocol.slotOffset(0) + SensorsShmProtocol.SLOT_OFFSET_CHECKSUM),
            )
            assertEquals(
                SensorsShmProtocol.computeHeaderChecksum(b2, SensorsShmProtocol.SLOT_COUNT),
                b2.getInt(SensorsShmProtocol.OFFSET_HEADER_CHECKSUM),
            )
        } finally {
            writer.close()
            file.delete()
            dir.delete()
        }
    }
}
