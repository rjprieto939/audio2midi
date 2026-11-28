cmake_minimum_required(VERSION 3.25)

# ==============================================================================
# Audio 2 MIDI
# Estructura inspirada en Pamplejuce (source/, tests/, librería SharedCode),
# pero JUCE y Catch2 se descargan con FetchContent (sin submódulos git), así el
# repo compila en GitHub Actions (Windows / macOS) sin dependencias locales.
# ==============================================================================

# Nombre interno (sin espacios): también es el nombre del target de JUCE
set(PROJECT_NAME "Audio2Midi")

# Nombre que verá el DAW (puede tener espacios)
set(PRODUCT_NAME "Audio 2 MIDI")

set(COMPANY_NAME "RJ Prieto Audio")
set(BUNDLE_ID "com.rjprieto.audio2midi")

# Formatos a compilar. Standalone sirve para pruebas rápidas sin DAW.
set(FORMATS VST3 Standalone)

# macOS: binario universal y versión mínima (debe ir antes de project())
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()

# La versión vive en el archivo VERSION (lo usan también el instalador y el CI)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" CURRENT_VERSION LIMIT_COUNT 1)

project(${PROJECT_NAME} VERSION ${CURRENT_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Windows: runtime estático (no requiere instalar Visual C++ Redistributable)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ------------------------------------------------------------------------------
# Dependencias
# ------------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.6
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# ------------------------------------------------------------------------------
# Plugin
# Ver docs/CMake API.md en el repo de JUCE para todas las opciones
# ------------------------------------------------------------------------------
juce_add_plugin("${PROJECT_NAME}"
    COMPANY_NAME                "${COMPANY_NAME}"
    BUNDLE_ID                   "${BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE    Rjpa
    PLUGIN_CODE                 A2Md
    FORMATS                     ${FORMATS}
    PRODUCT_NAME                "${PRODUCT_NAME}"

    # Efecto de audio que además produce MIDI
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE

    VST3_CATEGORIES             Fx Analyzer
    COPY_PLUGIN_AFTER_BUILD     FALSE)

# Código compartido entre el plugin y los tests (patrón de Pamplejuce, evita ODR)
add_library(SharedCode INTERFACE)

file(GLOB_RECURSE SourceFiles CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/source/*.h")
target_sources(SharedCode INTERFACE ${SourceFiles})
target_include_directories(SharedCode INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/source")

target_compile_definitions(SharedCode
    INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0

    # Lectura de MP3 (además de WAV, AIFF, FLAC y Ogg que vienen por defecto)
    JUCE_USE_MP3AUDIOFORMAT=1

    PRODUCT_NAME_WITHOUT_VERSION="${PRODUCT_NAME}"
    VERSION="${PROJECT_VERSION}")

# Los literales con acentos se leen como UTF-8 (MSVC usa la página de códigos local por defecto)
target_compile_options(SharedCode INTERFACE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(SharedCode
    INTERFACE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

target_link_libraries("${PROJECT_NAME}"
    PRIVATE
    SharedCode
    juce::juce_recommended_lto_flags)

# ------------------------------------------------------------------------------
# Tests (Catch2): cmake -DA2M_BUILD_TESTS=ON
# ------------------------------------------------------------------------------
option(A2M_BUILD_TESTS "Build the Catch2 test target" OFF)

if(A2M_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.16.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(Catch2)

    file(GLOB_RECURSE TestFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
    add_executable(Tests ${TestFiles})

    # Los tests instancian el processor fuera de un wrapper de plugin, así que
    # necesitan los macros JucePlugin_* del target del plugin
    target_include_directories(Tests PRIVATE
        $<TARGET_PROPERTY:${PROJECT_NAME},INCLUDE_DIRECTORIES>
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_compile_definitions(Tests PRIVATE
        $<TARGET_PROPERTY:${PROJECT_NAME},COMPILE_DEFINITIONS>
        JUCE_MODAL_LOOPS_PERMITTED=1)

    target_link_libraries(Tests PRIVATE SharedCode Catch2::Catch2)

    include(CTest)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
    include(Catch)
    catch_discover_tests(Tests DISCOVERY_MODE PRE_TEST)
endif()
