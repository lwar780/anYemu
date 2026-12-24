import java.util.Properties

val keystorePropertiesFile = rootProject.file("keystore.properties")
val keystoreProperties = Properties()
val hasReleaseSigning = keystorePropertiesFile.exists()
if (hasReleaseSigning) {
    keystorePropertiesFile.inputStream().use { keystoreProperties.load(it) }
}

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
    alias(libs.plugins.kotlin.serialization)
    alias(libs.plugins.hilt)
    alias(libs.plugins.ksp)
    alias(libs.plugins.room)
    alias(libs.plugins.ktlint)
}

android {
    namespace = "com.hexadecinull.vineos"

    sourceSets {
        getByName("main") {
            assets.srcDir(rootProject.file("strategies"))
        }
    }
    compileSdk = 37

    defaultConfig {
        applicationId = "com.hexadecinull.vineos"
        minSdk = 26
        targetSdk = 37
        versionCode = 1
        versionName = "0.1.0-alpha"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"

        ndk {
            // Xiaomi 15 / universal arm64 phone build (Wayondroid guest is 64-bit only).
            // Also filters native libraries pulled in from AAR dependencies at merge time.
            abiFilters += listOf("arm64-v8a")
        }

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++17", "-Wall", "-Wextra", "-Wpedantic")
                arguments += listOf(
                    "-DANDROID_STL=c++_static",
                    "-DANDROID_PLATFORM=android-26",
                )
            }
        }
    }

    signingConfigs {
        getByName("debug") {
            val ciKey = rootProject.file("ci/test-debug.keystore")
            if (ciKey.exists()) {
                storeFile = ciKey
                storePassword = "android"
                keyAlias = "androiddebugkey"
                keyPassword = "android"
            }
        }
        if (hasReleaseSigning) {
            create("release") {
                storeFile = file(keystoreProperties.getProperty("storeFile"))
                storePassword = keystoreProperties.getProperty("storePassword")
                keyAlias = keystoreProperties.getProperty("keyAlias")
                keyPassword = keystoreProperties.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            isDebuggable = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro",
            )
            // Without keystore.properties (e.g. a plain local checkout) this produces an unsigned release build rather than failing configuration entirely
            if (hasReleaseSigning) {
                signingConfig = signingConfigs.getByName("release")
            }
        }
        debug {
            applicationIdSuffix = ".debug"
            versionNameSuffix = "-debug"
            isDebuggable = true
        }
    }

    androidResources {
        // Only English resources exist in app/src/main/res; strip unused locales from AARs.
        // (AGP 9 equivalent of defaultConfig.resourceConfigurations += listOf("en").)
        localeFilters += listOf("en")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
        // AGP 9's built-in Kotlin reads the JVM target from here; there's no separate kotlinOptions block anymore
    }

    buildFeatures {
        compose = true
        buildConfig = true
        aidl = true
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    room {
        schemaDirectory("$projectDir/schemas")
    }

    testOptions {
        unitTests {
            isIncludeAndroidResources = true
            isReturnDefaultValues = true
        }
    }

    packaging {
        jniLibs {
            // libvine_helper.so (plus libtawcroot.so, libbinderd.so, libvine_browser.so) must be
            // extracted to disk so su/runtime can execute them instead of mapping from the APK.
            useLegacyPackaging = true
        }
        resources {
            excludes += "/META-INF/{AL2.0,LGPL2.1}"
            excludes += "/META-INF/DEPENDENCIES"
            excludes += "DebugProbesKt.bin"
        }
    }
}

ktlint {
    version.set("1.5.0")
    android.set(true)
    outputToConsole.set(true)
    ignoreFailures.set(false)
    reporters {
        reporter(org.jlleitschuh.gradle.ktlint.reporter.ReporterType.PLAIN)
        reporter(org.jlleitschuh.gradle.ktlint.reporter.ReporterType.CHECKSTYLE)
    }
    filter {
        exclude("**/generated/**")
        exclude("**/build/**")
        include("**/kotlin/**")
    }
}

dependencies {
    implementation(libs.core.ktx)
    implementation(libs.lifecycle.runtime)
    implementation(libs.lifecycle.viewmodel.compose)
    implementation(libs.lifecycle.runtime.compose)
    implementation(libs.activity.compose)

    implementation(platform(libs.compose.bom))
    implementation(libs.compose.ui)
    implementation(libs.compose.ui.graphics)
    implementation(libs.compose.material3)
    implementation(libs.compose.material.icons)

    implementation(libs.navigation.compose)

    implementation(libs.hilt.android)
    ksp(libs.hilt.compiler)
    implementation(libs.hilt.navigation.compose)
    implementation(libs.hilt.lifecycle.viewmodel.compose)

    implementation(libs.room.runtime)
    implementation(libs.room.ktx)
    ksp(libs.room.compiler)

    implementation(libs.datastore.preferences)
    implementation(libs.coroutines.android)
    implementation(libs.kotlinx.serialization)
    implementation(libs.okhttp)
    implementation(libs.coil.compose)
    implementation(libs.shizuku.api)
    implementation(libs.shizuku.provider)

    testImplementation(libs.junit)
    testImplementation(libs.mockk)
    testImplementation(libs.truth)
    testImplementation(libs.coroutines.test)
    testImplementation(libs.room.testing)

    androidTestImplementation(libs.junit.android)
    androidTestImplementation(libs.espresso.core)
    androidTestImplementation(libs.mockk.android)
    androidTestImplementation(libs.truth)
    androidTestImplementation(platform(libs.compose.bom))
    androidTestImplementation(libs.compose.ui.test.junit4)

    debugImplementation(libs.compose.ui.tooling)
    debugImplementation(libs.compose.ui.tooling.preview)
    debugImplementation(libs.compose.ui.test.manifest)
}

// tawcroot and binderd, the rootless engine's runtime (docs/rootless.md), staged as libtawcroot.so and libbinderd.so like libvine_helper.so.
// It only exists for the 64-bit ABIs, so the rootless engine is unavailable on armeabi-v7a and x86.
val ndkDirectory = androidComponents.sdkComponents.ndkDirectory
for ((abi, scriptAbi) in listOf("arm64-v8a" to "aarch64")) {
    val buildTawcroot = tasks.register<Exec>("buildTawcroot${scriptAbi.replaceFirstChar { it.uppercase() }}") {
        workingDir = rootProject.projectDir
        doFirst { environment("ANDROID_NDK_HOME", ndkDirectory.get().asFile.path) }
        commandLine("tawcroot/build.sh", "--abi=$scriptAbi")
        inputs.file(rootProject.file("tawcroot/build.sh"))
        inputs.dir(rootProject.file("tawcroot/src"))
        inputs.dir(rootProject.file("tawcroot/include"))
        inputs.dir(rootProject.file("tawcroot/binderd"))
        outputs.file("$projectDir/src/main/jniLibs/$abi/libtawcroot.so")
        outputs.file("$projectDir/src/main/jniLibs/$abi/libbinderd.so")
    }
    tasks.named("preBuild") { dependsOn(buildTawcroot) }
}
