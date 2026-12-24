package com.hexadecinull.vineos.bridge

import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import java.nio.charset.StandardCharsets
import java.util.concurrent.atomic.AtomicLong

/**
 * Atomic file I/O helpers shared by the host hardware bridge.
 */
object StateWriters {
    private val seq = AtomicLong(0L)

    /**
     * Returns all active rootless directories matching `filesDir/instances/<id>/rootless`.
     */
    fun findActiveRootlessDirs(filesDir: File): List<File> {
        val instancesDir = File(filesDir, "instances")
        if (!instancesDir.isDirectory) return emptyList()
        val children = instancesDir.listFiles() ?: return emptyList()
        return children
            .asSequence()
            .filter { it.isDirectory }
            .map { File(it, "rootless") }
            .filter { it.isDirectory }
            .sortedBy { it.absolutePath }
            .toList()
    }

    /**
     * Atomically writes [content] (UTF-8) to [target] via a sibling temp file + fsync + rename.
     */
    fun writeAtomicText(
        target: File,
        content: String,
    ): Boolean {
        val parent = target.parentFile ?: return false
        if (!parent.exists() && !parent.mkdirs()) return false
        val tmp = File(parent, ".${target.name}.${seq.incrementAndGet()}.tmp")
        return try {
            FileOutputStream(tmp).use { fos ->
                fos.write(content.toByteArray(StandardCharsets.UTF_8))
                fos.flush()
                runCatching { fos.fd.sync() }
            }
            if (tmp.renameTo(target)) {
                true
            } else {
                // Fallback for filesystems where renameTo refuses to overwrite.
                if (target.exists() && !target.delete()) {
                    tmp.delete()
                    false
                } else {
                    val renamed = tmp.renameTo(target)
                    if (!renamed) tmp.delete()
                    renamed
                }
            }
        } catch (_: Exception) {
            runCatching { tmp.delete() }
            false
        }
    }

    /**
     * Atomically writes a JSON object to [target].
     */
    fun writeAtomicJson(
        target: File,
        json: JSONObject,
    ): Boolean = writeAtomicText(target, json.toString())

    /**
     * Atomically claims a request file by renaming it before reading and deleting it.
     *
     * Returns the trimmed UTF-8 content, or null if the file does not exist or could not be claimed.
     * Guarantees each request file is consumed at most once.
     */
    fun consumeRequestFile(file: File): String? {
        if (!file.isFile) return null
        val parent = file.parentFile ?: return null
        val claimed = File(parent, ".${file.name}.processing.${seq.incrementAndGet()}")
        if (!file.renameTo(claimed)) return null
        return try {
            claimed.readText(StandardCharsets.UTF_8).trim()
        } catch (_: Exception) {
            null
        } finally {
            runCatching { claimed.delete() }
        }
    }

    /**
     * Lists all `*.req` regular files in [runDir] (ignoring hidden temp/processing dotfiles),
     * sorted deterministically by file name.
     */
    fun listRequestFiles(runDir: File): List<File> {
        if (!runDir.isDirectory) return emptyList()
        val children = runDir.listFiles() ?: return emptyList()
        return children
            .asSequence()
            .filter { it.isFile && !it.name.startsWith('.') && it.name.endsWith(".req") }
            .sortedBy { it.name }
            .toList()
    }

    /**
     * Atomically claims and consumes all `*.req` files currently present in [runDir].
     *
     * Returns `(fileName, trimmedPayload)` pairs in deterministic sorted name order.
     */
    fun consumeAllRequestFiles(runDir: File): List<Pair<String, String>> {
        val files = listRequestFiles(runDir)
        if (files.isEmpty()) return emptyList()
        return buildList {
            for (file in files) {
                val payload = consumeRequestFile(file) ?: continue
                add(file.name to payload)
            }
        }
    }

    /**
     * Writes a power_supply directory's individual sysfs attribute files plus a `uevent` file
     * formatted with `POWER_SUPPLY_*` keys for Android healthd.
     */
    fun writePowerSupplyDir(
        dir: File,
        name: String,
        attributes: Map<String, String>,
        cache: MutableMap<String, String>,
    ) {
        if (!dir.exists() && !dir.mkdirs()) return

        for ((key, value) in attributes) {
            val file = File(dir, key)
            val content = "$value\n"
            val cacheKey = file.absolutePath
            if (cache[cacheKey] != content || !file.exists()) {
                if (writeAtomicText(file, content)) {
                    cache[cacheKey] = content
                }
            }
        }

        val ueventBuilder = StringBuilder()
        ueventBuilder.append("POWER_SUPPLY_NAME=").append(name).append('\n')
        for ((key, value) in attributes) {
            ueventBuilder
                .append("POWER_SUPPLY_")
                .append(key.uppercase())
                .append('=')
                .append(value)
                .append('\n')
        }
        val ueventFile = File(dir, "uevent")
        val ueventContent = ueventBuilder.toString()
        val ueventCacheKey = ueventFile.absolutePath
        if (cache[ueventCacheKey] != ueventContent || !ueventFile.exists()) {
            if (writeAtomicText(ueventFile, ueventContent)) {
                cache[ueventCacheKey] = ueventContent
            }
        }
    }
}
