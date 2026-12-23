execute_process(COMMAND git describe --always --dirty --abbrev=12 "--exclude=*"
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE build_id OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT build_id MATCHES "^[0-9a-f]+(-dirty)?$")
  set(build_id "source")
endif()
set_property(SOURCE PluginEditor.cpp APPEND PROPERTY COMPILE_DEFINITIONS U110_BUILD_ID="${build_id}")
set(U110_FORMATS Standalone VST3)
if(APPLE)
  list(APPEND U110_FORMATS AU)
endif()
juce_add_plugin(U110Emulator
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/AppIcon.png"
  COMPANY_NAME "MIDI Vintage" BUNDLE_ID "org.midivintage.u110emulator"
  # Preserve the registered AU and VST3 identities for existing projects.
  PLUGIN_MANUFACTURER_CODE Rmid PLUGIN_CODE Uone PRODUCT_NAME "U-110 Emulator"
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
  FORMATS ${U110_FORMATS})
if(APPLE)
    # Only the app owns its Dock tile. Never set a DAW's application icon.
    target_sources(U110Emulator_Standalone PRIVATE DockIcon.mm)
    set_source_files_properties(DockIcon.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()
include(../cmake/MacStandaloneWindow.cmake)
use_mac_standalone_window(U110Emulator_Standalone "${u110_juce_build_source}/modules")
set(U110_PLUGIN_OUTPUT_DIR "" CACHE PATH "Optional clean bundle staging directory (outside synced folders)")
if(U110_PLUGIN_OUTPUT_DIR)
  set_target_properties(U110Emulator PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${U110_PLUGIN_OUTPUT_DIR}/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${U110_PLUGIN_OUTPUT_DIR}/$<CONFIG>"
    RUNTIME_OUTPUT_DIRECTORY "${U110_PLUGIN_OUTPUT_DIR}/$<CONFIG>")
endif()
target_sources(U110Emulator PRIVATE PluginProcessor.cpp ProcessorAudio.cpp ProcessorDefaults.cpp ProcessorState.cpp ProjectState.cpp PluginEditor.cpp FrontPanel.cpp MidiBackend.cpp NativeSysexPorts.cpp)
target_compile_definitions(U110Emulator PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(U110Emulator PRIVATE u110_loader juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(BUILD_TESTING)
  add_executable(U110ShellTest ../tests/state_compatibility.cpp ../tests/shell_test.cpp ../tests/user_default_test.cpp ../tests/live_midi_test.cpp ../tests/part_editing_host_test.cpp ../tests/multi_output_host_test.cpp LiveMidiTransfer.cpp)
  target_include_directories(U110ShellTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(U110ShellTest PRIVATE U110Emulator u110_core juce::juce_audio_utils)
  if(APPLE)
    target_sources(U110ShellTest PRIVATE ../tests/hosted_click_mac.mm)
    add_test(NAME u110_hosted_click COMMAND U110ShellTest --hosted-click)
  endif()
  add_test(NAME u110_state_compatibility COMMAND U110ShellTest --compatibility
    "${CMAKE_SOURCE_DIR}/tests/compatibility")
  set_tests_properties(u110_state_compatibility PROPERTIES LABELS compatibility TIMEOUT 60)
  if(APPLE OR WIN32)
    set(identity_args "$<TARGET_FILE_DIR:U110Emulator_VST3>/../Resources/moduleinfo.json")
    if(APPLE)
      list(APPEND identity_args "$<TARGET_BUNDLE_DIR:U110Emulator_AU>/Contents/Info.plist")
    endif()
    add_test(NAME u110_plugin_identity COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/plugin_identity.py" ${identity_args})
    set_tests_properties(u110_plugin_identity PROPERTIES LABELS compatibility)
  endif()
  add_test(NAME u110_default_store COMMAND U110ShellTest --default-store)
  set(U110_TEST_ROM_DIR "" CACHE PATH "Optional private U-110 ROMs for startup tests")
  add_executable(U110MediaValidation ../tests/media_validation.cpp)
  target_include_directories(U110MediaValidation PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(U110MediaValidation PRIVATE u110_core)
  add_test(NAME u110_media_validation COMMAND U110MediaValidation "${CMAKE_CURRENT_BINARY_DIR}/invalid-card-test.rom")
  add_test(NAME u110_release_checks COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/release_checks.py")
  if(U110_TEST_ROM_DIR)
    add_executable(U110AudioReference ../tests/audio_reference.cpp)
    target_link_libraries(U110AudioReference PRIVATE u110_core)
    add_test(NAME u110_audio_reference COMMAND U110AudioReference "${U110_TEST_ROM_DIR}")
    add_test(NAME u110_endurance COMMAND U110ShellTest --endurance "${U110_TEST_ROM_DIR}" 6)
    set_tests_properties(u110_endurance PROPERTIES TIMEOUT 300)
    add_test(NAME u110_panic_stress COMMAND U110ShellTest --panic-stress "${U110_TEST_ROM_DIR}")
    add_test(NAME u110_user_defaults COMMAND U110ShellTest --user-defaults "${U110_TEST_ROM_DIR}")
  endif()
  add_test(NAME u110_juce_shell COMMAND U110ShellTest)
  add_test(NAME u110_juce_worker_regressions COMMAND U110ShellTest --synthetic-worker)
endif()
if(APPLE)
  add_custom_target(U110SealBundles ALL)
  add_dependencies(U110SealBundles U110Emulator_Standalone U110Emulator_AU U110Emulator_VST3)
  foreach(bundle U110Emulator_Standalone U110Emulator_AU U110Emulator_VST3)
    add_custom_command(TARGET U110SealBundles POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/THIRD_PARTY.md"
        "${CMAKE_SOURCE_DIR}/third_party/mcs96/MAME-BSD-3-Clause.txt" "${CMAKE_SOURCE_DIR}/third_party/mcs96/NOTICE.md"
        "${CMAKE_SOURCE_DIR}/third_party/pcm-reference/MAME-PCM-BSD-3-Clause.txt" "${CMAKE_SOURCE_DIR}/third_party/pcm-reference/PCM-REFERENCE-NOTICE.md" "${U110_JUCE_SOURCE_DIR}/LICENSE.md"
        "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses"
      COMMAND "${CMAKE_COMMAND}" -E copy "${U110_JUCE_SOURCE_DIR}/modules/juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt"
        "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses/AudioUnitSDK-LICENSE.txt"
      COMMAND "${CMAKE_COMMAND}" -E copy "${U110_JUCE_SOURCE_DIR}/modules/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt"
        "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses/VST3SDK-LICENSE.txt"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/third_party/88emu-lp/LICENSE.md"
        "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses/88emu-LP-GPL-v3.md"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/third_party/88emu-lp/NOTICE.md"
        "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses/88emu-LP-NOTICE.md"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/patches/juce-8.0.15/NOTICE.md"
        "$<TARGET_BUNDLE_DIR:${bundle}>/Contents/Resources/Licenses/JUCE-MIDI-NOTICE.md"
      COMMAND /usr/bin/xattr -cr "$<TARGET_BUNDLE_DIR:${bundle}>"
      COMMAND /usr/bin/codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:${bundle}>"
      COMMAND /usr/bin/codesign --verify --deep --strict "$<TARGET_BUNDLE_DIR:${bundle}>" VERBATIM)
  endforeach()
  option(U110_INSTALL_LOCAL_AFTER_BUILD "Copy sealed U-110 bundles into the current user's folders" OFF)
  if(U110_INSTALL_LOCAL_AFTER_BUILD)
    add_custom_command(TARGET U110SealBundles POST_BUILD
      COMMAND /bin/bash "${CMAKE_SOURCE_DIR}/cmake/install-local-bundles.sh"
        "${CMAKE_BINARY_DIR}/u110-local-backups"
        "$<TARGET_BUNDLE_DIR:U110Emulator_AU>"
        "$<TARGET_BUNDLE_DIR:U110Emulator_VST3>"
        "$<TARGET_BUNDLE_DIR:U110Emulator_Standalone>"
        "$ENV{HOME}/Library/Audio/Plug-Ins/Components/U-110 Emulator.component"
        "$ENV{HOME}/Library/Audio/Plug-Ins/VST3/U-110 Emulator.vst3"
        "$ENV{HOME}/Applications/U-110 Emulator.app"
      VERBATIM)
  endif()
endif()
if(BUILD_TESTING AND APPLE)
  add_executable(U110BundleTest ../tests/bundle_test.cpp)
  target_compile_definitions(U110BundleTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(U110BundleTest PRIVATE u110_core juce::juce_audio_utils)
  add_dependencies(U110BundleTest U110SealBundles)
  add_test(NAME u110_bundle_loading COMMAND U110BundleTest
    "$<TARGET_BUNDLE_DIR:U110Emulator_VST3>" "$<TARGET_BUNDLE_DIR:U110Emulator_AU>")
endif()

if(BUILD_TESTING AND APPLE)
  set_tests_properties(u110_bundle_loading PROPERTIES TIMEOUT 60)
endif()

if(APPLE)
  include(../cmake/HostedMouse.cmake)
endif()

if(BUILD_TESTING)
  add_executable(U110MidiBoundary ../tests/juce_sysex_boundary_test.cpp)
  target_link_libraries(U110MidiBoundary PRIVATE juce::juce_audio_devices)
  target_compile_definitions(U110MidiBoundary PRIVATE JUCE_USE_CURL=0)
  add_test(NAME u110_midi_boundary COMMAND U110MidiBoundary)
endif()
