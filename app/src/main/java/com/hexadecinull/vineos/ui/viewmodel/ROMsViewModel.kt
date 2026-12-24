package com.hexadecinull.vineos.ui.viewmodel

import android.net.Uri
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.hexadecinull.vineos.data.models.DownloadProgress
import com.hexadecinull.vineos.data.models.ROMImage
import com.hexadecinull.vineos.data.repository.PickedFile
import com.hexadecinull.vineos.data.repository.ROMRepository
import com.hexadecinull.vineos.domain.ProvisionProgress
import dagger.hilt.android.lifecycle.HiltViewModel
import javax.inject.Inject
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

data class ROMsUiState(
    val roms: List<ROMImage> = emptyList(),
    val downloadProgress: Map<String, DownloadProgress> = emptyMap(),
    val isLoading: Boolean = true,
    val error: String? = null,
)

// The dialog that imports a system.img. removeOriginals is null until the user picks, as either answer has a cost.
data class RawImportUiState(
    val open: Boolean = false,
    val system: PickedFile? = null,
    val vendor: PickedFile? = null,
    val removeOriginals: Boolean? = null,
    val progress: ProvisionProgress? = null,
    val error: String? = null,
) {
    val canStart: Boolean get() = system != null && removeOriginals != null && progress == null
}

@HiltViewModel
class ROMsViewModel @Inject constructor(private val romRepo: ROMRepository) : ViewModel() {
    private val _importError = MutableStateFlow<String?>(null)
    val importError: StateFlow<String?> = _importError.asStateFlow()

    // No grace period on uiState: sources are already-cached hot flows, so a rebuild on resubscribe is cheap
    val uiState: StateFlow<ROMsUiState> = combine(
        romRepo.roms,
        romRepo.downloadProgress,
    ) { roms, progress ->
        ROMsUiState(roms = roms, downloadProgress = progress, isLoading = false)
    }.stateIn(
        scope = viewModelScope,
        started = SharingStarted.WhileSubscribed(),
        initialValue = ROMsUiState(),
    )

    init {
        fetchManifest()
    }

    fun fetchManifest() {
        viewModelScope.launch {
            romRepo.fetchManifest()
        }
    }

    fun download(rom: ROMImage) {
        viewModelScope.launch {
            romRepo.download(rom, onProgress = {})
        }
    }

    fun delete(rom: ROMImage) {
        viewModelScope.launch {
            romRepo.delete(rom)?.let { _importError.value = it }
        }
    }

    fun importLocalRom(uri: Uri) {
        viewModelScope.launch {
            romRepo.importLocalRom(uri).onFailure { e ->
                _importError.value = e.message ?: "Could not import that file"
            }
        }
    }

    private val _rawImport = MutableStateFlow(RawImportUiState())
    val rawImport: StateFlow<RawImportUiState> = _rawImport.asStateFlow()
    private var rawImportJob: Job? = null

    fun openRawImport() {
        _rawImport.value = RawImportUiState(open = true)
    }

    // Also cancels a running import, its partial files are removed
    fun closeRawImport() {
        rawImportJob?.cancel()
        _rawImport.value = RawImportUiState()
    }

    fun pickSystemImage(uri: Uri) {
        viewModelScope.launch {
            val file = romRepo.describe(uri)
            _rawImport.update { it.copy(system = file) }
        }
    }

    fun pickVendorImage(uri: Uri) {
        viewModelScope.launch {
            val file = romRepo.describe(uri)
            _rawImport.update { it.copy(vendor = file) }
        }
    }

    fun clearVendorImage() = _rawImport.update { it.copy(vendor = null) }

    fun setRemoveOriginals(remove: Boolean) = _rawImport.update { it.copy(removeOriginals = remove) }

    fun startRawImport() {
        val request = _rawImport.value
        val system = request.system ?: return
        val removeOriginals = request.removeOriginals ?: return
        if (request.progress != null) return
        _rawImport.update { it.copy(progress = ProvisionProgress(0f, "Checking ${system.name}"), error = null) }
        rawImportJob = viewModelScope.launch {
            val result = romRepo.importRawImages(system, request.vendor, removeOriginals) { progress ->
                _rawImport.update { if (it.progress == null) it else it.copy(progress = progress) }
            }
            result.onSuccess {
                _importError.value = it.message
                _rawImport.value = RawImportUiState()
            }
            result.onFailure { e ->
                _rawImport.update { it.copy(progress = null, error = e.message ?: "Could not import that image") }
            }
        }
    }

    fun clearImportError() {
        _importError.value = null
    }
}
