cmake_minimum_required(VERSION 3.22)
project(PrismaStrings VERSION 0.1.0 LANGUAGES C CXX)
if (APPLE)
  set(CMAKE_OSX_ARCHITECTURES arm64)          # Mac com chip Apple (M1 e mais novos): o torch (IA) nao tem mais versao para Mac Intel
  set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(libs/JUCE)

# ---- Motor do NAM (Neural Amp Modeler) ----
set(NAM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/NeuralAmpModelerCore)
file(GLOB NAM_SOURCES ${NAM_DIR}/NAM/*.cpp ${NAM_DIR}/NAM/*/*.cpp)
# OBJECT (e nao STATIC): o NAM registra os tipos de modelo com objetos estaticos que o linker
# descartaria de uma biblioteca estatica ("No config parser registered for architecture").
add_library(nam OBJECT ${NAM_SOURCES})
target_include_directories(nam PUBLIC ${NAM_DIR} ${NAM_DIR}/Dependencies/eigen ${NAM_DIR}/Dependencies/nlohmann)
target_compile_definitions(nam PUBLIC NAM_SAMPLE_FLOAT)
if (MSVC)
  target_compile_options(nam PRIVATE /O2 /bigobj /W0)
else()
  target_compile_options(nam PRIVATE -O2 -w)
endif()

# ---- Aplicativo ----
juce_add_gui_app(PrismaStrings
  PRODUCT_NAME "Prisma Strings"
  COMPANY_NAME "Prisma Strings"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/docs/icon.png"
  ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/docs/icon.png"
  BUNDLE_ID "com.prismastrings.app"
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "O Prisma Strings precisa do microfone/interface de audio para gravar e afinar o seu instrumento."
  VERSION 0.3.5)

target_sources(PrismaStrings PRIVATE
  src/Main.cpp
  src/MainComponent.cpp
  src/AudioEngine.cpp
  src/ToneChain.cpp
  src/WaveformView.cpp
  src/SelfTest.cpp
  src/Analysis.cpp
  src/FretboardView.cpp
        src/SeparatorPanel.cpp
        src/MedleyPanel.cpp)

target_compile_definitions(PrismaStrings PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PrismaStrings,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PrismaStrings,JUCE_VERSION>")

if (WIN32 AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/libs/asiosdk/common/iasiodrv.h)
  target_compile_definitions(PrismaStrings PRIVATE JUCE_ASIO=1)
  target_include_directories(PrismaStrings PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/libs/asiosdk/common)
  message(STATUS "ASIO: ligado")
else()
  message(STATUS "ASIO: SDK nao encontrado, usando WASAPI")
endif()

juce_add_binary_data(PrismaImages SOURCES docs/icon.png docs/logo.png docs/pix_qr.png
  lang/lang_en.txt lang/lang_es.txt lang/lang_it.txt lang/lang_fr.txt lang/lang_de.txt lang/lang_zh.txt lang/lang_ja.txt)

target_link_libraries(PrismaStrings PRIVATE
  PrismaImages
  nam
  juce::juce_audio_utils
  juce::juce_dsp
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
