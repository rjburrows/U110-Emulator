#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
struct MidiInputConnection {virtual ~MidiInputConnection()=default;virtual void start()=0;virtual void stop()=0;};
struct MidiOutputConnection {virtual ~MidiOutputConnection()=default;virtual void send(const juce::MidiMessage&)=0;};
struct MidiTransferBackend {
    virtual ~MidiTransferBackend()=default;
    virtual bool available(const juce::String&,bool input)=0;
    virtual std::unique_ptr<MidiInputConnection> openInput(const juce::String&,juce::MidiInputCallback*)=0;
    virtual std::unique_ptr<MidiOutputConnection> openOutput(const juce::String&)=0;
};
std::shared_ptr<MidiTransferBackend> makeCoreMidiBackend();
