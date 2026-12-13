#include "MidiBackend.h"
namespace {
bool available(const juce::Array<juce::MidiDeviceInfo>& ports,const juce::String& id){for(const auto& port:ports)if(port.identifier==id)return true;return false;}
struct CoreInput final:MidiInputConnection {std::unique_ptr<juce::MidiInput> port;void start()override{port->start();}void stop()override{port->stop();}};
struct CoreOutput final:MidiOutputConnection {std::unique_ptr<juce::MidiOutput> port;void send(const juce::MidiMessage& message)override{port->sendMessageNow(message);}};
struct CoreBackend final:MidiTransferBackend {
    bool available(const juce::String& id,bool input)override{return ::available(input?juce::MidiInput::getAvailableDevices():juce::MidiOutput::getAvailableDevices(),id);}
    std::unique_ptr<MidiInputConnection> openInput(const juce::String& id,juce::MidiInputCallback* callback)override{auto result=std::make_unique<CoreInput>();result->port=juce::MidiInput::openDevice(id,callback);if(!result->port)return {};return result;}
    std::unique_ptr<MidiOutputConnection> openOutput(const juce::String& id)override{auto result=std::make_unique<CoreOutput>();result->port=juce::MidiOutput::openDevice(id);if(!result->port)return {};return result;}
};
}
std::shared_ptr<MidiTransferBackend> makeCoreMidiBackend(){return std::make_shared<CoreBackend>();}
