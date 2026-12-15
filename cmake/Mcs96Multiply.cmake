# Preserve pinned imports; correct only the documented indexed MULUB operation.
set(multiply_base "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mcs96/mcs96ops.hxx")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${multiply_base}")
file(SHA256 "${multiply_base}" multiply_sha)
if(NOT multiply_sha STREQUAL "0bae3a0ed76a7bcdfab4c6578a9471737cadb7f99870d0336e68ca74f43dac2f")
  message(FATAL_ERROR "Indexed multiply correction requires the pinned CPU operations")
endif()
file(READ "${multiply_base}" multiply_source)
set(multiply_before [==[void Mcs96Cpu::mulub_indexed_3e_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = reg_r8(OP2);
	reg_w16(OP3, TMP);
	next(OPI & 0x01 ? 21 : 20);
}
]==])
set(multiply_after [==[void Mcs96Cpu::mulub_indexed_3e_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP3, TMP);
	next(OPI & 0x01 ? 21 : 20);
}
]==])
string(REPLACE "${multiply_before}" "${multiply_after}" multiply_patched "${multiply_source}")
if(multiply_patched STREQUAL multiply_source)
  message(FATAL_ERROR "Indexed multiply correction did not apply")
endif()
set(multiply_generated "${CMAKE_CURRENT_BINARY_DIR}/generated/mcs96ops.hxx")
file(CONFIGURE OUTPUT "${multiply_generated}" CONTENT "${multiply_patched}" @ONLY NEWLINE_STYLE LF)
