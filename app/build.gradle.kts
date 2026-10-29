plugins {
    alias(libs.plugins.android.application)
}

// This project lives under OneDrive (Desktop is synced via Known Folder
// Move), and OneDrive's real-time sync grabs a lock on files while CMake's
// configure step is rapidly creating/deleting them - that intermittently
// fails the build with "Unable to delete directory"/AccessDeniedException
// under app/build/intermediates/cxx and app/.cxx. Redirecting both the
// module's build output and CMake's own staging directory to %LOCALAPPDATA%
// (which OneDrive does not sync) avoids the lock entirely. Source stays in
// place under OneDrive for backup/sync as normal - only ephemeral build
// output moves.
val nativeBuildRoot = File(System.getenv("LOCALAPPDATA") ?: "${System.getProperty("user.home")}/AppData/Local", "RiftsNativeBuild")
layout.buildDirectory.set(File(nativeBuildRoot, "app-build"))

android {
    namespace = "com.example.rifts"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.example.rifts"
        minSdk = 33
        targetSdk = 35
        versionCode = 1
        versionName = "1.0"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }

    buildTypes {
        debug {
            isDebuggable = true
            // Debug builds only for the test phone's CPU: a quarter of the
            // native compile work and memory (four parallel ABI builds starved
            // the PC). Release builds keep every ABI.
            ndk { abiFilters += "arm64-v8a" }
        }
        release {
            optimization {
                enable = false
            }
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    buildFeatures {
        prefab = true
    }
    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
            buildStagingDirectory = File(nativeBuildRoot, ".cxx")
        }
    }
}

dependencies {
    implementation(libs.androidx.appcompat)
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.games.activity)
    implementation(libs.material)
    testImplementation(libs.junit)
    androidTestImplementation(libs.androidx.espresso.core)
    androidTestImplementation(libs.androidx.junit)
}