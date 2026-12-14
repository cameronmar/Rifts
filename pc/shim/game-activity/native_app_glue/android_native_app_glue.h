#pragma once
// PC stand-in for the GameActivity glue: only what the Renderer reads (its window, its assets).
// Input comes from SDL in pc_main.cpp, through the same Renderer calls the Kotlin HUD makes.
#include <android/asset_manager.h>
#include <android/native_window.h>
struct ANativeActivity { AAssetManager* assetManager = nullptr; };
struct android_app {
    void* userData = nullptr;
    ANativeWindow* window = nullptr;
    ANativeActivity* activity = nullptr;
    int destroyRequested = 0;
};
