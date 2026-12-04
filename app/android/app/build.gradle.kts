import java.io.File
import java.io.OutputStream
import java.net.URI
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.security.DigestInputStream
import java.security.MessageDigest
import java.util.HexFormat
import java.util.Properties
import java.util.zip.ZipInputStream

plugins {
    id("com.android.application")
    // The Flutter Gradle Plugin must be applied after the Android and Kotlin Gradle plugins.
    id("dev.flutter.flutter-gradle-plugin")
}

val localProperties = Properties().apply {
    val file = rootProject.file("local.properties")
    if (file.isFile) file.inputStream().use { load(it) }
}
val amapKey = providers.gradleProperty("amap.android.key")
    .orElse(providers.environmentVariable("AMAP_ANDROID_KEY"))
    .orElse(localProperties.getProperty("amap.android.key", ""))

val amapAar = layout.buildDirectory.file("amap/AMap-11.3.300.aar")
val localAmapAar = providers.environmentVariable("AMAP_ANDROID_SDK_AAR")
    .orNull?.let(::file)
val offline = gradle.startParameter.isOffline
val prepareAmapSdk by tasks.registering {
    val downloadUrl = "https://a.amap.com/lbs/static/zip/AMap3DMap_AMapSearch_AMapLocation_aar.zip"
    val archiveEntry = "AMap3DMap_11.3.300_11.3.300.173_AMapSearch_9.8.1_AMapLocation_11.3.300_20261120.aar"
    // 官网链接会更新，按文件摘要锁定实际参与构建的 SDK。
    val sha256 = "18f9348ce77ad5eed7d83cf068ff49f503a4f87c73507498b1ab811721e0e549"
    inputs.property("downloadUrl", downloadUrl)
    inputs.property("archiveEntry", archiveEntry)
    inputs.property("sha256", sha256)
    if (localAmapAar != null) inputs.file(localAmapAar)
    outputs.file(amapAar)

    doLast {
        val staged = File(temporaryDir, "AMap.aar")
        if (localAmapAar != null) {
            localAmapAar.copyTo(staged, overwrite = true)
        } else {
            check(!offline) { "离线构建需要设置 AMAP_ANDROID_SDK_AAR，指向高德官方 11.3.300 AAR" }
            val connection = URI.create(downloadUrl).toURL().openConnection().apply {
                connectTimeout = 15_000
                readTimeout = 30_000
            }
            ZipInputStream(connection.getInputStream().buffered()).use { archive ->
                var entry = archive.nextEntry
                while (entry != null && entry.name != archiveEntry) entry = archive.nextEntry
                check(entry != null) {
                    "高德官网已更新下载包，请通过 AMAP_ANDROID_SDK_AAR 提供官方 11.3.300 AAR"
                }
                staged.outputStream().use { archive.copyTo(it) }
            }
        }

        val digest = MessageDigest.getInstance("SHA-256")
        DigestInputStream(staged.inputStream().buffered(), digest).use {
            it.transferTo(OutputStream.nullOutputStream())
        }
        check(HexFormat.of().formatHex(digest.digest()) == sha256) {
            "高德 11.3.300 AAR 校验失败，请重新获取官方包"
        }
        val target = amapAar.get().asFile
        target.parentFile.mkdirs()
        Files.move(staged.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING)
    }
}

android {
    namespace = "top.byciclelocating.app"
    compileSdk = flutter.compileSdkVersion
    ndkVersion = flutter.ndkVersion

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    defaultConfig {
        applicationId = "top.byciclelocating.app"
        // You can update the following values to match your application needs.
        // For more information, see: https://flutter.dev/to/review-gradle-config.
        minSdk = flutter.minSdkVersion
        targetSdk = flutter.targetSdkVersion
        manifestPlaceholders["amapAndroidKey"] = amapKey.get().trim()
        ndk {
            // 让 Flutter 和高德的原生库运行在相同的 ABI 下。
            abiFilters.clear()
            abiFilters.addAll(listOf("armeabi-v7a", "arm64-v8a"))
        }
        // Uses the version code from pubspec.yaml. When using split APKs, 1000 * ABI_VERSION
        // is added automatically by Flutter. (https://developer.android.com/studio/build/configure-apk-splits#configure-APK-versions)
        // You can force using the value of versionCode by specifying the `-P force-version-code-ignoring-abi=true`
        // flag during build.
        versionCode = flutter.versionCode
        versionName = flutter.versionName
    }

    buildTypes {
        release {
            // TODO: Add your own signing config for the release build.
            // Signing with the debug keys for now, so `flutter run --release` works.
            signingConfig = signingConfigs.getByName("debug")
        }
    }
}

kotlin {
    compilerOptions {
        jvmTarget = org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17
    }
}

dependencies {
    implementation(files(amapAar).builtBy(prepareAmapSdk))
    // 高德定位 AAR 引用了 FastMath，但未随包提供该类。
    implementation("net.jafama:jafama:2.3.2")
}

flutter {
    source = "../.."
}
