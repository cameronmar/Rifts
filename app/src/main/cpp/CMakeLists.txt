# For more information about using CMake with Android Studio, read the
# documentation: https://d.android.com/studio/projects/add-native-code.html

cmake_minimum_required(VERSION 3.22.1)

project("rifts")

# Creates your game shared library. The name must be the same as the
# one used for loading in your Kotlin/Java or AndroidManifest.txt files.
add_library(rifts SHARED
        main.cpp
        AndroidOut.cpp
        Renderer.cpp
        Shader.cpp
        TextureAsset.cpp
        Utility.cpp
        Character.cpp
        Monster.cpp
        EnemyCards.cpp
        SmithingSystem.cpp
        ModelLoader.cpp
        GLBLoader.cpp
        SkeletalModel.cpp
        GpuSkinning.cpp
        ClothSim.cpp
        SpellFx.cpp
        Terrain.cpp
        Props.cpp
        Wheat.cpp
        Shadows.cpp
        Simulation.cpp)

# Optimize even in debug builds (debug symbols from -g are kept): the
# default debug config is -O0, and per-vertex work like CPU skinning ran
# ~38ms/frame unoptimized - the game was unplayable at ~20fps on device.
target_compile_options(rifts PRIVATE -O2)
# The per-vertex hot loops (CPU skinning, cloth) vectorize much better
# with -O3 and relaxed float math; nothing there depends on strict IEEE.
set_source_files_properties(SkeletalModel.cpp ClothSim.cpp PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")

# Searches for a package provided by the game activity dependency
find_package(game-activity REQUIRED CONFIG)

# Forces the linker to keep the JNI entry point for GameActivity
set(CMAKE_SHARED_LINKER_FLAGS
        "${CMAKE_SHARED_LINKER_FLAGS} -u Java_com_google_androidgamesdk_GameActivity_initializeNativeCode")

# Configure libraries CMake uses to link your target library.
target_link_libraries(rifts
        # The game activity
        game-activity::game-activity_static

        # EGL and other dependent libraries required for drawing
        # and interacting with Android system
        EGL
        GLESv3
        jnigraphics
        android
        log)