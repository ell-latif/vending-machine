plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.mesinair.tablet"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.mesinair.tablet"
        minSdk = 21
        targetSdk = 34
        versionCode = 11
        versionName = "1.3.1"
    }

    signingConfigs {
        getByName("debug") {
            enableV1Signing = true
            enableV2Signing = true
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }
}

tasks.configureEach {
    if (name != "assembleRelease") return@configureEach
    doLast {
        val apk = layout.buildDirectory.file("outputs/apk/release/app-release.apk").get().asFile
        val buildTools = File(android.sdkDirectory, "build-tools").listFiles()
            ?.filter { it.isDirectory }
            ?.maxByOrNull { it.name }
            ?: return@doLast
        val signerName = if (org.gradle.internal.os.OperatingSystem.current().isWindows) "apksigner.bat" else "apksigner"
        val keystore = File(System.getProperty("user.home"), ".android/debug.keystore")
        exec {
            commandLine(
                File(buildTools, signerName).absolutePath,
                "sign",
                "--ks", keystore.absolutePath,
                "--ks-pass", "pass:android",
                "--key-pass", "pass:android",
                "--ks-key-alias", "androiddebugkey",
                "--v1-signing-enabled", "true",
                "--v2-signing-enabled", "true",
                "--v3-signing-enabled", "true",
                "--min-sdk-version", "24",
                apk.absolutePath,
            )
        }
        copy {
            from(apk)
            into(rootProject.projectDir.parentFile)
            rename { "MesinAir.apk" }
        }
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.appcompat:appcompat:1.7.0")
    implementation("org.nanohttpd:nanohttpd:2.3.1")
    implementation("com.github.mik3y:usb-serial-for-android:3.9.0")
}
