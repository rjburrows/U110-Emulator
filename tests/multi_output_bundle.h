#pragma once
// Included inside bundle_test's test namespace, after JUCE/core includes.
juce::MemoryBlock outputSixState(const juce::String& folder){
    static juce::String previous;static juce::MemoryBlock cached;if(previous==folder && cached.getSize())return cached;
    auto specs=u110::catalog();
    specs.front().allowAliases=true;
    specs.push_back(u110::firmware200());
    auto images=u110::findRomImages(folder.toStdString(),specs);
    const auto find=[&](const u110::RomSpec& spec) {
        return std::find_if(images.begin(),images.end(),[&](const auto& image){return image.spec.id==spec.id;});
    };
    auto firmware=find(specs.front());
    if(firmware==images.end())firmware=find(specs.back());
    check(firmware!=images.end(),"Missing fixture firmware");
    auto roms=std::make_shared<u110::NativeRoms>();
    roms->firmware=std::make_shared<const u110::Bytes>(std::move(firmware->bytes));
    std::vector<u110::Bytes> waves;
    for(unsigned i=1;i<5;++i) {
        const auto wave=find(specs[i]);
        check(wave!=images.end(),"Missing fixture wave ROM");
        waves.push_back(std::move(wave->bytes));
    }
    roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(waves));
    u110::acceptance::PartAudit a(roms);for(unsigned bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u})a.tap(bit);a.adjust(-2);a.play();a.enterPart(0);a.taps(3,2);a.adjust(5);a.row("OUTPUT ASGN =  6");a.tap(3);a.adjust(8);a.row("MIDI RCV. CH=  9");a.play();const auto memory=a.engine.batteryImage();u110::Bytes bytes(memory.backup.begin(),memory.backup.end());bytes.insert(bytes.end(),memory.external.begin(),memory.external.end());
    juce::XmlElement xml("U110LoaderState");xml.setAttribute("schema","4");xml.setAttribute("volume",.75);xml.setAttribute("romFolder",folder);xml.setAttribute("engine","native");xml.setAttribute("patchRam",juce::Base64::toBase64(bytes.data(),bytes.size()));xml.setAttribute("patchSha256",juce::String(u110::sha256(bytes)));juce::AudioProcessor::copyXmlToBinary(xml,cached);previous=folder;return cached;
}
void vstOutputs(juce::AudioPluginInstance& plugin,const juce::String& folder){
    juce::MemoryBlock saved;plugin.getStateInformation(saved);auto container=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));check(bool(container),"VST3 multi-output state container");container->deleteAllChildElementsWithTagName("IComponent");container->createNewChildElement("IComponent")->addTextElement(outputSixState(folder).toBase64Encoding());juce::MemoryBlock state;juce::AudioProcessor::copyXmlToBinary(*container,state);plugin.setStateInformation(state.getData(),int(state.getSize()));
    for(unsigned mask:{63u,32u}){plugin.releaseResources();auto buses=plugin.getBusesLayout();for(int bus=1;bus<7;++bus)buses.outputBuses.set(bus,mask&(1u<<(bus-1))?juce::AudioChannelSet::mono():juce::AudioChannelSet::disabled());check(plugin.setBusesLayout(buses),"VST3 accepts full and sparse mono output arrangements");plugin.prepareToPlay(48000,128);juce::AudioBuffer<float> audio(plugin.getTotalNumOutputChannels(),128);juce::MidiBuffer midi;const int six=plugin.getChannelIndexInProcessBlockBuffer(false,6,0);bool heard=false;
        for(unsigned i=0;i<12000 && !heard;++i){midi.addEvent(juce::MidiMessage::noteOn(9,60,juce::uint8(100)),0);plugin.processBlock(audio,midi);heard=audio.getMagnitude(six,0,128)>.01f;if(!heard)std::this_thread::sleep_for(std::chrono::milliseconds(5));}check(heard && audio.getMagnitude(0,0,128)>.01f,"Actual VST3 routes channel-nine fixture to physical output six and full Mix");
        for(int bus=1;bus<6;++bus)if(plugin.getChannelCountOfBus(false,bus))check(audio.getMagnitude(plugin.getChannelIndexInProcessBlockBuffer(false,bus,0),0,128)==0,"VST3 unused independent buses remain silent");midi.addEvent(juce::MidiMessage::allNotesOff(9),0);for(unsigned i=0;i<700;++i)plugin.processBlock(audio,midi);check(audio.getMagnitude(0,128)==0,"VST3 note-off clears every active bus");
    }std::cout<<"PASS: actual VST3 full/sparse independent output-six routing, Mix and release\n";
}
void auOutputs(AudioComponentPlugInInterface* api,const juce::String& folder,AudioTimeStamp& time,unsigned channels=1){
    const auto getProperty=reinterpret_cast<AudioUnitGetPropertyProc>(api->Lookup(kAudioUnitGetPropertySelect));const auto setProperty=reinterpret_cast<AudioUnitSetPropertyProc>(api->Lookup(kAudioUnitSetPropertySelect));const auto render=reinterpret_cast<AudioUnitRenderProc>(api->Lookup(kAudioUnitRenderSelect));const auto sendMidi=reinterpret_cast<MusicDeviceMIDIEventProc>(api->Lookup(kMusicDeviceMIDIEventSelect));
    AudioStreamBasicDescription format{};UInt32 size=sizeof(format);check(getProperty(api,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,6,&format,&size)==noErr && format.mChannelsPerFrame==channels,"AU independent element has its negotiated format");
    CFPropertyListRef saved=nullptr;UInt32 bytes=sizeof(saved);check(getProperty(api,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&saved,&bytes)==noErr,"AU multi-output class info");auto state=CFDictionaryCreateMutableCopy(nullptr,0,static_cast<CFDictionaryRef>(saved));CFRelease(saved);const auto payload=outputSixState(folder);auto data=CFDataCreate(nullptr,static_cast<const UInt8*>(payload.getData()),CFIndex(payload.getSize()));CFDictionarySetValue(state,CFSTR("jucePluginState"),data);CFRelease(data);CFPropertyListRef property=state;check(setProperty(api,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&property,sizeof(property))==noErr,"AU native output-six fixture restore");CFRelease(state);
    std::array<float,128> left{},right{};struct MainBuffers{UInt32 count;AudioBuffer buffers[2];} main{2,{{1,sizeof(left),left.data()},{1,sizeof(right),right.data()}}};std::array<std::array<float,128>,6> dry{};std::array<float,128> dryRight{};AudioUnitRenderActionFlags flags=0;
    const auto dryBus=[&](unsigned bus) {
        dryRight.fill(1);
        MainBuffers list{channels,{{1,sizeof(dry[bus-1]),dry[bus-1].data()},{1,sizeof(dryRight),dryRight.data()}}};
        flags=0;
        check(render(api,&flags,&time,bus,128,reinterpret_cast<AudioBufferList*>(&list))==noErr,"AU auxiliary bus render");
        if(channels==2)check(dryRight==dry[bus-1],"Logic stereo auxiliary mirrors the same dry tap on both channels");
    };
    const auto block=[&]{time.mSampleTime+=128;dryBus(6);flags=0;check(render(api,&flags,&time,0,128,reinterpret_cast<AudioBufferList*>(&main))==noErr,"AU full Mix render alongside mono buses");for(unsigned bus=1;bus<6;++bus)dryBus(bus);const auto cached=dry[5];dryBus(6);check(cached==dry[5],"Repeated AU output render at one timestamp uses the same native frame");};
    bool heard=false;for(unsigned i=0;i<12000 && !heard;++i){check(sendMidi(api,0x98,60,100,0)==noErr,"AU channel-nine note-on");block();heard=std::any_of(dry[5].begin(),dry[5].end(),[](float value){return std::abs(value)>.01f;});if(!heard)std::this_thread::sleep_for(std::chrono::milliseconds(5));}check(heard && std::any_of(left.begin(),left.end(),[](float value){return std::abs(value)>.01f;}),"Actual AU routes native fixture to output six and full Mix");for(unsigned c=0;c<5;++c)check(std::all_of(dry[c].begin(),dry[c].end(),[](float value){return value==0;}),"AU unused mono outputs have exact silence");check(sendMidi(api,0xb8,123,0,0)==noErr,"AU all notes off on fixture channel");for(unsigned i=0;i<700;++i)block();check(std::all_of(dry[5].begin(),dry[5].end(),[](float value){return value==0;}),"AU independent output completes note-off");std::cout<<"PASS: actual AU seven output elements, output-six routing and same-timestamp render caching\n";
}
