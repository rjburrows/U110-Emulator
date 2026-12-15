"""Exercise the Logic-style echo route with a synthetic temporary patch.

Usage: python3 tests/direct_sysex_roundtrip.py PATH_TO_U110ShellTest ROM_FOLDER
Uses software MIDI endpoints only. No external instrument is addressed.
"""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def synthetic_midi():
    track = bytearray()
    for block in (1, 2):
        # Temporary patch at 01 01 00 and 01 02 00. Use 128 zero nibbles
        # per frame. Roland checksum covers the address and data.
        payload = bytes([1, block, 0]) + bytes(128)
        frame = bytes([0x41, 0x0F, 0x23, 0x12]) + payload + bytes([-sum(payload) % 128, 0xF7])
        assert len(frame) == 137
        track.extend(b'\x00\xf0\x81\x09' + frame)  # zero delta, F0, variable length 137
    track.extend(b'\x00\xff\x2f\x00')
    return struct.pack('>4sIHHH4sI', b'MThd', 6, 0, 1, 480, b'MTrk', len(track)) + track


if __name__ == '__main__':
    executable, roms = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory() as folder:
        midi = Path(folder) / 'synthetic.mid'
        midi.write_bytes(synthetic_midi())
        subprocess.run([executable.resolve(), '--au-direct-midi', roms.resolve(), midi], check=True)
