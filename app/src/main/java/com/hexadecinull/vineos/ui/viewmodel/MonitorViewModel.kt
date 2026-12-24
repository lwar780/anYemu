package com.hexadecinull.vineos.ui.viewmodel

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.hexadecinull.vineos.data.monitor.KillResult
import com.hexadecinull.vineos.data.monitor.ProcessMonitor
import com.hexadecinull.vineos.data.monitor.ProcessSnapshot
import dagger.hilt.android.lifecycle.HiltViewModel
import javax.inject.Inject
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

data class MonitorMessage(val text: String, val isError: Boolean = false)

@HiltViewModel
class MonitorViewModel @Inject constructor(private val monitor: ProcessMonitor) : ViewModel() {

    private val _snapshot = MutableStateFlow(
        ProcessSnapshot(ownPid = 0, ownUid = 0, processes = emptyList(), timestampMs = 0L),
    )
    val snapshot: StateFlow<ProcessSnapshot> = _snapshot.asStateFlow()

    private val _autoRefresh = MutableStateFlow(true)
    val autoRefresh: StateFlow<Boolean> = _autoRefresh.asStateFlow()

    private val _isLoading = MutableStateFlow(true)
    val isLoading: StateFlow<Boolean> = _isLoading.asStateFlow()

    private val _events = MutableSharedFlow<MonitorMessage>(extraBufferCapacity = 4)
    val events: SharedFlow<MonitorMessage> = _events.asSharedFlow()

    private val refreshMutex = Mutex()

    init {
        viewModelScope.launch {
            autoRefresh.collectLatest { enabled ->
                if (enabled) {
                    while (isActive) {
                        refreshInternal(showLoading = _snapshot.value.timestampMs == 0L)
                        delay(POLL_INTERVAL_MS)
                    }
                }
            }
        }
    }

    fun setAutoRefresh(enabled: Boolean) {
        _autoRefresh.value = enabled
    }

    fun refresh() {
        viewModelScope.launch {
            refreshInternal(showLoading = true)
        }
    }

    private suspend fun refreshInternal(showLoading: Boolean) {
        refreshMutex.withLock {
            if (showLoading) {
                _isLoading.value = true
            }
            try {
                val latest = withContext(Dispatchers.IO) { monitor.snapshot() }
                _snapshot.value = latest
            } catch (e: Exception) {
                _events.tryEmit(
                    MonitorMessage(
                        text = e.message ?: "Failed to read process snapshot",
                        isError = true,
                    ),
                )
            } finally {
                _isLoading.value = false
            }
        }
    }

    fun killProcess(pid: Int) {
        if (pid == _snapshot.value.ownPid && pid > 0) {
            _events.tryEmit(MonitorMessage("Refused to kill protected app process (PID $pid)", isError = true))
            return
        }
        viewModelScope.launch {
            try {
                val killed = withContext(Dispatchers.IO) { monitor.killProcess(pid) }
                if (killed) {
                    _events.tryEmit(MonitorMessage("Killed PID $pid"))
                } else {
                    _events.tryEmit(MonitorMessage("Failed to kill PID $pid", isError = true))
                }
            } catch (e: Exception) {
                _events.tryEmit(MonitorMessage(e.message ?: "Failed to kill PID $pid", isError = true))
            }
            refreshInternal(showLoading = false)
        }
    }

    fun killOrphans() {
        viewModelScope.launch {
            try {
                val result = withContext(Dispatchers.IO) { monitor.killOrphans() }
                _events.tryEmit(formatKillResult("orphans", result))
            } catch (e: Exception) {
                _events.tryEmit(MonitorMessage(e.message ?: "Failed to kill orphaned processes", isError = true))
            }
            refreshInternal(showLoading = false)
        }
    }

    fun killAllNonProtected() {
        viewModelScope.launch {
            try {
                val result = withContext(Dispatchers.IO) { monitor.killAllNonProtected() }
                _events.tryEmit(formatKillResult("non-protected processes", result))
            } catch (e: Exception) {
                _events.tryEmit(MonitorMessage(e.message ?: "Failed to kill non-protected processes", isError = true))
            }
            refreshInternal(showLoading = false)
        }
    }

    private fun formatKillResult(target: String, result: KillResult): MonitorMessage {
        val killedCount = result.killed.size
        val failedCount = result.failed.size
        val attempted = killedCount + failedCount
        return when {
            attempted == 0 -> MonitorMessage("No $target to kill")
            failedCount == 0 -> MonitorMessage("Killed $killedCount $target")
            else -> MonitorMessage(
                text = "Killed $killedCount, failed $failedCount for $target (${result.failed.joinToString()})",
                isError = true,
            )
        }
    }

    companion object {
        const val POLL_INTERVAL_MS = 1750L
    }
}
