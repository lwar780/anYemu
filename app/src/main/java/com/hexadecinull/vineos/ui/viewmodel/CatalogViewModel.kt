package com.hexadecinull.vineos.ui.viewmodel

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.hexadecinull.vineos.data.repository.CatalogRepository
import dagger.hilt.android.lifecycle.HiltViewModel
import javax.inject.Inject
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch

sealed interface CatalogRunState {
    data object Idle : CatalogRunState
    data class Running(val message: String, val fraction: Float?) : CatalogRunState
    data class Success(val message: String) : CatalogRunState
    data class Error(val message: String) : CatalogRunState
}

@HiltViewModel
class CatalogViewModel @Inject constructor(
    private val catalogRepository: CatalogRepository,
) : ViewModel() {
    private val _runState = MutableStateFlow<CatalogRunState>(CatalogRunState.Idle)
    val runState: StateFlow<CatalogRunState> = _runState.asStateFlow()

    fun quickRunLineage() {
        if (_runState.value is CatalogRunState.Running) return
        viewModelScope.launch {
            _runState.value = CatalogRunState.Running("Checking official Waydroid OTA…", null)
            catalogRepository.quickRunLineage { message, fraction ->
                _runState.value = CatalogRunState.Running(message, fraction)
            }.onSuccess { rom ->
                _runState.value = CatalogRunState.Success("${rom.displayName} is ready in ROMs. Create an instance to boot it.")
            }.onFailure { error ->
                _runState.value = CatalogRunState.Error(error.message ?: "Quick run failed")
            }
        }
    }

    fun clearError() {
        if (_runState.value is CatalogRunState.Error) _runState.value = CatalogRunState.Idle
    }
}
