triad_add_plugin(TriadDelay
    PRODUCT_NAME "Triad Delay"
    VERSION 1.0.0
    PLUGIN_CODE Dly1
    BUNDLE_SUFFIX delay
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

option(SONIC_LAB_BUILD_DSP_TESTS "Build offline DSP tests" OFF)

if(SONIC_LAB_BUILD_DSP_TESTS)
    juce_add_console_app(TriadDelayTimingTest PRODUCT_NAME "TriadDelayTimingTest")

    target_sources(TriadDelayTimingTest PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        tests/DelayTimingTest.cpp)

    target_include_directories(TriadDelayTimingTest PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_compile_definitions(TriadDelayTimingTest PRIVATE
        JucePlugin_Name="Triad Delay"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

    target_link_libraries(TriadDelayTimingTest PRIVATE
        triad_shared
        triad_dsp
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
