# Rifts for Windows (BUILD_ORDER step 14): the phone's engine in an SDL3 window, drawn through ANGLE.
# Built by tools/pc/build.sh (clang-cl, Ninja); dependencies from tools/pc/fetch_deps.sh.
cmake_minimum_required(VERSION 3.22)
project(rifts_pc CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
# native: the desktop OpenGL driver (pc_gl_native.cpp); angle: OpenGL ES through ANGLE on Direct3D 11.
set(RIFTS_GL native CACHE STRING "native or angle")
set(ENGINE ${ROOT}/app/src/main/cpp)
set(DEPS ${ROOT}/third_party/pc)

# The in-engine UI (step 15): the kit, the shell, every screen.
file(GLOB UI_SOURCES CONFIGURE_DEPENDS ${ENGINE}/ui/*.cpp ${ENGINE}/ui/screens/*.cpp)

# The phone build's sources (app/src/main/cpp/CMakeLists.txt) less main.cpp, the Android entry.
add_executable(rifts_pc
        pc_main.cpp
        pc_platform.cpp
        pc_audio.cpp
        rifts.rc
        $<IF:$<STREQUAL:${RIFTS_GL},angle>,pc_gl_angle.cpp,pc_gl_native.cpp>
        ${ENGINE}/AndroidOut.cpp
        ${ENGINE}/Renderer.cpp
        ${ENGINE}/Shader.cpp
        ${ENGINE}/TextureAsset.cpp
        ${ENGINE}/Utility.cpp
        ${ENGINE}/Character.cpp
        ${ENGINE}/Monster.cpp
        ${ENGINE}/EnemyCards.cpp
        ${ENGINE}/SmithingSystem.cpp
        ${ENGINE}/ModelLoader.cpp
        ${ENGINE}/GLBLoader.cpp
        ${ENGINE}/SkeletalModel.cpp
        ${ENGINE}/GpuSkinning.cpp
        ${ENGINE}/ClothSim.cpp
        ${ENGINE}/SpellFx.cpp
        ${ENGINE}/Terrain.cpp
        ${ENGINE}/Props.cpp
        ${ENGINE}/Wheat.cpp
        ${ENGINE}/Shadows.cpp
        ${ENGINE}/Simulation.cpp
        ${UI_SOURCES})

target_include_directories(rifts_pc PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/shim   # android/*.h, jni.h, the glue: PC stand-ins
        ${DEPS}/include                    # GLES3, EGL, KHR (the NDK's), stb
        ${DEPS}/SDL3/include
        ${ENGINE})

target_compile_definitions(rifts_pc PRIVATE
        RIFTS_PC
        EGL_NO_PLATFORM_SPECIFIC_TYPES     # keeps <windows.h> out of the engine's headers
        GL_GLES_PROTOTYPES=1
        NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)

# As the phone build: optimised, the hot loops more so.
target_compile_options(rifts_pc PRIVATE /O2 /EHsc /utf-8 -Wno-everything /FI${CMAKE_CURRENT_SOURCE_DIR}/shim/pc_compat.h)
set_source_files_properties(${ENGINE}/SkeletalModel.cpp ${ENGINE}/ClothSim.cpp PROPERTIES COMPILE_OPTIONS "/clang:-O3;/clang:-ffast-math")

target_link_directories(rifts_pc PRIVATE ${DEPS}/SDL3/lib/x64 ${DEPS}/angle)
if (RIFTS_GL STREQUAL "angle")
    target_link_libraries(rifts_pc PRIVATE SDL3 libEGL libGLESv2 winmm)
else()
    # The GL and EGL calls are defined here (pc_gl_native.cpp), not imported from a DLL.
    target_compile_definitions(rifts_pc PRIVATE GL_APICALL= EGLAPI= RIFTS_GL_NATIVE)
    target_link_libraries(rifts_pc PRIVATE SDL3 winmm)
endif()
set_target_properties(rifts_pc PROPERTIES WIN32_EXECUTABLE ON)   # no console: the log is rifts_log.txt

# The DLLs beside the game.
add_custom_command(TARGET rifts_pc POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${DEPS}/SDL3/lib/x64/SDL3.dll ${DEPS}/angle/libEGL.dll ${DEPS}/angle/libGLESv2.dll ${DEPS}/angle/d3dcompiler_47.dll
                $<TARGET_FILE_DIR:rifts_pc>)
