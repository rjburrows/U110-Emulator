#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
// D20-style editor-owned surface, scoped to this instance.
class U110SettingsOverlay final : public juce::Component {
  public:
    explicit U110SettingsOverlay(std::function<void()> close) : onClose(std::move(close)) {
        setComponentID("settings.dialog");
        setWantsKeyboardFocus(true);
        for (unsigned i = 0; i < 3; ++i) {
            addAndMakeVisible(tabs[i]);
            tabs[i].setButtonText(names[i]);
            tabs[i].setComponentID("settings.tab." + names[i].toLowerCase());
            tabs[i].onClick = [this, i] { select(i); };
            addChildComponent(pages[i]);
            pages[i].setComponentID("settings.page." + juce::String(i));
        }
        addAndMakeVisible(closeButton);
        closeButton.setComponentID("settings.close");
        closeButton.onClick = [this] { onClose(); };
        addAndMakeVisible(message);
        message.setColour(juce::Label::textColourId, juce::Colour(0xff9ccfc2));
        message.setJustificationType(juce::Justification::topLeft);
        message.setMinimumHorizontalScale(1.f);
    }
    juce::Component& page(unsigned i) { return pages[i]; }
    unsigned selectedPage() const { return selected; }
    void show(unsigned i) {
        select(i);
        setVisible(true);
        toFront(true);
        enterModalState(true, nullptr, false);
    }
    void close() {
        exitModalState(0);
        setVisible(false);
    }
    void setMessage(const juce::String& text) {
        if (text == message.getText())
            return;
        message.setText(text, juce::dontSendNotification);
        message.setTooltip(text);
    }
    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey) {
            onClose();
            return true;
        }
        return false;
    }
    bool canModalEventBeSentToComponent(const juce::Component* target) override {
        const auto* owner = getParentComponent();
        return owner && target != owner && !owner->isParentOf(target);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black.withAlpha(.62f));
        const auto box = card();
        g.setColour(juce::Colour(0xff222b32));
        g.fillRoundedRectangle(box.toFloat(), 12);
        g.setColour(juce::Colour(0xff667a81));
        g.drawRoundedRectangle(box.toFloat(), 12, 1);
        g.setColour(juce::Colours::whitesmoke);
        g.setFont(juce::FontOptions(23.f));
        g.drawText(names[selected], box.getX() + inset, box.getY() + 14, 400, 30,
                   juce::Justification::centredLeft);
    }
    void resized() override {
        const auto box = card();
        for (unsigned i = 0; i < 3; ++i) {
            tabs[i].setBounds(box.getX() + inset + int(i) * 230, box.getY() + 54, 220, 32);
            pages[i].setBounds(box.getX() + inset, box.getY() + 106, i == 0 ? configWidth : pageWidth, 318);
        }
        message.setBounds(box.getX() + inset, box.getY() + 432, box.getWidth() - 2 * inset, 44);
        closeButton.setBounds(box.getRight() - 134, box.getBottom() - 40, 110, 28);
    }

  private:
    static constexpr int inset = 24, pageWidth = 692, configWidth = 1046, cardHeight = 520;
    juce::Rectangle<int> card() const {
        const int width = (selected == 0 ? configWidth : pageWidth) + 2 * inset;
        return {(getWidth() - width) / 2, (getHeight() - cardHeight) / 2, width, cardHeight};
    }
    void select(unsigned i) {
        selected = std::min(i, 2u);
        for (unsigned n = 0; n < 3; ++n) {
            pages[n].setVisible(n == selected);
            tabs[n].setToggleState(n == selected, juce::dontSendNotification);
        }
        resized();
        repaint();
    }
    inline static const std::array<juce::String, 3> names{"Config", "SysEx", "Tools"};
    unsigned selected = 0;
    std::function<void()> onClose;
    std::array<juce::TextButton, 3> tabs;
    std::array<juce::Component, 3> pages;
    juce::TextButton closeButton{"Close"};
    juce::Label message;
};
