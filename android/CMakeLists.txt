cmake_minimum_required(VERSION 3.22)
project(SpireAndroid LANGUAGES C CXX)

if(NOT ANDROID)
    message(FATAL_ERROR "Use xmake apk or configure with the NDK toolchain")
endif()
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(COCOS2DX_ROOT_PATH "${ROOT}/build/android-deps/cocos")
list(APPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
set(BUILD_SHARED_LIBS OFF)
set(BUILD_EDITOR_COCOSTUDIO OFF CACHE BOOL "")
set(BUILD_EXTENSIONS OFF CACHE BOOL "")
include(CocosBuildSet)
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos/platform/android" "${ENGINE_BINARY_PATH}/cocos/platform")
target_include_directories(cocos2d PUBLIC "${COCOS2DX_ROOT_PATH}/external")

# Both platforms share the TCP protocol and transport, not the interface enumerator.
file(GLOB_RECURSE GAME CONFIGURE_DEPENDS "${ROOT}/src/game/*.cpp" "${ROOT}/src/session/*.cpp"
    "${ROOT}/src/net/*.cpp" "${ROOT}/src/scenes/*.cpp")
list(REMOVE_ITEM GAME "${ROOT}/src/net/UvInterfaces.cpp")
add_library(spire SHARED ${GAME} "${ROOT}/src/app/Application.cpp" "${ROOT}/src/platform/Viewport.cpp"
    AndroidView.cpp AndroidAudio.cpp AndroidInterfaces.cpp)
target_compile_features(spire PRIVATE cxx_std_20)
target_compile_definitions(spire PRIVATE SPIRE_ENABLE_LAN=1)
target_include_directories(spire PRIVATE "${ROOT}/include" "${ROOT}/src")
# JNI entry points are found by name, not referenced by the C++ game.
# Resolve API 24+ getifaddrs/freeifaddrs in Bionic first. The prebuilt uv and
# websockets archives also define legacy versions that require restricted netlink access.
target_link_libraries(spire PRIVATE c -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive cocos2d ext_uv)
target_link_options(spire PRIVATE -Wl,-z,max-page-size=16384 -Wl,--no-undefined)
