# Explicit release target only. A regular build never runs installer compilers.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/u110-release-$<CONFIG>.json"
  CONTENT "{\"version\":\"${PROJECT_VERSION}\",\"system\":\"${CMAKE_SYSTEM_NAME}\",\"config\":\"$<CONFIG>\",\"msvc\":\"${MSVC}\",\"static_msvc_runtime\":\"${U110_STATIC_MSVC_RUNTIME}\"}\n")
set(package_deps U110Emulator_Standalone U110Emulator_VST3)
if(APPLE)
  list(APPEND package_deps U110SealBundles)
endif()
add_custom_target(u110_package
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/package_release.py"
    --build-dir "${CMAKE_BINARY_DIR}" --juce-source "${U110_JUCE_SOURCE_DIR}" --config "$<CONFIG>"
  DEPENDS ${package_deps}
  VERBATIM)
if(BUILD_TESTING)
  add_test(NAME u110_packaging COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_packaging.py")
endif()
