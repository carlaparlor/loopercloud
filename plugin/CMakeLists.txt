cmake_minimum_required(VERSION 3.25.0)

project(loopercloud-vst3 VERSION 1.0.0
        DESCRIPTION "LooperCloud VST3 — free Looperman loops inside your DAW")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The editor needs VSTGUI, which on Linux needs X11/cairo/pango dev libraries.
# Turning this OFF builds a headless (audio-only) plugin — useful on minimal
# CI/sandbox images. Windows and macOS builds should always keep it ON.
option(LOOPCLOUD_ENABLE_VSTGUI "Build the VSTGUI editor" ON)

include(FetchContent)

# ---------------------------------------------------------------------------
# VST3 SDK (pluginterfaces, base, public.sdk, vstgui4).
# Override with -DVST3_SDK_PATH=/path/to/vst3sdk to use a local checkout.
# ---------------------------------------------------------------------------
if(DEFINED VST3_SDK_PATH AND EXISTS "${VST3_SDK_PATH}/CMakeLists.txt")
    message(STATUS "Using local VST3 SDK at ${VST3_SDK_PATH}")
    set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VSTGUI_SUPPORT ${LOOPCLOUD_ENABLE_VSTGUI} CACHE BOOL "" FORCE)
    # The SDK's own CMakeLists sets this in its scope; smtg_target_add_library_main
    # needs it in ours.
    set(public_sdk_SOURCE_DIR ${VST3_SDK_PATH}/public.sdk)
    add_subdirectory(${VST3_SDK_PATH} ${CMAKE_BINARY_DIR}/_vst3sdk)
else()
    FetchContent_Declare(vst3sdk
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96
        GIT_SHALLOW TRUE)
    FetchContent_Populate(vst3sdk)
    # The SDK is a set of git submodules; fetch the ones this plugin needs.
    execute_process(
        COMMAND git submodule update --init --depth 1 pluginterfaces base public.sdk vstgui4 cmake
        WORKING_DIRECTORY ${vst3sdk_SOURCE_DIR}
        RESULT_VARIABLE submodule_result)
    if(NOT submodule_result EQUAL 0)
        message(FATAL_ERROR "Failed to initialise the VST3 SDK submodules")
    endif()
    set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VSTGUI_SUPPORT ${LOOPCLOUD_ENABLE_VSTGUI} CACHE BOOL "" FORCE)
    set(public_sdk_SOURCE_DIR ${vst3sdk_SOURCE_DIR}/public.sdk)
    add_subdirectory(${vst3sdk_SOURCE_DIR} ${CMAKE_BINARY_DIR}/_vst3sdk)
endif()

set(loopercloud_sources
    source/loopcloud.cpp
    source/loopcloud.h
    source/loopcloudcids.h
    source/loopcloudparamids.h
    source/loopcloudcontroller.cpp
    source/loopcloudcontroller.h
    source/loopcloudentry.cpp
    source/wavreader.cpp
    source/wavreader.h
    source/libraryscanner.cpp
    source/libraryscanner.h
    source/bridgeclient.cpp
    source/bridgeclient.h
    source/version.h
)

if(LOOPCLOUD_ENABLE_VSTGUI AND SMTG_ENABLE_VSTGUI_SUPPORT)
    list(APPEND loopercloud_sources
        source/loopcloudeditor.cpp
        source/loopcloudeditor.h)
endif()

smtg_add_vst3plugin(loopercloud ${loopercloud_sources})
smtg_target_add_library_main(loopercloud)
smtg_target_configure_version_file(loopercloud)

target_link_libraries(loopercloud PRIVATE sdk)
if(LOOPCLOUD_ENABLE_VSTGUI AND SMTG_ENABLE_VSTGUI_SUPPORT)
    target_link_libraries(loopercloud PRIVATE vstgui_support)
    target_compile_definitions(loopercloud PRIVATE LOOPCLOUD_HAS_VSTGUI=1)
endif()
target_include_directories(loopercloud PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/source)

install(TARGETS loopercloud
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
