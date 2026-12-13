#include "lp/lp.h"
#include <algorithm>
#include "machine.h"
#include "native_engine.h"
#include "rom_catalog.h"
#include <cmath>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace {
void require(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}
// Exercise the unmodified regular voice runtime as a control experiment.
void compareRegularEnvelope(unsigned selector, unsigned rising, unsigned falling) {
    const u110::Bytes silentRom(16, 0);
    lpLib::LP regular(silentRom);
    regular.write(0x11, 1); // Enable regular voice 0 in this isolated LP instance.
    constexpr unsigned maxFrames = 32000;
    for (const auto word : {rising, falling, rising}) {
        const auto start = regular.voiceState(0).volume;
        const auto rate = std::uint8_t(word);
        const auto target = std::uint8_t(word >> 8);
        regular.write(0x07, target);
        regular.write(0x06, rate); // Commit the parameter pair.
        unsigned frames = 0;
        do {
            regular.renderSample();
            ++frames;
        } while (frames < maxFrames && !regular.interruptActive());
        const bool completed = regular.interruptActive();
        if (completed) require(regular.read(0) == 0, "Control must report regular voice 0");
        const auto end = regular.voiceState(0).volume;
        require(end == lpLib::LP::envelopeLevel(target), "Control must reach the target before the observation limit");
        std::cout << "{\"model\":\"regular-voice-control\",\"service_selector\":" << selector
                  << ",\"word\":" << word << ",\"start_level\":" << start
                  << ",\"end_level\":" << end << ",\"completion_irq\":"
                  << (completed ? "true" : "false")
                  << ",\"frames_observed\":" << frames << "}\n";
        // Advance the test sequence manually even if the control never raises an IRQ.
    }
}
enum class Diagnostic { None, RegularEnvelope, SpecialRuntime, Carrier, SystemCheck, BatteryFault, WaveFault };

double measureCarrier(u110::Machine& machine,const char* selection,unsigned voice=30) {
    constexpr unsigned sampleRate=32000;
    std::array<float,256> left{},right{};
    unsigned crossings=0;
    double energy=0;
    float previous=0;
    for (unsigned offset=0;offset<sampleRate;offset+=left.size()) {
        require(machine.render(left.data(),right.data(),left.size(),sampleRate),"Carrier render must run");
        for (unsigned i=0;i<left.size();++i) {
            const auto sample=left[i];
            require(std::isfinite(sample) && sample==right[i],"Probe carrier is finite and dry dual mono");
            if ((offset || i) && previous<=0 && sample>0) ++crossings;
            energy+=double(sample)*sample;
            previous=sample;
        }
    }
    const auto& state=machine.state();
    const auto& parameters=state.pcm.parameters[voice];
    const unsigned pitchStep=parameters[4]|(unsigned(parameters[5])<<8);
    const auto rms=std::sqrt(energy/sampleRate);
    std::cout << "{\"carrier_selection\":\"" << selection
              << "\",\"pitch_step\":" << pitchStep
              << ",\"output_route_slots_0_1\":[" << unsigned(state.outputControl.routes[0])
              << ',' << unsigned(state.outputControl.routes[1]) << ']'
              << ",\"dry_crossings_per_second\":" << crossings
              << ",\"dry_rms\":" << rms << "}\n";
    require(crossings>=438 && crossings<=442,"Dry carrier must match the documented 440 Hz test tone");
    return rms;
}
// Fresh volatile diagnostic machine for each profile: the service SRAM test
// destroys its RAM. Never apply this sequence to a loaded product session.
void run(const u110::Bytes& firmware,const u110::Bytes& waves,bool observeGate,Diagnostic diagnostic) {
    const bool compareEnvelope=diagnostic==Diagnostic::RegularEnvelope;
    const bool systemCheck=diagnostic==Diagnostic::SystemCheck;
    const bool compareCarrier=diagnostic==Diagnostic::Carrier || systemCheck;
    const bool specialRuntime=diagnostic==Diagnostic::SpecialRuntime || compareCarrier;
    u110::ProbeOptions options;
    options.modelPlayback=true;options.playbackFrameRate=32000;options.traceLimit=0;
    options.diagnosticOutputGateWrites=observeGate;
    options.diagnosticSpecialEnvelope=specialRuntime;
    options.captureMidiOut=systemCheck;
    if(diagnostic==Diagnostic::BatteryFault) options.batteryMv=2400;
    if(observeGate) {
        options.registerTracePcs={0xcde8,0xcdeb,0xcded};
        options.registerTraceWords={0x54};options.registerTraceLimit=3;
    }
    std::ostringstream quiet;
    u110::Bytes waveFixture;
    if(diagnostic==Diagnostic::WaveFault) waveFixture=waves;
    u110::Machine machine(firmware,options,quiet,waveFixture.empty()?&waves:&waveFixture);
    auto advance=[&](unsigned ms) {
        return machine.advanceTo(machine.state().cycles+std::uint64_t(ms)*12000);
    };
    auto report=[&] {
        const auto panel=machine.panelFrame();
        std::cout<<"{\"profile\":\""<<(observeGate?"gate-latches":"strict")
                 <<"\",\"lcd\":["<<u110::jsonString(panel.lcd.row(0))<<','
                 <<u110::jsonString(panel.lcd.row(1))<<"]}\n";
    };
    const auto tap=[&](unsigned mask) {
        machine.setPanelMask(std::uint8_t(mask));require(advance(200),"Service button press must run");
        machine.setPanelMask(0);require(advance(300),"Service button release must run");
    };
    bool ramChecked=false,lcdChecked=false,keysChecked=false,batteryChecked=false,midiChecked=false;
    bool wavesChecked=false,cardsChecked=false;
    const auto checkPage=[&] {
        const auto panel=machine.panelFrame();
        const auto first=panel.lcd.row(0),second=panel.lcd.row(1);
        if(!ramChecked && first.find("1.S-RAM CHECK")==0) {
            require(advance(5000),"SRAM pattern test must run");
            const auto lcd=machine.panelFrame().lcd;
            require(lcd.row(0).find("RAM1 = OK")!=std::string::npos &&
                    lcd.row(1).find("RAM2 = OK")!=std::string::npos,"Both emulated SRAMs pass firmware readback");
            ramChecked=true;report();
        }
        if(!lcdChecked && first.find("2.LCD CHECK")==0) {
            require(advance(1000),"LCD pattern test must run");
            const auto lcd=machine.panelFrame().lcd;
            require(lcd.row(0)==std::string(16,char(255)) && lcd.row(1)==std::string(16,char(255)),
                    "Both LCD rows contain 16 all-dot cells");
            lcdChecked=true;report();
        }
        if(!keysChecked && first.find("3.KEY&LED CHECK")==0) {
            require(advance(1000),"Switch prompt must settle");
            const auto baseline=machine.panelFrame();
            for(unsigned key=0;key<6;++key) {
                machine.setPanelMask(std::uint8_t(1u<<key));
                require(advance(150),"Individual key press must run");
                const auto pressed=machine.panelFrame();
                require(pressed.lcd.row(0)!=baseline.lcd.row(0) || pressed.lcd.row(1)!=baseline.lcd.row(1),
                        "Each key changes the firmware LCD pattern");
                require(pressed.leds.partOn()==(key==u110::PanelInputs::Part) &&
                        pressed.leds.editOn()==(key==u110::PanelInputs::Edit),"PART and EDIT latches follow their own switches");
                machine.setPanelMask(0);
                require(advance(150),"Individual key release must run");
                const auto released=machine.panelFrame();
                require(released.lcd.row(0)==baseline.lcd.row(0) && released.lcd.row(1)==baseline.lcd.row(1) &&
                        !released.leds.partOn() && !released.leds.editOn(),"Switch markers and LEDs clear after release");
            }
            keysChecked=true;
            std::cout<<"{\"system_keys\":6,\"part_edit_latches_verified\":true}\n";
        }
        if(!batteryChecked && first.find("4.BATTERY CHECK")==0) {
            require(advance(300),"Battery reading settles");
            require(machine.panelFrame().lcd.row(1).find("3.0V  Good")!=std::string::npos,
                    "Firmware accepts the modeled 3.0 V battery");
            batteryChecked=true;report();
        }
        if(!midiChecked && first.find("5.MIDI CHECK")==0) {
            const auto received=machine.state().midiBytes;
            std::uint8_t byte=0;unsigned echoed=0;
            for(unsigned elapsed=0;elapsed<1500;++elapsed) {
                while(machine.takeMidiOut(byte)) {
                    require(machine.enqueueMidi(machine.state().cycles,&byte,1),"Virtual MIDI cable queues TX byte");
                    ++echoed;
                }
                require(advance(1),"Service MIDI loopback must run");
            }
            require(echoed>0 && machine.state().midiBytes>received && !machine.state().midiOverruns,
                    "Service MIDI returns real transmitted bytes to the firmware without UART overrun");
            const auto chain=machine.panelFrame().lcd.row(1);
            require(chain.find("===")!=std::string::npos && chain.find("Connect")==std::string::npos,
                    "Firmware draws its connected MIDI chain");
            midiChecked=true;
            std::cout<<"{\"system_midi_echoed\":"<<echoed<<",\"firmware_rx\":"<<machine.state().midiBytes-received<<"}\n";
            report();
        }
        if(!wavesChecked && first.find("6.WAVE ROM CHECK")==0) {
            require(advance(1000),"Wave ROM check settles");
            const auto lcd=machine.panelFrame().lcd;
            require(lcd.row(0)=="1.V0.08 2.V0.08 " && lcd.row(1)=="3.V0.08 4.V0.08 ",
                    "Firmware identifies all four pinned internal wave ROMs");
            wavesChecked=true;report();
        }
        if(!cardsChecked && first.find("7.ROM CARD CHECK")==0) {
            require(advance(1000),"Card check settles");
            const auto lcd=machine.panelFrame().lcd;
            require(lcd.row(0)=="1. ***  2. ***  " && lcd.row(1)=="3. ***  4. ***  ",
                    "Firmware reports all four unpopulated slots");
            cardsChecked=true;report();
        }
    };
    require(machine.setPanelMask(48),"DEC+INC accepted at reset");
    require(advance(6000),"Native service opening must run");
    machine.setPanelMask(0);require(advance(200),"Release reset buttons");
    require(machine.panelFrame().lcd.row(0).find("Test Mode")!=std::string::npos,"Original service opening displayed");
    report();bool stopped=false,sawOffset=false,sawMsb=false,sawSound=false;
    for(unsigned page=0;page<24 && !stopped;++page) {
        if(diagnostic==Diagnostic::WaveFault && machine.panelFrame().lcd.row(0).find("5.MIDI CHECK")==0) {
            // Change only the volatile ROM-bus fixture after firmware startup.
            constexpr unsigned bank=0x100000;
            std::swap_ranges(waveFixture.begin(),waveFixture.begin()+bank,waveFixture.begin()+bank);
            std::fill_n(waveFixture.begin()+2*bank,bank,0xff);
        }
        machine.setPanelMask(48);
        if(!advance(100)) {stopped=true;break;}
        machine.setPanelMask(0);
        if(!advance(500)) {stopped=true;break;}
        report();
        if(systemCheck) checkPage();
        if(diagnostic==Diagnostic::BatteryFault && machine.panelFrame().lcd.row(0).find("4.BATTERY CHECK")==0) {
            require(advance(300),"Low battery reading settles");
            const auto reading=machine.panelFrame().lcd.row(1);
            require(reading.find("Error")!=std::string::npos,
                    "Firmware reports an error for a modeled 2.4 V battery");
            std::cout<<"{\"battery_input_mv\":2400,\"system_battery_low_lcd\":"<<u110::jsonString(reading)<<"}\n";
            return;
        }
        if(diagnostic==Diagnostic::WaveFault && machine.panelFrame().lcd.row(0).find("6.WAVE ROM CHECK")==0) {
            require(advance(1000),"Wave fault report settles");
            const auto lcd=machine.panelFrame().lcd;
            report();
            require(lcd.row(0).find("1.# Err 2.# Err")!=std::string::npos &&
                    lcd.row(1).find("3.NoROM 4.V0.08")!=std::string::npos,
                    "Firmware distinguishes exchanged ROMs, an absent image and a valid image");
            return;
        }
        sawOffset|=machine.panelFrame().lcd.row(0).find("8.DAC OFFSET")!=std::string::npos;
        sawMsb|=machine.panelFrame().lcd.row(0).find("9.DAC MSB")!=std::string::npos;
        sawSound=machine.panelFrame().lcd.row(0).find("10.SOUND CHECK")!=std::string::npos;
        if(sawSound) break;
    }
    const auto& state=machine.state();
    if(!observeGate) {
        require(stopped && state.reason=="unmodeled_device" && state.operation=="write", "Strict profile must stop explicitly");
        require(state.device=="output_control_command" && state.pc==0x8b45 && state.address==0x1f08 && state.value==0,"Default output-control boundary remains unchanged");
        std::cout<<"{\"profile\":\"strict\",\"boundary_verified\":true}\n";
        return;
    }
    require(!stopped && sawOffset && sawMsb && sawSound,"Native DAC pages must lead to SOUND CHECK");
    require(state.outputControl.controlWrites>2,"DAC OFFSET actually toggles the output latch");
    require(quiet.str().find("\"84\":16399")!=std::string::npos,"Read-only CPU tap must observe scratch word 0x400f at the DAC selector store");
    std::array<std::uint8_t,16> ordinaryCarrier{};
    double ordinaryRms=0;
    for(unsigned voice=0;voice<32;++voice) {
        if(voice) tap(1u<<u110::PanelInputs::Right);
        report();
        std::ostringstream label;label<<"Output VOICE-"<<std::setfill('0')<<std::setw(2)<<voice;
        require(machine.panelFrame().lcd.row(1).find(label.str())!=std::string::npos,("Arrow selects native test voice "+std::to_string(voice)).c_str());
        require(machine.snapshot().playback.enabledMask==(std::uint32_t(1)<<voice),"Sound test enables exactly the requested regular voice");
        if(systemCheck && voice!=30) {
            const auto identity="voice-"+std::to_string(voice);
            measureCarrier(machine,identity.c_str(),voice);
        }
        if(compareCarrier && voice==30) {
            ordinaryCarrier=machine.state().pcm.parameters[30];
            ordinaryRms=measureCarrier(machine,"ordinary");
        }
    }
    for(unsigned effect=0;effect<2;++effect) {
        tap(effect?32:16);report();
        // Original v2.03 LCD spelling is TREMORO.
        require(machine.panelFrame().lcd.row(1).find(effect?"TREMORO":"CHORUS")!=std::string::npos,"Native DEC/INC selects each effect test");
        const auto& pcm=machine.state().pcm;const auto& parameters=pcm.parameters[32+effect];
        const auto ram=machine.batteryImage();
        const unsigned base=effect?0x1788:0x178c;
        const unsigned rising=ram.backup[base]|(unsigned(ram.backup[base+1])<<8);
        const unsigned falling=ram.backup[base+2]|(unsigned(ram.backup[base+3])<<8);
        require(rising==(effect?0xff5fu:0xd52bu) && falling==(effect?0xafa1u:0xc5d5u),"Firmware installs distinct rising/falling effect segments");
        require(specialRuntime || (parameters[6]|(unsigned(parameters[7])<<8))==rising,"Special selector retains the initial rising segment");
        require(pcm.configuration[2]==(effect?0x12:0x18),"Native effect test sets its observed configuration");
        require(machine.snapshot().playback.enabledMask==(std::uint32_t(1)<<30),"Special test uses regular sample voice 30 without aliasing selector 32/33");
        std::cout<<"{\"effect\":\""<<(effect?"tremolo":"chorus")<<"\",\"selector\":"<<32+effect
                 <<",\"rising_segment\":"<<rising<<",\"falling_segment\":"<<falling<<",\"sample_voice\":30}\n";
        if(compareEnvelope) compareRegularEnvelope(32+effect,rising,falling);
        if(compareCarrier) {
            require(pcm.parameters[30]==ordinaryCarrier,"Effect preserves all eight ordinary carrier words");
            const auto& output=machine.state().outputControl;
            require(output.routes[0]==1 && output.routes[1]==2,"Effect directs slots 0 and 1 to separate outputs");
            const auto rms=measureCarrier(machine,effect ? "tremolo" : "chorus");
            require(std::abs(rms-ordinaryRms)<=ordinaryRms*.01,"Diagnostic clock preserves dry carrier level");
            require(pcm.parameters[30]==ordinaryCarrier,"Completed special segments preserve the carrier words");
        }
        if(specialRuntime) {
            const auto beforeAcks=machine.state().specialAcks[effect];
            const auto beforeReads=machine.state().specialReadRequests[effect];
            require(advance(3500),"Special service dwell must run");
            const auto acks=machine.state().specialAcks[effect]-beforeAcks;
            const auto reads=machine.state().specialReadRequests[effect]-beforeReads;
            require(acks>=4 && reads>=4,"Firmware must complete and read back repeated special segments");
            std::cout << "{\"diagnostic_special_selector\":" << 32+effect
                      << ",\"acks\":" << acks << ",\"read_requests\":" << reads << "}\n";
        }
    }
    if(systemCheck) {
        require(ramChecked && lcdChecked && keysChecked && batteryChecked && midiChecked &&
                wavesChecked && cardsChecked,"All early system pages must be exercised");
        tap(48);
        require(machine.panelFrame().lcd.row(0).find("11.OUTPUT CHECK")==0,"Firmware enters the output check");
        for(unsigned jack=0;jack<6;++jack) {
            if(jack) tap(1u<<u110::PanelInputs::Right);
            report();
            std::array<std::array<float,320>,6> out{};
            std::array<float*,6> dry{};
            for(unsigned channel=0;channel<6;++channel) dry[channel]=out[channel].data();
            std::array<float,320> left{},right{};
            unsigned present=0,crossings=0;
            float lastSample=0;
            for(unsigned block=0;block<100;++block) {
                bool valid=false;
                require(machine.renderBounded(left.data(),right.data(),left.size(),32000,512,dry.data(),&valid) && valid,
                        "Output service tone renders with six modeled dry channels");
                for(unsigned channel=0;channel<6;++channel)
                    for(const auto sample:out[channel])
                        if(std::abs(sample)>.001f) {present|=1u<<channel;break;}
                for(const auto sample:out[jack]) {
                    if(lastSample<=0 && sample>0) ++crossings;
                    lastSample=sample;
                }
            }
            std::cout<<"{\"system_jack_selection\":"<<jack+1<<",\"signal_mask\":"<<present
                     <<",\"positive_crossings_per_second\":"<<crossings<<"}\n";
            require(present==(1u<<jack),"Exactly the selected modeled individual output carries the service tone");
            require(crossings>=438 && crossings<=442,"Selected output must carry the documented 440 Hz tone");
        }
        tap(48);report();
        require(machine.panelFrame().lcd.row(0).find("End of Test Mode")!=std::string::npos,"Firmware enters service exit");
    }
    std::cout<<"{\"profile\":\"gate-latches\",\"sound_test_reached\":true,\"regular_voice_selections\":32,\"effect_control_selections\":2,\"selector_scratch_word_verified\":16399}\n";
}
void checkDigitalSilence(const u110::Bytes& firmware,const u110::Bytes& waves) {
    auto roms=std::make_shared<u110::NativeRoms>();
    roms->firmware=std::make_shared<const u110::Bytes>(firmware);
    roms->waves=std::make_shared<const u110::Bytes>(waves);
    u110::NativeEngine engine(roms);
    require(engine.panelFrame().lcd.row(0).find("P-01:Ac.Piano")==0,"Factory piano is selected at cold boot");
    std::array<float,320> left{},right{};
    for(unsigned block=0;block<100;++block) {
        engine.render(left.data(),right.data(),left.size(),32000,1.f);
        for(unsigned sample=0;sample<left.size();++sample)
            require(left[sample]==0.f && right[sample]==0.f,"Digital mix is silent at maximum gain with no MIDI");
    }
    require(!engine.fault(),"Digital noise control must render without a fault");
    std::cout<<"{\"factory_piano_idle_zero_frames\":32000,\"analog_noise_measured\":false}\n";
}

}
int main(int argc,char** argv) {try {
    Diagnostic diagnostic=Diagnostic::None;
    if (argc==3) {
        const std::string flag=argv[2];
        if (flag=="--compare-regular-envelope") diagnostic=Diagnostic::RegularEnvelope;
        if (flag=="--diagnostic-special-runtime") diagnostic=Diagnostic::SpecialRuntime;
        if (flag=="--compare-carrier") diagnostic=Diagnostic::Carrier;
        if (flag=="--system-check") diagnostic=Diagnostic::SystemCheck;
    }
    require(argc==2 || diagnostic!=Diagnostic::None,
            "Usage: u110_service_test_probe ROM_FOLDER [--compare-regular-envelope|--diagnostic-special-runtime|--compare-carrier|--system-check]");
    auto images=u110::loadRoms(argv[1],u110::catalog());
    std::vector<u110::Bytes> inputs;
    for(unsigned i=1;i<5;++i) inputs.push_back(std::move(images[i].bytes));
    auto waves=u110::assembleWaves(inputs);
    run(images[0].bytes,waves,false,Diagnostic::None);
    run(images[0].bytes,waves,true,diagnostic);
    if(diagnostic==Diagnostic::SystemCheck) {
        run(images[0].bytes,waves,true,Diagnostic::BatteryFault);
        run(images[0].bytes,waves,true,Diagnostic::WaveFault);
        checkDigitalSilence(images[0].bytes,waves);
    }
    std::cout<<"{\"diagnostic_sequence_verified\":true,\"sound_test_reached\":true,\"modulation_audio_implemented\":false}\n";
} catch(const std::exception& error) {std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
