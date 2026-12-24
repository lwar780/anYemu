package com.hexadecinull.vineos.ui.viewmodel

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.hexadecinull.vineos.data.models.GuestResolution
import com.hexadecinull.vineos.data.models.ROMImage
import com.hexadecinull.vineos.data.models.VMInstance
import com.hexadecinull.vineos.data.models.VMStatus
import com.hexadecinull.vineos.data.repository.AppPreferences
import com.hexadecinull.vineos.data.repository.InstanceRepository
import com.hexadecinull.vineos.domain.InstancePropValidator
import com.hexadecinull.vineos.domain.InstancePropsStore
import com.hexadecinull.vineos.data.repository.ROMRepository
import com.hexadecinull.vineos.domain.InstanceProvisioner
import com.hexadecinull.vineos.domain.RawImageOrigin
import com.hexadecinull.vineos.domain.RawRomStore
import com.hexadecinull.vineos.domain.VineVMManager
import com.hexadecinull.vineos.helper.SnapshotInfo
import com.hexadecinull.vineos.ui.screens.InstancePropsUiState
import dagger.hilt.android.lifecycle.HiltViewModel
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import javax.inject.Inject
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
data class InstanceDetailUiState(val instance: VMInstance? = null, val diagnostics: String = "")

data class SnapshotsUiState(val items: List<SnapshotInfo> = emptyList(), val busy: String? = null, val message: String? = null)

data class SystemImageUiState(val origin: RawImageOrigin? = null, val busy: Boolean = false, val message: String? = null)

@HiltViewModel
class InstanceDetailViewModel @Inject constructor(
    private val instanceRepo: InstanceRepository,
    private val vmManager: VineVMManager,
    prefs: AppPreferences,
    private val provisioner: InstanceProvisioner,
    romRepo: ROMRepository,
) : ViewModel() {
    private val instanceIdFlow = MutableStateFlow("")
    private val diagnosticsFlow = MutableStateFlow("")

    // No grace period on uiState: sources are already-cached hot flows, so a rebuild on resubscribe is cheap
    val uiState: StateFlow<InstanceDetailUiState> = combine(
        instanceIdFlow,
        instanceRepo.observeAll(),
        diagnosticsFlow,
    ) { id, all, diagnostics ->
        InstanceDetailUiState(instance = all.find { it.id == id }, diagnostics = diagnostics)
    }.stateIn(viewModelScope, SharingStarted.WhileSubscribed(), InstanceDetailUiState())

    private val propsFlow = MutableStateFlow(InstancePropsUiState())
    val props: StateFlow<InstancePropsUiState> = propsFlow.asStateFlow()
    private var loadedPropsPath: String? = null

    fun load(id: String) {
        instanceIdFlow.value = id
        loadImageOrigin()
    }

    fun ensurePropsLoaded(storagePath: String) {
        if (storagePath.isBlank() || loadedPropsPath == storagePath) return
        loadedPropsPath = storagePath
        viewModelScope.launch {
            val (userProps, report) = withContext(Dispatchers.IO) {
                InstancePropsStore.readUserProps(storagePath) to InstancePropsStore.readAppliedReport(storagePath)
            }
            propsFlow.value = InstancePropsUiState(
                profileName = report.profileName,
                profileProps = report.profileProps,
                userProps = userProps,
            )
        }
    }

    fun setUserProp(key: String, value: String) {
        val validation = InstancePropValidator.validate(key, value)
        if (!validation.isValid) {
            propsFlow.update { it.copy(error = validation.error) }
            return
        }
        applyUserProps(mapOf(key to value))
    }

    fun applyUserProps(updates: Map<String, String>) {
        val storagePath = loadedPropsPath ?: uiState.value.instance?.storagePath ?: return
        for ((k, v) in updates) {
            val validation = InstancePropValidator.validate(k, v)
            if (!validation.isValid) {
                propsFlow.update { it.copy(error = validation.error) }
                return
            }
        }
        val next = LinkedHashMap(propsFlow.value.userProps)
        next.putAll(updates)
        propsFlow.update { it.copy(userProps = next, error = null) }
        viewModelScope.launch(Dispatchers.IO) {
            InstancePropsStore.writeUserProps(storagePath, next)
        }
    }

    fun removeUserProp(key: String) {
        val storagePath = loadedPropsPath ?: uiState.value.instance?.storagePath ?: return
        val next = LinkedHashMap(propsFlow.value.userProps)
        if (next.remove(key) == null) return
        propsFlow.update { it.copy(userProps = next, error = null) }
        viewModelScope.launch(Dispatchers.IO) {
            InstancePropsStore.writeUserProps(storagePath, next)
        }
    }

    // ROMs whose system.img can replace an instance's
    val replacementRoms: StateFlow<List<ROMImage>> = romRepo.roms
        .map { roms -> roms.filter { RawRomStore.isRawRom(it.localPath) } }
        .stateIn(viewModelScope, SharingStarted.WhileSubscribed(), emptyList())

    private val systemImageFlow = MutableStateFlow(SystemImageUiState())
    val systemImage: StateFlow<SystemImageUiState> = systemImageFlow.asStateFlow()

    private fun loadImageOrigin() {
        viewModelScope.launch {
            val instance = instanceRepo.getById(instanceIdFlow.value) ?: return@launch
            val origin = provisioner.rawImageOrigin(File(instance.storagePath))
            systemImageFlow.update { it.copy(origin = origin) }
        }
    }

    fun replaceSystemImage(rom: ROMImage) {
        if (systemImageFlow.value.busy) return
        systemImageFlow.update { it.copy(busy = true, message = null) }
        viewModelScope.launch {
            val message = replaceWith(rom)
            systemImageFlow.update { it.copy(busy = false, message = message) }
            loadImageOrigin()
        }
    }

    private suspend fun replaceWith(rom: ROMImage): String {
        val instance = instanceRepo.getById(instanceIdFlow.value) ?: return "This instance no longer exists"
        val image = rom.localPath?.let { File(it) } ?: return "That ROM's image is missing"
        val running = vmManager.isActive(instance.id) || (instance.status != VMStatus.STOPPED && instance.status != VMStatus.ERROR)
        provisioner.replaceSystemImage(File(instance.storagePath), image, running).onFailure {
            return it.message ?: "Could not replace the system image"
        }
        instanceRepo.update(instance.copy(romId = rom.id, romVersion = rom.androidVersion, androidVersionDisplay = rom.displayName))
        return "System image replaced with ${rom.displayName}"
    }

    fun clearSystemImageMessage() = systemImageFlow.update { it.copy(message = null) }

    // What an instance without its own resolution gets
    val appResolution: StateFlow<GuestResolution> =
        prefs.guestResolution.stateIn(viewModelScope, SharingStarted.Eagerly, GuestResolution.BALANCED)

    fun setRefreshHz(hz: Int) = editInstance { it.copy(refreshHz = hz) }

    fun setResolution(resolution: GuestResolution?) = editInstance { it.copy(resolution = resolution?.name) }

    private fun editInstance(change: (VMInstance) -> VMInstance) {
        viewModelScope.launch {
            val current = instanceRepo.getById(instanceIdFlow.value) ?: return@launch
            instanceRepo.update(change(current))
        }
    }

    fun launch(instance: VMInstance) {
        viewModelScope.launch {
            instanceRepo.updateStatus(instance.id, VMStatus.BOOTING)
            instanceRepo.touchLastUsed(instance.id)
            vmManager.startInstance(instance)
        }
    }

    fun stop(instance: VMInstance) {
        viewModelScope.launch {
            vmManager.stopInstance(instance)
            instanceRepo.updateStatus(instance.id, VMStatus.STOPPED)
        }
    }

    fun delete(instance: VMInstance) {
        viewModelScope.launch {
            if (instance.status != VMStatus.STOPPED) vmManager.killInstance(instance.id)
            vmManager.deleteInstanceFiles(instance)
            instanceRepo.delete(instance)
        }
    }

    fun refreshDiagnostics() {
        val id = instanceIdFlow.value
        viewModelScope.launch { diagnosticsFlow.value = vmManager.fetchDiagnostics(id) }
    }

    private val snapshotsFlow = MutableStateFlow(SnapshotsUiState())
    val snapshots: StateFlow<SnapshotsUiState> = snapshotsFlow.asStateFlow()

    // Snapshot copies run in the background, this follows their results
    suspend fun observeSnapshotEvents() {
        vmManager.snapshotEvents.collect { event ->
            if (event.instanceId != instanceIdFlow.value) return@collect
            val what = if (event.kind == "restore") "Restore" else "Snapshot"
            val text = if (event.ok) "$what finished" else "$what failed: ${event.message}"
            snapshotsFlow.update { it.copy(busy = null, message = text) }
            loadSnapshots()
        }
    }

    fun loadSnapshots() {
        viewModelScope.launch {
            val instance = instanceRepo.getById(instanceIdFlow.value) ?: return@launch
            val items = vmManager.listSnapshots(instance)
            snapshotsFlow.update { it.copy(items = items) }
        }
    }

    fun createSnapshot() {
        val name = "snapshot-" + SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(Date())
        runSnapshotJob("Creating a snapshot") { vmManager.createSnapshot(it, name) }
    }

    fun restoreSnapshot(name: String) = runSnapshotJob("Restoring $name") { vmManager.restoreSnapshot(it, name) }

    fun deleteSnapshot(name: String) {
        viewModelScope.launch {
            val instance = instanceRepo.getById(instanceIdFlow.value) ?: return@launch
            val reply = vmManager.deleteSnapshot(instance, name)
            if (!reply.ok) snapshotsFlow.update { it.copy(message = reply.payload) }
            loadSnapshots()
        }
    }

    fun clearSnapshotMessage() = snapshotsFlow.update { it.copy(message = null) }

    private fun runSnapshotJob(busyText: String, call: suspend (VMInstance) -> com.hexadecinull.vineos.helper.HelperReply) {
        viewModelScope.launch {
            val instance = instanceRepo.getById(instanceIdFlow.value) ?: return@launch
            snapshotsFlow.update { it.copy(busy = busyText, message = null) }
            val reply = call(instance)
            if (!reply.ok) snapshotsFlow.update { it.copy(busy = null, message = reply.payload) }
        }
    }
}
