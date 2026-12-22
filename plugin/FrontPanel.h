#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "probe.h"
#include "machine.h"
#include "MidiActivity.h"
#include <memory>
#include <atomic>

// Drawn rack panel styled alongside the U-220. Rendering never writes emulated state.
class U110FrontPanel final : public juce::Component {
public:
    U110FrontPanel();
    ~U110FrontPanel() override;
    void update(std::shared_ptr<const u110::ProbeResult>);
    void bindVolume(std::atomic<float>&);
    void syncVolume(float);
    void bindButtons(std::function<void(unsigned,bool)>,std::function<void(unsigned)> cancel={});
    void cancelGestures();
    void setContrast(int value) { contrast = float(value) * .01f; repaint(); }
    void setPanelEnabled(bool);
    void bindCardMenus(std::function<void(unsigned,juce::Component&)>);
    void setCardNotice(const juce::String&);
    void setCardSlot(unsigned slot,const juce::String& number,const juce::String& description);
    void updateLive(const u110::PanelFrame&);
    void setMidiActivity(const MidiActivityDisplay::Lights&);
    void paint(juce::Graphics&) override;
    // Base size before uniform Config zoom.
    static constexpr int panelWidth=1440,panelHeight=148;
private:
    float contrast = .9f;
    class Cap final : public juce::TextButton {
    public:
        explicit Cap(const juce::String& name):TextButton(name) {}
        void paintButton(juce::Graphics&,bool,bool) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseEnter(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override {}
        void cancelGesture();
        bool activeFor(int source) const {return gesture!=Gesture::none && pointer==source;}
        std::function<void(int)> beforePress;
        void setHeld(bool held) {latched=held;repaint();}
        bool isHeld() const {return latched;}
        std::function<void()> onHoldChanged,onMouseReleased;
        void setLamp(bool value){if(lit!=value){lit=value;repaint();}}
    private:
        enum class Gesture { none, press, command };
        Gesture gesture=Gesture::none;
        int pointer=-1;
        bool lit=false,latched=false;
    };
    class Volume final : public juce::Slider {
    public:
        Volume();
        void paint(juce::Graphics&) override;
    } volume;
    class CardSlot final : public juce::Component, public juce::SettableTooltipClient {
    public:
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        juce::String insertedNumber;
        std::function<void()> onMenu;
    };
    std::array<std::unique_ptr<Cap>,6> buttons;
    std::array<CardSlot,4> cards;
    std::shared_ptr<const u110::ProbeResult> boot;
    u110::PanelFrame live;
    juce::String cardNotice;
    bool hasLive=false,panelEnabled=false;
    MidiActivityDisplay::Lights midiLights;
    void updateLamps(const u110::PanelLeds&);
    void syncButton(unsigned);
    void releaseJumpHold();
    std::array<bool,6> physicalDown{};
    bool cancelling=false;
    std::function<void(unsigned,bool)> buttonCallback;
    std::function<void(unsigned)> cancelCallback;
};
