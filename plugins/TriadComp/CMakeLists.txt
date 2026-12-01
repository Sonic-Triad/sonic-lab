triad_add_plugin(TriadComp
    PRODUCT_NAME "Triad Comp"
    VERSION 1.0.0
    PLUGIN_CODE Cmp1
    BUNDLE_SUFFIX comp
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/GainReductionMeter.cpp)

option(SONIC_LAB_BUILD_DSP_TESTS "Build the Triad Comp offline gain-reduction test" OFF)

if(SONIC_LAB_BUILD_DSP_TESTS)
    juce_add_console_app(TriadCompGainTest PRODUCT_NAME "TriadCompGainTest")

    target_sources(TriadCompGainTest PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/GainReductionMeter.cpp
        tests/GainReductionTest.cpp)

    target_include_directories(TriadCompGainTest PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_compile_definitions(TriadCompGainTest PRIVATE
        JucePlugin_Name="Triad Comp"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

    target_link_libraries(TriadCompGainTest PRIVATE
        triad_shared
        triad_dsp
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
