"""U-110 adaptation of D-20 private JUCE MIDI preparation (AGPL-3.0)."""
import sys, hashlib, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
PATCHES = ROOT / 'patches/juce-8.0.15'


def read_text(path):
    return path.read_text(encoding='utf-8')


def write_text(path, content):
    path.write_text(content, encoding='utf-8')


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError('JUCE patch anchor changed; refusing an ambiguous patch')
    return text.replace(old, new, 1)


def replace_class(text, name, replacement):
    start = text.index('class ' + name + '\n')
    end = text.index('\n};', start) + len('\n};')
    return text[:start] + replacement.rstrip() + text[end:]



def prepare(source, output):
    if source.resolve() == output.resolve():
        raise ValueError("Expected a private JUCE build tree")
    for rel, digest in json.loads(read_text(PATCHES / 'upstream-sha256.json')).items():
        original = read_text(source / rel)
        if hashlib.sha256(original.encode()).hexdigest() != digest:
            raise ValueError("Unexpected JUCE 8.0.15 input: " + rel)
        write_text(output / rel, original)
    basic = output / 'modules/juce_audio_basics/midi'
    path = basic / 'juce_MidiDataConcatenator.h'
    text = replace_class(read_text(path), 'MidiDataConcatenator',
                         read_text(PATCHES / 'BoundedSysex.h') + '\n' +
                         read_text(PATCHES / 'MidiDataConcatenator.h'))
    # System Reset is a real-time byte, including when interleaved with SysEx.
    text = replace_once(text, 'return std::byte (0xf8) <= byte && byte <= std::byte (0xfe);',
                              'return std::byte (0xf8) <= byte;')
    write_text(path, text)
    for filename, name in [('juce_UMPDispatcher.h', 'BytestreamToUMPDispatcher'),
                           ('juce_UMPMidi1ToBytestreamTranslator.h', 'SingleGroupMidi1ToBytestreamTranslator')]:
        path = basic / 'ump' / filename
        write_text(path, replace_class(read_text(path), name, read_text(PATCHES / (name + '.h'))))
    devices = output / 'modules/juce_audio_devices/midi_io'
    path = devices / 'juce_MidiDevices.h'
    text = read_text(path)
    text = replace_once(text, '    void start();',
        '    // U-110: call with the sender stopped; clears this client\'s partial assembly.\n'
        '    void resetPendingSysex();\n    void start();')
    text = replace_once(text, '    virtual ~MidiInputCallback()  = default;',
        '    virtual ~MidiInputCallback()  = default;\n'
        '    // D-20 private JUCE extension; called on the MIDI input thread.\n'
        '    virtual void handleSysexInputError (MidiInput*, const String&) {}')
    write_text(path, text)
    path = devices / 'juce_MidiDevices.cpp'
    text = read_text(path)
    text = replace_once(text, '    void start()\n',
        '    void resetPendingSysex()\n    {\n'
        '        const SpinLock::ScopedLockType lock { spinLock };\n'
        '        converter.reset();\n    }\n\n    void start()\n')
    text = replace_once(text, '        connection.addConsumer (*this);',
        '        converter.translator.setU110SysexCallbacks (\n'
        '            [this] (const uint8* data, int size, double time)\n'
        '            {\n'
        '                callbacks.call ([&] (MidiInputCallback& cb) { cb.handlePartialSysexMessage (owner, data, size, time); });\n'
        '            },\n'
        '            [this] (const char* reason)\n'
        '            {\n'
        '                callbacks.call ([&] (MidiInputCallback& cb) { cb.handleSysexInputError (owner, String (reason)); });\n'
        '            });\n'
        '        connection.addConsumer (*this);')
    text = replace_once(text, 'MidiInput::MidiInput() = default;',
        'void MidiInput::resetPendingSysex() { pimpl->resetPendingSysex(); }\n\nMidiInput::MidiInput() = default;')
    write_text(path, text)

if __name__ == '__main__':
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
