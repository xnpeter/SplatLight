cmake_minimum_required(VERSION 3.24)
project(SplatLight VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui GuiPrivate Widgets Concurrent ShaderTools)
qt_add_executable(SplatLight MACOSX_BUNDLE
    src/main.cpp src/project.cpp src/project.h src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/model.h src/viewport.cpp src/renderparameters.cpp src/viewport.h
    src/widgets.cpp src/widgets.h src/mainwindow.cpp src/mainwindow_selection.cpp src/mainwindow.h
    src/gpusort.cpp src/gpusort.h src/visibility.cpp src/preview.cpp src/preview.h src/windowgizmo.cpp src/windowgizmo.h src/scopes.cpp src/scopes.h)
target_compile_definitions(SplatLight PRIVATE SPLATLIGHT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(SplatLight PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
qt_add_shaders(SplatLight "splat_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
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
option(SPLATLIGHT_BUILD_SH3_EXPERIMENT "Build isolated SH3 bake/Window research tools" OFF)
if(SPLATLIGHT_BUILD_SH3_EXPERIMENT)
    qt_add_executable(splatlight_sh3_bake experiments/sh3_bake/main.cpp experiments/sh3_bake/bake.cpp
        src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp)
    target_include_directories(splatlight_sh3_bake PRIVATE src experiments/sh3_bake)
    target_link_libraries(splatlight_sh3_bake PRIVATE Qt6::Gui)
    if(BUILD_TESTING)
        qt_add_executable(sl_sh3_bake_tests experiments/sh3_bake/test_bake.cpp experiments/sh3_bake/bake.cpp
            src/model.cpp src/selection.cpp src/shbake.cpp src/project.cpp src/colortransform.cpp)
        target_include_directories(sl_sh3_bake_tests PRIVATE src experiments/sh3_bake)
        target_link_libraries(sl_sh3_bake_tests PRIVATE Qt6::Gui)
        add_test(NAME sh3_bake_experiment COMMAND sl_sh3_bake_tests)
    endif()
endif()
if(BUILD_TESTING)
    qt_add_executable(sl_colortransform_tests tests/test_colortransform.cpp src/colortransform.cpp)
    target_include_directories(sl_colortransform_tests PRIVATE src)
    target_link_libraries(sl_colortransform_tests PRIVATE Qt6::Gui)
    add_test(NAME color_transform COMMAND sl_colortransform_tests)
    qt_add_executable(splatlight_tests tests/test_core.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/model.h)
    target_link_libraries(splatlight_tests PRIVATE Qt6::Gui)
    add_test(NAME core COMMAND splatlight_tests)
    qt_add_executable(sl_project_tests tests/test_project.cpp src/project.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp)
    target_link_libraries(sl_project_tests PRIVATE Qt6::Gui)
    target_compile_definitions(sl_project_tests PRIVATE PROJECT_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    add_test(NAME project_codec COMMAND sl_project_tests)
    qt_add_executable(sl_renderparameter_tests tests/test_renderparameters.cpp src/renderparameters.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp)
    target_link_libraries(sl_renderparameter_tests PRIVATE Qt6::Gui)
    add_test(NAME render_parameters COMMAND sl_renderparameter_tests)
    qt_add_executable(sl_parameter_tests tests/test_parametercontrol.cpp src/widgets.cpp src/widgets.h src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/model.h)
    target_link_libraries(sl_parameter_tests PRIVATE Qt6::Widgets)
    add_test(NAME parameter_control COMMAND sl_parameter_tests)
    qt_add_executable(sl_scopeswidget_tests tests/test_scopeswidget.cpp src/widgets.cpp src/widgets.h src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/model.h)
    target_link_libraries(sl_scopeswidget_tests PRIVATE Qt6::Widgets)
    add_test(NAME scopes_widget COMMAND sl_scopeswidget_tests)
    set_tests_properties(scopes_widget PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    set_tests_properties(parameter_control PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    qt_add_executable(splatlight_visibility_tests tests/test_visibility.cpp src/visibility.cpp)
    target_link_libraries(splatlight_visibility_tests PRIVATE Qt6::Gui)
    add_test(NAME visibility COMMAND splatlight_visibility_tests)
    qt_add_executable(sl_gpu_sort_tests tests/test_gpusort.cpp src/gpusort.cpp src/gpusort.h)
    target_link_libraries(sl_gpu_sort_tests PRIVATE Qt6::Gui Qt6::GuiPrivate Qt6::Concurrent)
    qt_add_shaders(sl_gpu_sort_tests "gpu_sort_test_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12
        FILES shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
        shaders/sort_scatter.comp shaders/sort_output.comp)
    add_test(NAME gpu_sort COMMAND sl_gpu_sort_tests)
    set_tests_properties(gpu_sort PROPERTIES SKIP_RETURN_CODE 77)
    qt_add_executable(sl_scopes_tests tests/test_scopes.cpp src/scopes.cpp src/scopes.h)
    target_link_libraries(sl_scopes_tests PRIVATE Qt6::Gui Qt6::GuiPrivate Qt6::Concurrent)
    qt_add_shaders(sl_scopes_tests "scopes_test_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12 FILES shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp)
    add_test(NAME scopes COMMAND sl_scopes_tests)
    set_tests_properties(scopes PROPERTIES SKIP_RETURN_CODE 77)
    qt_add_executable(sl_preview_tests tests/test_preview.cpp src/preview.cpp src/preview.h)
    target_link_libraries(sl_preview_tests PRIVATE Qt6::Gui Qt6::GuiPrivate Qt6::Concurrent)
    qt_add_shaders(sl_preview_tests "preview_test_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12 FILES shaders/preview.vert shaders/preview.frag)
    add_test(NAME preview_lifecycle COMMAND sl_preview_tests)
    set_tests_properties(preview_lifecycle PROPERTIES SKIP_RETURN_CODE 77)
    qt_add_executable(sl_windowgizmo_tests tests/test_windowgizmo.cpp src/windowgizmo.cpp src/windowgizmo.h
        src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/viewport.cpp src/renderparameters.cpp src/viewport.h src/visibility.cpp src/gpusort.cpp src/preview.cpp src/scopes.cpp)
    target_link_libraries(sl_windowgizmo_tests PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
    qt_add_shaders(sl_windowgizmo_tests "windowgizmo_test_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12
        FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
        shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
        shaders/sort_scatter.comp shaders/sort_output.comp)
    add_test(NAME windowgizmo COMMAND sl_windowgizmo_tests)
    set_tests_properties(windowgizmo PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Manual real-GPU benchmark; not a headless CTest.
qt_add_executable(splatlight_bench tests/bench_viewport.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/viewport.cpp src/renderparameters.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp src/windowgizmo.cpp src/scopes.cpp)
target_include_directories(splatlight_bench PRIVATE src)
target_link_libraries(splatlight_bench PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
qt_add_shaders(splatlight_bench "bench_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
    shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
    shaders/sort_scatter.comp shaders/sort_output.comp)

# Full-resolution scope throughput in the actual animated viewport.
qt_add_executable(splatlight_scopes_bench tests/bench_scopes_viewport.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/viewport.cpp src/renderparameters.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp src/windowgizmo.cpp src/scopes.cpp)
target_include_directories(splatlight_scopes_bench PRIVATE src)
target_link_libraries(splatlight_scopes_bench PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
qt_add_shaders(splatlight_scopes_bench "scopes_bench_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
    shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
    shaders/sort_scatter.comp shaders/sort_output.comp)

qt_add_executable(splatlight_verify tests/verify_viewport.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/viewport.cpp src/renderparameters.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp src/windowgizmo.cpp src/scopes.cpp)
target_include_directories(splatlight_verify PRIVATE src)
target_link_libraries(splatlight_verify PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
qt_add_shaders(splatlight_verify "verify_shaders" PREFIX "/shaders" BASE "shaders"
    GLSL "440" HLSL 50 MSL 12
    FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
    shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
    shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp
    shaders/sort_scatter.comp shaders/sort_output.comp)

# qt_add_shaders / qsb depfiles track the shared colortransform.glsl include.

if(SPLATLIGHT_BUILD_SH3_EXPERIMENT)
    qt_add_executable(splatlight_full_bake experiments/sh3_bake/full_bake.cpp experiments/sh3_bake/bake.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/project.cpp)
    target_include_directories(splatlight_full_bake PRIVATE src experiments/sh3_bake)
    target_link_libraries(splatlight_full_bake PRIVATE Qt6::Gui Qt6::Concurrent)
    qt_add_executable(splatlight_render_project experiments/sh3_bake/render_project.cpp experiments/sh3_bake/verify_sh_preview.cpp experiments/sh3_bake/bake.cpp src/project.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp src/viewport.cpp src/renderparameters.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp src/windowgizmo.cpp src/scopes.cpp)
    target_include_directories(splatlight_render_project PRIVATE src)
    target_link_libraries(splatlight_render_project PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
    qt_add_shaders(splatlight_render_project "render_project_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12
        FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
        shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
        shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp shaders/sort_scatter.comp shaders/sort_output.comp)
endif()

# Headless access to the production exporter, also used by real-asset validation.
qt_add_executable(splatlight_export tools/export_project.cpp src/project.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp)
target_include_directories(splatlight_export PRIVATE src)
target_link_libraries(splatlight_export PRIVATE Qt6::Gui)

if(BUILD_TESTING)
    qt_add_executable(sl_selection_tests tests/test_selection.cpp src/model.cpp src/selection.cpp src/project.cpp src/shbake.cpp src/colortransform.cpp)
    target_include_directories(sl_selection_tests PRIVATE src)
    target_link_libraries(sl_selection_tests PRIVATE Qt6::Gui)
    add_test(NAME selection COMMAND sl_selection_tests)
endif()
if(BUILD_TESTING)
    qt_add_executable(sl_selection_gpu_tests tests/test_selection_gpu.cpp src/model.cpp src/selection.cpp src/shbake.cpp src/colortransform.cpp
        src/viewport.cpp src/renderparameters.cpp src/windowgizmo.cpp src/visibility.cpp src/gpusort.cpp src/preview.cpp src/scopes.cpp)
    target_include_directories(sl_selection_gpu_tests PRIVATE src)
    target_link_libraries(sl_selection_gpu_tests PRIVATE Qt6::Widgets Qt6::GuiPrivate Qt6::Concurrent)
    qt_add_shaders(sl_selection_gpu_tests "selection_gpu_shaders" PREFIX "/shaders" BASE "shaders"
        GLSL "440" HLSL 50 MSL 12
        FILES shaders/splat.vert shaders/splat.frag shaders/preview.vert shaders/preview.frag
        shaders/scopes_clear.comp shaders/scopes_accumulate.comp shaders/scopes_plot.comp
        shaders/sort_keys.comp shaders/sort_histogram.comp shaders/sort_prefix.comp shaders/sort_scatter.comp shaders/sort_output.comp)
    add_test(NAME selection_gpu COMMAND sl_selection_gpu_tests)
    set_tests_properties(selection_gpu PROPERTIES SKIP_RETURN_CODE 77)
endif()
