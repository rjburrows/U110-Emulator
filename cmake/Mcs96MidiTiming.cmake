# Fourth, narrowly scoped derivative. Original CPU imports remain byte-identical.
file(READ "${adc_generated}" midi_timing_source)
set(midi_timing_before "serial_send_timer = total_cycles_ + 9600;")
set(midi_timing_after "serial_send_timer = total_cycles_ + (((sp_con & 3) == 1 && baud_reg == 0x8005) ? u64(64) * 6 * 10 : u64(9600));")
string(REPLACE "${midi_timing_before}" "${midi_timing_after}" midi_timing_patched "${midi_timing_source}")
if(midi_timing_patched STREQUAL midi_timing_source)
  message(FATAL_ERROR "Known U-110 MIDI frame timing correction did not apply")
endif()
file(CONFIGURE OUTPUT "${adc_generated}" CONTENT "${midi_timing_patched}" @ONLY NEWLINE_STYLE LF)
