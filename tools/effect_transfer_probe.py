#!/usr/bin/env python3
"""Compare observable signatures of isolated U-110 effect hypotheses."""

import json
import math
import struct

FRAME_RATE = 32_000
SERVICE_TONE_HZ = 440
RAM_BYTES = 2_048


def envelope_units(target):
    """Decode an ordinary LP envelope target, before the final << 13."""
    if target < 0x30:
        return 0
    mantissa = 16 | (target & 15)
    shift = (target >> 4) - 7
    return mantissa << shift if shift >= 0 else mantissa >> -shift


class DelayControl:
    """One quantized history stream and two illustrative sum/difference slots."""

    def __init__(self, sample_bytes):
        self.format = 'b' if sample_bytes == 1 else 'h'
        self.sample_bytes = sample_bytes
        self.memory = bytearray(RAM_BYTES)
        self.scale = (1 << (sample_bytes * 8 - 1)) - 1
        self.write_offset = 0

    def frame(self, dry, tap_bytes=None):
        wet = 0.0
        if tap_bytes is not None:
            if not self.sample_bytes <= tap_bytes < RAM_BYTES or tap_bytes % self.sample_bytes:
                raise ValueError("Tap must address an aligned past sample in effect RAM")
            read_offset = (self.write_offset - tap_bytes) % RAM_BYTES
            wet = struct.unpack_from('<' + self.format, self.memory, read_offset)[0] / self.scale
        value = round(max(-1, min(1, dry)) * self.scale)
        struct.pack_into('<' + self.format, self.memory, self.write_offset, value)
        self.write_offset = (self.write_offset + self.sample_bytes) % RAM_BYTES
        return dry + wet, dry - wet


def impulse_signature(sample_bytes, tap_bytes):
    model = DelayControl(sample_bytes)
    # Write the impulse at the final slot, then read it after the write head wraps.
    for _ in range(RAM_BYTES // sample_bytes - 1):
        assert model.frame(0.0) == (0.0, 0.0)
    assert model.frame(1.0, tap_bytes) == (1.0, 1.0)
    expected = tap_bytes // sample_bytes
    for frame in range(1, expected + 2):
        slots = model.frame(0.0, tap_bytes)
        assert slots == ((1.0, -1.0) if frame == expected else (0.0, 0.0))
    return expected


def main():
    # High bytes of the two observed chorus service-test words.
    low, high = map(envelope_units, (0xC5, 0xD5))
    for sample_bytes in (1, 2):
        first = impulse_signature(sample_bytes, low)
        last = impulse_signature(sample_bytes, high)
        print(json.dumps({
            'hypothesis': 'envelope-addressed history with sum/difference slots',
            'sample_bytes': sample_bytes,
            'tap_bytes': [low, high],
            'echo_frames': [first, last],
            'echo_ms': [1000 * frame / FRAME_RATE for frame in (first, last)],
            'carrier_lag_degrees_mod_360': [
                round((frame * SERVICE_TONE_HZ * 360 / FRAME_RATE) % 360, 3)
                for frame in (first, last)
            ],
        }))

    # A memoryless gain model can only respond while the input is present.
    # Use the observed tremolo service targets and a candidate unity of 4096.
    low, high = map(envelope_units, (0xAF, 0xFF))
    gains = [level / 4096 for level in (low, high)]
    print(json.dumps({
        'hypothesis': 'memoryless tremolo gain',
        'gain_range': gains,
        'gain_span_db': 20 * math.log10(gains[1] / gains[0]),
        'echo_frames': [],
    }))


if __name__ == '__main__':
    main()
