# Shared source-build discovery. A normal CMake build never publishes to EXE
# or shared inference runtime directories; registered release entries opt in.
include_guard(GLOBAL)

get_filename_component(_armistice_source_root
    "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(ARMISTICE_SOURCE_ROOT "${_armistice_source_root}" CACHE PATH
    "Root of the ARMISTICE source checkout")
option(ARMISTICE_PUBLISH_ARTIFACTS
    "Publish fleet sidecars and shared runtimes (release workflow only)" OFF)
option(ARMISTICE_CANONICAL_PATH_FALLBACK
    "Allow validated C:/ARMISTICE runtime discovery after executable-relative lookup" ON)

# A macro deliberately leaves the selected prefix in the consuming directory.
# Explicit Qt6_DIR, CMAKE_PREFIX_PATH, and their environment forms win over
# repository-local SDK fallbacks. CMAKE_PREFIX_PATH can contain several roots.
macro(armistice_select_qt static_qt)
    if(NOT Qt6_DIR AND NOT CMAKE_PREFIX_PATH
       AND NOT DEFINED ENV{Qt6_DIR} AND NOT DEFINED ENV{CMAKE_PREFIX_PATH})
        if(${static_qt})
            set(_armistice_qt_fallback "${ARMISTICE_SOURCE_ROOT}/FERRUM/ENGINES/qt6_static")
        else()
            set(_armistice_qt_fallback "${ARMISTICE_SOURCE_ROOT}/FERRUM/ENGINES/qt6/6.8.3/msvc2022_64")
        endif()
        if(EXISTS "${_armistice_qt_fallback}/lib/cmake/Qt6/Qt6Config.cmake")
            set(CMAKE_PREFIX_PATH "${_armistice_qt_fallback}")
        endif()
    endif()
endmacro()

macro(armistice_capture_qt_prefix)
    if(NOT Qt6_DIR OR NOT EXISTS "${Qt6_DIR}/Qt6Config.cmake")
        message(FATAL_ERROR "Qt6 package directory is unavailable. Set Qt6_DIR or CMAKE_PREFIX_PATH.")
    endif()
    get_filename_component(ARMISTICE_QT_ROOT "${Qt6_DIR}/../../.." ABSOLUTE)
endmacro()

# Build-tree staging keeps CPU/GPU and llama/diffusion namespaces disjoint.
# The release path remains byte-for-byte compatible with the fleet registry.
macro(armistice_inference_runtime_dirs flavor)
    if(ARMISTICE_PUBLISH_ARTIFACTS)
        if("${flavor}" STREQUAL "cpu")
            set(ARMISTICE_MIND_BIN "${ARMISTICE_LLAMA_ROOT}/bin_cpu")
            set(ARMISTICE_DIFFUSION_BIN "${ARMISTICE_SD_ROOT}/bin_cpu")
        else()
            set(ARMISTICE_MIND_BIN "${ARMISTICE_LLAMA_ROOT}/bin")
            set(ARMISTICE_DIFFUSION_BIN "${ARMISTICE_SD_ROOT}/bin")
        endif()
    else()
        set(ARMISTICE_MIND_BIN "${CMAKE_BINARY_DIR}/runtime/${flavor}/llama")
        set(ARMISTICE_DIFFUSION_BIN "${CMAKE_BINARY_DIR}/runtime/${flavor}/diffusion")
    endif()
endmacro()
