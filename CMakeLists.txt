cmake_minimum_required(VERSION 3.25)

project(baccan-synth
    VERSION 0.1.5
    DESCRIPTION "Baccan Multi-Wave 16-Voice Polysynth (First-Party Baccan Audio Plugin)"
    HOMEPAGE_URL "https://github.com/baccan-audio/baccan-synth"
    LANGUAGES CXX)

add_library(baccan_synth_headers INTERFACE)
target_include_directories(baccan_synth_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
add_library(baccan::synth_headers ALIAS baccan_synth_headers)

if(TARGET baccan_audio AND TARGET baccan::clap_headers)
    add_library(baccan_synth_clap MODULE
        src/baccan_synth_clap.cpp
        "${CMAKE_SOURCE_DIR}/src/audio/devices/basic_synth.cpp")
    target_include_directories(baccan_synth_clap PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/src")
    target_compile_options(baccan_synth_clap PRIVATE -fno-exceptions -fno-rtti)
    target_link_libraries(baccan_synth_clap PRIVATE baccan::clap_headers baccan::warnings)
    set_target_properties(baccan_synth_clap PROPERTIES
        PREFIX ""
        OUTPUT_NAME "baccan-synth"
        SUFFIX ".clap"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
endif()
