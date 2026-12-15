# Compose a bounded no-progress return after the separately pinned ADC correction.
file(READ "${adc_generated}" guard_source)
set(guard_before "break; // a case fell through without consuming cycles - avoid a hang")
set(guard_after "return int(total_cycles_ - startTotal); // Bound a no-progress instruction dispatch.")
string(REPLACE "${guard_before}" "${guard_after}" guard_patched "${guard_source}")
if(guard_patched STREQUAL guard_source)
  message(FATAL_ERROR "CPU no-progress guard did not apply")
endif()
file(CONFIGURE OUTPUT "${adc_generated}" CONTENT "${guard_patched}" @ONLY NEWLINE_STYLE LF)
