import java.io.File
import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

// D6: release signing material lives only on the operator machine — either a
// `keystore.properties` file (never committed) or environment variables with
// the same names. CI builds (assembleDebug) never need it and fall through to
// the default debug keystore.
val keystoreProps = Properties().apply {
    val f = rootProject.file("keystore.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}
fun signingValue(name: String): String? = keystoreProps.getProperty(name) ?: System.getenv(name)

val releaseKeystorePath = signingValue("POKO_RELEASE_KEYSTORE_PATH")
val releaseKeystoreConfigured = releaseKeystorePath != null &&
    File(releaseKeystorePath).exists() &&
    signingValue("POKO_RELEASE_KEYSTORE_PASSWORD") != null &&
    signingValue("POKO_RELEASE_KEY_ALIAS") != null

android {
    namespace = "com.poko.client"
    compileSdk = 35
    // D6: pinned so local, CI, and the release build all use the same NDK
    // (the version preinstalled on GitHub ubuntu-24.04 runners).
    ndkVersion = "27.3.13750724"

    defaultConfig {
        applicationId = "com.poko.client"
        minSdk = 30
        targetSdk = 35
        versionCode = 1
        versionName = "0.1.0"
        ndk {
            abiFilters += "arm64-v8a"
        }
        externalNativeBuild {
            cmake {
                // Static STL: the shell is the only consumer of the library
                // in-process, so libc++_shared would only add a second .so.
                arguments += "-DANDROID_STL=c++_static"
            }
        }
    }

    buildFeatures {
        compose = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }

    if (releaseKeystoreConfigured) {
        signingConfigs {
            create("release") {
                storeFile = File(releaseKeystorePath!!)
                storePassword = signingValue("POKO_RELEASE_KEYSTORE_PASSWORD")
                keyAlias = signingValue("POKO_RELEASE_KEY_ALIAS")
                keyPassword = signingValue("POKO_RELEASE_KEY_PASSWORD")
                    ?: signingValue("POKO_RELEASE_KEYSTORE_PASSWORD")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            if (releaseKeystoreConfigured) {
                signingConfig = signingConfigs.getByName("release")
            }
            // Without the keystore the release build stays unsigned: it is a
            // local/CI artifact, never a distributable (D6 runbook).
        }
    }

    // D6: dependency resolution is locked; the gradle.lockfile files next to
    // the build files are committed and regenerated with --write-locks.
    dependencyLocking {
        lockAllConfigurations()
    }

    externalNativeBuild {
        cmake {
            path = file("../native/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.10.01"))
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material3:material3")
    // OD-2 D2: JoinController runs the join on Dispatchers.IO. The version is
    // already pinned in gradle.lockfile (pulled in transitively by Compose).
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.7.3")

    testImplementation("junit:junit:4.13.2")
}
