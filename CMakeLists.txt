cmake_minimum_required(VERSION 3.22)

project(TheUmbrella VERSION 0.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: the C++ runtime built into the program, so it runs on any PC without installing Microsoft's runtime first
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)   # the same objects go into the program and the plugin

enable_testing()
include(FetchContent)

# TheUmbrella itself is part of Modular DAW: its panel, capture, X-ray, IRs and test guitar come from there (pinned), so
# there is one copy of the code. A fix is made there, and comes along here at the next pin.
FetchContent_Declare(ModularDaw
    GIT_REPOSITORY https://github.com/rockymountainmusicman/ModularDaw.git
    GIT_TAG 291e357e82897692c1b5ecef87312d2b1c74ca79)
# The Workshop (Umberfield's effect rack), built in, so a chain can be made of our own effects. The same pin as Modular DAW's.
# Move the two pins together: from ModularDaw 5170b0f on, the NAM insert needs The Workshop at 5332f4d or later.
FetchContent_Declare(TheWorkshop
    GIT_REPOSITORY https://github.com/rockymountainmusicman/theworkshop.git
    GIT_TAG 7506a624cd5d43de07ee97b63e06c8ffc6bd8715)
# NeuralAmpModelerCore, to play NAMs (pinned; only its Eigen submodule is needed)
FetchContent_Declare(NeuralAmpModelerCore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG 98e6836298529c130241c3a54fc990a2c841f3ec
    GIT_SUBMODULES Dependencies/eigen)
foreach(part ModularDaw TheWorkshop NeuralAmpModelerCore)
    FetchContent_GetProperties(${part})
    string(TOLOWER ${part} lower)
    if(NOT ${lower}_POPULATED)
        FetchContent_Populate(${part})   # the files only: their own programs aren't built here
    endif()
endforeach()
set(DAW "${modulardaw_SOURCE_DIR}")

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

file(GLOB_RECURSE NAM_CORE_SRC ${neuralampmodelercore_SOURCE_DIR}/NAM/*.cpp)
add_library(nam_core OBJECT ${NAM_CORE_SRC})
target_include_directories(nam_core SYSTEM PUBLIC
    ${neuralampmodelercore_SOURCE_DIR}
    ${neuralampmodelercore_SOURCE_DIR}/Dependencies/eigen
    ${neuralampmodelercore_SOURCE_DIR}/Dependencies/nlohmann)
target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT)
if(MSVC)
    target_compile_options(nam_core PRIVATE /bigobj /O2)
else()
    target_compile_options(nam_core PRIVATE -O2 -w)
endif()

include(${theworkshop_SOURCE_DIR}/cmake/WorkshopChain.cmake)

# the emblem, the fonts and the training notebook
juce_add_binary_data(MdawAssets
    HEADER_NAME MdawAssets.h
    NAMESPACE MdawAssets
    SOURCES ${DAW}/Resources/umbrella/umberfield.png ${DAW}/Resources/umbrella/TheUmbrella.ipynb
        ${DAW}/Resources/umbrella/Limelight.ttf ${DAW}/Resources/umbrella/ZillaSlab-Medium.ttf ${DAW}/Resources/umbrella/ZillaSlab-Bold.ttf)

set(UMBRELLA_MODULES MdawAssets nam_core juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    juce::juce_audio_formats juce::juce_audio_devices juce::juce_gui_basics)

juce_add_gui_app(TheUmbrella
    PRODUCT_NAME "TheUmbrella"
    COMPANY_NAME "Umberfield Audio"
    BUNDLE_ID com.ufxaudio.theumbrella
    MICROPHONE_PERMISSION_ENABLED TRUE   # the Mac asks once; without this it records silence
    MICROPHONE_PERMISSION_TEXT "TheUmbrella needs your audio inputs to capture your gear."
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/icon-small.png")
target_sources(TheUmbrella PRIVATE Source/Main.cpp)
target_include_directories(TheUmbrella PRIVATE "${DAW}/Source" "${theworkshop_SOURCE_DIR}/Source/effects")
workshop_add_chain(TheUmbrella)
target_compile_definitions(TheUmbrella PRIVATE
    MDAW_EDITION=7
    MDAW_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_APPLICATION_NAME_STRING="TheUmbrella"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(TheUmbrella PRIVATE ${UMBRELLA_MODULES}
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# the same panel as a plugin: VST3, and an Audio Unit on the Mac
juce_add_plugin(TheUmbrellaPlugin
    PRODUCT_NAME "TheUmbrella"
    COMPANY_NAME "Umberfield Audio"
    BUNDLE_ID com.ufxaudio.theumbrella.plugin
    PLUGIN_MANUFACTURER_CODE uFx1
    PLUGIN_CODE Umbr
    FORMATS VST3 AU
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/icon-small.png")
target_sources(TheUmbrellaPlugin PRIVATE Source/Plugin.cpp)
target_include_directories(TheUmbrellaPlugin PRIVATE "${DAW}/Source" "${theworkshop_SOURCE_DIR}/Source/effects")
workshop_add_chain(TheUmbrellaPlugin)
target_compile_definitions(TheUmbrellaPlugin PUBLIC
    MDAW_EDITION=7
    MDAW_PLUGIN=1
    MDAW_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TheUmbrellaPlugin PRIVATE ${UMBRELLA_MODULES}
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# the plugin in a pretend DAW: a loop through another channel, two copies on threads of their own, and a song that jumps
juce_add_console_app(PluginTest PRODUCT_NAME "PluginTest")
target_sources(PluginTest PRIVATE tests/PluginTest.cpp Source/Plugin.cpp)
target_include_directories(PluginTest PRIVATE Source "${DAW}/Source" "${theworkshop_SOURCE_DIR}/Source/effects")
target_compile_definitions(PluginTest PRIVATE MDAW_EDITION=7 MDAW_PLUGIN=1 THEUMBRELLA_TEST=1 MDAW_VERSION="${PROJECT_VERSION}" MDAW_NO_WORKSHOP=1
    JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1)
target_link_libraries(PluginTest PRIVATE ${UMBRELLA_MODULES} PUBLIC juce::juce_recommended_config_flags)
add_test(NAME PluginTest COMMAND PluginTest)

# TheUmbrella's own checks, from Modular DAW: the recording checks, X-ray, IRs, test guitar, plugin chain and saved captures
juce_add_console_app(UmbrellaTest PRODUCT_NAME "UmbrellaTest")
target_sources(UmbrellaTest PRIVATE "${DAW}/tests/UmbrellaTest.cpp")
target_include_directories(UmbrellaTest PRIVATE "${DAW}/Source" "${theworkshop_SOURCE_DIR}/Source/effects")
target_compile_definitions(UmbrellaTest PRIVATE MDAW_EDITION=7 JUCE_MODAL_LOOPS_PERMITTED=1 MDAW_NO_WORKSHOP=1 JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 MDAW_NAM_EXAMPLE="${neuralampmodelercore_SOURCE_DIR}/example_models/wavenet.nam")
juce_generate_juce_header(UmbrellaTest)
target_link_libraries(UmbrellaTest PRIVATE ${UMBRELLA_MODULES} PUBLIC juce::juce_recommended_config_flags)
add_test(NAME UmbrellaTest COMMAND UmbrellaTest)

# Windows: ASIO, from the SDK files in Modular DAW's repository, and the Windows drivers with exclusive mode for low latency
if(WIN32)
    target_compile_definitions(TheUmbrella PRIVATE JUCE_WASAPI_EXCLUSIVE=1)
    file(GLOB_RECURSE ASIO_HDR "${DAW}/asiosdk/*iasiodrv.h")
    if(ASIO_HDR)
        list(GET ASIO_HDR 0 ASIO_FIRST)
        get_filename_component(ASIO_DIR "${ASIO_FIRST}" DIRECTORY)
        set(ASIO_PATCHED "${CMAKE_BINARY_DIR}/asio_patched")
        file(REMOVE_RECURSE "${ASIO_PATCHED}")
        file(MAKE_DIRECTORY "${ASIO_PATCHED}")
        file(GLOB ASIO_COPY "${ASIO_DIR}/asio*.h" "${ASIO_DIR}/iasiodrv.h" "${ASIO_DIR}/combase.h" "${ASIO_DIR}/wxdebug.h")
        file(COPY ${ASIO_COPY} DESTINATION "${ASIO_PATCHED}")
        if(EXISTS "${ASIO_PATCHED}/asio.h")
            file(READ "${ASIO_PATCHED}/asio.h" ASIO_TEXT)
            string(REPLACE "typedef int32_t ASIOInt32;"   "typedef long ASIOInt32;"           ASIO_TEXT "${ASIO_TEXT}")
            string(REPLACE "typedef uint32_t ASIOUInt32;" "typedef unsigned long ASIOUInt32;" ASIO_TEXT "${ASIO_TEXT}")
            file(WRITE "${ASIO_PATCHED}/asio.h" "${ASIO_TEXT}")
        endif()
        target_compile_definitions(TheUmbrella PRIVATE JUCE_ASIO=1 IEEE754_64FLOAT=1 NATIVE_INT64=0)
        target_include_directories(TheUmbrella PRIVATE "${ASIO_PATCHED}")
        message(STATUS "ASIO enabled")
    else()
        message(FATAL_ERROR "The ASIO files are missing from Modular DAW's repository")
    endif()
endif()
