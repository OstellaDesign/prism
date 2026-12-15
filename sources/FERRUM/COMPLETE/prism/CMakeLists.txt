cmake_minimum_required(VERSION 3.21)
project(Prism LANGUAGES CXX C)

include("${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_source_config.cmake")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(PRISM_STATIC "Build with static Qt6" OFF)

if(PRISM_STATIC)
    armistice_select_qt(TRUE)
    # CORE tests copy this property, so use the static Release SDK's literal CRT.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
else()
    armistice_select_qt(FALSE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
armistice_capture_qt_prefix()

if(PRISM_STATIC)
    get_target_property(prism_qt_type Qt6::Core TYPE)
    if(NOT prism_qt_type STREQUAL "STATIC_LIBRARY")
        message(FATAL_ERROR "PRISM_STATIC requires a static Qt SDK built with the static MSVC runtime.")
    endif()
    set(prism_image_plugins Qt6::QICOPlugin Qt6::QJpegPlugin Qt6::QWebpPlugin Qt6::QTiffPlugin)
    set(prism_app_plugins Qt6::QWindowsIntegrationPlugin Qt6::QModernWindowsStylePlugin ${prism_image_plugins})
    foreach(plugin IN LISTS prism_app_plugins)
        if(NOT TARGET ${plugin})
            message(FATAL_ERROR "PRISM_STATIC requires the ${plugin} target in the Qt SDK.")
        endif()
    endforeach()
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE ${CMAKE_BINARY_DIR}/armistice_core)

set(PRISM_SOURCES
    src/main.cpp
    src/prism_studio.cpp
    src/prism_canvas.cpp
    src/prism_engine.cpp
)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_app_icon.cmake)
armistice_app_icon(prism PRISM_RC)
add_executable(prism WIN32 ${PRISM_SOURCES} ${PRISM_RC})
qt_add_resources(prism prism_icon
    PREFIX "/prism" BASE "${ARMISTICE_ICO_DIR}"
    FILES "${ARMISTICE_ICO_DIR}/prism.ico")

target_include_directories(prism PRIVATE
    src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include
)

target_link_libraries(prism PRIVATE armistice_core dwmapi)
if(PRISM_STATIC)
    qt6_import_plugins(prism NO_DEFAULT INCLUDE ${prism_app_plugins})
endif()

target_compile_definitions(prism PRIVATE NOMINMAX)
target_compile_options(prism PRIVATE
    /Zc:__cplusplus /permissive- /W3 /utf-8 /O2 /fp:fast
)
# NOTE: OpenMP intentionally disabled — k-means runs fast enough serial,
# and keeping the exe libomp-free preserves naked-Windows compatibility.

include(CTest)
if(BUILD_TESTING)
    if(PRISM_STATIC AND NOT TARGET Qt6::QOffscreenIntegrationPlugin)
        message(FATAL_ERROR "PRISM_STATIC tests require the Qt offscreen platform plugin.")
    endif()
    add_executable(prism_palette_test tests/prism_palette_test.cpp src/prism_engine.cpp)
    target_include_directories(prism_palette_test PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include)
    get_target_property(PRISM_TEST_LIBRARIES prism LINK_LIBRARIES)
    target_link_libraries(prism_palette_test PRIVATE ${PRISM_TEST_LIBRARIES})
    target_compile_options(prism_palette_test PRIVATE /utf-8)
    target_compile_definitions(prism_palette_test PRIVATE NOMINMAX)
    if(PRISM_STATIC)
        qt6_import_plugins(prism_palette_test NO_DEFAULT INCLUDE
            Qt6::QOffscreenIntegrationPlugin ${prism_image_plugins})
    endif()
    add_test(NAME prism.palette_export COMMAND prism_palette_test)
    set_tests_properties(prism.palette_export PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${ARMISTICE_QT_ROOT}/bin")
    add_executable(prism_export_ownership_test
        tests/prism_export_ownership_test.cpp src/prism_studio.cpp
        src/prism_canvas.cpp src/prism_engine.cpp)
    target_include_directories(prism_export_ownership_test PRIVATE src)
    target_link_libraries(prism_export_ownership_test PRIVATE ${PRISM_TEST_LIBRARIES})
    target_compile_definitions(prism_export_ownership_test PRIVATE NOMINMAX)
    target_compile_options(prism_export_ownership_test PRIVATE /utf-8 /W4)
    if(PRISM_STATIC)
        qt6_import_plugins(prism_export_ownership_test NO_DEFAULT INCLUDE
            Qt6::QOffscreenIntegrationPlugin ${prism_image_plugins})
    endif()
    add_test(NAME prism.export_ownership COMMAND prism_export_ownership_test)
    set_tests_properties(prism.export_ownership PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${ARMISTICE_QT_ROOT}/bin")
endif()
