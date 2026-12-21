#!/usr/bin/env python3
"""Check the vendored CPU and generated catalog without the original D-20 tree or ROMs."""
from pathlib import Path
import hashlib
import json
import re
import sys

root = Path(__file__).resolve().parents[1]
pin = json.loads((root / 'references/d20-baseline.json').read_text(encoding="utf-8"))
for name, expected in pin['imported_files_sha256'].items():
    actual = hashlib.sha256((root / 'third_party/mcs96' / name).read_bytes()).hexdigest()
    if actual != expected:
        raise SystemExit(f'Imported CPU/reference changed: {name}')
timing = json.loads((root/'references/mcs96-adc-timing.json').read_text(encoding="utf-8"))
source = (root/'third_party/mcs96/mcs96_cpu.cpp').read_text(encoding="utf-8")
assert hashlib.sha256(source.encode()).hexdigest() == timing['base_sha256']
assert source.count('ad_done = current_time + 88;') == 1
patched = source.replace('ad_done = current_time + 88;', 'ad_done = current_time + u64(88) * cycles_scaling;')
patched = patched.replace('// Preserve the unbound D-110 default and existing conversion deadline.', '// U-110 build: preserve unbound-zero sampling; schedule 88 CPU state times.')
assert hashlib.sha256(patched.encode()).hexdigest() == timing['compiled_derivative_sha256']
if len(sys.argv)>1:
    guard=json.loads((root/'references/mcs96-no-progress-return.json').read_text(encoding="utf-8"))
    assert guard['base_sha256']==timing['compiled_derivative_sha256']
    guarded=patched.replace('break; // a case fell through without consuming cycles - avoid a hang','return int(total_cycles_ - startTotal); // Bound a no-progress instruction dispatch.')
    assert hashlib.sha256(guarded.encode()).hexdigest()==guard['compiled_derivative_sha256']
    midi=json.loads((root/'references/mcs96-u110-midi-timing.json').read_text(encoding="utf-8"))
    assert midi['base_sha256']==guard['compiled_derivative_sha256']
    midi_fixed=guarded.replace('serial_send_timer = total_cycles_ + 9600;', 'serial_send_timer = total_cycles_ + (((sp_con & 3) == 1 && baud_reg == 0x8005) ? u64(64) * 6 * 10 : u64(9600));')
    assert hashlib.sha256(midi_fixed.encode()).hexdigest()==midi['compiled_derivative_sha256']
    word=json.loads((root/'references/mcs96-word-bus.json').read_text(encoding="utf-8"))
    assert word['base_sha256']==midi['compiled_derivative_sha256']
    line='else if (busWrite8) { busWrite8(adr, u8(data)); busWrite8(adr + 1, u8(data >> 8)); }'
    wide=midi_fixed.replace(line,'else if (busWrite16) busWrite16(adr, data);\n\t'+line)
    original_header=(root/'third_party/mcs96/mcs96_cpu.h').read_text(encoding="utf-8")
    assert hashlib.sha256(original_header.encode()).hexdigest()==word['header_base_sha256']
    header=original_header.replace('std::function<void(u16 addr, u8 data)> busWrite8;', 'std::function<void(u16 addr, u8 data)> busWrite8;\n\t// Optional complete external word transaction; unset retains byte callbacks.\n\tstd::function<void(u16 addr, u16 data)> busWrite16;')
    assert hashlib.sha256(wide.encode()).hexdigest()==word['compiled_derivative_sha256']
    assert hashlib.sha256(header.encode()).hexdigest()==word['header_derivative_sha256']
    quiet = json.loads((root/'references/mcs96-quiet-step.json').read_text(encoding='utf-8'))
    assert quiet['base_sha256'] == word['compiled_derivative_sha256']
    compiled = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha256(compiled).hexdigest() == quiet['compiled_derivative_sha256']
    import difflib
    quiet_diff = difflib.unified_diff(wide.splitlines(True), compiled.decode().splitlines(True),
                                      fromfile='a/mcs96_cpu.cpp', tofile='b/mcs96_cpu.cpp')
    assert (root/quiet['patch']).read_text(encoding='utf-8') == ''.join(quiet_diff)
    if len(sys.argv) > 3:
        assert Path(sys.argv[3]).read_bytes() == header.encode(), 'Compiled CPU header differs'
    import difflib
    patch=''.join(difflib.unified_diff(midi_fixed.splitlines(True),wide.splitlines(True),fromfile='a/mcs96_cpu.cpp',tofile='b/mcs96_cpu.cpp'))+''.join(difflib.unified_diff(original_header.splitlines(True),header.splitlines(True),fromfile='a/mcs96_cpu.h',tofile='b/mcs96_cpu.h'))
    assert (root/word['patch']).read_text(encoding="utf-8")==patch
    import difflib
    assert (root/midi['patch']).read_text(encoding="utf-8")==''.join(difflib.unified_diff(guarded.splitlines(True),midi_fixed.splitlines(True),fromfile='a/mcs96_cpu.cpp',tofile='b/mcs96_cpu.cpp'))
    import difflib
    assert (root/guard['patch']).read_text(encoding="utf-8")==''.join(difflib.unified_diff(patched.splitlines(True),guarded.splitlines(True),fromfile='a/mcs96_cpu.cpp',tofile='b/mcs96_cpu.cpp'))
import difflib
expected_patch = ''.join(difflib.unified_diff(source.splitlines(True), patched.splitlines(True), fromfile='a/mcs96_cpu.cpp', tofile='b/mcs96_cpu.cpp'))
assert (root/timing['patch']).read_text(encoding="utf-8") == expected_patch
assert 'set(adc_after "ad_done = current_time + u64(88) * cycles_scaling;")' in (root/'cmake/Mcs96AdcTiming.cmake').read_text(encoding="utf-8")
catalog = json.loads((root / 'references/rom-catalog.json').read_text(encoding="utf-8"))
header = (root / 'src/rom_catalog.h').read_text(encoding="utf-8")
for spec in catalog:
    row = '{' + ','.join([json.dumps(spec['id']), json.dumps(spec['filename']), str(spec['size']), json.dumps(spec['sha256'])]) + '},'
    if row not in header:
        raise SystemExit(f'Generated ROM catalog differs: {spec["id"]}')
expected_ops = {int(x, 16) for x in re.findall(r'case 0x([0-9a-f]+):', (root / 'third_party/mcs96/mcs96_exec.hxx').read_text(encoding="utf-8")) if int(x, 16) < 512}
actual_ops = {int(x, 16) for x in re.findall(r'table\[0x([0-9a-f]+)\]=true;', (root / 'src/cpu_opcodes.h').read_text(encoding="utf-8"))}
if actual_ops != expected_ops:
    raise SystemExit('Opcode guard differs from pinned decoder')
print(f'PASS: {len(pin["imported_files_sha256"])} imported files, {len(catalog)} ROM specifications, {len(actual_ops)} supported dispatches')

lp=json.loads((root/'references/lp-reference.json').read_text(encoding="utf-8"))
for name, expected in lp['files_sha256'].items():
    assert hashlib.sha256((root/'third_party/88emu-lp'/name).read_bytes()).hexdigest()==expected, f'LP reference pin changed: {name}'
print(f"PASS: {len(lp['files_sha256'])} unmodified experimental LP reference files")

multiply=json.loads((root/'references/mcs96-indexed-multiply.json').read_text(encoding="utf-8"))
ops=(root/'third_party/mcs96/mcs96ops.hxx').read_text(encoding="utf-8")
assert hashlib.sha256(ops.encode()).hexdigest()==multiply['base_sha256']
start=ops.index('void Mcs96Cpu::mulub_indexed_3e_full()')
end=ops.index('\nvoid ',start+1)
before=ops[start:end]
assert before.count('TMP = reg_r8(OP2);')==1
after=before.replace('TMP = reg_r8(OP2);','TMP *= reg_r8(OP2);')
fixed=ops[:start]+after+ops[end:]
assert hashlib.sha256(fixed.encode()).hexdigest()==multiply['compiled_derivative_sha256']
assert (root/multiply['patch']).read_text(encoding="utf-8")==''.join(difflib.unified_diff(ops.splitlines(True),fixed.splitlines(True),fromfile='a/mcs96ops.hxx',tofile='b/mcs96ops.hxx'))
if len(sys.argv)>2:
    assert hashlib.sha256(Path(sys.argv[2]).read_bytes()).hexdigest()==multiply['compiled_derivative_sha256'],'Compiled operation derivative differs'
print('PASS: indexed MULUB correction is the only generated opcode change')
