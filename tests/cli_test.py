import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = sys.argv[1]
checks = 0
def run(args, code, text):
    global checks
    p = subprocess.run([exe, *args], capture_output=True, text=True, timeout=10)
    if p.returncode != code or text not in p.stdout+p.stderr:
        raise AssertionError((args, p.returncode, p.stdout, p.stderr))
    checks += 1

run(['--help'], 0, 'stage 0')
run([], 2, '--rom-dir is required')
run(['--bogus'], 2, 'Unknown option')
run(['--rom-dir'], 2, 'Missing value')
for bad in ['-1', '0', '120000001', '12x', '18446744073709551616']:
    run(['--rom-dir', '.', '--cycles', bad], 2, 'error')
run(['--rom-dir', '.', '--validate-only', '--trace', 'x'], 2, 'cannot be combined')
run(['--rom-dir', '.', '--stage0', '--stage1a'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1a', '--stage1b'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1a', '--floating-p24-high'], 2, 'requires the current')
run(['--rom-dir', '.', '--stage0', '--floating-p24-high'], 2, 'requires the current')
run(['--rom-dir', '.', '--stage1b', '--floating-p24-high'], 2, 'requires the current')
run(['--rom-dir', '.', '--stage1b', '--stage1c'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1c', '--floating-p24-high'], 2, 'requires the current')
run(['--rom-dir', '.', '--stage1c', '--lcd-no-completion-irq'], 2, 'requires the current')
run(['--rom-dir', '.', '--stage1c', '--stage1d'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1d', '--battery-mv', '3000'], 2, 'requires the current')
run(['--rom-dir', '.', '--battery-mv', '5001'], 2, 'error')
run(['--rom-dir', '.', '--battery-mv', '-1'], 2, 'error')
run(['--rom-dir', '.', '--battery-mv'], 2, 'Missing value')
run(['--rom-dir', '.', '--stage1d', '--stage1e'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1e', '--stage0'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1e', '--stage1f'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1f', '--stage1d'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1f', '--stage1g'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1g', '--mute-sense-low'], 2, 'requires the current')
run(['--rom-dir', '.', '--stage1g', '--stage1h'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1h', '--stage1i'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1i', '--stage1j'], 2, 'Choose only one')
run(['--rom-dir', '.', '--stage1j', '--stage0'], 2, 'Choose only one')
with tempfile.TemporaryDirectory(prefix='u110-cli-') as temp:
    folder = Path(temp)
    run(['--rom-dir', str(folder/'missing')], 1, 'does not exist')
    run(['--rom-dir', temp, '--validate-only'], 1, 'Missing required ROM firmware')
    rom = folder/'roland_u110_pgm_(15179960).bin'
    rom.write_bytes(b'x')
    run(['--rom-dir', temp], 1, 'Wrong size')
    rom.write_bytes(bytes(65536))
    run(['--rom-dir', temp], 1, 'SHA-256 mismatch')
    rom.unlink()
    (folder/'huge.bin').write_bytes(bytes(524289))
    run(['--rom-dir', temp], 1, 'Missing required ROM firmware')
    (folder/'huge.bin').unlink()
    for i in range(129): (folder/f'{i}.bin').write_bytes(b'')
    run(['--rom-dir', temp], 1, 'Too many ROM candidates')
print(f'PASS: {checks} CLI checks')
