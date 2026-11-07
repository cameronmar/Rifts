plugins {
    alias(libs.plugins.android.application)
}

// Build output stays in the project's own app/build and app/.cxx (git-ignored).
// (While the project lived under OneDrive it was redirected to %LOCALAPPDATA%
// to dodge OneDrive's file locks; out of OneDrive that isn't needed, and a
// shared folder there would build whichever copy configured it first.)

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