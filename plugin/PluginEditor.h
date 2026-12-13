#pragma once
#include "PluginProcessor.h"
#include "FrontPanel.h"
#include "SettingsOverlay.h"
class U110Editor final:public juce::AudioProcessorEditor,private juce::Timer {
public:
    explicit U110Editor(U110Processor&);
    ~U110Editor()override;
    void paint(juce::Graphics&)override;
    void resized()override;
    static constexpr int headerHeight=54,closedHeight=232,settingsHeight=590;
private:
    void timerCallback()override;
    void updateSettings(int fault);
    void updateConfig();
    void updateCardSlots();
    void showCardMenu(unsigned slot,juce::Component& target);
    void chooseCard(unsigned slot);
    void changeCard(unsigned slot,const juce::File&);
    void updateCardNotice(double now);
    void updateSysEx(int fault);
    void updateTools(int fault);
    void updateStatus(int fault);
    void showSettings(unsigned);void closeSettings();void chooseRoms();void refreshPorts();void selectPorts();void chooseSysexFile(bool save);void updateEditorSize();
    U110Processor& loaderProcessor;LoaderSession::EditorStatus current;U110FrontPanel panel;MidiActivityDisplay activityDisplay;U110SettingsOverlay settings;
    juce::TextButton configMenu{"Config"},sysexMenu{"SysEx"},audition{"Audition"},toolsMenu{"Tools"};
    juce::TextButton choose{"ROM folder..."},cold{"Cold boot"},warm{"Warm boot"},refresh{"Refresh ports"},resetInput{"Reset input"},copyDiagnostics{"Copy diagnostics"};
    juce::TextButton loadSysex{"Load .syx"},saveSysex{"Save .syx"},clearCapture{"Clear capture"};
    juce::String sysexFileStatus;
    juce::Label status;
    bool receivingFile=false;
    std::uint64_t cardOperation=0;
    double cardCheckUntil=0,cardErrorUntil=0;
    std::array<std::uint64_t,4> lastPortCounts{};
    std::array<std::uint64_t,9> lastToolValues{};
    std::array<std::uint64_t,4> lastConfig{{UINT64_MAX}};
    std::uint64_t readyRevision=UINT64_MAX;
    juce::Label romHeading,powerHeading,portHeading,toolsHeading,paths,powerHelp,sysexHelp,portStatus,diagnostics;
    juce::Label zoomLabel,firmwareLabel,cardHeading;
    class CardMenuButton final : public juce::TextButton {
        void paintButton(juce::Graphics&,bool hovered,bool pressed) override;
    };
    std::array<CardMenuButton,4> cardButtons;
    u110::PcmCardSlots displayedCards;
    std::uint64_t displayedCardRevision=UINT64_MAX;
    juce::ComboBox firmwareChoice;
    std::vector<std::string> displayedVersions;
    juce::ComboBox input,output,zoom;juce::ToggleButton safePacing{"Safe incoming SysEx pacing (120 ms)"};
    juce::Array<juce::MidiDeviceInfo> inputs,outputs;
    bool choosing=false;std::unique_ptr<juce::FileChooser> chooser;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(U110Editor)
};
