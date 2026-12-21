cmake_minimum_required(VERSION 3.18)

if(UNIX AND NOT APPLE)
    set(CMAKE_POSITION_INDEPENDENT_CODE TRUE)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()
set(CMAKE_SUPPRESS_REGENERATION true)
set(CMAKE_XCODE_GENERATE_SCHEME true)
set(CMAKE_XCODE_ATTRIBUTE_DEBUG_INFORMATION_FORMAT "dwarf-with-dsym")
set(CMAKE_XCODE_ATTRIBUTE_GCC_GENERATE_DEBUGGING_SYMBOLS "YES")

option(PARTIELS_MANUAL_ONLY "Only generate documentation targets (PartielsManual, PartielsPatchs) and release metadata" OFF)

if(NOT PARTIELS_MANUAL_ONLY)
    set(SDIF_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDIF_TESTS OFF CACHE BOOL "" FORCE)

    set(IFP_CLI ON CACHE STRING "" FORCE)
    set(IFP_TEST OFF CACHE STRING "" FORCE)
    set(IVE_PLUGIN_EXAMPLE ON CACHE STRING "" FORCE)
    
    set(TIMESTAMP_SERVER_URL "http://timestamp.sectigo.com" CACHE STRING "The timestamp server URL")
    set(PARTIELS_CODESIGN_WINDOWS_KEYFILE "" CACHE PATH "The Windows (.pfx) certificate file")
    set(PARTIELS_CODESIGN_WINDOWS_KEYPASSWORD "" CACHE STRING "The password of the Windows (.pfx) certificate file")
    option(PARTIELS_NOTARIZE "Code-sign and notarize the Windows package after building" OFF)
    option(PARTIELS_USE_SCCACHE "Use sccache as compiler launcher when available" ON)

    set(JUCE_ENABLE_MODULE_SOURCE_GROUPS ON CACHE BOOL "" FORCE)
    set_property(GLOBAL PROPERTY USE_FOLDERS YES)
endif()

if(PARTIELS_USE_SCCACHE AND NOT PARTIELS_MANUAL_ONLY)
    if(NOT CMAKE_C_COMPILER_LAUNCHER AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
        find_program(PARTIELS_SCCACHE_PROGRAM sccache)
        if(PARTIELS_SCCACHE_PROGRAM)
            set(CMAKE_C_COMPILER_LAUNCHER "${PARTIELS_SCCACHE_PROGRAM}" CACHE STRING "C compiler launcher" FORCE)
            set(CMAKE_CXX_COMPILER_LAUNCHER "${PARTIELS_SCCACHE_PROGRAM}" CACHE STRING "C++ compiler launcher" FORCE)
            set(PARTIELS_SCCACHE_LAUNCHER_MANAGED ON CACHE INTERNAL "Whether Partiels enabled the compiler launcher with sccache")
            message(VERBOSE "sccache found, compiler launcher enabled")
        else()
            message(VERBOSE "sccache not found, continuing without compiler cache")
        endif()
    endif()
elseif(PARTIELS_SCCACHE_LAUNCHER_MANAGED)
    unset(CMAKE_C_COMPILER_LAUNCHER CACHE)
    unset(CMAKE_CXX_COMPILER_LAUNCHER CACHE)
    unset(PARTIELS_SCCACHE_LAUNCHER_MANAGED CACHE)
    message(VERBOSE "sccache compiler launcher disabled")
endif()

project(Partiels VERSION 3.0.0 LANGUAGES C CXX)

### Version ###
execute_process(COMMAND git log -1 --format=%h WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR} OUTPUT_VARIABLE PARTIELS_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND git status --porcelain WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR} OUTPUT_VARIABLE GIT_HAS_DIFF OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT GIT_HAS_DIFF STREQUAL "")
    set(PARTIELS_BUILD_ID "${PARTIELS_BUILD_ID}-head")
endif()

if(NOT PARTIELS_BUILD_TAG OR PARTIELS_BUILD_TAG STREQUAL "")
    set(PARTIELS_BUILD_TAG ${CMAKE_PROJECT_VERSION})
endif()
message(STATUS "Partiels: " ${PARTIELS_BUILD_TAG} " (" ${PARTIELS_BUILD_ID} ")")
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _ ${PARTIELS_BUILD_TAG})
if(DEFINED CMAKE_MATCH_1 AND DEFINED CMAKE_MATCH_2 AND DEFINED CMAKE_MATCH_3)
    set(PARTIELS_VERSION_MAJOR ${CMAKE_MATCH_1})
    set(PARTIELS_VERSION_MINOR ${CMAKE_MATCH_2})
    set(PARTIELS_VERSION_PATCH ${CMAKE_MATCH_3})
else()
    message(FATAL_ERROR "PARTIELS_BUILD_TAG is not in the format X.Y.Z")
endif()
set(PARTIELS_VERSION_STRING "${PARTIELS_VERSION_MAJOR}.${PARTIELS_VERSION_MINOR}.${PARTIELS_VERSION_PATCH}")

# The release of the Partiels Vamp Plugins associated with this version of Partiels: it is linked by the release notes
# and used by the application unless a newer release compatible with this version of Partiels is available
if(NOT PARTIELS_VAMP_PLUGINS_TAG OR PARTIELS_VAMP_PLUGINS_TAG STREQUAL "")
    set(PARTIELS_VAMP_PLUGINS_TAG "2.1.0")
endif()
message(STATUS "Partiels Vamp Plugins: " ${PARTIELS_VAMP_PLUGINS_TAG})

# The groups of plugins of this release of the Partiels Vamp Plugins, each one distributed by a bundle installer (see
# the group property in resource/plugins.json of the Partiels Vamp Plugins): they are linked by the release notes, in
# the order of the release. An empty list links the single bundle installer of the legacy releases.
if(NOT DEFINED PARTIELS_VAMP_PLUGINS_GROUPS)
    set(PARTIELS_VAMP_PLUGINS_GROUPS "Signal;Speech;Music")
endif()

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/version.txt ${PARTIELS_BUILD_TAG})

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt "v${PARTIELS_BUILD_TAG}")
file(APPEND ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt "\n\n")
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Resource/ChangeLog.txt PARTIELS_CHANGE_LOG)
file(APPEND ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt ${PARTIELS_CHANGE_LOG})

file(COPY_FILE ${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Resource/About.txt ${CMAKE_CURRENT_BINARY_DIR}/Install.txt)
file(READ ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt CHANGELOG_CONTENT)
file(APPEND ${CMAKE_CURRENT_BINARY_DIR}/Install.txt "\n")
file(APPEND ${CMAKE_CURRENT_BINARY_DIR}/Install.txt ${CHANGELOG_CONTENT})

### Manual ###
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/Docs/Partiels-Manual.md MANUAL_CONTENT)
string(REPLACE "APPVERSION" "${PARTIELS_BUILD_TAG} (${PARTIELS_BUILD_ID})" MANUAL_CONTENT "${MANUAL_CONTENT}")
file(RELATIVE_PATH PARTIELS_DOCS_REL ${CMAKE_CURRENT_BINARY_DIR} "${CMAKE_CURRENT_SOURCE_DIR}/Docs")
string(REPLACE "src=\"Images/" "src=\"${PARTIELS_DOCS_REL}/Images/" MANUAL_CONTENT "${MANUAL_CONTENT}")
file(RELATIVE_PATH PARTIELS_BIN_REL ${CMAKE_CURRENT_BINARY_DIR} "${CMAKE_CURRENT_SOURCE_DIR}/BinaryData")
string(REPLACE "src=\"../BinaryData/" "src=\"${PARTIELS_BIN_REL}/" MANUAL_CONTENT "${MANUAL_CONTENT}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/Partiels-Manual.md "${MANUAL_CONTENT}")
find_program(MDPDF_EXE "mdpdf")
if(MDPDF_EXE)
    add_custom_target(PartielsManual COMMAND ${MDPDF_EXE} Partiels-Manual.md Partiels-Manual.pdf --style=${CMAKE_CURRENT_SOURCE_DIR}/Docs/style.css --gh-style VERBATIM WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
else()
    message(STATUS "Manual target cannot be generated because mdpdf is not found")
endif()
add_custom_target(PartielsPatchs COMMAND ${CMAKE_COMMAND} -E tar "cfv" "${CMAKE_CURRENT_BINARY_DIR}/Partiels-Patchs.zip" --format=zip "*" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Patchs/.")

### Publishing ###
# The download links of the release notes, with the table of the bundle installers of the Partiels Vamp Plugins (one row
# per operating system and one column per group of plugins)
set(PARTIELS_DOWNLOAD_URL "https://github.com/Ircam-Partiels/Partiels/releases/download/${PARTIELS_BUILD_TAG}")
set(PARTIELS_VAMP_PLUGINS_DOWNLOAD_URL "https://github.com/Ircam-Partiels/Partiels-Vamp-Plugins/releases/download/${PARTIELS_VAMP_PLUGINS_TAG}")
if(PARTIELS_VAMP_PLUGINS_GROUPS)
    set(PARTIELS_VAMP_PLUGINS_COLUMNS ${PARTIELS_VAMP_PLUGINS_GROUPS})
else()
    set(PARTIELS_VAMP_PLUGINS_COLUMNS "Plugins")
endif()
list(JOIN PARTIELS_VAMP_PLUGINS_COLUMNS " | " PARTIELS_VAMP_PLUGINS_HEADER)
list(TRANSFORM PARTIELS_VAMP_PLUGINS_COLUMNS REPLACE ".+" "---" OUTPUT_VARIABLE PARTIELS_VAMP_PLUGINS_SEPARATOR)
list(JOIN PARTIELS_VAMP_PLUGINS_SEPARATOR " | " PARTIELS_VAMP_PLUGINS_SEPARATOR)
set(PARTIELS_VAMP_PLUGINS_BUNDLES "| System | ${PARTIELS_VAMP_PLUGINS_HEADER} |" "| --- | ${PARTIELS_VAMP_PLUGINS_SEPARATOR} |")
foreach(PARTIELS_VAMP_PLUGINS_OS_ASSET "MacOS.pkg" "Windows.exe" "Linux.zip")
    string(REGEX MATCH "^[^.]+" PARTIELS_VAMP_PLUGINS_OS "${PARTIELS_VAMP_PLUGINS_OS_ASSET}")
    string(REGEX MATCH "[^.]+$" PARTIELS_VAMP_PLUGINS_EXTENSION "${PARTIELS_VAMP_PLUGINS_OS_ASSET}")
    if(PARTIELS_VAMP_PLUGINS_EXTENSION STREQUAL "zip")
        set(PARTIELS_VAMP_PLUGINS_LABEL "Archive (.zip)")
    else()
        set(PARTIELS_VAMP_PLUGINS_LABEL "Installer (.${PARTIELS_VAMP_PLUGINS_EXTENSION})")
    endif()
    string(REPLACE "MacOS" "macOS" PARTIELS_VAMP_PLUGINS_ROW "| ${PARTIELS_VAMP_PLUGINS_OS} |")
    foreach(PARTIELS_VAMP_PLUGINS_COLUMN ${PARTIELS_VAMP_PLUGINS_COLUMNS})
        if(PARTIELS_VAMP_PLUGINS_GROUPS)
            set(PARTIELS_VAMP_PLUGINS_FILE "Partiels-Vamp-Plugins-${PARTIELS_VAMP_PLUGINS_COLUMN}-${PARTIELS_VAMP_PLUGINS_OS_ASSET}")
        else()
            set(PARTIELS_VAMP_PLUGINS_FILE "Partiels-Vamp-Plugins-${PARTIELS_VAMP_PLUGINS_OS_ASSET}")
        endif()
        string(APPEND PARTIELS_VAMP_PLUGINS_ROW " [${PARTIELS_VAMP_PLUGINS_LABEL}](${PARTIELS_VAMP_PLUGINS_DOWNLOAD_URL}/${PARTIELS_VAMP_PLUGINS_FILE}) |")
    endforeach()
    list(APPEND PARTIELS_VAMP_PLUGINS_BUNDLES "${PARTIELS_VAMP_PLUGINS_ROW}")
endforeach()
list(JOIN PARTIELS_VAMP_PLUGINS_BUNDLES "\n" PARTIELS_VAMP_PLUGINS_BUNDLES)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Resource/Partiels-Release.md.in ${CMAKE_CURRENT_BINARY_DIR}/Partiels-Release.md @ONLY)

if(PARTIELS_MANUAL_ONLY)
    return()
endif()

### Application ###
#### Dependencies
set(VAMP_SDK_PATH "${CMAKE_SOURCE_DIR}/Dependencies/vamp-plugin-sdk" CACHE PATH "The path to the Vamp plugin SDK" FORCE)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "ggml: build shared libraries" FORCE)
set(GGML_USE_METAL ON CACHE BOOL "ggml: use Metal" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "ggml: optimize the build for the current system" FORCE)
option(GGML_METAL_EMBED_LIBRARY "ggml: embed Metal library" ON)
option(GGML_LTO "ggml: use LTO" ON)
option(GGML_OPENMP "ggml: use OpenMP" OFF)
option(GGML_CCACHE "ggml: use ccache" OFF)
if(APPLE)
    option(GGML_BLAS "ggml: use BLAS" OFF)
else()
    # The Vulkan backend computes on the GPUs of Windows and Linux (the CPU backend is used without Vulkan driver)
    option(GGML_VULKAN "ggml: use Vulkan" ON)
endif()
option(GGML_CPU  "ggml: enable CPU backend" ON)
option(LLAMA_BUILD_COMMON "llama: build common utils library" ON)
option(LLAMA_BUILD_MTMD "llama: build tools/mtmd library standalone" ON)
option(LLAMA_HTTPLIB    "llama: httplib for downloading functionality" OFF)
option(LLAMA_OPENSSL    "llama: use openssl to support HTTPS" OFF)
option(BUILD_MD2HTML_EXECUTABLE "Whether to compile the md2html executable" OFF)
set(MTMD_VIDEO OFF CACHE BOOL "enable video support in mtmd (requires ffmpeg binary in PATH)" FORCE)

add_subdirectory(JUCE)
add_subdirectory(Dependencies/llama.cpp)
add_subdirectory(Dependencies/hnswlib)
add_subdirectory(Dependencies/ircam-vamp-extension)
add_subdirectory(Dependencies/md4c)
add_subdirectory(Dependencies/sdif)
add_subdirectory(VampPlugins)

file(READ ${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Resource/macos-plist-to-merge.plist PARTIELS_PLIST_TO_MERGE)

# Set specific compile options and properties for ggml and llama targets
function(set_ggml_options)
    foreach(target IN LISTS ARGN)
        if(CMAKE_GENERATOR STREQUAL "Xcode")
            target_compile_options(${target} PRIVATE -Wno-shorten-64-to-32 -Wno-implicit-float-conversion -Wno-shadow-field-in-constructor -Wno-missing-noreturn -Wno-unused-parameter)
            set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_GCC_WARN_64_TO_32_BIT_CONVERSION "NO")
            set_target_properties(${target} PROPERTIES STATIC_LIBRARY_OPTIONS "-no_warning_for_no_symbols")
        elseif(UNIX)
            target_compile_options(${target} PRIVATE -Wno-unused-function -Wno-unused-parameter -Wno-c99-extensions -Wno-missing-braces)
        elseif(MSVC)
            target_compile_options(${target} PRIVATE /wd4003 /wd4005 /wd4068 /wd4244 /wd4305 /wd4319)
        endif()
    endforeach()
endfunction()

if(APPLE)
    set_ggml_options(llama ggml ggml-base ggml-cpu llama-common ggml-metal mtmd)
elseif(UNIX)
    set_ggml_options(llama ggml ggml-base  ggml-cpu llama-common)
elseif(MSVC)
    set_ggml_options(llama ggml ggml-base ggml-cpu llama-common mtmd)
endif()
if(GGML_VULKAN)
    set_ggml_options(ggml-vulkan)
endif()

#### Partiels Application
set(PARTIELS_BUNDLE_ID fr.ircam.dev.partiels)
juce_add_gui_app(Partiels
    PRODUCT_NAME                        "Partiels"
    VERSION                             ${PARTIELS_VERSION_STRING}
    BUNDLE_ID                           ${PARTIELS_BUNDLE_ID}
    COMPANY_COPYRIGHT                   "Copyright 2026 Ircam"
    COMPANY_NAME                        "Ircam"
    COMPANY_WEBSITE                     "https://www.ircam.fr/"
    ICON_BIG                            "${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Resource/icon_square.png"
    NEEDS_CURL                          FALSE
    NEEDS_STORE_KIT                     FALSE
    NEEDS_WEB_BROWSER                   TRUE
    NEEDS_WEBVIEW2                      TRUE
    HARDENED_RUNTIME_ENABLED            TRUE
    HARDENED_RUNTIME_OPTIONS            "com.apple.security.cs.disable-library-validation"
    PLIST_TO_MERGE                      "${PARTIELS_PLIST_TO_MERGE}"
    )

juce_generate_juce_header(Partiels)

set_target_properties(Partiels PROPERTIES CXX_STANDARD 20)

if(APPLE)
file(GLOB_RECURSE PartielsSources
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/**/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/**/*.h
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/**/*.mm
        )
else()
file(GLOB_RECURSE PartielsSources
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/**/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/**/*.h
        )
endif()
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/Source PREFIX "Source" FILES ${PartielsSources})

file(GLOB GlobalSources
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Main.cpp
    ${CMAKE_CACHEFILE_DIR}/Partiels_artefacts/JuceLibraryCode/JuceHeader.h
    )
source_group("Source/Global" FILES ${GlobalSources})
target_sources(Partiels PRIVATE ${GlobalSources} ${PartielsSources})

target_compile_definitions(Partiels PRIVATE
    APP_DOC_PREFIX="ptl"
    PARTIELS_BUNDLE_ID="${PARTIELS_BUNDLE_ID}"
    DONT_SET_USING_JUCE_NAMESPACE=1
    JUCE_CATCH_UNHANDLED_EXCEPTIONS=1
    JUCE_DISABLE_JUCE_VERSION_PRINTING=1
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_ALLOW_STATIC_NULL_VARIABLES=0
    JUCE_LOG_ASSERTIONS=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_ENABLE_REPAINT_DEBUGGING=0
    JUCE_ALSA=1
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_ASIO=1
    MISC_IGNORE_MODEL_ACCESS_MESSAGE_MANAGER_WEAK_ASSERT=1
    MISC_IGNORE_ASSERT=0
    MISC_ZOOM_ENABLED
    MISC_TRANSPORT_ENABLED
    PARTIELS_BUILD_TAG="${PARTIELS_BUILD_TAG}"
    PARTIELS_BUILD_ID="${PARTIELS_BUILD_ID}"
    PARTIELS_VAMP_PLUGINS_TAG="${PARTIELS_VAMP_PLUGINS_TAG}"
    )
if(UNIX AND NOT APPLE)
    target_compile_definitions(Partiels PRIVATE 
    JUCE_JACK=1
    JUCE_USE_MP3AUDIOFORMAT=1
    )
    target_link_libraries(Partiels PRIVATE atomic)
endif()

target_include_directories(Partiels PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies)

set(PARTIELS_BINARYDATA_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/BinaryData)

file(GLOB PartielsResourceDataSources
    ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/About.txt
    ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/CP-LOGO-IRCAM-noir.svg
    ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/Pompidou-logo-noir-RS.png
    ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/icon.png
    )
juce_add_binary_data(AnlResourceData HEADER_NAME "AnlResourceData.h" NAMESPACE AnlResourceData SOURCES ${PartielsResourceDataSources})

file(GLOB PartielsIconsDataSources ${PARTIELS_BINARYDATA_DIRECTORY}/Icons/*.svg)
juce_add_binary_data(AnlIconsData HEADER_NAME "AnlIconsData.h" NAMESPACE AnlIconsData SOURCES ${PartielsIconsDataSources})

file(GLOB PartielsCursorsDataSources ${PARTIELS_BINARYDATA_DIRECTORY}/Cursors/*.png)
juce_add_binary_data(AnlCursorsData HEADER_NAME "AnlCursorsData.h" NAMESPACE AnlCursorsData SOURCES ${PartielsCursorsDataSources})

file(GLOB PartielsFontsDataSources ${PARTIELS_BINARYDATA_DIRECTORY}/Fonts/*.ttf)
juce_add_binary_data(MiscFontsData HEADER_NAME "MiscFontsData.h" NAMESPACE MiscFontsData SOURCES ${PartielsFontsDataSources})

file(GLOB PartielsNeuralyzerDataSources
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/*.js
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/*.json
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/*.md
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/*.txt
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/Collection/*.json
    ${CMAKE_CURRENT_BINARY_DIR}/Partiels-Manual.md
    )
juce_add_binary_data(AnlNeuralyzerData HEADER_NAME "AnlNeuralyzerData.h" NAMESPACE AnlNeuralyzerData SOURCES ${PartielsNeuralyzerDataSources})

# The images of the manual, exposed with the documentation by the MCP server (only the images used by the manual)
file(GLOB PartielsNeuralyzerImageCandidates ${CMAKE_CURRENT_SOURCE_DIR}/Docs/Images/*.png ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/*.png)
set(PartielsNeuralyzerImageDataSources)
foreach(IMAGE_FILE ${PartielsNeuralyzerImageCandidates})
    get_filename_component(IMAGE_NAME ${IMAGE_FILE} NAME)
    string(FIND "${MANUAL_CONTENT}" "/${IMAGE_NAME}\"" IMAGE_POSITION)
    if(NOT IMAGE_POSITION EQUAL -1)
        list(APPEND PartielsNeuralyzerImageDataSources ${IMAGE_FILE})
    endif()
endforeach()
juce_add_binary_data(AnlNeuralyzerImageData HEADER_NAME "AnlNeuralyzerImageData.h" NAMESPACE AnlNeuralyzerImageData SOURCES ${PartielsNeuralyzerImageDataSources})

file(GLOB PartielsMermaidDataSources
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/Mermaid/*.html
    ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/Mermaid/*.js
    )
juce_add_binary_data(AnlMermaidData HEADER_NAME "AnlMermaidData.h" NAMESPACE AnlMermaidData SOURCES ${PartielsMermaidDataSources})

file(GLOB PartielsNeuralyzerTutorialDataSources ${PARTIELS_BINARYDATA_DIRECTORY}/Neuralyzer/Tutorials/*.md)
juce_add_binary_data(AnlNeuralyzerTutorialData HEADER_NAME "AnlNeuralyzerTutorialData.h" NAMESPACE AnlNeuralyzerTutorialData SOURCES ${PartielsNeuralyzerTutorialDataSources})

file(GLOB TestResultsDataSources
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.csv
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.lab
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.json
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.dat
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.cue
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.txt
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.sdif
    ${PARTIELS_BINARYDATA_DIRECTORY}/Tests/*.jinja
    )
juce_add_binary_data(TestResultsData HEADER_NAME "TestResultsData.h" NAMESPACE TestResultsData SOURCES ${TestResultsDataSources})

target_link_libraries(Partiels PRIVATE
    ive_host_static
    llama-common
    mtmd
    hnswlib::hnswlib
    md4c-html
    sdif
    MiscFontsData
    TestResultsData
    AnlResourceData
    AnlIconsData
    AnlCursorsData
    AnlNeuralyzerData
    AnlNeuralyzerTutorialData
    AnlNeuralyzerImageData
    AnlMermaidData
    juce::juce_gui_extra
    juce::juce_audio_formats
    juce::juce_audio_devices
    juce::juce_osc
    juce::juce_cryptography
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
    )

if(MSVC AND GGML_VULKAN)
    # The Vulkan loader is installed with the graphics drivers: it is loaded on demand so that the application also
    # starts without it (see the delay load failure hook in Application::Neuralyzer::EngineLocal)
    target_link_options(Partiels PRIVATE "/DELAYLOAD:vulkan-1.dll")
    target_link_libraries(Partiels PRIVATE delayimp)
    target_compile_definitions(Partiels PRIVATE PARTIELS_VULKAN_DELAY_LOAD=1)
endif()

if(DEFINED PARTIELS_PROVISIONING_PROFILE_SPECIFIER AND DEFINED PARTIELS_DEVELOPMENT_TEAM)
    message(STATUS "Partiels Code-signing enabled")
    set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${PARTIELS_DEVELOPMENT_TEAM}")
    set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Developer ID Application")
    set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_PROVISIONING_PROFILE_SPECIFIER "${PARTIELS_PROVISIONING_PROFILE_SPECIFIER}")
elseif(DEFINED ENV{PARTIELS_PROVISIONING_PROFILE_SPECIFIER} AND DEFINED ENV{PARTIELS_DEVELOPMENT_TEAM})
    message(STATUS "Partiels Code-signing enabled")
    set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "$ENV{PARTIELS_DEVELOPMENT_TEAM}")
    set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Developer ID Application")
    set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_PROVISIONING_PROFILE_SPECIFIER "$ENV{PARTIELS_PROVISIONING_PROFILE_SPECIFIER}")
endif()
set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_DEBUG_INFORMATION_FORMAT "dwarf-with-dsym")
set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_GCC_GENERATE_DEBUGGING_SYMBOLS "YES")
set_target_properties(Partiels PROPERTIES XCODE_ATTRIBUTE_COPY_PHASE_STRIP "NO")
set_target_properties(Partiels PROPERTIES XCODE_SCHEME_ENVIRONMENT "VAMP_PATH=/Library/Audio/Plug-Ins/Vamp:$ENV{HOME}/Library/Audio/Plug-Ins/Vamp:${CMAKE_CURRENT_BINARY_DIR}/Debug:${CMAKE_CURRENT_BINARY_DIR}/Release")

include(${PARTIELS_BINARYDATA_DIRECTORY}/Resource/XcodeSetupWarnings.cmake)
target_enable_xcode_full_warnings(Partiels)
target_enable_xcode_full_warnings(partiels-vamp-plugins)

if(WIN32)
    target_compile_options(Partiels PRIVATE /wd4244)
    # The program database is generated in release to symbolize the dumps saved by Windows Error Reporting when the
    # application crashes (the debug information is stored in the object files with /Z7 to be compatible with sccache)
    target_compile_options(Partiels PRIVATE $<$<CONFIG:Release>:/Z7>)
    target_link_options(Partiels PRIVATE "$<$<CONFIG:Release>:/DEBUG;/OPT:REF;/OPT:ICF>")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
    target_compile_options(Partiels PRIVATE -fno-aligned-allocation)
endif()

add_dependencies(Partiels partiels-vamp-plugins)

### Packaging ###
# The files distributed with Partiels are installed by the CPack components (each package selects its components in
# CPackProjectConfig.cmake):
# - partiels: the application and its resources
# - documentation: the description, the change log and the licenses
# - archive: the installation script of the Linux archive
# - system: the command and the desktop entry of the Linux package
include(${PARTIELS_BINARYDATA_DIRECTORY}/Resource/ThirdPartyLicenses.cmake)
set(PARTIELS_LICENSES_DIR ${CMAKE_CURRENT_BINARY_DIR}/Licenses)
file(MAKE_DIRECTORY ${PARTIELS_LICENSES_DIR})
file(COPY_FILE ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE ${PARTIELS_LICENSES_DIR}/LICENSE.txt ONLY_IF_DIFFERENT)
partiels_generate_third_party_licenses(${PARTIELS_LICENSES_DIR}/ThirdPartyLicenses.txt)

# Adds resources to the application in the directory DESTINATION: the resources are copied next to the executable
# after each build (in the resources of the bundle on macOS) so that the application and the tests use them from the
# build directory, and they are installed with the application
function(partiels_add_resources DESTINATION)
    foreach(RESOURCE IN LISTS ARGN)
        if(APPLE)
            target_sources(Partiels PRIVATE ${RESOURCE})
            set_source_files_properties(${RESOURCE} PROPERTIES HEADER_FILE_ONLY TRUE MACOSX_PACKAGE_LOCATION "Resources/${DESTINATION}")
        else()
            add_custom_command(TARGET Partiels POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Partiels>/${DESTINATION}"
                COMMAND ${CMAKE_COMMAND} -E copy "${RESOURCE}" "$<TARGET_FILE_DIR:Partiels>/${DESTINATION}")
            if(RESOURCE MATCHES "\\.sh$")
                install(PROGRAMS ${RESOURCE} DESTINATION ${DESTINATION} COMPONENT partiels)
            else()
                install(FILES ${RESOURCE} DESTINATION ${DESTINATION} COMPONENT partiels)
            endif()
        endif()
    endforeach()
endfunction()

set(TRANSLATION_KEYS_FILE "${CMAKE_CURRENT_BINARY_DIR}/Scripts/TranslationKeys.txt")
file(GLOB PartielsTranslationFiles ${PARTIELS_BINARYDATA_DIRECTORY}/Translations/*.txt)
if(WIN32)
    set(PARTIELS_TRANSLATION_SCRIPT ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/generate-translation-file.ps1)
else()
    set(PARTIELS_TRANSLATION_SCRIPT ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/generate-translation-file.sh)
endif()
partiels_add_resources(Preset ${PARTIELS_BINARYDATA_DIRECTORY}/Preset/Partiels.trackpresets.settings)
partiels_add_resources(Templates ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/FactoryTemplate.ptldoc)
partiels_add_resources(Translations ${PartielsTranslationFiles})
partiels_add_resources(Scripts ${PARTIELS_TRANSLATION_SCRIPT} ${TRANSLATION_KEYS_FILE})

if(APPLE)
    set_target_properties(Partiels PROPERTIES XCODE_EMBED_PLUGINS partiels-vamp-plugins XCODE_EMBED_PLUGINS_CODE_SIGN_ON_COPY ON)
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        add_custom_command(TARGET Partiels POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:Partiels>/PlugIns"
            COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:partiels-vamp-plugins>" "$<TARGET_BUNDLE_CONTENT_DIR:Partiels>/PlugIns"
        )
    endif()
    partiels_add_resources(Licenses ${PARTIELS_LICENSES_DIR}/LICENSE.txt ${PARTIELS_LICENSES_DIR}/ThirdPartyLicenses.txt)
    # The bundle is copied as is to preserve its signature
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:Partiels>" DESTINATION . USE_SOURCE_PERMISSIONS COMPONENT partiels)
    install(FILES ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/About.txt ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt DESTINATION . COMPONENT documentation)
else()
    add_custom_command(TARGET Partiels POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Partiels>/PlugIns"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:partiels-vamp-plugins>" "$<TARGET_FILE_DIR:Partiels>/PlugIns"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE_DIR:partiels-vamp-plugins>/partiels-vamp-plugins.cat" "$<TARGET_FILE_DIR:Partiels>/PlugIns"
    )
    install(PROGRAMS $<TARGET_FILE:Partiels> DESTINATION . COMPONENT partiels)
    install(FILES $<TARGET_FILE:partiels-vamp-plugins> $<TARGET_FILE_DIR:partiels-vamp-plugins>/partiels-vamp-plugins.cat DESTINATION PlugIns COMPONENT partiels)
    install(FILES ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/About.txt ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt ${PARTIELS_LICENSES_DIR}/LICENSE.txt ${PARTIELS_LICENSES_DIR}/ThirdPartyLicenses.txt DESTINATION . COMPONENT documentation)
endif()

if(UNIX AND NOT APPLE)
    install(FILES ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/icon.png DESTINATION . COMPONENT partiels)
    install(FILES ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/Partiels.desktop DESTINATION . COMPONENT archive)
    install(PROGRAMS ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/linux-install.sh DESTINATION . RENAME Partiels-install.sh COMPONENT archive)
    # The Linux package installs the application in /opt/Partiels (see CPackProjectConfig.cmake)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Link)
    file(CREATE_LINK /opt/Partiels/Partiels ${CMAKE_CURRENT_BINARY_DIR}/Link/Partiels SYMBOLIC)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Link/Partiels DESTINATION /usr/bin COMPONENT system)
    install(FILES ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/Partiels.desktop DESTINATION /usr/share/applications COMPONENT system)
endif()

set(CPACK_PACKAGE_VENDOR "Ircam")
set(CPACK_PACKAGE_VERSION ${PARTIELS_VERSION_STRING})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Analysis of digital audio files")
file(STRINGS ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/About.txt CPACK_PACKAGE_DESCRIPTION LIMIT_COUNT 1)
set(CPACK_PACKAGE_HOMEPAGE_URL "https://ircam-partiels.github.io/Partiels/")
set(CPACK_PACKAGE_CONTACT "Ircam <partiels-dev@ircam.fr>")
set(CPACK_RESOURCE_FILE_WELCOME ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/About.txt)
set(CPACK_RESOURCE_FILE_README ${CMAKE_CURRENT_BINARY_DIR}/ChangeLog.txt)
set(CPACK_RESOURCE_FILE_LICENSE ${PARTIELS_LICENSES_DIR}/LICENSE.txt)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
set(CPACK_COMPONENT_PARTIELS_DISPLAY_NAME "Partiels")
set(CPACK_COMPONENT_PARTIELS_REQUIRED ON)
set(CPACK_PROJECT_CONFIG_FILE ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/CPackProjectConfig.cmake)
set(CPACK_POST_BUILD_SCRIPTS ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/CPackPostBuild.cmake)
set(CPACK_VERBATIM_VARIABLES ON)

if(APPLE)
    set(PARTIELS_MACOS_ARCHITECTURE ${CMAKE_OSX_ARCHITECTURES})
    if(NOT PARTIELS_MACOS_ARCHITECTURE)
        set(PARTIELS_MACOS_ARCHITECTURE ${CMAKE_HOST_SYSTEM_PROCESSOR})
    endif()
    if(PARTIELS_MACOS_ARCHITECTURE STREQUAL "x86_64")
        set(CPACK_PACKAGE_FILE_NAME "Partiels-MacOS-Intel")
    elseif(PARTIELS_MACOS_ARCHITECTURE STREQUAL "arm64")
        set(CPACK_PACKAGE_FILE_NAME "Partiels-MacOS-ARM")
    else()
        set(CPACK_PACKAGE_FILE_NAME "Partiels-MacOS-Universal")
    endif()
    set(CPACK_GENERATOR "DragNDrop;productbuild")
    set(CPACK_DMG_VOLUME_NAME "Partiels")
    set(CPACK_DMG_SLA_USE_RESOURCE_FILE_LICENSE OFF)
    set(CPACK_DMG_BACKGROUND_IMAGE ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/macos-dmg-background.tiff)
    set(CPACK_DMG_DS_STORE_SETUP_SCRIPT ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/macos-dmg-setup.applescript)
    set(CPACK_PACKAGE_ICON ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/macos-dmg-icon.icns)
    set(CPACK_PARTIELS_DMG_ICON_RESOURCE ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/macos-dmg-icon.rsrc)
    # productbuild appends the name of the component to the identifier, so the package of the application keeps the
    # identifier of the bundle
    set(CPACK_PRODUCTBUILD_IDENTIFIER "fr.ircam.dev")
    # The installer shows the logo of Ircam like the installers of the Partiels Vamp Plugins
    file(COPY ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/Ircam-logo-noir-RS.png ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/Ircam-logo-blanc-RS.png DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/ProductBuildResources)
    set(CPACK_PRODUCTBUILD_RESOURCES_DIR ${CMAKE_CURRENT_BINARY_DIR}/ProductBuildResources)
    set(CPACK_PRODUCTBUILD_BACKGROUND "Ircam-logo-noir-RS.png")
    set(CPACK_PRODUCTBUILD_BACKGROUND_ALIGNMENT "bottomleft")
    set(CPACK_PRODUCTBUILD_BACKGROUND_DARKAQUA "Ircam-logo-blanc-RS.png")
    set(CPACK_PRODUCTBUILD_BACKGROUND_DARKAQUA_ALIGNMENT "bottomleft")
    # The packages are signed when the application is signed
    get_target_property(PARTIELS_DEVELOPMENT_TEAM_ATTRIBUTE Partiels XCODE_ATTRIBUTE_DEVELOPMENT_TEAM)
    if(PARTIELS_DEVELOPMENT_TEAM_ATTRIBUTE)
        set(CPACK_PRODUCTBUILD_IDENTITY_NAME "Developer ID Installer")
        set(CPACK_PARTIELS_CODESIGN_IDENTITY "Developer ID Application")
    endif()
elseif(WIN32)
    set(CPACK_PACKAGE_FILE_NAME "Partiels-Windows")
    set(CPACK_GENERATOR "INNOSETUP;WIX")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "Partiels")
    set(CPACK_PACKAGE_EXECUTABLES "Partiels" "Partiels")
    get_target_property(PARTIELS_GENERATED_SOURCES_DIRECTORY Partiels JUCE_GENERATED_SOURCES_DIRECTORY)
    # The Inno Setup installer keeps the identifier and the 32-bit mode of the previous installers (that install in the
    # 64-bit program files) to update the existing installations
    set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "{{2BE88D38-04D3-44AE-B6F6-2D78BD410D58}}")
    set(CPACK_INNOSETUP_ARCHITECTURE "x86")
    set(CPACK_INNOSETUP_INSTALL_ROOT "{autopf64}")
    set(CPACK_INNOSETUP_PROGRAM_MENU_FOLDER ".")
    set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
    set(CPACK_INNOSETUP_IGNORE_LICENSE_PAGE ON)
    set(CPACK_INNOSETUP_RUN_EXECUTABLES "Partiels")
    set(CPACK_INNOSETUP_ICON_FILE ${PARTIELS_GENERATED_SOURCES_DIRECTORY}/icon.ico)
    set(CPACK_INNOSETUP_SETUP_DisableDirPage OFF)
    cmake_path(NATIVE_PATH CMAKE_CURRENT_BINARY_DIR PARTIELS_BINARY_DIR_NAT)
    cmake_path(NATIVE_PATH PARTIELS_BINARYDATA_DIRECTORY PARTIELS_BINARYDATA_DIRECTORY_NAT)
    set(CPACK_INNOSETUP_SETUP_InfoBeforeFile "${PARTIELS_BINARY_DIR_NAT}\\Install.txt")
    set(CPACK_INNOSETUP_SETUP_WizardImageFile "${PARTIELS_BINARYDATA_DIRECTORY_NAT}\\Resource\\Ircam-logo-noir-RS.bmp")
    set(CPACK_INNOSETUP_SETUP_WizardSmallImageFile "${PARTIELS_BINARYDATA_DIRECTORY_NAT}\\Resource\\windows-inno-small.bmp")
    # The installers define the LocalDumps key of the application so that Windows Error Reporting saves a dump when the
    # application crashes
    set(CPACK_INNOSETUP_EXTRA_SCRIPTS "${PARTIELS_BINARYDATA_DIRECTORY_NAT}\\Resource\\windows-inno-localdumps.iss")
    set(CPACK_WIX_PATCH_FILE ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/windows-wix-localdumps.xml)
    set(CPACK_WIX_UPGRADE_GUID "CBFAAA43-076D-4736-BC91-F465413590DC")
    set(CPACK_WIX_PRODUCT_ICON ${PARTIELS_GENERATED_SOURCES_DIRECTORY}/icon.ico)
    set(CPACK_WIX_PROGRAM_MENU_FOLDER ".")
    set(CPACK_WIX_UI_DIALOG ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/windows-wix-dialog.bmp)
    set(CPACK_WIX_UI_BANNER ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/windows-wix-banner.bmp)
    set(CPACK_WIX_INSTALL_SCOPE "perMachine")
    set(CPACK_WIX_PROPERTY_ARPURLINFOABOUT ${CPACK_PACKAGE_HOMEPAGE_URL})
    if(PARTIELS_NOTARIZE)
        file(GLOB_RECURSE SIGNTOOL_CANDIDATES
        "$ENV{ProgramFiles}/Windows Kits/10/bin/*/x64/signtool.exe"
        "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/*/x64/signtool.exe"
        )
        foreach(SIGNTOOL_CANDIDATE IN LISTS SIGNTOOL_CANDIDATES)
            get_filename_component(SIGNTOOL_CANDIDATE_DIR ${SIGNTOOL_CANDIDATE} DIRECTORY)
            list(APPEND SIGNTOOL_CANDIDATE_DIRS ${SIGNTOOL_CANDIDATE_DIR})
        endforeach()
        find_program(SIGNTOOL_EXE "signtool" HINTS ${SIGNTOOL_CANDIDATE_DIRS} REQUIRED)
        set(CPACK_PARTIELS_SIGNTOOL ${SIGNTOOL_EXE})
        set(CPACK_PARTIELS_CODESIGN_WINDOWS_KEYFILE ${PARTIELS_CODESIGN_WINDOWS_KEYFILE})
        set(CPACK_PARTIELS_CODESIGN_WINDOWS_KEYPASSWORD ${PARTIELS_CODESIGN_WINDOWS_KEYPASSWORD})
        set(CPACK_PARTIELS_TIMESTAMP_SERVER_URL ${TIMESTAMP_SERVER_URL})
    endif()
else()
    set(CPACK_PACKAGE_FILE_NAME "Partiels-Linux")
    set(CPACK_GENERATOR "TGZ;DEB")
    set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
    set(CPACK_DEB_COMPONENT_INSTALL ON)
    set(CPACK_DEBIAN_PACKAGE_NAME "partiels")
    # The suffix of a pre-release tag is written with a tilde so that Debian sorts the pre-release before the release
    # (3.1.0~dev3 < 3.1.0)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+.*" CPACK_DEBIAN_PACKAGE_VERSION ${PARTIELS_BUILD_TAG})
    string(REPLACE "-" "~" CPACK_DEBIAN_PACKAGE_VERSION ${CPACK_DEBIAN_PACKAGE_VERSION})
    set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    # The web browser component loads WebKitGTK when it is available
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libwebkit2gtk-4.1-0 | libwebkit2gtk-4.0-37")
endif()
include(CPack)

# The extension of Partiels for the Claude desktop application (independent of the platform)
add_custom_target(PartielsClaudeExtension
    COMMAND $<TARGET_FILE:Partiels> --mcpb --output=${CMAKE_CURRENT_BINARY_DIR}/Partiels.mcpb
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/Partiels.mcpb
    COMMENT "Creating the Claude extension Partiels.mcpb")
add_dependencies(PartielsClaudeExtension Partiels)

### Format ###
find_program(CLANG_FORMAT_EXE "clang-format" HINTS "C:/Program Files/LLVM/bin")
if(CLANG_FORMAT_EXE)
    file(GLOB_RECURSE ClangFormatSources
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp 
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h
        ${CMAKE_CURRENT_SOURCE_DIR}/VampPlugins/*.cpp 
        ${CMAKE_CURRENT_SOURCE_DIR}/VampPlugins/*.h
        ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/ircam-vamp-extension/Source/*.cpp 
        ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/ircam-vamp-extension/Source/*.h
        ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/ircam-vamp-extension/Example/*.cpp 
        ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/ircam-vamp-extension/Example/*.h
    )
    add_custom_target(PartielsCheckFormat ${CLANG_FORMAT_EXE} --Werror --dry-run --verbose -style=file ${ClangFormatSources})
    add_custom_target(PartielsApplyFormat ${CLANG_FORMAT_EXE} -i -style=file ${ClangFormatSources})
else()
    message(WARNING "Clang Format targets cannot be generated because clang-format is not found")
endif()

### Translation Key Extraction ###
add_custom_target(PartielsExtractTranslationKeys COMMAND ${CMAKE_COMMAND} -DKEYS_FILE="${TRANSLATION_KEYS_FILE}" -DQUOTED_KEY_LIST=ON -P ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/TranslationKeysExtractor.cmake BYPRODUCTS ${TRANSLATION_KEYS_FILE} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_dependencies(Partiels PartielsExtractTranslationKeys)

add_custom_target(PartielsUpdateTranslationFrench COMMAND ${CMAKE_COMMAND} -DKEYS_FILE="${TRANSLATION_KEYS_FILE}" -DTRANS_FILE="${PARTIELS_BINARYDATA_DIRECTORY}/Translations/French.txt" -DOUT_FILE="${CMAKE_CURRENT_BINARY_DIR}/Translations/French.txt" -P ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/TranslationKeysUpdater.cmake WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_dependencies(PartielsUpdateTranslationFrench PartielsExtractTranslationKeys)

add_custom_target(PartielsUpdateTranslationPortuguese COMMAND ${CMAKE_COMMAND} -DKEYS_FILE="${TRANSLATION_KEYS_FILE}" -DTRANS_FILE="${PARTIELS_BINARYDATA_DIRECTORY}/Translations/Portuguese.txt" -DOUT_FILE="${CMAKE_CURRENT_BINARY_DIR}/Translations/Portuguese.txt" -P ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/TranslationKeysUpdater.cmake WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_dependencies(PartielsUpdateTranslationPortuguese PartielsExtractTranslationKeys)

add_custom_target(PartielsCheckTranslations
    COMMAND ${CMAKE_COMMAND} -DKEYS_FILE="${TRANSLATION_KEYS_FILE}" -DTRANS_FILE="${PARTIELS_BINARYDATA_DIRECTORY}/Translations/French.txt" -P ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/TranslationKeysChecker.cmake
    COMMAND ${CMAKE_COMMAND} -DKEYS_FILE="${TRANSLATION_KEYS_FILE}" -DTRANS_FILE="${PARTIELS_BINARYDATA_DIRECTORY}/Translations/Portuguese.txt" -P ${PARTIELS_BINARYDATA_DIRECTORY}/Resource/TranslationKeysChecker.cmake
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_dependencies(PartielsCheckTranslations PartielsExtractTranslationKeys)

### Testing ###
enable_testing()

set(TESTS_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Tests)
set(TESTS_EXPECTED_DIRECTORY ${TESTS_DIRECTORY}/Expected)
set(TESTS_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/TestsOutput)
set(TESTS_SPECTRUM_FILE_NAME "Group_1_Simple_Power_Spectrum")
set(TESTS_CENTROID_FILE_NAME "Group_1_Spectral_Centroid")
set(TESTS_FOLLOWER_FILE_NAME "Group_2_Amplitude_Follower")
set(TESTS_ONSET_FILE_NAME "Group_2_Simple_Percussion_Onset_Detector")

find_package(ImageMagick COMPONENTS compare QUIET)
if(NOT ImageMagick_compare_FOUND)
    find_program(ImageMagick_EXECUTABLE "magick" HINTS ${ImageMagick_DIR})
    if(ImageMagick_EXECUTABLE)
        set(ImageMagick_ARGS "compare")
    else()
        message(NOTICE "ImageMagick compare tool not found. Please install ImageMagick with the compare component to compare images during tests.")
    endif()
else()
    set(ImageMagick_EXECUTABLE ${ImageMagick_compare_EXECUTABLE})
    set(ImageMagick_ARGS "")
endif()

set(ImageMagick_THRESHOLD "0.05")
function(add_compare_image_test test_name test_name_ext filename format extension)
    if(ImageMagick_EXECUTABLE)
        add_test(NAME ${test_name}${test_name_ext} COMMAND ${CMAKE_COMMAND} -DMAGICKEXE=${ImageMagick_EXECUTABLE} -DMAGICKARGS=${ImageMagick_ARGS} -DIMAGE1=${TESTS_EXPECTED_DIRECTORY}/${format}/${filename}.${extension} -DIMAGE2=${TESTS_OUTPUT_DIRECTORY}/${format}/${filename}.${extension} -DTHRESHOLD=${ImageMagick_THRESHOLD} -P ${TESTS_DIRECTORY}/CompareImages.cmake)
        set_tests_properties(${test_name}${test_name_ext} PROPERTIES DEPENDS "${test_name}")
    endif()
endfunction(add_compare_image_test)

function(add_compare_image_tests test_name format extension)
    add_compare_image_test(${test_name} "CompareSpectrum" "${TESTS_SPECTRUM_FILE_NAME}" ${format} ${extension})
    add_compare_image_test(${test_name} "CompareCentroid" "${TESTS_CENTROID_FILE_NAME}" ${format} ${extension})
    add_compare_image_test(${test_name} "CompareFollower" "${TESTS_FOLLOWER_FILE_NAME}" ${format} ${extension})
    add_compare_image_test(${test_name} "CompareOnset" "${TESTS_ONSET_FILE_NAME}" ${format} ${extension})
    add_compare_image_test("${test_name}Group" "Compare1" "Group_1" ${format} ${extension})
    add_compare_image_test("${test_name}Group" "Compare2" "Group_2" ${format} ${extension})
endfunction(add_compare_image_tests) 

function(add_compare_text_test test_name test_name_ext filename format extension)
    add_test(NAME ${test_name}${test_name_ext} COMMAND ${CMAKE_COMMAND} -E compare_files "${TESTS_EXPECTED_DIRECTORY}/${format}/${filename}.${extension}" "${TESTS_OUTPUT_DIRECTORY}/${format}/${filename}.${extension}")
    set_tests_properties(${test_name}${test_name_ext} PROPERTIES DEPENDS "${test_name}")
endfunction(add_compare_text_test)

function(add_compare_text_tests test_name format extension)
    add_compare_text_test(${test_name} "CompareSpectrum" "${TESTS_SPECTRUM_FILE_NAME}" ${format} ${extension})
    add_compare_text_test(${test_name} "CompareCentroid" "${TESTS_CENTROID_FILE_NAME}" ${format} ${extension})
    add_compare_text_test(${test_name} "CompareOnset" "${TESTS_ONSET_FILE_NAME}" ${format} ${extension})
endfunction(add_compare_text_tests)

set(VAMP_EXAMPLES_DIRECTORY ${VAMP_SDK_PATH}/examples)
file(GLOB VAMP_EXAMPLE_PLUGINS_SOURCES ${VAMP_EXAMPLES_DIRECTORY}/*h  ${VAMP_EXAMPLES_DIRECTORY}/*cpp ${VAMP_EXAMPLES_DIRECTORY}/*c)
source_group("Vamp/Examples" FILES ${VAMP_EXAMPLE_PLUGINS_SOURCES})
add_library(vamp-example-plugins SHARED ${VAMP_EXAMPLE_PLUGINS_SOURCES})
vamp_prepare_plugin_target(vamp-example-plugins)
if(WIN32)
    target_compile_options(vamp-example-plugins PRIVATE /wd4244)
elseif(UNIX)
    target_compile_options(vamp-example-plugins PRIVATE -Wno-deprecated-declarations)
    target_compile_options(vamp-example-plugins PRIVATE -Wno-shorten-64-to-32)
endif()

add_test(NAME UnitTests COMMAND Partiels --unit-tests)
set_tests_properties(UnitTests PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:ive_plugin_example>")

add_test(NAME Version COMMAND Partiels --version)
set_tests_properties(Version PROPERTIES PASS_REGULAR_EXPRESSION "${PARTIELS_BUILD_TAG}")

add_test(NAME Help COMMAND Partiels --help)

add_test(NAME ClaudeExtension COMMAND Partiels --mcpb --output=${TESTS_OUTPUT_DIRECTORY}/Partiels.mcpb)

# Checks the Claude extension and that its MCP relay and the MCP host of Partiels behave the same way
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    add_test(NAME McpRelay COMMAND ${NODE_EXECUTABLE} ${TESTS_DIRECTORY}/McpRelayTest.js $<TARGET_FILE:Partiels> ${CMAKE_CURRENT_BINARY_DIR}/TestsClaudeExtension)
else()
    message(STATUS "Node.js not found: the McpRelay test is disabled")
endif()

add_test(NAME CleanDirectory COMMAND ${CMAKE_COMMAND} -E remove_directory ${TESTS_OUTPUT_DIRECTORY})

add_test(NAME ExportEmbeddedPlugins COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${CMAKE_CURRENT_SOURCE_DIR}/BinaryData/Resource/FactoryTemplate.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/JPEG/ --format=jpeg --width=800 --height=600)

add_test(NAME ExportDocument COMMAND Partiels --export --document=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/Document/ --format=jpeg --width=800 --height=600)
set_tests_properties(ExportDocument PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportDocumentWithFileUnix COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileUnix.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/Document/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportDocumentWithFileUnix PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportDocumentWithFileWindows COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileWindows.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportDocumentWithFileWindows PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportDocumentWithInvalidFile COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithInvalidFile.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportDocumentWithInvalidFile PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(ExportDocumentWithInvalidFile PROPERTIES WILL_FAIL TRUE)

add_test(NAME ExportDocumentWithFileExtraCsv COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileExtra.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportDocumentWithFileExtraCsv PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME CompareFilesExtraCsvCsv COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtra.csv "${TESTS_OUTPUT_DIRECTORY}/CSV/Group_1_PointsWithExtraCSV.csv")
set_tests_properties(CompareFilesExtraCsvCsv PROPERTIES DEPENDS "ExportDocumentWithFileExtraCsv")
add_test(NAME CompareFilesExtraCsvJson COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtra.csv "${TESTS_OUTPUT_DIRECTORY}/CSV/Group_1_PointsWithExtraJSON.csv")
set_tests_properties(CompareFilesExtraCsvJson PROPERTIES DEPENDS "ExportDocumentWithFileExtraCsv")

add_test(NAME ExportDocumentWithFileExtraThresholdsCsv COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileExtra.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSVFiltered/ --format=csv --nogrids --header=generic --separator=, --thresholds)
set_tests_properties(ExportDocumentWithFileExtraThresholdsCsv PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME CompareFilesExtraThresholdsCsvCsv COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtraFiltered.csv "${TESTS_OUTPUT_DIRECTORY}/CSVFiltered/Group_1_PointsWithExtraCSV.csv")
set_tests_properties(CompareFilesExtraThresholdsCsvCsv PROPERTIES DEPENDS "ExportDocumentWithFileExtraThresholdsCsv")
add_test(NAME CompareFilesExtraThresholdsCsvJson COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtraFiltered.csv "${TESTS_OUTPUT_DIRECTORY}/CSVFiltered/Group_1_PointsWithExtraJSON.csv")
set_tests_properties(CompareFilesExtraThresholdsCsvJson PROPERTIES DEPENDS "ExportDocumentWithFileExtraThresholdsCsv")

add_test(NAME ExportDocumentWithFileExtraJson COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileExtra.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/JSON/ --format=json --nogrids --header=generic --separator=,)
set_tests_properties(ExportDocumentWithFileExtraJson PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME CompareFilesExtraJsonCsv COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtra.json "${TESTS_OUTPUT_DIRECTORY}/JSON/Group_1_PointsWithExtraCSV.json")
set_tests_properties(CompareFilesExtraJsonCsv PROPERTIES DEPENDS "ExportDocumentWithFileExtraJson")
add_test(NAME CompareFilesExtraJsonJson COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtra.json "${TESTS_OUTPUT_DIRECTORY}/JSON/Group_1_PointsWithExtraJSON.json")
set_tests_properties(CompareFilesExtraJsonJson PROPERTIES DEPENDS "ExportDocumentWithFileExtraJson")

add_test(NAME ExportDocumentWithFileExtraThresholdsJson COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileExtra.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/JSONFiltered/ --format=json --nogrids --header=generic --separator=, --thresholds)
set_tests_properties(ExportDocumentWithFileExtraThresholdsJson PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME CompareFilesExtraThresholdsJsonCsv COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtraFiltered.json "${TESTS_OUTPUT_DIRECTORY}/JSONFiltered/Group_1_PointsWithExtraCSV.json")
set_tests_properties(CompareFilesExtraThresholdsJsonCsv PROPERTIES DEPENDS "ExportDocumentWithFileExtraThresholdsJson")
add_test(NAME CompareFilesExtraThresholdsJsonJson COMMAND Partiels --compare-files ${TESTS_DIRECTORY}/PointsWithExtraFiltered.json "${TESTS_OUTPUT_DIRECTORY}/JSONFiltered/Group_1_PointsWithExtraJSON.json")
set_tests_properties(CompareFilesExtraThresholdsJsonJson PROPERTIES DEPENDS "ExportDocumentWithFileExtraThresholdsJson")

add_test(NAME ExportOptions COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/Xml/ --options=${TESTS_DIRECTORY}/exportOptions.xml)
set_tests_properties(ExportOptions PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportJpeg COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/JPEG/ --format=jpeg --width=800 --height=600)
set_tests_properties(ExportJpeg PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME ExportJpegGroup COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/JPEG/ --format=jpeg --width=800 --height=600  --groups)
set_tests_properties(ExportJpegGroup PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_compare_image_tests(ExportJpeg "JPEG" "jpeg")

add_test(NAME ExportPng COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/PNG/ --format=png --width=1200 --height=900 )
set_tests_properties(ExportPng PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME ExportPngGroup COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/PNG/ --format=png --width=1200 --height=900 --groups)
set_tests_properties(ExportPngGroup PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_compare_image_tests(ExportPng "PNG" "png")

add_test(NAME ExportCsv COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportCsv PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportCsvWithFileUnix COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/TemplateWithFileUnix.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportCsvWithFileUnix PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportCsvWithFileWindows COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/TemplateWithFileWindows.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportCsvWithFileWindows PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportCsvWithFileNoColour COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/TemplateWithFileNoColour.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportCsvWithFileNoColour PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportCsvWithInvalidFile COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/TemplateWithInvalidFile.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CSV/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportCsvWithInvalidFile PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(ExportCsvWithInvalidFile PROPERTIES WILL_FAIL TRUE)

# The voices of an output are analyzed by linked tracks that share the same analysis (with a number of voices
# defined by the tracks, the output that follows the voices is moved according to the number of voices)
add_test(NAME ExportVoicesCsv COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/TemplateVoices.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/Voices/ --format=csv --nogrids --header=generic --separator=,)
set_tests_properties(ExportVoicesCsv PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:ive_plugin_example>")
add_test(NAME ExportVoicesCsvCompareVoice1 COMMAND ${CMAKE_COMMAND} -E compare_files "${TESTS_EXPECTED_DIRECTORY}/Voices/Group_1_Voice_1.csv" "${TESTS_OUTPUT_DIRECTORY}/Voices/Group_1_Voice_1.csv")
set_tests_properties(ExportVoicesCsvCompareVoice1 PROPERTIES DEPENDS "ExportVoicesCsv")
add_test(NAME ExportVoicesCsvCompareVoice2 COMMAND ${CMAKE_COMMAND} -E compare_files "${TESTS_OUTPUT_DIRECTORY}/Voices/Group_1_Single_Voice_2.csv" "${TESTS_OUTPUT_DIRECTORY}/Voices/Group_1_Voice_2.csv")
set_tests_properties(ExportVoicesCsvCompareVoice2 PROPERTIES DEPENDS "ExportVoicesCsv")
add_test(NAME ExportVoicesCsvCompareVoice3 COMMAND ${CMAKE_COMMAND} -E compare_files "${TESTS_EXPECTED_DIRECTORY}/Voices/Group_1_Voice_3.csv" "${TESTS_OUTPUT_DIRECTORY}/Voices/Group_1_Voice_3.csv")
set_tests_properties(ExportVoicesCsvCompareVoice3 PROPERTIES DEPENDS "ExportVoicesCsv")
add_test(NAME ExportVoicesCsvCompareActive COMMAND ${CMAKE_COMMAND} -E compare_files "${TESTS_EXPECTED_DIRECTORY}/Voices/Group_1_Active_Voices.csv" "${TESTS_OUTPUT_DIRECTORY}/Voices/Group_1_Active_Voices.csv")
set_tests_properties(ExportVoicesCsvCompareActive PROPERTIES DEPENDS "ExportVoicesCsv")

add_test(NAME ExportJson COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/JSON/ --format=json)
set_tests_properties(ExportJson PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_compare_text_tests(ExportJson "JSON" "json")

add_test(NAME ExportPureData COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileExtra.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/PUREDATA/ --format=puredata)
set_tests_properties(ExportPureData PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_compare_text_test(ExportPureData "CompareCSV" "Group_1_PointsWithExtraCSV" "PUREDATA" "txt")
add_compare_text_test(ExportPureData "CompareJSON" "Group_1_PointsWithExtraJSON" "PUREDATA" "txt")

add_test(NAME ExportMax COMMAND Partiels --export --document=${TESTS_DIRECTORY}/TemplateWithFileExtra.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/MAX/ --format=max)
set_tests_properties(ExportMax PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_compare_text_test(ExportMax "CompareCSV" "Group_1_PointsWithExtraCSV" "MAX" "txt")
add_compare_text_test(ExportMax "CompareJSON" "Group_1_PointsWithExtraJSON" "MAX" "txt")

add_test(NAME ExportCue COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/CUE/ --format=cue)
set_tests_properties(ExportCue PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportSdif COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/SDIF/ --format=sdif --frame=1TST --matrix=1TST --colname=Column)
set_tests_properties(ExportSdif PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

add_test(NAME ExportFail COMMAND Partiels --export --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template-Failure.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/Xml/ --options=${TESTS_DIRECTORY}/exportOptions.xml)
set_tests_properties(ExportFail PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(ExportFail PROPERTIES WILL_FAIL TRUE)

add_test(NAME NewDocument COMMAND Partiels --new --input=${TESTS_DIRECTORY}/Sound.wav --template=${TESTS_DIRECTORY}/Template.ptldoc --output=${TESTS_OUTPUT_DIRECTORY}/Document/new.ptldoc)
set_tests_properties(NewDocument PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")

set(EXPECTED_CSV_FILE_SV "${TESTS_DIRECTORY}/SpectralCentroid-SV.csv")
set(EXPECTED_CSV_FILE_FAILURE "${TESTS_DIRECTORY}/SpectralCentroid-failure.csv")
set(GENERATED_CSV_FILE "${TESTS_OUTPUT_DIRECTORY}/CSV/Group_1_Spectral_Centroid.csv")
add_test(NAME CompareFilesSV COMMAND Partiels --compare-files ${EXPECTED_CSV_FILE_SV} ${GENERATED_CSV_FILE})
set_tests_properties(CompareFilesSV PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
add_test(NAME CompareFilesFailure COMMAND Partiels --compare-files ${EXPECTED_CSV_FILE_FAILURE} ${GENERATED_CSV_FILE})
set_tests_properties(CompareFilesFailure PROPERTIES WILL_FAIL TRUE)

function(parse_expected_results expected_file output_content)
    file(READ "${expected_file}" parsed_content)
    string(REPLACE "\[" "\\[" parsed_content "${parsed_content}")
    string(REPLACE "\]" "\\]" parsed_content "${parsed_content}")
    string(REPLACE "\<" "\\<" parsed_content "${parsed_content}")
    string(REPLACE "\>" "\\>" parsed_content "${parsed_content}")
    string(REPLACE "\:" "\\:" parsed_content "${parsed_content}")
    string(REPLACE "\?" "\\?" parsed_content "${parsed_content}")
    string(REGEX REPLACE "\"details\":.*" "\"details\":.*" parsed_content "${parsed_content}")
    string(REGEX REPLACE "\"details\"=.*" "\"details\"=.*" parsed_content "${parsed_content}")
    set(${output_content} "${parsed_content}" PARENT_SCOPE)
endfunction()

parse_expected_results("${TESTS_DIRECTORY}/PluginList.json" PLUGIN_LIST_JSON_CONTENT)
add_test(NAME PluginListJson COMMAND Partiels --plugin-list --vamp-path-only --format=json)
set_tests_properties(PluginListJson PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(PluginListJson PROPERTIES PASS_REGULAR_EXPRESSION "${PLUGIN_LIST_JSON_CONTENT}")

parse_expected_results("${TESTS_DIRECTORY}/PluginList.xml" PLUGIN_LIST_XML_CONTENT)
add_test(NAME PluginListXml COMMAND Partiels --plugin-list --vamp-path-only --format=xml)
set_tests_properties(PluginListXml PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(PluginListXml PROPERTIES PASS_REGULAR_EXPRESSION "${PLUGIN_LIST_XML_CONTENT}")

parse_expected_results("${TESTS_DIRECTORY}/PluginListDescription.json" PLUGIN_LIST_DESCRIPTION_JSON_CONTENT)
add_test(NAME PluginListDescriptionJson COMMAND Partiels --plugin-list --vamp-path-only --description --format=json)
set_tests_properties(PluginListDescriptionJson PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(PluginListDescriptionJson PROPERTIES PASS_REGULAR_EXPRESSION "${PLUGIN_LIST_DESCRIPTION_JSON_CONTENT}")

parse_expected_results("${TESTS_DIRECTORY}/PluginListDescription.xml" PLUGIN_LIST_DESCRIPTION_XML_CONTENT)
add_test(NAME PluginListDescriptionXml COMMAND Partiels --plugin-list --vamp-path-only --description --format=xml)
set_tests_properties(PluginListDescriptionXml PROPERTIES ENVIRONMENT "VAMP_PATH=$<TARGET_FILE_DIR:partiels-vamp-plugins>$<IF:$<PLATFORM_ID:Windows>,$<SEMICOLON>,:>$<TARGET_FILE_DIR:vamp-example-plugins>")
set_tests_properties(PluginListDescriptionXml PROPERTIES PASS_REGULAR_EXPRESSION "${PLUGIN_LIST_DESCRIPTION_XML_CONTENT}")

