package com.hexadecinull.vineos.bridge

import org.junit.Assert.assertEquals
import org.junit.Test

class InstanceNamesTest {
    private val names = mapOf("aaaa-1" to "OneUI", "bbbb-2" to "DerpFest", "cccc-3" to "OneUI")

    @Test
    fun uniqueNameHasNoSuffix() = assertEquals("DerpFest", InstanceNames.label(listOf("bbbb-2"), names))

    @Test
    fun sharedNameGetsSuffix() = assertEquals("OneUI (aaaa), DerpFest", InstanceNames.label(listOf("aaaa-1", "bbbb-2"), names))

    @Test
    fun unknownInstanceNeverShowsItsId() = assertEquals("Guest", InstanceNames.label(listOf("zzzz-9"), names))
}
