# Apply the VST3 and standalone wrapper changes to a build-local JUCE copy.
set(juce_vst_common "modules/juce_audio_processors_headless/format_types/juce_VST3Common.h")
set(juce_vst_client "modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
set(juce_standalone "modules/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${U110_JUCE_SOURCE_DIR}/${juce_vst_common}"
    "${U110_JUCE_SOURCE_DIR}/${juce_vst_client}"
    "${U110_JUCE_SOURCE_DIR}/${juce_standalone}"
    "${CMAKE_CURRENT_LIST_DIR}/juce-vst3-sysex.patch"
    "${CMAKE_CURRENT_LIST_DIR}/juce-standalone-state.patch")
set(u110_juce_build_source "${CMAKE_CURRENT_BINARY_DIR}/juce-source")
file(COPY "${U110_JUCE_SOURCE_DIR}/" DESTINATION "${u110_juce_build_source}"
    PATTERN ".git" EXCLUDE
    PATTERN "juce_VST3Common.h" EXCLUDE
    PATTERN "juce_audio_plugin_client_VST3.cpp" EXCLUDE
    PATTERN "juce_StandaloneFilterWindow.h" EXCLUDE)
find_program(U110_PATCH_EXECUTABLE patch REQUIRED)
set(juce_patch_stage "${CMAKE_CURRENT_BINARY_DIR}/juce-patch-stage")
foreach(relative_path IN ITEMS "${juce_vst_common}" "${juce_vst_client}" "${juce_standalone}")
    file(READ "${U110_JUCE_SOURCE_DIR}/${relative_path}" juce_original)
    file(WRITE "${juce_patch_stage}/${relative_path}" "${juce_original}")
endforeach()
foreach(patch IN ITEMS juce-vst3-sysex.patch juce-standalone-state.patch)
    execute_process(
        COMMAND "${U110_PATCH_EXECUTABLE}" --batch --forward --fuzz=0
            -p1 -i "${CMAKE_CURRENT_LIST_DIR}/${patch}"
        WORKING_DIRECTORY "${juce_patch_stage}"
        RESULT_VARIABLE juce_patch_result)
    if(NOT juce_patch_result EQUAL 0)
        message(FATAL_ERROR "Could not apply ${patch} to JUCE 8.0.15")
    endif()
endforeach()
foreach(relative_path IN ITEMS "${juce_vst_common}" "${juce_vst_client}" "${juce_standalone}")
    configure_file("${juce_patch_stage}/${relative_path}"
        "${u110_juce_build_source}/${relative_path}" COPYONLY)
endforeach()

# Older in-place builds configured the manifest helper against the original
# checkout. Discard that generated cache once when switching its source path.
set(juce_legacy_helper_cache "${CMAKE_BINARY_DIR}/vst3_helpers/U110Emulator/CMakeCache.txt")
if(EXISTS "${juce_legacy_helper_cache}")
    file(STRINGS "${juce_legacy_helper_cache}" juce_helper_source
        REGEX "^CMAKE_HOME_DIRECTORY:INTERNAL=")
    if(juce_helper_source STREQUAL
        "CMAKE_HOME_DIRECTORY:INTERNAL=${U110_JUCE_SOURCE_DIR}/extras/Build/CMake/juce_vst3_helper")
        file(REMOVE "${juce_legacy_helper_cache}")
    endif()
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)
file(GLOB midi_recipe CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../patches/juce-8.0.15/*")
set(midi_script "${CMAKE_CURRENT_LIST_DIR}/../tools/prepare_midi.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${midi_script}" ${midi_recipe})
execute_process(COMMAND "${Python3_EXECUTABLE}" "${midi_script}"
    "${U110_JUCE_SOURCE_DIR}" "${u110_juce_build_source}" COMMAND_ERROR_IS_FATAL ANY)
