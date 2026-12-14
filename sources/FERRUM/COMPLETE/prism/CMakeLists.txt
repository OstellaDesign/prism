cmake_minimum_required(VERSION 3.21)
project(Prism LANGUAGES CXX C)

include("${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_source_config.cmake")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(PRISM_STATIC "Build with static Qt6" OFF)

if(PRISM_STATIC)
    armistice_select_qt(TRUE)
    set(QT_SKIP_AUTO_PLUGIN_INCLUSION TRUE)
else()
    armistice_select_qt(FALSE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
armistice_capture_qt_prefix()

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

target_include_directories(prism PRIVATE
    src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include
)

if(PRISM_STATIC)
    target_compile_definitions(prism PRIVATE QT_STATICPLUGIN)
    target_link_libraries(prism PRIVATE armistice_core dwmapi)
    set_property(TARGET prism PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    set_property(TARGET armistice_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    set_property(TARGET armistice_engine PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")

    set(QTS "${ARMISTICE_QT_ROOT}")
    # Prism ingests user-provided images: JPEG support matters. The WHOLEARCHIVE
    # keeps the qjpeg plugin linked into the static exe.
    target_link_options(prism PRIVATE
        /WHOLEARCHIVE:${QTS}/plugins/platforms/qwindows.lib
        /WHOLEARCHIVE:${QTS}/plugins/styles/qmodernwindowsstyle.lib
        /WHOLEARCHIVE:${QTS}/plugins/imageformats/qico.lib
        /WHOLEARCHIVE:${QTS}/plugins/imageformats/qjpeg.lib
    )
    target_link_libraries(prism PRIVATE
        ${QTS}/plugins/platforms/qwindows.lib
        ${QTS}/plugins/styles/qmodernwindowsstyle.lib
        ${QTS}/plugins/imageformats/qico.lib
        ${QTS}/plugins/imageformats/qjpeg.lib
        ${QTS}/lib/Qt6BundledFreetype.lib
        ${QTS}/lib/Qt6BundledHarfbuzz.lib
        ${QTS}/lib/Qt6BundledLibpng.lib
        ${QTS}/lib/Qt6BundledZLIB.lib
        ${QTS}/lib/Qt6BundledPcre2.lib
        ${QTS}/lib/Qt6BundledLibjpeg.lib
        winspool uxtheme imm32 winmm d3d11 dxgi dxguid dwrite opengl32
        uiautomationcore shcore shlwapi setupapi d3d9 wtsapi32
    )
else()
    target_link_libraries(prism PRIVATE armistice_core dwmapi)
endif()

target_compile_definitions(prism PRIVATE NOMINMAX)
target_compile_options(prism PRIVATE
    /Zc:__cplusplus /permissive- /W3 /utf-8 /O2 /fp:fast
)
# NOTE: OpenMP intentionally disabled — k-means runs fast enough serial,
# and keeping the exe libomp-free preserves naked-Windows compatibility.

include(CTest)
if(BUILD_TESTING)
    add_executable(prism_palette_test tests/prism_palette_test.cpp src/prism_engine.cpp)
    target_include_directories(prism_palette_test PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include)
    get_target_property(PRISM_TEST_LIBRARIES prism LINK_LIBRARIES)
    target_link_libraries(prism_palette_test PRIVATE ${PRISM_TEST_LIBRARIES})
    target_compile_options(prism_palette_test PRIVATE /utf-8)
    target_compile_definitions(prism_palette_test PRIVATE NOMINMAX)
    if(PRISM_STATIC)
        target_compile_definitions(prism_palette_test PRIVATE QT_STATICPLUGIN)
        set_property(TARGET prism_palette_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
        target_link_libraries(prism_palette_test PRIVATE ${QTS}/plugins/platforms/qoffscreen.lib)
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
        target_compile_definitions(prism_export_ownership_test PRIVATE QT_STATICPLUGIN)
        set_property(TARGET prism_export_ownership_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
        target_link_libraries(prism_export_ownership_test PRIVATE ${QTS}/plugins/platforms/qoffscreen.lib)
    endif()
    add_test(NAME prism.export_ownership COMMAND prism_export_ownership_test)
    set_tests_properties(prism.export_ownership PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${ARMISTICE_QT_ROOT}/bin")
endif()
