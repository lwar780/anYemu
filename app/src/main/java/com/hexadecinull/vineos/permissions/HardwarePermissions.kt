package com.hexadecinull.vineos.permissions

import android.Manifest
import android.app.Activity
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat

/**
 * Runtime permission helper for host hardware passthrough (microphone, camera, location).
 *
 * Prompts at most once automatically so the UI is never blocked and foreground location
 * is never requested repeatedly on subsequent launches or configuration changes.
 */
object HardwarePermissions {
    val REQUIRED_PERMISSIONS: Array<String> = arrayOf(
        Manifest.permission.RECORD_AUDIO,
        Manifest.permission.CAMERA,
        Manifest.permission.ACCESS_FINE_LOCATION,
        Manifest.permission.ACCESS_COARSE_LOCATION,
    )

    private const val PREFS_NAME = "hardware_permissions"
    private const val KEY_PROMPTED_ONCE = "prompted_once"

    fun missingPermissions(context: Context): List<String> = REQUIRED_PERMISSIONS.filter {
        ContextCompat.checkSelfPermission(context, it) != PackageManager.PERMISSION_GRANTED
    }

    fun hasAnyLocation(context: Context): Boolean =
        ContextCompat.checkSelfPermission(context, Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED ||
            ContextCompat.checkSelfPermission(context, Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED

    fun shouldAutoPrompt(context: Context): Boolean {
        val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        if (prefs.getBoolean(KEY_PROMPTED_ONCE, false)) return false
        return missingPermissions(context).isNotEmpty()
    }

    fun markPrompted(context: Context) {
        context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit()
            .putBoolean(KEY_PROMPTED_ONCE, true)
            .apply()
    }

    fun shouldShowRationale(activity: Activity, permissions: List<String>): Boolean =
        permissions.any { ActivityCompat.shouldShowRequestPermissionRationale(activity, it) }

    fun describeMissing(permissions: List<String>): String {
        val labels = linkedSetOf<String>()
        for (permission in permissions) {
            when (permission) {
                Manifest.permission.RECORD_AUDIO -> labels.add("microphone")
                Manifest.permission.CAMERA -> labels.add("camera")
                Manifest.permission.ACCESS_FINE_LOCATION,
                Manifest.permission.ACCESS_COARSE_LOCATION,
                -> labels.add("location")
            }
        }
        return labels.joinToString(", ")
    }
}

@Composable
fun HardwarePermissionsRequester(activity: ComponentActivity) {
    var showRationale by rememberSaveable { mutableStateOf(false) }

    val launcher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.RequestMultiplePermissions(),
    ) {
        // Results are read dynamically via ContextCompat.checkSelfPermission when needed.
    }

    LaunchedEffect(activity) {
        if (!HardwarePermissions.shouldAutoPrompt(activity)) return@LaunchedEffect
        val missing = HardwarePermissions.missingPermissions(activity)
        if (missing.isEmpty()) return@LaunchedEffect

        if (HardwarePermissions.shouldShowRationale(activity, missing)) {
            showRationale = true
        } else {
            HardwarePermissions.markPrompted(activity)
            launcher.launch(missing.toTypedArray())
        }
    }

    // Android 13+ keeps notifications off by default: without POST_NOTIFICATIONS the live
    // stats notification and hardware alerts are silently dropped. Ask once, independently
    // of the hardware-permission prompt above.
    val notificationLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.RequestPermission(),
    ) {}
    LaunchedEffect(activity) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return@LaunchedEffect
        if (ContextCompat.checkSelfPermission(activity, Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) {
            return@LaunchedEffect
        }
        val prefs = activity.getSharedPreferences("hardware_permissions", Context.MODE_PRIVATE)
        if (prefs.getBoolean("notifications_prompted_once", false)) return@LaunchedEffect
        prefs.edit().putBoolean("notifications_prompted_once", true).apply()
        notificationLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
    }

    if (showRationale) {
        val missing = HardwarePermissions.missingPermissions(activity)
        val labelText = HardwarePermissions.describeMissing(missing).ifEmpty { "microphone, camera, and location" }
        AlertDialog(
            onDismissRequest = {
                HardwarePermissions.markPrompted(activity)
                showRationale = false
            },
            title = { Text("Hardware access for guest apps") },
            text = {
                Text(
                    "Allow optional access to $labelText so Android apps inside the guest VM can use host hardware. " +
                        "You can continue without these permissions and change them anytime in system settings.",
                )
            },
            confirmButton = {
                TextButton(
                    onClick = {
                        HardwarePermissions.markPrompted(activity)
                        showRationale = false
                        val toRequest = HardwarePermissions.missingPermissions(activity)
                        if (toRequest.isNotEmpty()) {
                            launcher.launch(toRequest.toTypedArray())
                        }
                    },
                ) {
                    Text("Continue")
                }
            },
            dismissButton = {
                TextButton(
                    onClick = {
                        HardwarePermissions.markPrompted(activity)
                        showRationale = false
                    },
                ) {
                    Text("Not now")
                }
            },
        )
    }
}
