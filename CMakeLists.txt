cmake_minimum_required(VERSION 3.22)

project(SF000 VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# JUCE lives in ./JUCE (build.sh clones it on first run, pinned to the tag the suite uses).
# SF-000 builds JUCE with its own patch on it (patches/, applied by build.sh): on the Mac, the CoreAudio buffer-length fix.
if(APPLE)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_audio_devices/native/juce_CoreAudio_mac.cpp" SF000_COREAUDIO_SRC)
    string(FIND "${SF000_COREAUDIO_SRC}" "sf000CoreAudioFix" SF000_COREAUDIO_AT)
    if(SF000_COREAUDIO_AT EQUAL -1)
        message(FATAL_ERROR "JUCE is not patched (patches/juce-8.0.4-coreaudio-buffer-length.patch). Run ./build.sh, which applies it.")
    endif()
endif()
add_subdirectory(JUCE)

# One app. It compiles the suite's sound code (./suite, copied from SF Live Suite) and SF-000's own
# engine, sequencer, snapshots and screens (./Source). The offline checks live in the app itself:
#   SF-000 --test            run the audio and timing checks, print a report
#   SF-000 --shot out.png    draw the main screen to a PNG
# SF000_MINI: Mini-J, the four-lane instrument, as an app of its own (its name, its bundle, its library). The same source.
option(SF000_MINI "Build Mini-J" OFF)
if(SF000_MINI)
    set(SF000_PRODUCT "Mini-J")
    set(SF000_BUNDLE "fm.strangefrequencies.minij")
    set(SF000_ICON "assets/icon-mini.png")
else()
    set(SF000_PRODUCT "SF-000 Grid")
    set(SF000_BUNDLE "fm.strangefrequencies.sf000.gridstudio")
    set(SF000_ICON "assets/icon.png")
endif()
juce_add_gui_app(SF000
    PRODUCT_NAME                "${SF000_PRODUCT}"
    COMPANY_NAME                "Strange Frequencies"
    COMPANY_WEBSITE             "https://strangefrequencies.fm"
    BUNDLE_ID                   "${SF000_BUNDLE}"
    ICON_BIG                    "${CMAKE_CURRENT_SOURCE_DIR}/${SF000_ICON}"
    PLIST_TO_MERGE              "<plist><dict><key>NSLocalNetworkUsageDescription</key><string>To play in time with other instruments on this network (LINK).</string></dict></plist>"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT  "SF-000 records what comes into your audio interface into a lane's sampler (CONFIG, RECORD).")

juce_add_binary_data(SF000Assets SOURCES
    assets/fonts/B612-Regular.ttf
    assets/fonts/B612Mono-Regular.ttf
    assets/fonts/BarlowCondensed-Medium.ttf
    assets/fonts/BarlowCondensed-SemiBold.ttf
    assets/fonts/BarlowSemiCondensed-Medium.ttf
    assets/fonts/BarlowSemiCondensed-SemiBold.ttf
    assets/wear.png
    assets/icon-remote.png
    remote/minij.mesh
    remote/web/index_remote.html
    controllers/e16/rings.lua
    authoring/web/index.html
    authoring/web/app.js
    authoring/web/app.css
    authoring/sdk/js/sf000.js
    authoring/sdk/js/sf000.d.ts)

# macOS draws a window's changed parts as one box round all of them. With the meters in one corner
# and a travelling knob in another that box is most of the screen, drawn 30 times a second. This
# has JUCE draw each changed part on its own (its Metal layer renderer). To compare without it:
#   cmake -B build -DSF000_SPLIT_PAINT=OFF && cmake --build build
option(SF000_SPLIT_PAINT "Draw each changed part of the window on its own (macOS)" ON)

# The suite's instruments and time effects each held their sound back 512 samples so the kick's
# reports reached them in time, whatever order Live ran its plugins in. SF-000 runs the kick's lane
# first, so they need no wait: 0. (512 builds them as the suite does, to compare.)
set(SF000_POCKET_LATENCY 0 CACHE STRING "Samples the suite's pocket holds each module's sound back (the suite's own: 512)")

# The commit this is built from, for the line a session file keeps of what wrote it. In a header of
# its own, written only when it changes, so a new commit recompiles one file and not all of them.
execute_process(COMMAND git describe --always --dirty WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE SF000_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT SF000_COMMIT)
    set(SF000_COMMIT "unknown")
endif()
configure_file(${CMAKE_SOURCE_DIR}/cmake/Build.h.in ${CMAKE_BINARY_DIR}/gen/Build.h @ONLY)

file(GLOB SF_SUITE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/suite/core/*.cpp ${CMAKE_SOURCE_DIR}/suite/modules/*.cpp)
file(GLOB SF_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/Source/*.cpp)

target_sources(SF000 PRIVATE ${SF_SUITE_SOURCES} ${SF_APP_SOURCES})
target_include_directories(SF000 PRIVATE ${CMAKE_SOURCE_DIR}/suite ${CMAKE_SOURCE_DIR}/suite/third_party ${CMAKE_SOURCE_DIR}/Source ${CMAKE_BINARY_DIR}/gen)
target_compile_definitions(SF000 PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_JACK=0
    JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=$<BOOL:${SF000_SPLIT_PAINT}>
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:SF000,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:SF000,JUCE_VERSION>"
    SF_MODULE_ID="SF000"
    SF000_MINI=$<BOOL:${SF000_MINI}>
    SF000_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    SF_POCKET_LATENCY=${SF000_POCKET_LATENCY})
target_link_libraries(SF000
    PRIVATE
        SF000Assets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_opengl
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags)

# Ableton Link, and the Asio it is made with (third_party/README.md): seen by the two files that use them.
if(APPLE)
    set(SF_LINK_PLATFORM LINK_PLATFORM_UNIX=1 LINK_PLATFORM_MACOSX=1)
elseif(UNIX)
    set(SF_LINK_PLATFORM LINK_PLATFORM_UNIX=1 LINK_PLATFORM_LINUX=1)
    target_link_libraries(SF000 PRIVATE atomic pthread)
endif()
set_source_files_properties(${CMAKE_SOURCE_DIR}/Source/LinkSync.cpp ${CMAKE_SOURCE_DIR}/Source/LinkCheck.cpp ${CMAKE_SOURCE_DIR}/Source/LinkMix.cpp ${CMAKE_SOURCE_DIR}/Source/MixCheck.cpp ${CMAKE_SOURCE_DIR}/Source/RemoteCheck.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/third_party/link/include;${CMAKE_SOURCE_DIR}/third_party/asio/include"
    COMPILE_DEFINITIONS "${SF_LINK_PLATFORM};ASIO_STANDALONE=1;ASIO_NO_TYPEID=1;ASIO_VERSION_NAMESPACE=sf_link_asio")

# Mini-J Remote: the box on another machine's screen, playing it over the network (remote/). An app of its own with no
# instrument in it, built beside Mini-J on a Mac or a Linux desktop.
option(SF000_REMOTE "Build Mini-J Remote beside Mini-J" ON)
if(SF000_MINI AND SF000_REMOTE AND NOT WIN32)
    juce_add_gui_app(MiniJRemote
        PRODUCT_NAME                "Mini-J Remote"
        COMPANY_NAME                "Strange Frequencies"
        BUNDLE_ID                   "fm.strangefrequencies.minij.remote"
        ICON_BIG                    "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon-remote.png"
        PLIST_TO_MERGE              "<plist><dict><key>NSLocalNetworkUsageDescription</key><string>To find and play the Mini-J on this network.</string></dict></plist>")
    juce_add_binary_data(MiniJRemoteAssets HEADER_NAME RemoteAssets.h NAMESPACE RemoteAssets SOURCES
        remote/minij.mesh assets/fonts/BarlowSemiCondensed-Medium.ttf assets/fonts/BarlowSemiCondensed-SemiBold.ttf)
    target_sources(MiniJRemote PRIVATE remote/Main.cpp remote/View.cpp remote/Client.cpp)
    target_compile_definitions(MiniJRemote PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_APPLICATION_NAME_STRING="Mini-J Remote" JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
    target_link_libraries(MiniJRemote PRIVATE MiniJRemoteAssets juce::juce_gui_extra juce::juce_opengl juce::juce_recommended_config_flags)
endif()
