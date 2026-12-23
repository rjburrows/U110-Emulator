#pragma once
#include "PluginProcessor.h"
#include "FrontPanel.h"
#include "SettingsOverlay.h"
class U110Editor final : public juce::AudioProcessorEditor, private juce::Timer {
  public:
    explicit U110Editor(U110Processor&);
    ~U110Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    const juce::String& diagnosticReport() const noexcept { return supportReport; }
    static juce::String defaultQuestion(U110Processor::DefaultAction, bool exists);
    static constexpr int headerHeight = 54, closedHeight = 232, settingsHeight = 590;

  private:
    void visibilityChanged() override;
    void parentHierarchyChanged() override;
    void timerCallback() override;
    void updateSettings(int fault);
    void updateConfig();
    void refreshEditor(bool openingSettings);
    void updateCardSlots(bool force);
    void showCardMenu(unsigned slot, juce::Component& target);
    void chooseCard(unsigned slot, bool relink = false);
    void changeCard(unsigned slot, const juce::File&, const std::string& expectedHash = {});
    void locateMissing();
    void showPatchMedia();
    void showAbout();
    juce::TextButton locate{"Locate Missing Files"}, mediaReport{"Check Patch Cards"}, about{"About"};
    juce::ComboBox contrast;
    juce::String supportReport;
    void updateCardNotice(double now);
    void updateSysEx(int fault);
    void updateTools(int fault);
    void updateStatus(int fault);
    void showSettings(unsigned);
    void closeSettings();
    void chooseRoms();
    void refreshPorts();
    void selectPorts();
    void chooseSysexFile(bool save);
    void updateEditorSize();
    U110Processor& loaderProcessor;
    LoaderSession::EditorStatus current;
    U110FrontPanel panel;
    MidiActivityDisplay activityDisplay;
    U110SettingsOverlay settings;
    juce::TextButton configMenu{"Config"}, sysexMenu{"SysEx"}, audition{"Audition"}, toolsMenu{"Tools"};
    juce::TextButton choose{"ROM folder..."}, cold{"Cold boot"}, warm{"Warm boot"}, refresh{"Refresh ports"},
        resetInput{"Reset input"}, resumeSaving{"Resume auto-save"}, copyDiagnostics{"Copy diagnostics"};
    juce::TextButton loadSysex{"Load .syx"}, saveSysex{"Save .syx"}, clearCapture{"Clear capture"};
    juce::String sysexFileStatus;
    juce::Label status;
    bool receivingFile = false;
    std::uint64_t cardOperation = 0;
    double cardCheckUntil = 0, cardErrorUntil = 0;
    std::array<std::uint64_t, 4> lastPortCounts{};
    std::array<std::uint64_t, 26> lastToolValues{};
    struct ConfigRevision {
        std::uint64_t revision = 0;
        bool choosing = false, receiving = false;
        int fault = 0;
        bool operator==(const ConfigRevision& other) const noexcept {
            return revision == other.revision && choosing == other.choosing && receiving == other.receiving &&
                   fault == other.fault;
        }
    };
    ConfigRevision lastConfig;
    std::uint64_t statusRevision = 0;
    bool wasShown = false;
    int lastFault = -1;
    std::uint64_t readyRevision = UINT64_MAX;
    juce::Label romHeading, powerHeading, portHeading, toolsHeading, paths, powerHelp, sysexHelp, portStatus,
        diagnostics;
    juce::TextButton discardProject{"Discard Unresolved State"};
    void bindDefaults();
    void refreshDefaults(const std::string&, const u110::startup::DefaultInfo* verified = nullptr);
    void defaultAction(U110Processor::DefaultAction);
    juce::Label defaultHeading, defaultSummary;
    juce::TextButton saveDefault{"Save Current State as Default"}, restoreDefault{"Restore User Default"},
        clearDefault{"Clear Default"};
    juce::ComboBox startupMode, standaloneMode;
    std::string defaultRevision;
    u110::startup::DefaultInfo defaultState;
    bool refreshDefaultInfo = true;
    juce::Label zoomLabel, firmwareLabel, cardHeading;
    class CardMenuButton final : public juce::TextButton {
        void paintButton(juce::Graphics&, bool hovered, bool pressed) override;
    };
    std::array<CardMenuButton, 4> cardButtons;
    u110::PcmCardSlots displayedCards;
    std::uint64_t displayedCardRevision = UINT64_MAX;
    juce::ComboBox firmwareChoice;
    std::vector<std::string> displayedVersions;
    juce::ComboBox input, output, zoom;
    juce::ToggleButton safePacing{"Safe incoming SysEx pacing (120 ms)"};
    juce::Array<juce::MidiDeviceInfo> inputs, outputs;
    bool choosing = false;
    std::unique_ptr<juce::FileChooser> chooser;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(U110Editor)
};
