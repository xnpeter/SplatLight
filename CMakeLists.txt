cmake_minimum_required(VERSION 3.24)
project(SplatLight VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui GuiPrivate Widgets Concurrent ShaderTools)
qt_add_executable(SplatLight MACOSX_BUNDLE
    src/main.cpp src/model.cpp src/model.h src/viewport.cpp src/viewport.h
    src/widgets.cpp src/widgets.h src/mainwindow.cpp src/mainwindow.h
    src/gpusort.cpp src/gpusort.h src/visibility.cpp src/preview.cpp src/preview.h)
target_link_libraries(SplatLight PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
qt_add_shaders(SplatLight "splat_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
    shaders/sort_scatter.comp shaders/sort_output.comp)
set_target_properties(SplatLight PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "studio.splatlight.prototype"
    MACOSX_BUNDLE_BUNDLE_NAME "SplatLight"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
    WIN32_EXECUTABLE TRUE)
if(MSVC)
    target_compile_options(SplatLight PRIVATE /W4 /utf-8)
else()
    target_compile_options(SplatLight PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
include(CTest)
if(BUILD_TESTING)
    qt_add_executable(splatlight_tests tests/test_core.cpp src/model.cpp src/model.h)
    target_link_libraries(splatlight_tests PRIVATE Qt6::Gui)
    add_test(NAME core COMMAND splatlight_tests)
    qt_add_executable(splatlight_visibility_tests tests/test_visibility.cpp src/visibility.cpp)
    target_link_libraries(splatlight_visibility_tests PRIVATE Qt6::Gui)
    add_test(NAME visibility COMMAND splatlight_visibility_tests)
    qt_add_executable(sl_gpu_sort_tests tests/test_gpusort.cpp src/gpusort.cpp src/gpusort.h)
    target_link_libraries(sl_gpu_sort_tests PRIVATE Qt6::Gui Qt6::GuiPrivate)
    qt_add_shaders(sl_gpu_sort_tests "gpu_sort_test_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12
        FILES shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
        shaders/sort_scatter.comp shaders/sort_output.comp)
    add_test(NAME gpu_sort COMMAND sl_gpu_sort_tests)
    set_tests_properties(gpu_sort PROPERTIES SKIP_RETURN_CODE 77)
    qt_add_executable(sl_preview_tests tests/test_preview.cpp src/preview.cpp src/preview.h)
    target_link_libraries(sl_preview_tests PRIVATE Qt6::Gui Qt6::GuiPrivate)
    qt_add_shaders(sl_preview_tests "preview_test_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12 FILES shaders/preview.vert shaders/preview.frag)
    add_test(NAME preview_lifecycle COMMAND sl_preview_tests)
    set_tests_properties(preview_lifecycle PROPERTIES SKIP_RETURN_CODE 77)
endif()

# Manual real-GPU benchmark; not a headless CTest.
qt_add_executable(splatlight_bench tests/bench_viewport.cpp src/model.cpp src/viewport.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp)
target_include_directories(splatlight_bench PRIVATE src)
target_link_libraries(splatlight_bench PRIVATE Qt6::Widgets Qt6::GuiPrivate)
qt_add_shaders(splatlight_bench "bench_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
    shaders/sort_scatter.comp shaders/sort_output.comp)

qt_add_executable(splatlight_verify tests/verify_viewport.cpp src/model.cpp src/viewport.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp)
target_include_directories(splatlight_verify PRIVATE src)
target_link_libraries(splatlight_verify PRIVATE Qt6::Widgets Qt6::GuiPrivate)
qt_add_shaders(splatlight_verify "verify_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
    shaders/sort_scatter.comp shaders/sort_output.comp)
