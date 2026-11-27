cmake_minimum_required(VERSION 3.22)
project(MiawyResonator VERSION 0.6.24 LANGUAGES C CXX)
option(MS_ENABLE_VISAGE "Build the Visage editor with JUCE fallback" ${WIN32})
set(MS_VISAGE_SOURCE_DIR "" CACHE PATH "Local Visage checkout; empty fetches the pinned tag")
set(MS_VISAGE_GIT_TAG "f5b629238771bdb3e0d7d0a5b9485431b71e5472" CACHE STRING
    "Visage commit to fetch (the one P0-P4 were built and tested against; v1.0.0 = 5754ff8 is untested)")
if(MS_ENABLE_VISAGE)
    # Visage requires C++20 (cxx_std_20 is PUBLIC on its target); build the whole plugin with it.
    set(CMAKE_CXX_STANDARD 20)
else()
    set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()
set(JUCE_PATH "" CACHE PATH "Path to a JUCE source tree")
if(JUCE_PATH STREQUAL "" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "JUCE source tree" FORCE)
endif()
if(JUCE_PATH STREQUAL "" OR NOT EXISTS "${JUCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "Supply -DJUCE_PATH=/path/to/JUCE, or place JUCE in <repo>/JUCE")
endif()
cmake_path(ABSOLUTE_PATH JUCE_PATH NORMALIZE OUTPUT_VARIABLE TONAL_JUCE_PATH)
add_subdirectory("${TONAL_JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
option(TONAL_COPY_PLUGIN_AFTER_BUILD "Install plugins in the system plugin directory" OFF)
option(TONAL_BUILD_LEGACY_FLAGSHIP "Build the archived Tonal Effect Processor and its old tests" OFF)
set(TONAL_PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND TONAL_PLUGIN_FORMATS AU)
endif()
option(TONAL_ENABLE_AAX "Build AAX using a separately licensed Avid SDK" OFF)
set(TONAL_AAX_SDK_PATH "" CACHE PATH "Licensed Avid AAX SDK")
if(TONAL_ENABLE_AAX)
    if(NOT (WIN32 OR APPLE) OR TONAL_AAX_SDK_PATH STREQUAL "")
        message(FATAL_ERROR "AAX requires Windows/macOS and TONAL_AAX_SDK_PATH")
    endif()
    juce_set_aax_sdk_path("${TONAL_AAX_SDK_PATH}")
    list(APPEND TONAL_PLUGIN_FORMATS AAX)
endif()
include(CTest)
# The active product contains both engines in one parallel resonator.
juce_add_plugin(MiawyResonator
    COMPANY_NAME "EXCILLEX"
    BUNDLE_ID "com.miawy.resonator"
    PLUGIN_MANUFACTURER_CODE Miaw
    PLUGIN_CODE Rmdl
    PRODUCT_NAME "MASTER SPARK"
    VERSION ${PROJECT_VERSION}
    FORMATS ${TONAL_PLUGIN_FORMATS}
    VST3_CATEGORIES Fx Resonator
    NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE IS_SYNTH FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${TONAL_COPY_PLUGIN_AFTER_BUILD})
set(MS_BINARY_ASSETS
    Resources/fonts/Inter-Medium.ttf
    Resources/icons/bypass.svg
    Resources/icons/freeze.svg
    Resources/icons/link.svg
    Resources/icons/reset_settings.svg
    Resources/icons/save.svg)
if(MS_ENABLE_VISAGE)
    # v3 design needs a bold weight; Visage cannot synthesise bold. Only the Visage build embeds it.
    list(APPEND MS_BINARY_ASSETS Resources/fonts/Inter-SemiBold.ttf)
endif()
juce_add_binary_data(MiawyResonatorAssets
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${MS_BINARY_ASSETS})

target_sources(MiawyResonator PRIVATE
    plugins/DualResonator/DualResonatorProcessor.cpp
    plugins/DualResonator/DualResonatorEditor.cpp
    plugins/DualResonator/ResonatorLookAndFeel.cpp
    plugins/DualResonator/ParameterControl.cpp
    plugins/DualResonator/PresetLibrary.cpp
    plugins/DualResonator/ui/model/ControlModel.cpp
    plugins/DualResonator/ui/model/EditorModel.cpp
    plugins/DualResonator/NativeValueEditor.cpp
    plugins/DualResonator/ResochordParameters.cpp
    plugins/DualResonator/ModalParameters.cpp
    src/dsp/Resochord.cpp src/dsp/ModalSynth.cpp
    src/dsp/StringResonator.cpp src/dsp/GridMembrane.cpp
    src/dsp/EffectProcessor.cpp)
if(NOT MS_ENABLE_VISAGE)
    target_sources(MiawyResonator PRIVATE src/dsp/ScaleQuantizer.cpp)
endif()
target_include_directories(MiawyResonator PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/DualResonator")
target_compile_definitions(MiawyResonator PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
# Keep module implementation private to the shared-code library, so wrappers
# and contract tests do not compile the entire JUCE framework again.
target_link_libraries(MiawyResonator PRIVATE MiawyResonatorAssets juce::juce_audio_utils
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(MS_ENABLE_VISAGE)
    if(NOT WIN32)
        message(FATAL_ERROR "MS_ENABLE_VISAGE is only available on Windows")
    endif()
    include(FetchContent)
    if(MS_VISAGE_SOURCE_DIR STREQUAL "")
        FetchContent_Declare(visage GIT_REPOSITORY https://github.com/VitalAudio/visage.git
            GIT_TAG ${MS_VISAGE_GIT_TAG})   # full history: a pinned commit cannot be fetched shallow
    else()
        FetchContent_Declare(visage SOURCE_DIR "${MS_VISAGE_SOURCE_DIR}")
    endif()
    FetchContent_MakeAvailable(visage)
    # Visage's own sources stay outside this file; only ui/visage_shell/ includes its headers.
    add_library(MasterSparkVisageUi STATIC
        plugins/DualResonator/ui/visage_shell/VisageView.cpp
        plugins/DualResonator/ui/visage_shell/Shell.cpp
        plugins/DualResonator/ui/visage_shell/ResochordPage.cpp
        plugins/DualResonator/ui/visage_shell/ModalPage.cpp
        plugins/DualResonator/ui/visage_shell/MasterPage.cpp
        src/dsp/ScaleQuantizer.cpp
        plugins/DualResonator/ui/visage_shell/kit/Painter.cpp
        plugins/DualResonator/ui/visage_shell/kit/Widgets.cpp
        plugins/DualResonator/ui/visage_shell/kit/KitBoard.cpp)
    target_include_directories(MasterSparkVisageUi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/plugins/DualResonator/ui"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(MasterSparkVisageUi PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(MasterSparkVisageUi PRIVATE visage)
    target_compile_features(MasterSparkVisageUi PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(MasterSparkVisageUi PRIVATE /utf-8)
    endif()
    target_sources(MiawyResonator PRIVATE plugins/DualResonator/ui/VisageHostComponent.cpp
        plugins/DualResonator/ui/ControlModelBinding.cpp)
    target_compile_definitions(MiawyResonator PUBLIC MS_ENABLE_VISAGE=1)
    target_link_libraries(MiawyResonator PRIVATE MasterSparkVisageUi)
    # Offscreen render of the Visage shell to PNG (D3D11; on GPU-less CI use WARP).
    add_executable(MasterSparkVisageSnapshot tools/visage_snapshot/main.cpp)
    target_link_libraries(MasterSparkVisageSnapshot PRIVATE MasterSparkVisageUi MiawyResonatorAssets visage)
    if(BUILD_TESTING)
        add_test(NAME visage_shell_snapshots COMMAND MasterSparkVisageSnapshot
            "${CMAKE_BINARY_DIR}/Testing/visage-shell")
        # Headless gesture contract of the Visage kit widgets (no window, no GPU).
        add_executable(MasterSparkVisageKitTest tools/visage_kit_test/main.cpp)
        target_link_libraries(MasterSparkVisageKitTest PRIVATE MasterSparkVisageUi visage)
        add_test(NAME visage_kit_interaction COMMAND MasterSparkVisageKitTest)
    endif()
endif()
if(BUILD_TESTING)
    add_executable(ResonatorDynamicsLab tools/resonator_lab/dynamics/coupled_modes.cpp)
    target_compile_definitions(ResonatorDynamicsLab PRIVATE JUCE_USE_CURL=0)
    target_link_libraries(ResonatorDynamicsLab PRIVATE juce::juce_core juce::juce_recommended_config_flags)
    add_executable(ResonatorCpuSoak tools/resonator_lab/cpu_soak.cpp)
    add_executable(ResonatorEngineCpuAblation tools/resonator_lab/engine_cpu_ablation.cpp
        src/dsp/Resochord.cpp src/dsp/EffectProcessor.cpp src/dsp/ScaleQuantizer.cpp)
    target_include_directories(ResonatorEngineCpuAblation PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(ResonatorEngineCpuAblation PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(ResonatorEngineCpuAblation PRIVATE juce::juce_audio_processors)
    target_include_directories(ResonatorCpuSoak PRIVATE $<TARGET_PROPERTY:MiawyResonator,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ResonatorCpuSoak PRIVATE $<TARGET_PROPERTY:MiawyResonator,COMPILE_DEFINITIONS>)
    target_link_libraries(ResonatorCpuSoak PRIVATE MiawyResonator MiawyResonatorAssets)
    if(WIN32)
        target_link_libraries(ResonatorCpuSoak PRIVATE psapi)
    endif()
    add_executable(ResonatorResearchTest tools/resonator_lab/research.cpp
        tools/resonator_lab/modal_calibration/render_poles.cpp
        tools/resonator_lab/modal_calibration/render_positions.cpp)
    target_include_directories(ResonatorResearchTest PRIVATE $<TARGET_PROPERTY:MiawyResonator,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ResonatorResearchTest PRIVATE $<TARGET_PROPERTY:MiawyResonator,COMPILE_DEFINITIONS>)
    target_link_libraries(ResonatorResearchTest PRIVATE MiawyResonator MiawyResonatorAssets)
    add_test(NAME resonator_research_candidates COMMAND ResonatorResearchTest)
    add_executable(ResonatorMaturityContractTest tests/resonator_maturity_contract.cpp)
    target_include_directories(ResonatorMaturityContractTest PRIVATE $<TARGET_PROPERTY:MiawyResonator,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ResonatorMaturityContractTest PRIVATE $<TARGET_PROPERTY:MiawyResonator,COMPILE_DEFINITIONS>)
    target_link_libraries(ResonatorMaturityContractTest PRIVATE MiawyResonator MiawyResonatorAssets)
    add_test(NAME resonator_maturity_contract COMMAND ResonatorMaturityContractTest)
    add_test(NAME resonator_factory_presets COMMAND ResonatorMaturityContractTest --presets "${CMAKE_CURRENT_SOURCE_DIR}/presets/0.6.7")
    add_executable(ResonatorUiContractTest tests/resonator_ui_contract.cpp)
    target_include_directories(ResonatorUiContractTest PRIVATE
        $<TARGET_PROPERTY:MiawyResonator,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ResonatorUiContractTest PRIVATE
        $<TARGET_PROPERTY:MiawyResonator,COMPILE_DEFINITIONS>)
    target_link_libraries(ResonatorUiContractTest PRIVATE MiawyResonator MiawyResonatorAssets)
    add_test(NAME resonator_ui_contract COMMAND ResonatorUiContractTest
        "${CMAKE_BINARY_DIR}/Testing/resonator-ui")
    set_tests_properties(resonator_ui_contract PROPERTIES TIMEOUT 180 ENVIRONMENT "MASTER_SPARK_RENDERER=juce")
    add_executable(DualResonatorContractTest tests/dual_resonator_contract.cpp)
    target_include_directories(DualResonatorContractTest PRIVATE
        $<TARGET_PROPERTY:MiawyResonator,INCLUDE_DIRECTORIES>)
    target_compile_definitions(DualResonatorContractTest PRIVATE
        $<TARGET_PROPERTY:MiawyResonator,COMPILE_DEFINITIONS>)
    target_link_libraries(DualResonatorContractTest PRIVATE MiawyResonator MiawyResonatorAssets)
    add_test(NAME dual_resonator_contract COMMAND DualResonatorContractTest
        "${CMAKE_BINARY_DIR}/Testing/combined-screenshots")
    add_executable(ResochordStringContractTest tests/resochord_string_contract.cpp)
    target_include_directories(ResochordStringContractTest PRIVATE
        $<TARGET_PROPERTY:MiawyResonator,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ResochordStringContractTest PRIVATE
        $<TARGET_PROPERTY:MiawyResonator,COMPILE_DEFINITIONS>)
    target_link_libraries(ResochordStringContractTest PRIVATE MiawyResonator)
    add_test(NAME resochord_string_contract COMMAND ResochordStringContractTest
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/resochord-softness-20261020")
    foreach(pair IN ITEMS "Resochord;resochord_smoke;Resochord" "ModalSynth;physical_resonator_smoke;ModalSynth")
        list(GET pair 0 product)
        list(GET pair 1 test_source)
        list(GET pair 2 engine)
        add_executable(${product}EngineTest tests/${test_source}.cpp
            src/dsp/${engine}.cpp src/dsp/EffectProcessor.cpp src/dsp/ScaleQuantizer.cpp)
        target_include_directories(${product}EngineTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_compile_definitions(${product}EngineTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(${product}EngineTest PRIVATE juce::juce_audio_processors)
        add_test(NAME ${product}_engine COMMAND ${product}EngineTest)
    endforeach()
    target_sources(ModalSynthEngineTest PRIVATE src/dsp/StringResonator.cpp src/dsp/GridMembrane.cpp)
    # Reuse the generic VST3 host runner, now loading the single combined product.
    add_executable(SingleEffectHostTest tests/single_effect_host.cpp tools/resonator_lab/renderer.cpp)
    target_compile_definitions(SingleEffectHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1)
    target_link_libraries(SingleEffectHostTest PRIVATE juce::juce_audio_utils)
    add_dependencies(SingleEffectHostTest MiawyResonator_VST3)
    add_test(NAME combined_vst3_host COMMAND SingleEffectHostTest
        "${CMAKE_BINARY_DIR}/MiawyResonator_artefacts/$<CONFIG>/VST3/MASTER SPARK.vst3" "MASTER SPARK")
    set_tests_properties(dual_resonator_contract combined_vst3_host PROPERTIES TIMEOUT 180)
endif()
if(TONAL_BUILD_LEGACY_FLAGSHIP)
    include(cmake/LegacyFlagship.cmake)
endif()
