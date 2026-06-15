plugins {
    id("com.android.application")
    id("kotlin-android")
    id("dev.flutter.flutter-gradle-plugin")
}

android {
    namespace = "ai.arboris.os"
    compileSdk = 34
    ndkVersion = "28.2.13676358"

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlin {
        compilerOptions {
            jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17)
        }
    }

    defaultConfig {
        applicationId = "ai.arboris.os"
        minSdk = 29
        targetSdk = 34
        versionCode = 1
        versionName = "1.0.0"

        ndk {
            abiFilters.add("arm64-v8a")
        }

        // A configuração de CMake deve estar unificada aqui
        externalNativeBuild {
            cmake {
                abiFilters.add("arm64-v8a")
                cppFlags.addAll(listOf("-std=c++20", "-fPIC"))
                arguments.addAll(listOf(
                    "-DANDROID_STL=c++_shared",
                    "-DANDROID_TOOLCHAIN=clang",
                    "-DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld -Wl,--export-dynamic -Wl,-u,DissolveNode -Wl,-u,Get4DRenderBuffer"
                ))
            }
        }
    }

    // Unificação: Remova a segunda declaração externaNativeBuild que estava fora do defaultConfig
    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    signingConfigs {
        create("release") {
            // Ajuste para evitar falhas de caminho durante o build
            storeFile = rootProject.file("arboris-release.keystore")
            storePassword = System.getenv("ARBORIS_STORE_PASSWORD") ?: "arboris2026"
            keyAlias = "arboris"
            keyPassword = System.getenv("ARBORIS_KEY_PASSWORD") ?: "arboris2026"
            enableV1Signing = true
            enableV2Signing = true
            enableV3Signing = true
            enableV4Signing = true
        }
    }

    buildTypes {
        getByName("release") {
            signingConfig = signingConfigs.getByName("release")
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
            ndk {
                debugSymbolLevel = "FULL"
            }
        }
    }

    packaging {
        jniLibs {
            keepDebugSymbols.add("**/*.so")
        }
    }
}

flutter {
    source = "../../arboris_hub"
}