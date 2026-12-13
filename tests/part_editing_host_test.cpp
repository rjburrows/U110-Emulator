#include "PluginProcessor.h"
#include "rom_catalog.h"
#include "sysex.h"
#include "../tools/part_editing_audit.h"
#include <chrono>
#include <iostream>
#include <thread>

void runPartEditingHostTests(const char* directory,const juce::File& preview){
    unsigned checks=0;const auto check=[&](bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);};
    auto images=u110::loadRoms(directory,u110::catalog());auto roms=std::make_shared<u110::NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));
    std::vector<u110::Bytes> waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(waves));
    const auto fixture=u110::acceptance::runPartEditingAudit(roms,std::cout);
    const auto wait=[&](U110Processor& processor){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(processor.session.view().busy && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));check(!processor.session.view().busy && processor.session.view().loaded,"Custom-part host session must finish worker preparation");};
    U110Processor original;original.session.request(directory,std::make_shared<const u110::BatteryImage>(fixture.split));wait(original);
    juce::MemoryBlock state;original.getStateInformation(state);U110Processor restored;restored.setStateInformation(state.getData(),int(state.getSize()));wait(restored);
    const auto expected=u110::parsePatchFile(u110::exportPatchFile(*roms,fixture.split,false)),actual=u110::parsePatchFile(u110::exportPatchFile(*roms,*restored.session.view().bootMemory,false));
    check(expected.packets.size()==2 && actual.packets.size()==2 && expected.packets[0].data==actual.packets[0].data && expected.packets[1].data==actual.packets[1].data,"Schema-4 project restore must preserve complete custom split patch read back through firmware");
    restored.prepareToPlay(48000,256);juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;
    const auto render=[&](unsigned frames){float peak=0;while(frames){const auto n=std::min(frames,256u);audio.setSize(2,int(n),false,false,true);restored.processBlock(audio,midi);check(restored.session.audioFault()==0,"Actual processor custom-part playback remains healthy");peak=std::max(peak,audio.getMagnitude(0,int(n)));frames-=n;}return peak;};
    for(int key:{59,60}){midi.addEvent(juce::MidiMessage::noteOn(1,key,juce::uint8(100)),0);check(render(9600)>.01f,"Both sides of restored custom split produce audio in processBlock");midi.addEvent(juce::MidiMessage::noteOff(1,key),0);render(96000);check(audio.getMagnitude(0,audio.getNumSamples())==0,"Restored custom split completes native note-off");}
    std::unique_ptr<juce::AudioProcessorEditor> editor(restored.createEditor());auto* panel=editor->findChildWithID("frontPanel");
    const auto tap=[&](const char* id){auto* button=dynamic_cast<juce::TextButton*>(panel->findChildWithID(juce::String("panel.")+id));check(button && button->isEnabled(),"Actual editor part control must be connected");button->setState(juce::Button::buttonDown);render(2400);button->setState(juce::Button::buttonNormal);render(7200);};
    tap("edit");tap("cursorLeft");tap("cursorLeft");tap("cursorRight");tap("inc");tap("cursorLeft");tap("cursorLeft");tap("cursorRight");tap("inc");tap("inc");tap("part");
    for(unsigned i=0;i<5;++i)tap("cursorLeft");for(unsigned i=0;i<5;++i)tap("cursorRight");
    NativeState live;check(restored.session.nativeState(live) && live.panel.lcd.row(0).find("PART6")!=std::string::npos && live.panel.leds.partOn() && live.panel.leds.editOn(),"Actual editor selects part six with genuine red Part/Edit latch states");
    // Give the real UI timer a chance to consume that native frame.
    std::this_thread::sleep_for(std::chrono::milliseconds(45));juce::Timer::callPendingTimersSynchronously();
    juce::Image image(juce::Image::RGB,editor->getWidth()*2,editor->getHeight()*2,true);juce::Graphics graphics(image);graphics.addTransform(juce::AffineTransform::scale(2.f));editor->paintEntireComponent(graphics,true);
    const auto lensLit=[&](const char* id) {
        const auto* button=panel->findChildWithID(id);
        if(!button) return false;
        const auto centre=editor->getLocalPoint(button,juce::Point<int>(button->getWidth()/2,6));
        const auto pixel=image.getPixelAt(2*centre.x,2*centre.y);
        return pixel.getRed()>200 && pixel.getGreen()<130;
    };
    check(lensLit("panel.part") && lensLit("panel.edit"),
          "Original firmware activity lights both centred red cap lenses in the actual editor");
    if(preview!=juce::File{}){auto stream=preview.createOutputStream();check(stream && stream->setPosition(0) && stream->truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image,*stream),"Saved actual firmware part-selection preview");}
    tap("part");for(unsigned i=0;i<4;++i)tap("edit");check(restored.session.nativeState(live) && !live.panel.leds.partOn() && !live.panel.leds.editOn(),"Exiting real editor operations clears firmware Part/Edit LEDs");
    std::cout<<"PASS: "<<checks<<" custom part/project/editor checks; no ROM or patch dumps written\n";
}
