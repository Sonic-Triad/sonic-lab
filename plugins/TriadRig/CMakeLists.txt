triad_add_plugin(TriadRig
    PRODUCT_NAME "Triad Rig"
    VERSION 1.0.0
    PLUGIN_CODE Rig1
    BUNDLE_SUFFIX rig
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

option(SONIC_LAB_BUILD_DSP_TESTS "Build offline DSP tests" OFF)

if(SONIC_LAB_BUILD_DSP_TESTS)
    juce_add_console_app(TriadRigChainTest PRODUCT_NAME "TriadRigChainTest")

    target_sources(TriadRigChainTest PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        tests/ChainTest.cpp)

    target_include_directories(TriadRigChainTest PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_compile_definitions(TriadRigChainTest PRIVATE
        JucePlugin_Name="Triad Rig"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

    target_link_libraries(TriadRigChainTest PRIVATE
        triad_shared
        triad_dsp
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
