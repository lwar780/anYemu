package com.hexadecinull.vineos.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.DeleteForever
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Shield
import androidx.compose.material.icons.filled.Warning
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.hilt.lifecycle.viewmodel.compose.hiltViewModel
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.hexadecinull.vineos.data.monitor.ProcessInfo
import com.hexadecinull.vineos.data.monitor.ProcessRole
import com.hexadecinull.vineos.ui.theme.VineStatusBooting
import com.hexadecinull.vineos.ui.theme.VineStatusError
import com.hexadecinull.vineos.ui.theme.VineStatusPaused
import com.hexadecinull.vineos.ui.theme.VineStatusRunning
import com.hexadecinull.vineos.ui.viewmodel.MonitorViewModel
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

private enum class ProcessFilter(val label: String) {
    ALL("All"),
    ORPHANS("Orphans"),
    HELPERS("Helpers"),
    GUESTS("Guests"),
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MonitorScreen(
    modifier: Modifier = Modifier,
    viewModel: MonitorViewModel = hiltViewModel(),
) {
    val snapshot by viewModel.snapshot.collectAsStateWithLifecycle()
    val autoRefresh by viewModel.autoRefresh.collectAsStateWithLifecycle()
    val isLoading by viewModel.isLoading.collectAsStateWithLifecycle()

    val snackbarHostState = remember { SnackbarHostState() }
    val lifecycleOwner = LocalLifecycleOwner.current

    var selectedFilter by remember { mutableStateOf(ProcessFilter.ALL) }
    var processPendingKill by remember { mutableStateOf<ProcessInfo?>(null) }
    var showKillOrphansDialog by remember { mutableStateOf(false) }
    var showKillAllDialog by remember { mutableStateOf(false) }

    DisposableEffect(lifecycleOwner) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_RESUME) {
                viewModel.refresh()
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose { lifecycleOwner.lifecycle.removeObserver(observer) }
    }

    LaunchedEffect(viewModel) {
        viewModel.events.collect { message ->
            snackbarHostState.showSnackbar(
                message = message.text,
                duration = if (message.isError) SnackbarDuration.Long else SnackbarDuration.Short,
            )
        }
    }

    val processes = snapshot.processes
    val orphans = remember(processes) { processes.filter { it.isOrphan } }
    val helperCount = remember(processes) { processes.count { it.role == ProcessRole.HELPER } }
    val guestCount = remember(processes) { processes.count { it.role == ProcessRole.GUEST } }
    val totalRssKb = snapshot.totalRssKb
    val nonProtectedCount = snapshot.nonProtectedCount


    val visibleProcesses = remember(processes, selectedFilter) {
        val filtered = when (selectedFilter) {
            ProcessFilter.ALL -> processes
            ProcessFilter.ORPHANS -> processes.filter { it.isOrphan }
            ProcessFilter.HELPERS -> processes.filter { it.role == ProcessRole.HELPER }
            ProcessFilter.GUESTS -> processes.filter { it.role == ProcessRole.GUEST }
        }
        filtered.sortedWith(compareByDescending<ProcessInfo> { it.isOrphan })
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Monitor") },
                actions = {
                    if (isLoading) {
                        CircularProgressIndicator(
                            modifier = Modifier
                                .padding(end = 12.dp)
                                .size(20.dp),
                            strokeWidth = 2.dp,
                        )
                    } else {
                        IconButton(onClick = viewModel::refresh) {
                            Icon(Icons.Filled.Refresh, contentDescription = "Refresh processes")
                        }
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.background,
                ),
            )
        },
        snackbarHost = { SnackbarHost(snackbarHostState) },
        modifier = modifier,
    ) { innerPadding ->
        LazyColumn(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding),
            contentPadding = PaddingValues(horizontal = 16.dp, vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            item(key = "summary") {
                SummarySection(
                    totalProcesses = processes.size,
                    orphanCount = orphans.size,
                    helperCount = helperCount,
                    guestCount = guestCount,
                    totalRssKb = totalRssKb,
                    appPid = snapshot.ownPid,
                    appUid = snapshot.ownUid,
                    capturedAtMs = snapshot.timestampMs,
                )
            }

            item(key = "controls") {
                RefreshControlsCard(
                    autoRefresh = autoRefresh,
                    isLoading = isLoading,
                    onAutoRefreshChange = viewModel::setAutoRefresh,
                    onRefreshClick = viewModel::refresh,
                )
            }

            item(key = "orphans") {
                OrphanAlertSection(
                    orphans = orphans,
                    onKillAllOrphansClick = { showKillOrphansDialog = true },
                )
            }

            item(key = "absolute_control") {
                AbsoluteControlSection(
                    orphanCount = orphans.size,
                    nonProtectedCount = nonProtectedCount,
                    onKillOrphansClick = { showKillOrphansDialog = true },
                    onKillAllClick = { showKillAllDialog = true },
                )
            }

            item(key = "filters") {
                FilterChipsRow(
                    selected = selectedFilter,
                    counts = mapOf(
                        ProcessFilter.ALL to processes.size,
                        ProcessFilter.ORPHANS to orphans.size,
                        ProcessFilter.HELPERS to helperCount,
                        ProcessFilter.GUESTS to guestCount,
                    ),
                    onSelect = { selectedFilter = it },
                )
            }

            if (isLoading && processes.isEmpty()) {
                item(key = "loading") {
                    Card(modifier = Modifier.fillMaxWidth()) {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(24.dp),
                            horizontalArrangement = Arrangement.Center,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            CircularProgressIndicator(modifier = Modifier.size(20.dp), strokeWidth = 2.dp)
                            Spacer(modifier = Modifier.width(12.dp))
                            Text("Scanning processes...", style = MaterialTheme.typography.bodyMedium)
                        }
                    }
                }
            } else if (visibleProcesses.isEmpty()) {
                item(key = "empty") {
                    Card(modifier = Modifier.fillMaxWidth()) {
                        Column(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(24.dp),
                            horizontalAlignment = Alignment.CenterHorizontally,
                        ) {
                            Text(
                                text = if (processes.isEmpty()) {
                                    "No processes captured yet"
                                } else {
                                    "No processes match ${selectedFilter.label}"
                                },
                                style = MaterialTheme.typography.titleSmall,
                            )
                            Spacer(modifier = Modifier.height(4.dp))
                            Text(
                                text = "Pull a fresh snapshot with Refresh.",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }
                }
            } else {
                items(items = visibleProcesses, key = { it.pid }) { process ->
                    val isProtected = process.isProtected ||
                        process.pid == snapshot.ownPid ||
                        process.role == ProcessRole.APP
                    ProcessRowCard(
                        process = process,
                        isProtected = isProtected,
                        onKillClick = { processPendingKill = process },
                    )
                }
            }

            item(key = "bottom_spacer") {
                Spacer(modifier = Modifier.height(12.dp))
            }
        }
    }

    processPendingKill?.let { target ->
        AlertDialog(
            onDismissRequest = { processPendingKill = null },
            icon = {
                Icon(
                    Icons.Filled.Warning,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.error,
                )
            },
            title = { Text("Kill process?") },
            text = {
                Text(
                    "Terminate ${target.name} (PID ${target.pid}, ${target.role.name})? " +
                        "Any unsaved state inside this process will be lost.",
                )
            },
            confirmButton = {
                Button(
                    onClick = {
                        viewModel.killProcess(target.pid)
                        processPendingKill = null
                    },
                    colors = ButtonDefaults.buttonColors(
                        containerColor = MaterialTheme.colorScheme.error,
                        contentColor = MaterialTheme.colorScheme.onError,
                    ),
                ) {
                    Text("Kill")
                }
            },
            dismissButton = {
                TextButton(onClick = { processPendingKill = null }) {
                    Text("Cancel")
                }
            },
        )
    }

    if (showKillOrphansDialog) {
        AlertDialog(
            onDismissRequest = { showKillOrphansDialog = false },
            icon = {
                Icon(
                    Icons.Filled.Warning,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.error,
                )
            },
            title = { Text("Kill all orphans?") },
            text = {
                val preview = orphans.take(6).joinToString("\n") { "• ${it.name} (PID ${it.pid})" }
                val more = if (orphans.size > 6) "\n…and ${orphans.size - 6} more" else ""
                Text(
                    "This will terminate ${orphans.size} orphaned process(es):\n$preview$more",
                )
            },
            confirmButton = {
                Button(
                    onClick = {
                        viewModel.killOrphans()
                        showKillOrphansDialog = false
                    },
                    colors = ButtonDefaults.buttonColors(
                        containerColor = MaterialTheme.colorScheme.error,
                        contentColor = MaterialTheme.colorScheme.onError,
                    ),
                ) {
                    Text("Kill orphans")
                }
            },
            dismissButton = {
                TextButton(onClick = { showKillOrphansDialog = false }) {
                    Text("Cancel")
                }
            },
        )
    }

    if (showKillAllDialog) {
        AlertDialog(
            onDismissRequest = { showKillAllDialog = false },
            icon = {
                Icon(
                    Icons.Filled.DeleteForever,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.error,
                )
            },
            title = { Text("Kill all processes except the app?") },
            text = {
                Text(
                    "This will forcefully terminate all $nonProtectedCount non-protected helper, " +
                        "guest, and background processes owned by Wayondroid. " +
                        "Running VMs may lose unsaved data. The app process itself " +
                        "(PID ${snapshot.ownPid}) will remain protected.",
                )
            },
            confirmButton = {
                Button(
                    onClick = {
                        viewModel.killAllNonProtected()
                        showKillAllDialog = false
                    },
                    colors = ButtonDefaults.buttonColors(
                        containerColor = MaterialTheme.colorScheme.error,
                        contentColor = MaterialTheme.colorScheme.onError,
                    ),
                ) {
                    Text("Kill all")
                }
            },
            dismissButton = {
                TextButton(onClick = { showKillAllDialog = false }) {
                    Text("Cancel")
                }
            },
        )
    }
}

@Composable
private fun SummarySection(
    totalProcesses: Int,
    orphanCount: Int,
    helperCount: Int,
    guestCount: Int,
    totalRssKb: Long,
    appPid: Int,
    appUid: Int,
    capturedAtMs: Long,
) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            SummaryCard(
                label = "Total",
                value = totalProcesses.toString(),
                modifier = Modifier.weight(1f),
            )
            SummaryCard(
                label = "Orphans",
                value = orphanCount.toString(),
                highlighted = orphanCount > 0,
                modifier = Modifier.weight(1f),
            )
            SummaryCard(
                label = "Helpers / Guests",
                value = "$helperCount / $guestCount",
                modifier = Modifier.weight(1.2f),
            )
        }
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            SummaryCard(
                label = "Total RSS",
                value = formatRss(totalRssKb),
                modifier = Modifier.weight(1f),
            )
            SummaryCard(
                label = "App PID / UID",
                value = if (appPid > 0) "$appPid / $appUid" else "—",
                modifier = Modifier.weight(1.1f),
            )
            SummaryCard(
                label = "Captured",
                value = formatCapturedTime(capturedAtMs),
                modifier = Modifier.weight(0.9f),
            )
        }
    }
}

@Composable
private fun SummaryCard(
    label: String,
    value: String,
    modifier: Modifier = Modifier,
    highlighted: Boolean = false,
) {
    val containerColor = if (highlighted) {
        MaterialTheme.colorScheme.errorContainer
    } else {
        MaterialTheme.colorScheme.surfaceContainerLow
    }
    val contentColor = if (highlighted) {
        MaterialTheme.colorScheme.onErrorContainer
    } else {
        MaterialTheme.colorScheme.onSurface
    }
    Card(
        modifier = modifier,
        colors = CardDefaults.cardColors(containerColor = containerColor),
    ) {
        Column(modifier = Modifier.padding(horizontal = 12.dp, vertical = 10.dp)) {
            Text(
                text = label,
                style = MaterialTheme.typography.labelSmall,
                color = if (highlighted) contentColor else MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Spacer(modifier = Modifier.height(2.dp))
            Text(
                text = value,
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.SemiBold,
                color = contentColor,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

@Composable
private fun RefreshControlsCard(
    autoRefresh: Boolean,
    isLoading: Boolean,
    onAutoRefreshChange: (Boolean) -> Unit,
    onRefreshClick: () -> Unit,
) {
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow),
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 14.dp, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier.weight(1f),
            ) {
                Switch(
                    checked = autoRefresh,
                    onCheckedChange = onAutoRefreshChange,
                )
                Spacer(modifier = Modifier.width(12.dp))
                Column {
                    Text("Auto-refresh", style = MaterialTheme.typography.bodyMedium)
                    Text(
                        text = if (autoRefresh) "Polling every 1.75s" else "Paused",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
            OutlinedButton(
                onClick = onRefreshClick,
                enabled = !isLoading,
            ) {
                Icon(Icons.Filled.Refresh, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(modifier = Modifier.width(6.dp))
                Text("Refresh")
            }
        }
    }
}

@Composable
private fun OrphanAlertSection(
    orphans: List<ProcessInfo>,
    onKillAllOrphansClick: () -> Unit,
) {
    if (orphans.isEmpty()) {
        Card(
            modifier = Modifier.fillMaxWidth(),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow),
        ) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(14.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Icon(
                    Icons.Filled.CheckCircle,
                    contentDescription = null,
                    tint = VineStatusRunning,
                )
                Spacer(modifier = Modifier.width(10.dp))
                Text(
                    text = "No orphaned processes",
                    style = MaterialTheme.typography.titleSmall,
                )
            }
        }
    } else {
        Card(
            modifier = Modifier.fillMaxWidth(),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.errorContainer),
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(14.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(
                        Icons.Filled.Warning,
                        contentDescription = null,
                        tint = MaterialTheme.colorScheme.error,
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        text = "${orphans.size} orphaned process(es) detected",
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.SemiBold,
                        color = MaterialTheme.colorScheme.onErrorContainer,
                    )
                }
                Text(
                    text = orphans.take(5).joinToString(", ") { "${it.name} (${it.pid})" } +
                        if (orphans.size > 5) " +${orphans.size - 5} more" else "",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onErrorContainer,
                )
                Button(
                    onClick = onKillAllOrphansClick,
                    colors = ButtonDefaults.buttonColors(
                        containerColor = MaterialTheme.colorScheme.error,
                        contentColor = MaterialTheme.colorScheme.onError,
                    ),
                ) {
                    Text("Kill all orphans")
                }
            }
        }
    }
}

@Composable
private fun AbsoluteControlSection(
    orphanCount: Int,
    nonProtectedCount: Int,
    onKillOrphansClick: () -> Unit,
    onKillAllClick: () -> Unit,
) {
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text(
                text = "Absolute Control",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold,
            )
            Text(
                text = "Stop helpers or terminate every non-protected process. The Wayondroid app process is always shielded and never killed.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                OutlinedButton(
                    onClick = onKillOrphansClick,
                    enabled = orphanCount > 0,
                    modifier = Modifier.weight(1f),
                ) {
                    Text("Kill orphans ($orphanCount)", maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
                Button(
                    onClick = onKillAllClick,
                    enabled = nonProtectedCount > 0,
                    colors = ButtonDefaults.buttonColors(
                        containerColor = MaterialTheme.colorScheme.error,
                        contentColor = MaterialTheme.colorScheme.onError,
                    ),
                    modifier = Modifier.weight(1f),
                ) {
                    Icon(
                        Icons.Filled.DeleteForever,
                        contentDescription = null,
                        modifier = Modifier.size(18.dp),
                    )
                    Spacer(modifier = Modifier.width(6.dp))
                    Text("Kill all except app", maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
        }
    }
}

@Composable
private fun FilterChipsRow(
    selected: ProcessFilter,
    counts: Map<ProcessFilter, Int>,
    onSelect: (ProcessFilter) -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .horizontalScroll(rememberScrollState()),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        ProcessFilter.entries.forEach { filter ->
            FilterChip(
                selected = selected == filter,
                onClick = { onSelect(filter) },
                label = { Text("${filter.label} (${counts[filter] ?: 0})") },
            )
        }
    }
}

@Composable
private fun ProcessRowCard(
    process: ProcessInfo,
    isProtected: Boolean,
    onKillClick: () -> Unit,
) {
    val indentDp = (process.depth.coerceIn(0, 6) * 14).dp
    val containerColor = if (process.isOrphan) {
        MaterialTheme.colorScheme.errorContainer.copy(alpha = 0.45f)
    } else {
        MaterialTheme.colorScheme.surfaceContainerLow
    }

    Row(modifier = Modifier.fillMaxWidth()) {
        if (indentDp > 0.dp) {
            Spacer(modifier = Modifier.width(indentDp - 6.dp))
            Box(
                modifier = Modifier
                    .width(2.dp)
                    .height(56.dp)
                    .align(Alignment.CenterVertically)
                    .background(
                        color = MaterialTheme.colorScheme.outlineVariant,
                        shape = RoundedCornerShape(1.dp),
                    ),
            )
            Spacer(modifier = Modifier.width(4.dp))
        }
        Card(
            modifier = Modifier.weight(1f),
            colors = CardDefaults.cardColors(containerColor = containerColor),
        ) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 12.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Column(
                    modifier = Modifier.weight(1f),
                    verticalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                    ) {
                        Text(
                            text = process.name.ifBlank { "pid-${process.pid}" },
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.Medium,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                            modifier = Modifier.weight(1f, fill = false),
                        )
                        RoleBadge(role = process.role)
                    }
                    if (process.isOrphan) {
                        Surface(
                            color = MaterialTheme.colorScheme.error,
                            shape = RoundedCornerShape(4.dp),
                        ) {
                            Text(
                                text = "ORPHAN · parent dead/detached",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onError,
                                modifier = Modifier.padding(horizontal = 6.dp, vertical = 2.dp),
                            )
                        }
                    }
                    Text(
                        text = "PID ${process.pid} · PPID ${process.ppid} · ${process.state} · " +
                            "${formatRss(process.rssKb)} · ${process.threadCount} thr",
                        style = MaterialTheme.typography.bodySmall,
                        fontFamily = FontFamily.Monospace,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    if (process.cmdline.isNotBlank()) {
                        Text(
                            text = process.cmdline,
                            style = MaterialTheme.typography.labelSmall,
                            fontFamily = FontFamily.Monospace,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                }
                Spacer(modifier = Modifier.width(8.dp))
                if (isProtected) {
                    Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        Icon(
                            imageVector = Icons.Filled.Shield,
                            contentDescription = "Protected process",
                            tint = VineStatusRunning,
                            modifier = Modifier.size(20.dp),
                        )
                        Text(
                            text = "Protected",
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                } else {
                    IconButton(onClick = onKillClick) {
                        Icon(
                            imageVector = Icons.Filled.Close,
                            contentDescription = "Kill PID ${process.pid}",
                            tint = MaterialTheme.colorScheme.error,
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun RoleBadge(role: ProcessRole) {
    val color: Color = when (role) {
        ProcessRole.APP -> VineStatusRunning
        ProcessRole.HELPER -> VineStatusPaused
        ProcessRole.GUEST -> VineStatusBooting
        ProcessRole.OTHER -> VineStatusError.copy(alpha = 0.7f)
    }
    Surface(
        color = color.copy(alpha = 0.16f),
        shape = RoundedCornerShape(4.dp),
    ) {
        Text(
            text = role.name,
            style = MaterialTheme.typography.labelSmall,
            color = color,
            fontWeight = FontWeight.SemiBold,
            modifier = Modifier.padding(horizontal = 6.dp, vertical = 2.dp),
        )
    }
}

private fun formatRss(rssKb: Long): String {
    return when {
        rssKb >= 1024L * 1024L -> String.format(Locale.US, "%.2f GB", rssKb / (1024.0 * 1024.0))
        rssKb >= 1024L -> String.format(Locale.US, "%.1f MB", rssKb / 1024.0)
        else -> "$rssKb KB"
    }
}

private fun formatCapturedTime(capturedAtMs: Long): String {
    if (capturedAtMs <= 0L) return "—"
    return SimpleDateFormat("HH:mm:ss", Locale.getDefault()).format(Date(capturedAtMs))
}
