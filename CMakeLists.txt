cmake_minimum_required(VERSION 3.22)
project(PictureForge VERSION 0.3.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
  add_compile_options(/utf-8 /Zc:__cplusplus)
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(PF_JUCE_PATH "" CACHE PATH "Dossier des sources JUCE 8")
set(PF_ORT_PATH "" CACHE PATH "Dossier ONNX Runtime (vide : version sans IA)")
option(PF_CARD "ONNX Runtime et DirectML pour la carte graphique (Windows)" OFF)
if(NOT PF_JUCE_PATH)
  message(FATAL_ERROR "Indique le dossier de JUCE : -DPF_JUCE_PATH=...")
endif()
add_subdirectory("${PF_JUCE_PATH}" juce EXCLUDE_FROM_ALL)

file(GLOB PF_CORE CONFIGURE_DEPENDS src/*.cpp)
list(FILTER PF_CORE EXCLUDE REGEX "Main.cpp$")

function(pf_setup target)
  target_compile_definitions(${target} PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="Picture Forge" JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
    PF_VERSION="${PROJECT_VERSION}")
  target_include_directories(${target} PRIVATE src)
  target_link_libraries(${target} PRIVATE juce::juce_gui_basics juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
  if(PF_ORT_PATH)
    target_compile_definitions(${target} PRIVATE PF_WITH_AI=1 PF_WITH_CARD=$<BOOL:${PF_CARD}>)
    target_include_directories(${target} PRIVATE "${PF_ORT_PATH}/include")
    if(WIN32)
      target_link_libraries(${target} PRIVATE "${PF_ORT_PATH}/lib/onnxruntime.lib")
    else()
      target_link_libraries(${target} PRIVATE "${PF_ORT_PATH}/lib/libonnxruntime.so")
    endif()
  else()
    target_compile_definitions(${target} PRIVATE PF_WITH_AI=0 PF_WITH_CARD=0)
  endif()
endfunction()

juce_add_gui_app(PictureForge PRODUCT_NAME "Picture Forge" COMPANY_NAME "ANKS Labs" BUNDLE_ID com.ankslabs.pictureforge VERSION ${PROJECT_VERSION}
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/docs/icone.png")
target_sources(PictureForge PRIVATE src/Main.cpp ${PF_CORE})
pf_setup(PictureForge)

juce_add_console_app(pf_tests PRODUCT_NAME "pf_tests")
target_sources(pf_tests PRIVATE tests/tests.cpp ${PF_CORE})
pf_setup(pf_tests)
target_compile_definitions(pf_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
