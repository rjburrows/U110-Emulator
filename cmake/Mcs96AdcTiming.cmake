# Keep the imported CPU source byte-identical. Compile a generated derivative
# containing only the separately recorded ADC oscillator-unit correction.
set(adc_base "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mcs96/mcs96_cpu.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${adc_base}")
file(SHA256 "${adc_base}" adc_base_sha)
if(NOT adc_base_sha STREQUAL "ff2c0a030f9432fe5218fa5b1995bd3d31afc7e5fd134d77edc93d35523a4929")
  message(FATAL_ERROR "ADC timing patch requires the pinned D-20 CPU source")
endif()
file(READ "${adc_base}" adc_source)
set(adc_before "ad_done = current_time + 88;")
set(adc_after "ad_done = current_time + u64(88) * cycles_scaling;")
string(REPLACE "${adc_before}" "${adc_after}" adc_patched "${adc_source}")
if(adc_patched STREQUAL adc_source)
  message(FATAL_ERROR "ADC timing patch did not apply")
endif()
string(REPLACE "// Preserve the unbound D-110 default and existing conversion deadline."
  "// U-110 build: preserve unbound-zero sampling; schedule 88 CPU state times."
  adc_patched "${adc_patched}")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(adc_generated "${CMAKE_CURRENT_BINARY_DIR}/generated/mcs96_cpu.cpp")
# The derivative SHA-256 pins include LF bytes, including on Windows.
file(CONFIGURE OUTPUT "${adc_generated}" CONTENT "${adc_patched}" @ONLY NEWLINE_STYLE LF)
