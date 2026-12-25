package com.hexadecinull.vineos.bridge

/** Display names of the instances, kept current by VineVMManager, for notifications. */
object InstanceNames {
    @Volatile private var names: Map<String, String> = emptyMap()

    fun update(byId: Map<String, String>) {
        names = byId
    }

    fun label(ids: List<String>): String = label(ids, names)

    /** Joined names. A name used by several instances gets a short, stable suffix from its id. */
    internal fun label(
        ids: List<String>,
        names: Map<String, String>,
    ): String {
        if (ids.isEmpty()) return "Guest"
        val uses = names.values.groupingBy { it.trim() }.eachCount()
        return ids.joinToString(", ") { id ->
            val name = names[id]?.trim().orEmpty()
            when {
                name.isEmpty() -> "Guest"
                (uses[name] ?: 0) > 1 -> "$name (${id.take(SUFFIX_LENGTH)})"
                else -> name
            }
        }
    }

    private const val SUFFIX_LENGTH = 4
}
