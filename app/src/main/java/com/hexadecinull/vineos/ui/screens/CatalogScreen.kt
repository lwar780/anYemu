package com.hexadecinull.vineos.ui.screens

import android.os.Build
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.outlined.FileOpen
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.hexadecinull.vineos.ui.viewmodel.CatalogRunState

private data class UiCatalogEntry(
    val name: String,
    val android: String,
    val note: String,
    val ready: Boolean,
)

private val uiCatalog = listOf(
    UiCatalogEntry(
        name = "LineageOS 20",
        android = "Android 13 · Official Waydroid arm64",
        note = "Clean near-AOSP UI with the most mature rootless hardware support. One tap downloads and packs the official image.",
        ready = true,
    ),
    UiCatalogEntry(
        name = "crDroid 9.38 (microG GSI)",
        android = "Android 13 · Needs Waydroid-patched build",
        note = "Raw crDroid GSI was tested on Xiaomi 15 and guest init segfaulted; an adapted crDroid .vrom built with Waydroid patches is required.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "ColorOS 17 (OPPO)",
        android = "Android 16 · Needs adapted .vrom",
        note = "Official image is not container-ready. Import a skin-ROM .vrom packaged from a Waydroid/Lineage base.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "One UI 8 (Samsung)",
        android = "Android 16 · Needs adapted .vrom",
        note = "Official image is tied to Samsung vendor services; use an adapted .vrom if one is available.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "HyperOS 3 (Xiaomi)",
        android = "Android 16 · Needs adapted .vrom",
        note = "Official image needs Xiaomi vendor HALs; run an adapted .vrom instead of a stock package.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "OxygenOS 11 (OnePlus)",
        android = "Android 11 · Needs adapted .vrom",
        note = "Official OxygenOS 11 is device-bound (dynamic partitions + OnePlus vendor HALs). Use an adapted .vrom box built from a device dump.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "OriginOS 6 (vivo)",
        android = "Android 16 · Needs adapted .vrom",
        note = "Stock image is not container-ready. Import an adapted .vrom.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "Pixel · Material 3",
        android = "AOSP / GSI · Build your own .vrom",
        note = "Closest to pure AOSP UX. Package an AOSP/GSI image as a .vrom, then import it here.",
        ready = false,
    ),
    UiCatalogEntry(
        name = "Nothing OS",
        android = "Android 15 · Needs adapted .vrom",
        note = "Monochrome launcher experience; requires a ported container-ready .vrom.",
        ready = false,
    ),
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun CatalogScreen(
    runState: CatalogRunState,
    onQuickRun: () -> Unit,
    onOpenRoms: () -> Unit,
    onClearError: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val hostIsArm64 = remember { Build.SUPPORTED_ABIS.any { it == "arm64-v8a" } }
    val snackbarHostState = remember { SnackbarHostState() }
    LaunchedEffect(runState) {
        if (runState is CatalogRunState.Error) {
            snackbarHostState.showSnackbar(runState.message)
            onClearError()
        }
    }
    val running = runState is CatalogRunState.Running

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Try UI") },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.background,
                ),
            )
        },
        snackbarHost = { SnackbarHost(snackbarHostState) },
        modifier = modifier,
    ) { innerPadding ->
        LazyColumn(
            modifier = Modifier.fillMaxSize().padding(innerPadding),
            contentPadding = PaddingValues(horizontal = 16.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            item {
                Text(
                    text = "Try another Android UI — without rebooting or touching HyperOS.",
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.SemiBold,
                )
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "A real ROM runs inside this app in its own sandbox. Everything stays uninstallable and reversible.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }

            item {
                Card(
                    modifier = Modifier.fillMaxWidth(),
                    colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer),
                ) {
                    Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        Text(
                            text = "Quick run · LineageOS 20",
                            style = MaterialTheme.typography.titleMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = MaterialTheme.colorScheme.onPrimaryContainer,
                        )
                        Text(
                            text = "Downloads the official Waydroid arm64 system + vendor images, verifies them, and installs a ready .vrom.",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onPrimaryContainer,
                        )
                        if (!hostIsArm64) {
                            Text(
                                text = "This device is not arm64; the quick-run image cannot boot here.",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.error,
                            )
                        }
                        when (runState) {
                            is CatalogRunState.Running -> {
                                Text(runState.message, style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onPrimaryContainer)
                                val fraction = runState.fraction
                                if (fraction != null) {
                                    LinearProgressIndicator(
                                        progress = { fraction.coerceIn(0f, 1f) },
                                        modifier = Modifier.fillMaxWidth(),
                                    )
                                } else {
                                    CircularProgressIndicator(
                                        modifier = Modifier.width(22.dp).height(22.dp),
                                        strokeWidth = 2.dp,
                                    )
                                }
                            }
                            is CatalogRunState.Success -> {
                                Text(
                                    runState.message,
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onPrimaryContainer,
                                )
                            }
                            else -> {}
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                            Button(
                                onClick = onQuickRun,
                                enabled = hostIsArm64 && !running,
                            ) {
                                Icon(Icons.Filled.Download, contentDescription = null)
                                Spacer(Modifier.width(6.dp))
                                Text(if (runState is CatalogRunState.Success) "Install again" else "Download & Install")
                            }
                            FilledTonalButton(onClick = onOpenRoms) {
                                Text("Open ROMs")
                            }
                        }
                    }
                }
            }

            item {
                Text(
                    text = "Popular UIs to try",
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.SemiBold,
                )
            }

            items(uiCatalog.filter { !it.ready }, key = { it.name }) { entry ->
                Card(modifier = Modifier.fillMaxWidth()) {
                    Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Column(Modifier.weight(1f)) {
                                Text(entry.name, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.SemiBold)
                                Text(
                                    entry.android,
                                    style = MaterialTheme.typography.labelSmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                            }
                        }
                        Text(
                            entry.note,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                        FilledTonalButton(onClick = onOpenRoms) {
                            Icon(Icons.Outlined.FileOpen, contentDescription = null)
                            Spacer(Modifier.width(6.dp))
                            Text("Import .vrom")
                        }
                    }
                }
            }

            item {
                Text(
                    text = "How to run any UI: obtain a container-ready .vrom (an Android image packaged in the Wayondroid format), then open ROMs → import → create an instance. Stock OEM images need an adapted .vrom; no unofficial ROMs are bundled.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.padding(bottom = 12.dp),
                )
            }
        }
    }
}
