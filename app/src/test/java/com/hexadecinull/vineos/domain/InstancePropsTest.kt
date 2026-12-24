package com.hexadecinull.vineos.domain

import com.google.common.truth.Truth.assertThat
import java.io.File
import java.nio.file.Files
import org.junit.Test

class InstancePropsTest {
    @Test
    fun `accepts allowed prefixes and normal values`() {
        assertThat(InstancePropValidator.validate("ro.product.model", "Pixel 9 Pro").isValid).isTrue()
        assertThat(InstancePropValidator.validate("persist.sys.timezone", "America/New_York").isValid).isTrue()
        assertThat(InstancePropValidator.validate("dalvik.vm.heapsize", "512m").isValid).isTrue()
    }

    @Test
    fun `rejects disallowed prefixes and reserved host bridge prefixes`() {
        assertThat(InstancePropValidator.validate("sys.foo", "1").isValid).isFalse()
        assertThat(InstancePropValidator.validate("debug.foo", "1").isValid).isFalse()
        assertThat(InstancePropValidator.validate("vine.bridge.enabled", "0").isValid).isFalse()
        assertThat(InstancePropValidator.validate("gsm.sim.state", "READY").isValid).isFalse()
        assertThat(InstancePropValidator.validate("persist.vine.mode", "off").isValid).isFalse()
        assertThat(InstancePropValidator.validate("ro.", "1").isValid).isFalse()
    }

    @Test
    fun `rejects spaces and equals in key and newlines in key or value`() {
        assertThat(InstancePropValidator.validate("ro.product model", "x").isValid).isFalse()
        assertThat(InstancePropValidator.validate("ro.product\nmodel", "x").isValid).isFalse()
        assertThat(InstancePropValidator.validate("ro.product=model", "x").isValid).isFalse()
        assertThat(InstancePropValidator.validate("ro.product.model", "foo\nbar").isValid).isFalse()
        assertThat(InstancePropValidator.validate("ro.product.model", "foo\rbar").isValid).isFalse()
    }

    @Test
    fun `flags dangerous props with warning while remaining valid`() {
        val debuggable = InstancePropValidator.validate("ro.debuggable", "1")
        assertThat(debuggable.isValid).isTrue()
        assertThat(debuggable.warning).isNotNull()

        val secure = InstancePropValidator.validate("ro.secure", "0")
        assertThat(secure.isValid).isTrue()
        assertThat(secure.warning).isNotNull()
    }

    @Test
    fun `store writes reads filters invalid keys and deletes when empty`() {
        val dir = Files.createTempDirectory("vine-props-test").toFile()
        try {
            InstancePropsStore.writeUserProps(
                dir.absolutePath,
                mapOf(
                    "ro.product.model" to "Pixel 9 Pro",
                    "vine.forbidden" to "nope",
                    "ro.sf.lcd_density" to "420",
                ),
            )
            assertThat(InstancePropsStore.readUserProps(dir.absolutePath)).containsExactly(
                "ro.product.model", "Pixel 9 Pro",
                "ro.sf.lcd_density", "420",
            ).inOrder()

            File(dir, InstancePropsStore.APPLIED_REPORT_FILE).apply {
                parentFile?.mkdirs()
                writeText(
                    """
                    {
                      "profileName": "oneui",
                      "profile": { "ro.apex.updatable": "false" },
                      "user": { "ro.product.model": "Pixel 9 Pro" }
                    }
                    """.trimIndent(),
                )
            }
            val report = InstancePropsStore.readAppliedReport(dir.absolutePath)
            assertThat(report.profileName).isEqualTo("oneui")
            assertThat(report.profileProps).containsExactly("ro.apex.updatable", "false")
            assertThat(report.userProps).containsExactly("ro.product.model", "Pixel 9 Pro")

            InstancePropsStore.writeUserProps(dir.absolutePath, emptyMap())
            assertThat(InstancePropsStore.propsFile(dir.absolutePath).exists()).isFalse()
        } finally {
            dir.deleteRecursively()
        }
    }
}
