# The panel as a picture, headless (Linux):  cmake -S tools/render -B build-render -DSG_JUCE_DIR=/path/to/JUCE
cmake_minimum_required(VERSION 3.22)
project(SGRender VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(SG_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(SG_JUCE_DIR)
    add_subdirectory(${SG_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.9 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()
set(R ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(SG_SOURCES ${R}/src/PluginProcessor.cpp ${R}/src/PluginEditor.cpp ${R}/src/Art.cpp ${R}/src/Render.cpp ${R}/src/Toggle.cpp
    ${R}/dsp/gemein.c ${R}/dsp/params.c ${R}/dsp/params_data.c ${R}/dsp/presets.c)
juce_add_console_app(sg_render PRODUCT_NAME "sg_render")
juce_add_binary_data(SGRenderData SOURCES
    ${R}/fonts/FiraSans-SemiBold.ttf ${R}/fonts/FiraSans-Bold.ttf ${R}/fonts/AnonymousPro-Bold.ttf ${R}/res/swtdr34mz-tag.png)
target_sources(sg_render PRIVATE render.cpp ${SG_SOURCES})
target_include_directories(sg_render PRIVATE ${R}/dsp ${R}/src)
target_compile_definitions(sg_render PRIVATE
    JucePlugin_Name="SUPER-GEMEIN" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0
    JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0
    JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0
    JUCE_MODAL_LOOPS_PERMITTED=0)
target_link_libraries(sg_render PRIVATE SGRenderData juce::juce_audio_utils juce::juce_recommended_config_flags)

# the window's size kept (tools/render/ui_test.cpp)
juce_add_console_app(sg_ui_test PRODUCT_NAME "sg_ui_test")
target_sources(sg_ui_test PRIVATE ui_test.cpp ${SG_SOURCES})
target_include_directories(sg_ui_test PRIVATE ${R}/dsp ${R}/src)
get_target_property(SG_DEFS sg_render COMPILE_DEFINITIONS)
target_compile_definitions(sg_ui_test PRIVATE ${SG_DEFS})
target_link_libraries(sg_ui_test PRIVATE SGRenderData juce::juce_audio_utils juce::juce_recommended_config_flags)

# the demo film, played and filmed by the plugin (tools/render/film.cpp)
juce_add_console_app(sg_film PRODUCT_NAME "sg_film")
target_sources(sg_film PRIVATE film.cpp ${SG_SOURCES})
target_include_directories(sg_film PRIVATE ${R}/dsp ${R}/src)
target_compile_definitions(sg_film PRIVATE ${SG_DEFS})
target_link_libraries(sg_film PRIVATE SGRenderData juce::juce_audio_utils juce::juce_recommended_config_flags)

juce_add_console_app(sg_film_epic PRODUCT_NAME "sg_film_epic")
target_sources(sg_film_epic PRIVATE film_epic.cpp ${SG_SOURCES})
target_include_directories(sg_film_epic PRIVATE ${R}/dsp ${R}/src)
target_compile_definitions(sg_film_epic PRIVATE ${SG_DEFS})
target_link_libraries(sg_film_epic PRIVATE SGRenderData juce::juce_audio_utils juce::juce_recommended_config_flags)
