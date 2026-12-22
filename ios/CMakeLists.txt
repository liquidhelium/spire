cmake_minimum_required(VERSION 3.22)
project(SpireIOS LANGUAGES C CXX OBJC OBJCXX)

if(NOT IOS)
    message(FATAL_ERROR "Configure with -DCMAKE_SYSTEM_NAME=iOS (or run python3 ios/build.py on macOS)")
endif()

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(COCOS2DX_ROOT_PATH "${ROOT}/build/ios-deps/cocos" CACHE PATH "Path to Cocos2d-x 4.0 sources")
list(APPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")

set(BUILD_SHARED_LIBS OFF)
set(BUILD_EDITOR_COCOSTUDIO OFF CACHE BOOL "")
set(BUILD_EXTENSIONS OFF CACHE BOOL "")
set(BUILD_LUA_LIBS OFF CACHE BOOL "")
set(BUILD_JS_LIBS OFF CACHE BOOL "")
set(BUILD_TESTS OFF CACHE BOOL "")
set(CMAKE_XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "13.0" CACHE STRING "")

include(CocosBuildSet)
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")
target_include_directories(cocos2d PUBLIC "${COCOS2DX_ROOT_PATH}/external")

# Share gameplay, session, scenes, and TCP transport; replace libuv NIC enumerator with iOS getifaddrs.
file(GLOB_RECURSE GAME CONFIGURE_DEPENDS
    "${ROOT}/src/game/*.cpp"
    "${ROOT}/src/session/*.cpp"
    "${ROOT}/src/net/*.cpp"
    "${ROOT}/src/scenes/*.cpp")
list(REMOVE_ITEM GAME "${ROOT}/src/net/UvInterfaces.cpp")

set(IOS_PLATFORM_OBJC
    "${CMAKE_CURRENT_SOURCE_DIR}/main.m"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppController.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/RootViewController.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/IosView.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/IosAudio.mm"
)
set_source_files_properties(${IOS_PLATFORM_OBJC} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")

set(IOS_BUNDLE_RESOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/LaunchScreen.storyboard"
)

add_executable(Spire MACOSX_BUNDLE
    ${GAME}
    "${ROOT}/src/app/Application.cpp"
    "${ROOT}/src/platform/Viewport.cpp"
    ${IOS_PLATFORM_OBJC}
    "${CMAKE_CURRENT_SOURCE_DIR}/AppController.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/RootViewController.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/IosInterfaces.cpp"
    ${IOS_BUNDLE_RESOURCES}
)

target_compile_features(Spire PRIVATE cxx_std_20)
target_compile_definitions(Spire PRIVATE SPIRE_ENABLE_LAN=1)
target_include_directories(Spire PRIVATE "${ROOT}/include" "${ROOT}/src" "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(Spire PRIVATE cocos2d ext_uv)

set_target_properties(Spire PROPERTIES
    OUTPUT_NAME "Spire"
    RESOURCE "${IOS_BUNDLE_RESOURCES}"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.spire.game"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "13.0"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_ENABLE_BITCODE "NO"
    XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH "YES"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
    XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
    XCODE_ATTRIBUTE_CLANG_CXX_LANGUAGE_STANDARD "c++20"
)
