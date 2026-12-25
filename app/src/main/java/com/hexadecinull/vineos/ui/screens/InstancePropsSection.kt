package com.hexadecinull.vineos.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.ExpandLess
import androidx.compose.material.icons.filled.ExpandMore
import androidx.compose.material.icons.filled.Warning
import androidx.compose.material3.AssistChip
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.hexadecinull.vineos.domain.InstancePropPresets
import com.hexadecinull.vineos.domain.InstancePropValidator

data class InstancePropsUiState(
    val profileName: String? = null,
    val profileProps: Map<String, String> = emptyMap(),
    val userProps: Map<String, String> = emptyMap(),
    val error: String? = null,
)

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun InstancePropsSection(
    state: InstancePropsUiState,
    running: Boolean,
    onSetProp: (key: String, value: String) -> Unit,
    onApplyPreset: (props: Map<String, String>) -> Unit,
    onRemoveProp: (key: String) -> Unit,
    modifier: Modifier = Modifier,
) {
    var expanded by remember { mutableStateOf(false) }
    var draftKey by remember { mutableStateOf("") }
    var draftValue by remember { mutableStateOf("") }
    var draftTouched by remember { mutableStateOf(false) }

    val draftValidation = remember(draftKey, draftValue) {
        InstancePropValidator.validate(draftKey, draftValue)
    }
    val timezones = remember { InstancePropPresets.timezones() }

    Column(modifier = modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text("Properties", style = MaterialTheme.typography.titleSmall)
                val summary = buildString {
                    append("${state.userProps.size} user")
                    if (state.profileProps.isNotEmpty()) {
                        append(" · ${state.profileProps.size} ROM")
                        if (!state.profileName.isNullOrBlank()) {
                            append(" (${state.profileName})")
                        }
                    }
                }
                Text(
                    summary,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            TextButton(onClick = { expanded = !expanded }) {
                Text(if (expanded) "Hide" else "Edit")
                Spacer(Modifier.width(4.dp))
                Icon(
                    if (expanded) Icons.Filled.ExpandLess else Icons.Filled.ExpandMore,
                    contentDescription = null,
                    modifier = Modifier.size(18.dp),
                )
            }
        }

        if (!expanded) {
            Text(
                if (running) {
                    "Instance is running — property changes apply on the next boot."
                } else {
                    "Per-instance system properties apply on the next boot."
                },
                style = MaterialTheme.typography.bodySmall,
                color = if (running) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant,
            )
            return
        }

        Spacer(Modifier.height(8.dp))

        if (running) {
            Surface(
                color = MaterialTheme.colorScheme.errorContainer,
                shape = MaterialTheme.shapes.small,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Row(
                    modifier = Modifier.padding(10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Icon(
                        Icons.Filled.Warning,
                        contentDescription = null,
                        tint = MaterialTheme.colorScheme.onErrorContainer,
                        modifier = Modifier.size(18.dp),
                    )
                    Text(
                        "Instance is running. Property changes will take effect on the next boot.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onErrorContainer,
                    )
                }
            }
            Spacer(Modifier.height(8.dp))
        }

        state.error?.let { err ->
            Text(
                err,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
            )
            Spacer(Modifier.height(6.dp))
        }

        Card(
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)),
            modifier = Modifier.fillMaxWidth(),
        ) {
            Column(
                modifier = Modifier.padding(12.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text("Presets", style = MaterialTheme.typography.labelLarge)

                Text("Host defaults", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text(
                    InstancePropPresets.HOST_DEFAULTS_NOTE,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    InstancePropPresets.hostDefaults().forEach { preset ->
                        AssistChip(
                            onClick = { onApplyPreset(preset.props) },
                            label = { Text(preset.label) },
                        )
                    }
                }

                Text("Device identity", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    InstancePropPresets.deviceIdentities.forEach { preset ->
                        AssistChip(
                            onClick = { onApplyPreset(preset.props) },
                            label = { Text(preset.label) },
                        )
                    }
                }

                Text("Locale", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    InstancePropPresets.locales.forEach { preset ->
                        AssistChip(
                            onClick = { onApplyPreset(preset.props) },
                            label = { Text(preset.label) },
                        )
                    }
                }

                Text("Timezone", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    timezones.forEach { preset ->
                        AssistChip(
                            onClick = { onApplyPreset(preset.props) },
                            label = { Text(preset.label) },
                        )
                    }
                }

                Text("Screen DPI", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    InstancePropPresets.screenDpis.forEach { preset ->
                        AssistChip(
                            onClick = { onApplyPreset(preset.props) },
                            label = { Text(preset.label) },
                        )
                    }
                }
            }
        }

        Spacer(Modifier.height(10.dp))

        Text("Add or override property", style = MaterialTheme.typography.labelLarge)
        Text(
            "Allowed prefixes: ro.*, persist.*, dalvik.vm.* (vine.*, gsm.*, persist.vine.* are reserved).",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        Spacer(Modifier.height(6.dp))

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            OutlinedTextField(
                value = draftKey,
                onValueChange = {
                    draftKey = it
                    draftTouched = true
                },
                label = { Text("Key") },
                placeholder = { Text("ro.product.model") },
                singleLine = true,
                isError = draftTouched && !draftValidation.isValid,
                modifier = Modifier.weight(1f),
            )
            OutlinedTextField(
                value = draftValue,
                onValueChange = {
                    draftValue = it
                    draftTouched = true
                },
                label = { Text("Value") },
                singleLine = true,
                isError = draftTouched && draftValidation.error != null && draftKey.isNotEmpty() && InstancePropValidator.validateKey(draftKey).isValid,
                modifier = Modifier.weight(1f),
            )
        }

        if (draftTouched && draftValidation.error != null) {
            Text(
                draftValidation.error,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
                modifier = Modifier.padding(top = 4.dp),
            )
        } else if (draftValidation.warning != null) {
            Row(
                modifier = Modifier.padding(top = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                Icon(
                    Icons.Filled.Warning,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.tertiary,
                    modifier = Modifier.size(16.dp),
                )
                Text(
                    draftValidation.warning,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.tertiary,
                )
            }
        }

        Spacer(Modifier.height(6.dp))
        Button(
            onClick = {
                draftTouched = true
                if (draftValidation.isValid) {
                    onSetProp(draftKey, draftValue)
                    draftKey = ""
                    draftValue = ""
                    draftTouched = false
                }
            },
            enabled = draftKey.isNotEmpty() && draftValidation.isValid,
        ) {
            Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(18.dp))
            Spacer(Modifier.width(6.dp))
            Text("Save property")
        }

        val allKeys = (state.userProps.keys + state.profileProps.keys).toList()
        if (allKeys.isNotEmpty()) {
            Spacer(Modifier.height(12.dp))
            HorizontalDivider()
            Spacer(Modifier.height(6.dp))
            allKeys.forEach { key ->
                val userValue = state.userProps[key]
                val profileValue = state.profileProps[key]
                val isUser = userValue != null
                val overridesProfile = isUser && profileValue != null
                val warning = if (isUser) InstancePropValidator.warningFor(key) else null

                PropertyRow(
                    key = key,
                    value = userValue ?: profileValue.orEmpty(),
                    badge = when {
                        overridesProfile -> "User (overrides ROM)"
                        isUser -> "User"
                        else -> "ROM profile"
                    },
                    isUser = isUser,
                    warning = warning,
                    onEdit = {
                        draftKey = key
                        draftValue = userValue ?: profileValue.orEmpty()
                        draftTouched = true
                    },
                    onDelete = if (isUser) ({ onRemoveProp(key) }) else null,
                )
            }
        }
    }
}

@Composable
private fun PropertyRow(
    key: String,
    value: String,
    badge: String,
    isUser: Boolean,
    warning: String?,
    onEdit: () -> Unit,
    onDelete: (() -> Unit)?,
) {
    Column(modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    "$key=$value",
                    fontFamily = FontFamily.Monospace,
                    style = MaterialTheme.typography.bodySmall,
                    fontWeight = if (isUser) FontWeight.Medium else FontWeight.Normal,
                )
                Text(
                    badge,
                    style = MaterialTheme.typography.labelSmall,
                    color = if (isUser) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            TextButton(onClick = onEdit) {
                Text(if (isUser) "Edit" else "Override")
            }
            if (onDelete != null) {
                IconButton(onClick = onDelete) {
                    Icon(
                        Icons.Filled.Delete,
                        contentDescription = "Remove $key",
                        modifier = Modifier.size(18.dp),
                    )
                }
            }
        }
        if (warning != null) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Icon(
                    Icons.Filled.Warning,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.tertiary,
                    modifier = Modifier.size(14.dp),
                )
                Text(
                    warning,
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.tertiary,
                )
            }
        }
    }
}
