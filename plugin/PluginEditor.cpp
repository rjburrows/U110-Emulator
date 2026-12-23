#include "PluginEditor.h"
#include "PatchMedia.h"
namespace {
const juce::Colour background(0xff11171c), accent(0xff9ccfc2);
void heading(juce::Label& label, const char* text) {
    label.setText(text, juce::dontSendNotification);
    label.setColour(juce::Label::textColourId, accent);
    label.setInterceptsMouseClicks(false, false);
}
juce::String cardNumber(unsigned number) {
    if (number == u110::spla01) return "SN-SPLA-01";
    if (number == 25) return "Musitronics 25";
    if (number == 30) return "SN-MV30-02";
    if (number == 31) return "SN-MV30-01";
    return "SN-U110-" + juce::String(number).paddedLeft('0', 2);
}
juce::String cardDescription(const u110::PcmCardSlot& card) {
    if (card.path.empty())
        return "Empty";
    const auto name = u110::pcmCardLibrary(card.number);
    return cardNumber(card.number) + " " + juce::String::fromUTF8(name.data(), int(name.size())) +
           (card.mounted ? "" : " (unavailable)");
}
} // namespace
void U110Editor::CardMenuButton::paintButton(juce::Graphics& graphics, bool hovered, bool pressed) {
    auto& look = getLookAndFeel();
    look.drawButtonBackground(graphics, *this, findColour(buttonColourId), hovered, pressed);
    graphics.setFont(look.getTextButtonFont(*this, getHeight()));
    graphics.setColour(findColour(textColourOffId).withMultipliedAlpha(isEnabled() ? 1.f : .5f));
    graphics.drawFittedText(getButtonText(), getLocalBounds().reduced(12, 0),
                            juce::Justification::centredLeft, 1);
}

U110Editor::U110Editor(U110Processor& p)
    : AudioProcessorEditor(p), loaderProcessor(p), activityDisplay(p.midiActivity.snapshot()),
      settings([this] { closeSettings(); }) {
    addAndMakeVisible(panel);
    panel.bindVolume(p.masterGain);
    panel.bindButtons([&p](unsigned bit, bool down) { p.session.panelButton(bit, down); },
                      [&p](unsigned bit) { p.session.cancelPanelButton(bit); });
    panel.bindCardMenus([this](unsigned slot, juce::Component& target) { showCardMenu(slot, target); });
    for (auto* button : {&configMenu, &sysexMenu, &audition, &toolsMenu})
        addAndMakeVisible(*button);
    configMenu.setComponentID("menu.config");
    sysexMenu.setComponentID("menu.sysex");
    toolsMenu.setComponentID("menu.tools");
    audition.setComponentID("audio.audition");
    configMenu.onClick = [this] { showSettings(0); };
    sysexMenu.onClick = [this] { showSettings(1); };
    toolsMenu.onClick = [this] { showSettings(2); };
    audition.onClick = [this] { loaderProcessor.requestAudition(); };
    status.setComponentID("panel.status");
    status.setFont(juce::FontOptions(12.f));
    status.setJustificationType(juce::Justification::centredLeft);
    status.setBorderSize({0, 0, 0, 0});
    addAndMakeVisible(status);
    addChildComponent(settings);
    auto& config = settings.page(0);
    auto& sysex = settings.page(1);
    auto& tools = settings.page(2);
    for (auto* item : std::initializer_list<juce::Component*>{&romHeading, &choose, &paths, &powerHeading,
                                                              &cold, &warm, &powerHelp, &zoomLabel, &zoom,
                                                              &firmwareLabel, &firmwareChoice})
        config.addAndMakeVisible(item);
    config.addAndMakeVisible(cardHeading);
    heading(cardHeading, "PCM cards");
    bindDefaults();
    for (unsigned slot = 0; slot < cardButtons.size(); ++slot) {
        auto& button = cardButtons[slot];
        config.addAndMakeVisible(button);
        button.setComponentID("config.card." + juce::String(slot + 1));
        button.onClick = [this, slot] { showCardMenu(slot, cardButtons[slot]); };
    }
    for (auto* item : std::initializer_list<juce::Component*>{&portHeading, &input, &output, &safePacing,
                                                              &sysexHelp, &refresh, &resetInput, &resumeSaving, &portStatus,
                                                              &loadSysex, &saveSysex, &clearCapture})
        sysex.addAndMakeVisible(item);
    for (auto* item : std::initializer_list<juce::Component*>{&toolsHeading, &diagnostics, &copyDiagnostics})
        tools.addAndMakeVisible(item);
    config.addAndMakeVisible(locate);
    locate.setComponentID("media.locate");
    locate.onClick = [this] { locateMissing(); };
    tools.addAndMakeVisible(mediaReport);
    mediaReport.setComponentID("tools.media");
    mediaReport.onClick = [this] { showPatchMedia(); };
    tools.addAndMakeVisible(about);
    about.setComponentID("tools.about");
    about.onClick = [this] { showAbout(); };
    config.addAndMakeVisible(contrast);
    contrast.setComponentID("view.contrast");
    for (int i = 50; i <= 100; i += 5)
        contrast.addItem("LCD contrast " + juce::String(i) + "%", i);
    const auto initialContrast = p.lcdContrast();
    contrast.setSelectedId(initialContrast, juce::dontSendNotification);
    panel.setContrast(initialContrast);
    contrast.onChange = [this] {
        const int value = contrast.getSelectedId();
        panel.setContrast(value);
        if (!loaderProcessor.saveContrast(value))
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "LCD contrast", "Changed for this window only. Could not save the preference.", "OK", this);
    };
    heading(romHeading, "ROM locations");
    heading(powerHeading, "Power");
    heading(portHeading, "Direct SysEx ports");
    heading(toolsHeading, "Diagnostics");
    for (auto* label : {&defaultSummary, &paths, &powerHelp, &sysexHelp, &portStatus, &diagnostics}) {
        label->setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        label->setFont(juce::FontOptions(13.f));
        label->setJustificationType(juce::Justification::topLeft);
        label->setMinimumHorizontalScale(1.f);
    }
    heading(firmwareLabel, "Firmware");
    firmwareLabel.setComponentID("rom.firmwareLabel");
    firmwareChoice.setComponentID("rom.firmwareVersion");
    firmwareChoice.onChange = [this] {
        const auto item = firmwareChoice.getSelectedItemIndex();
        const auto selection = loaderProcessor.session.firmwareSelection();
        if (item >= 0 && std::size_t(item) < displayedVersions.size() &&
            displayedVersions[std::size_t(item)] != selection.firmwareVersion && !current.busy && !choosing)
            loaderProcessor.session.request(selection.referenceDirectory, {},
                                            displayedVersions[std::size_t(item)],
                                            LoaderSession::RomLoad::Config);
    };
    heading(zoomLabel, "Zoom");
    zoom.setComponentID("view.zoom");
    for (int percent = 75; percent <= 250; percent += 25)
        zoom.addItem(juce::String(percent) + "%", percent);
    zoom.setSelectedId(int(p.editorZoom), juce::dontSendNotification);
    zoom.onChange = [this] {
        const int selected = zoom.getSelectedId();
        if (selected >= 75 && selected <= 250) {
            loaderProcessor.editorZoom = unsigned(selected);
            updateEditorSize();
        }
    };
    zoom.setTooltip("Scale the complete interface.");
    choose.setComponentID("rom.choose");
    cold.setComponentID("power.cold");
    warm.setComponentID("power.warm");
    cold.setTooltip("Cold boot initializes factory sound RAM. Save your sounds before using it.");
    warm.setTooltip("Restart firmware while retaining sound RAM.");
    powerHelp.setText(
        "Cold boot initializes factory sound RAM. Warm boot retains your sounds and temporary edits.",
        juce::dontSendNotification);
    choose.onClick = [this] { chooseRoms(); };
    cold.onClick = [this] {
        loaderProcessor.session.requestBoot(true);
        timerCallback();
    };
    warm.onClick = [this] {
        loaderProcessor.session.requestBoot(false);
        timerCallback();
    };
    input.setComponentID("sysex.input");
    output.setComponentID("sysex.output");
    safePacing.setComponentID("sysex.safePacing");
    resetInput.setComponentID("sysex.resetInput");
    refresh.setComponentID("sysex.refresh");
    input.setTooltip(
        p.wrapperType == juce::AudioProcessor::wrapperType_AudioUnit
            ? "Selecting a direct input replaces AU host SysEx. Select None for host SysEx. Notes and "
              "controllers still come from Logic or your DAW."
            : "Direct SysEx input only. Performance notes continue through the host MIDI input.");
    output.setTooltip("The live U-110 firmware sends its own replies and bulk dumps to this port.");
    safePacing.setToggleState(p.nativeSysex.safePacing(), juce::dontSendNotification);
    safePacing.onClick = [this] { loaderProcessor.nativeSysex.setSafePacing(safePacing.getToggleState()); };
    sysexHelp.setText("Use the original U-110 menus for bulk dump and receive settings.\nUse one route per "
                      "transfer. Ordinary notes use host MIDI.\nStop the sender before Reset input, then "
                      "replay the complete transfer.",
                      juce::dontSendNotification);
    refresh.onClick = [this] { refreshPorts(); };
    resumeSaving.setComponentID("sysex.resumeSaving");
    resumeSaving.onClick = [this] {
        const auto ticket = loaderProcessor.nativeSysex.interruption();
        const auto revision = loaderProcessor.session.editorRevision();
        juce::Component::SafePointer<U110Editor> safe(this);
        juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon,
            "Resume automatic saving?",
            "An interrupted transfer may have changed only part of a bank. Confirm only after "
            "resending the full transfer or verifying the current sounds.",
            "Resume saving", "Cancel", this, juce::ModalCallbackFunction::create([safe, ticket, revision](int ok) {
                if (ok && safe && revision == safe->loaderProcessor.session.editorRevision())
                    safe->loaderProcessor.nativeSysex.acknowledge(ticket);
            }));
    };
    resetInput.onClick = [this] { loaderProcessor.nativeSysex.resetInput(); };
    refreshPorts();
    input.onChange = [this] { selectPorts(); };
    output.onChange = [this] { selectPorts(); };
    loadSysex.setComponentID("sysex.loadFile");
    saveSysex.setComponentID("sysex.saveCapture");
    clearCapture.setComponentID("sysex.clearCapture");
    loadSysex.onClick = [this] { chooseSysexFile(false); };
    saveSysex.onClick = [this] { chooseSysexFile(true); };
    clearCapture.onClick = [this] {
        loaderProcessor.nativeSysex.clearCapture();
        sysexFileStatus = "Capture cleared.";
        timerCallback();
    };
    copyDiagnostics.setComponentID("tools.copyDiagnostics");
    copyDiagnostics.onClick = [this] {
        updateTools(lastFault);
        juce::SystemClipboard::copyTextToClipboard(supportReport);
    };
    updateEditorSize();
    timerCallback();
    startTimerHz(30);
}
U110Editor::~U110Editor() {
    stopTimer();
    panel.cancelGestures();
    settings.close();
    chooser.reset();
}
void U110Editor::visibilityChanged() {
    if (!isShowing()) {
        panel.cancelGestures();
    } else {
        wasShown = true;
        timerCallback();
    }
}
void U110Editor::parentHierarchyChanged() {
    if (!getPeer())
        panel.cancelGestures();
}
void U110Editor::showSettings(unsigned page) {
    if (choosing)
        return;
    panel.cancelGestures();
    refreshDefaultInfo = true;
    settings.show(page);
    updateEditorSize();
    refreshEditor(true);
}
void U110Editor::closeSettings() {
    if (choosing)
        return;
    settings.close();
    updateEditorSize();
}
void U110Editor::updateEditorSize() {
    const float scale = float(loaderProcessor.editorZoom) * .01f;
    const int height = settings.isVisible() ? settingsHeight : closedHeight;
    setSize(juce::roundToInt(U110FrontPanel::panelWidth * scale), juce::roundToInt(float(height) * scale));
    resized();
    repaint();
}
void U110Editor::chooseRoms() {
    if (choosing)
        return;
    choosing = true;
    timerCallback();
    const auto path = loaderProcessor.session.firmwareSelection().referenceDirectory;
    chooser = std::make_unique<juce::FileChooser>(
        "Choose your U-110 ROM folder",
        path.empty() ? juce::File{} : juce::File(juce::String::fromUTF8(path.c_str())), "", true);
    juce::Component::SafePointer<U110Editor> safe(this);
    chooser->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safe](const juce::FileChooser& dialog) {
            if (!safe)
                return;
            safe->choosing = false;
            const auto folder = dialog.getResult();
            if (folder != juce::File{})
                safe->loaderProcessor.session.request(folder.getFullPathName().toStdString(), {}, {},
                                                      LoaderSession::RomLoad::Config);
            safe->timerCallback();
        });
}
void U110Editor::showCardMenu(unsigned slot, juce::Component& target) {
    if (choosing)
        return;
    const auto& card = displayedCards[slot];
    const bool ready = current.loaded && !current.busy;
    juce::PopupMenu menu;
    menu.addSectionHeader(cardButtons[slot].getButtonText());
    if (!ready)
        menu.addSectionHeader(current.busy ? "Wait for loading to finish" : "Load the base ROMs first");
    menu.addItem(1, "Insert PCM card", ready);
    if (!card.path.empty())
        menu.addItem(2, "Remove PCM card", ready);
    juce::Component::SafePointer<U110Editor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&target), [safe, slot](int action) {
        if (!safe)
            return;
        if (action == 1)
            safe->chooseCard(slot);
        if (action == 2)
            safe->changeCard(slot, {});
    });
}

void U110Editor::chooseCard(unsigned slot, bool relink) {
    if (choosing || current.busy || !current.loaded)
        return;
    choosing = true;
    timerCallback();
    const auto expected = relink ? displayedCards[slot].sha256 : std::string{};
    if (relink && (expected.empty() || displayedCards[slot].mounted)) {
        choosing = false;
        timerCallback();
        return;
    }
    const auto& path = displayedCards[slot].path;
    const auto initial =
        path.empty()
            ? juce::File(juce::String(loaderProcessor.session.firmwareSelection().referenceDirectory))
            : juce::File(juce::String(path)).getParentDirectory();
    chooser = std::make_unique<juce::FileChooser>((relink ? "Locate saved PCM card for slot " : "Insert PCM card into slot ") + juce::String(slot + 1),
                                                  initial, "*.bin;*.rom;*.BIN;*.ROM", true);
    juce::Component::SafePointer<U110Editor> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe, slot, expected](const juce::FileChooser& dialog) {
                             if (!safe)
                                 return;
                             safe->choosing = false;
                             const auto file = dialog.getResult();
                             if (file != juce::File{})
                                 safe->changeCard(slot, file, expected);
                             else
                                 safe->timerCallback();
                         });
}

void U110Editor::changeCard(unsigned slot, const juce::File& file, const std::string& expectedHash) {
    const bool inserting = file != juce::File{};
    cardOperation = loaderProcessor.session.requestCard(slot, inserting ? file.getFullPathName().toStdString()
                                                                        : std::string{}, expectedHash);
    if (!cardOperation && !expectedHash.empty())
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Locate PCM card",
            "The slot or project changed. Check the slot and try again.", "OK", this);
    cardCheckUntil = cardOperation && inserting ? juce::Time::getMillisecondCounterHiRes() + 360 : 0;
    cardErrorUntil = 0;
    timerCallback();
}

void U110Editor::updateCardNotice(double now) {
    if (cardOperation && !current.busy && now >= cardCheckUntil) {
        const auto& result = current.cardChange;
        if (result.ticket == cardOperation && result.failed()) {
            cardErrorUntil = now + 1600;
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "PCM card",
                                                   juce::String::fromUTF8(result.detail.c_str()), "OK", this);
        }
        cardOperation = 0;
    }
    panel.setCardNotice(cardOperation && cardCheckUntil > 0 ? "Checking card..."
                        : now < cardErrorUntil              ? "Illegal CARD"
                                                            : "");
}

void U110Editor::chooseSysexFile(bool save) {
    if (choosing)
        return;
    choosing = true;
    timerCallback();
    chooser = std::make_unique<juce::FileChooser>(
        save ? "Save firmware SysEx capture" : "Replay SysEx into U-110", juce::File{}, "*.syx", true);
    const auto flags =
        save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
             : juce::FileBrowserComponent::openMode;
    juce::Component::SafePointer<U110Editor> safe(this);
    chooser->launchAsync(
        flags | juce::FileBrowserComponent::canSelectFiles, [safe, save](const juce::FileChooser& dialog) {
            if (!safe)
                return;
            safe->choosing = false;
            const auto file = dialog.getResult();
            if (file != juce::File{}) {
                auto& ports = safe->loaderProcessor.nativeSysex;
                if (save) {
                    const auto capture = ports.capturedSysex();
                    safe->sysexFileStatus = capture.empty() ? "No complete SysEx captured."
                                            : file.replaceWithData(capture.data(), capture.size())
                                                ? "Firmware capture saved."
                                                : "Could not save the capture.";
                } else {
                    safe->sysexFileStatus =
                        ports.queueReplayFile(file)
                            ? ""
                            : "Could not queue the file. Check framing, size, loaded ROMs and input status.";
                }
            }
            safe->timerCallback();
        });
}
void U110Editor::refreshPorts() {
    const auto selected = loaderProcessor.nativeSysex.view();
    inputs = juce::MidiInput::getAvailableDevices();
    outputs = juce::MidiOutput::getAvailableDevices();
    const auto populate = [](juce::ComboBox& combo, const auto& ports, const juce::String& id,
                             const juce::String& emptyLabel) {
        combo.clear(juce::dontSendNotification);
        combo.addItem(emptyLabel, 1);
        combo.setSelectedId(1, juce::dontSendNotification);
        for (int i = 0; i < ports.size(); ++i) {
            const auto& port = ports[i];
            const auto matches = std::count_if(ports.begin(), ports.end(),
                                               [&](const auto& other) { return other.name == port.name; });
            combo.addItem(port.name + (matches > 1 ? " [" + port.identifier + "]" : juce::String{}), i + 2);
            if (port.identifier == id)
                combo.setSelectedId(i + 2, juce::dontSendNotification);
        }
    };
    populate(input, inputs, selected.input, "SysEx MIDI In: None");
    populate(output, outputs, selected.output, "SysEx MIDI Out: None");
}
void U110Editor::selectPorts() {
    const int in = input.getSelectedId() - 2, out = output.getSelectedId() - 2;
    loaderProcessor.nativeSysex.configure(
        in >= 0 && in < inputs.size() ? inputs[in].identifier : juce::String{},
        out >= 0 && out < outputs.size() ? outputs[out].identifier : juce::String{});
}
void U110Editor::timerCallback() {
    refreshEditor(false);
}
void U110Editor::refreshEditor(bool openingSettings) {
    const bool visible = isShowing();
    wasShown |= visible;
    const int period = visible ? 1000 / 30 : 200;
    if (getTimerInterval() != period)
        startTimer(period);
    const auto fault = loaderProcessor.session.audioFault();
    const auto revision = loaderProcessor.session.editorRevision();
    // Detached, never-shown editors also serve offline previews. Once hosted,
    // skip polling panel, ports, and meters while hidden. Re-show refreshes immediately.
    if (!openingSettings && wasShown && !visible && revision == statusRevision && fault == lastFault &&
        !cardOperation && !choosing && !receivingFile)
        return;
    const bool wasLoading = current.busy && !cardOperation;
    if (openingSettings || revision != statusRevision || fault != lastFault) {
        current = loaderProcessor.session.editorStatus(true);
        statusRevision = revision;
        lastFault = fault;
    }
    receivingFile = loaderProcessor.nativeSysex.fileReplayActive();
    updateCardSlots(openingSettings || wasLoading != (current.busy && !cardOperation));
    const auto now = juce::Time::getMillisecondCounterHiRes();
    updateCardNotice(now);
    const bool panelEnabled = current.loaded && (!current.busy || cardOperation) && !fault;
    panel.setMidiActivity(activityDisplay.poll(loaderProcessor.midiActivity.snapshot(), now));
    panel.update(current.boot);
    panel.syncVolume(loaderProcessor.masterGain.load());
    panel.setPanelEnabled(panelEnabled);
    LoaderSession::PanelState live;
    if (current.loaded && loaderProcessor.session.nativePanel(live) &&
        live.generation == current.memoryGeneration)
        panel.updateLive(live.panel);

    if (fault && !current.busy &&
        (current.failure == LoaderFailure::None || current.failure == LoaderFailure::Boot)) {
        const auto reason = u110::faultDescription(static_cast<u110::AudioFault>(fault));
        current.message =
            std::string(reason) + (loaderProcessor.session.warmRecoveryAttempted()
                                       ? " Save sounds first. Config > Cold boot resets sound RAM."
                                       : " Open Config and choose Warm boot.");
    }
    audition.setEnabled(panelEnabled);
    for (auto* menu : {&configMenu, &sysexMenu, &toolsMenu})
        menu->setEnabled(!choosing);
    updateStatus(fault);
    if (settings.isVisible())
        updateSettings(fault);
}
void U110Editor::updateSettings(int fault) {
    if (settings.selectedPage() != 0)
        refreshDefaultInfo = true;
    switch (settings.selectedPage()) {
    case 0:
        updateConfig();
        if (cardOperation && cardCheckUntil > 0) {
            settings.setMessage("Checking card...");
            return;
        }
        if (current.loaded || current.restoringState || current.previousState ||
            current.failure != LoaderFailure::None) {
            settings.setMessage(status.getText());
            return;
        }
        break;
    case 1:
        updateSysEx(fault);
        return;
    case 2:
        updateTools(fault);
        break;
    }
    settings.setMessage(juce::String::fromUTF8(current.message.c_str()));
}
void U110Editor::updateCardSlots(bool force) {
    if (!force && displayedCardRevision == current.completed)
        return;
    displayedCardRevision = current.completed;
    displayedCards = loaderProcessor.session.cardSlots();
    for (unsigned slot = 0; slot < displayedCards.size(); ++slot) {
        const auto& card = displayedCards[slot];
        const auto description = "Slot " + juce::String(slot + 1) + "   " + cardDescription(card);
        const auto tooltip = card.path.empty() ? description : description + "\n" + juce::String(card.path);
        panel.setCardSlot(slot, card.mounted ? cardNumber(card.number) : juce::String{}, tooltip);
        const auto label = current.busy && !cardOperation
                               ? "Slot " + juce::String(slot + 1) + (current.loaded ? "   Loading" : "   Loading ROMs")
                               : description;
        cardButtons[slot].setButtonText(label);
        cardButtons[slot].setTooltip(current.busy && !cardOperation ? label : tooltip);
    }
}

void U110Editor::updateConfig() {
    const ConfigRevision config{statusRevision, choosing, receivingFile, lastFault};
    if (!refreshDefaultInfo && config == lastConfig)
        return;
    lastConfig = config;
    const auto selection = loaderProcessor.session.firmwareSelection();
    if (refreshDefaultInfo || defaultRevision != selection.firmwareVersion)
        refreshDefaults(selection.firmwareVersion);
    const bool available = !choosing && !current.busy && current.loaded;
    const bool ready = available && !current.restoringState && !receivingFile && !lastFault &&
                       !current.unresolved && current.failure != LoaderFailure::Restore &&
                       !defaultRevision.empty();
    startupMode.setEnabled(available && defaultState.valid);
    saveDefault.setEnabled(ready);
    restoreDefault.setEnabled(ready && defaultState.valid);
    clearDefault.setEnabled(available && defaultState.exists);
    standaloneMode.setEnabled(!choosing);
    const bool missing = std::any_of(displayedCards.begin(), displayedCards.end(),
                                    [](const auto& c) { return !c.path.empty() && !c.mounted; });
    locate.setEnabled(!choosing && !current.busy && !receivingFile &&
                      (missing || current.unresolved || !current.loaded));
    discardProject.setVisible(current.unresolved);
    discardProject.setEnabled(!current.busy && !choosing);
    const auto path = selection.referenceDirectory.empty()
                          ? juce::String("No ROM folder selected")
                          : juce::String::fromUTF8(selection.referenceDirectory.c_str());
    if (path != paths.getText()) {
        paths.setText(path, juce::dontSendNotification);
        paths.setTooltip(path);
    }
    if (displayedVersions != selection.firmwareVersions) {
        displayedVersions = selection.firmwareVersions;
        firmwareChoice.clear(juce::dontSendNotification);
        for (std::size_t i = 0; i < displayedVersions.size(); ++i)
            firmwareChoice.addItem(juce::String(displayedVersions[i]), int(i + 1));
    }
    firmwareLabel.setVisible(!displayedVersions.empty());
    firmwareLabel.setText(displayedVersions.size() == 1
                              ? juce::String("Firmware ") + juce::String(displayedVersions.front())
                              : juce::String("Firmware"),
                          juce::dontSendNotification);
    firmwareChoice.setVisible(displayedVersions.size() > 1);
    firmwareChoice.setEnabled(!current.busy && !choosing);
    if (!current.busy) {
        const auto active =
            std::find(displayedVersions.begin(), displayedVersions.end(), selection.firmwareVersion);
        firmwareChoice.setSelectedId(
            active == displayedVersions.end() ? 0 : int(active - displayedVersions.begin() + 1),
            juce::dontSendNotification);
    }
    choose.setEnabled(!choosing && !current.busy);
    cold.setEnabled(current.loaded && !current.busy && !choosing);
    warm.setEnabled(cold.isEnabled());
    for (auto& button : cardButtons)
        button.setEnabled(!choosing);
}
void U110Editor::updateSysEx(int fault) {
    const auto ports = loaderProcessor.nativeSysex.view();
    const auto captured = loaderProcessor.nativeSysex.capturedSize();
    const bool captureFull = loaderProcessor.nativeSysex.captureFull();
    loadSysex.setEnabled(current.loaded && !current.busy && !fault && !ports.inputError && !choosing &&
                         !receivingFile);
    const bool interrupted = loaderProcessor.wrapperType == juce::AudioProcessor::wrapperType_Standalone &&
                             loaderProcessor.nativeSysex.interruption();
    resumeSaving.setVisible(interrupted);
    resumeSaving.setEnabled(!current.busy && !ports.inputError && !loaderProcessor.nativeSysex.inputInFlight());
    saveSysex.setEnabled(captured > 0 && !captureFull && !choosing);
    clearCapture.setEnabled(!choosing);
    const std::array<std::uint64_t, 4> counts{ports.received, ports.sent,
                                              loaderProcessor.nativeSysex.filePacketsDelivered(), captured};
    if (portStatus.getText().isEmpty() || counts != lastPortCounts) {
        lastPortCounts = counts;
        portStatus.setText("Received " + juce::String(juce::int64(counts[0])) + " | Sent " +
                               juce::String(juce::int64(counts[1])) + " | File packets " +
                               juce::String(juce::int64(counts[2])) + " | Captured " +
                               juce::String(juce::int64(counts[3])) + " bytes",
                           juce::dontSendNotification);
    }

    if (captureFull)
        settings.setMessage("Capture exceeded 1 MiB. Clear capture and repeat the dump.");
    else if (ports.inputError || ports.outputError)
        settings.setMessage(juce::String::fromUTF8(ports.message.c_str()));
    else if (receivingFile)
        settings.setMessage("Receiving SysEx…");
    else if (interrupted)
        settings.setMessage("Auto-save paused. Resend the complete transfer, then choose Resume auto-save.");
    else if (sysexFileStatus.isNotEmpty())
        settings.setMessage(sysexFileStatus);
    else
        settings.setMessage(juce::String::fromUTF8(ports.message.c_str()));
}
void U110Editor::updateTools(int fault) {
    const auto ports = loaderProcessor.nativeSysex.view();
    const bool dry = loaderProcessor.dryOutputsAvailable.load();
    const auto audioDrops = loaderProcessor.diagnostics.hostSysExDrops.load(std::memory_order_relaxed);
    const auto layout = loaderProcessor.auxiliaryLayout.load();
    const auto deferred = loaderProcessor.diagnostics.deferredBlocks.load();
    const auto overflows = loaderProcessor.diagnostics.deferredOverflows.load();
    const auto& stats = loaderProcessor.diagnostics;
    const auto sysexOverflows = stats.sysexOverflows.load();
    const auto stale = stats.staleBatches.load();
    const auto waits = stats.storageWaits.load();
    const auto growths = stats.bufferGrowths.load();
    const auto& sysex = loaderProcessor.nativeSysex;
    const auto captured = sysex.capturedSize();
    const auto late = stats.lateBlocks.load();
    const auto rate = stats.rateHz.load();
    const auto frames = stats.blockSize.load();
    const auto submitted = stats.submitted.load();
    const auto interruption = sysex.interruption();
    const std::array<std::uint64_t, 26> values{rate, frames, late, submitted, captured, interruption,
                                               sysex.safePacing(), ports.inputOpen, ports.inputError, receivingFile,
                                               current.loaded, sysexOverflows, stale, waits, growths,
                                               std::uint64_t(fault),
                                               dry,
                                               ports.received,
                                               ports.sent,
                                               audioDrops,
                                               layout,
                                               deferred,
                                               overflows,
                                               statusRevision,
                                               displayedCardRevision,
                                               loaderProcessor.session.warmRecoveryAttempted()};
    if (diagnostics.getText().isNotEmpty() && values == lastToolValues)
        return;
    lastToolValues = values;
    juce::String outputSummary = "Stereo Mix";
    if (layout) {
        if (layout & 255u)
            outputSummary += " + " + juce::String(layout & 255u) + " mono";
        if (layout >> 8)
            outputSummary += " + " + juce::String(layout >> 8) + " stereo (dual mono)";
    } else
        outputSummary += " only";
    const auto routing = !current.loaded || fault ? "Firmware unavailable"
                         : !layout                ? "Disabled in host"
                         : dry                    ? "Ready"
                                                  : "Unavailable (check effect mode)";
    juce::String detail;
    LoaderSession::FaultDetails info;
    if (fault && loaderProcessor.session.readFault(info) && info.code == fault) {
        detail = "\nPC 0x" + juce::String::toHexString(int(info.pc)) + "  " +
                 juce::String::fromUTF8(info.reason.data());
        if (info.operation[0])
            detail += juce::String(" ") + juce::String::fromUTF8(info.operation.data()) + " " +
                      juce::String::fromUTF8(info.device.data()) + " 0x" +
                      juce::String::toHexString(int(info.address));
        detail += "\nMIDI overruns " + juce::String(juce::int64(info.overruns)) + " | Disabled drops " +
                  juce::String(juce::int64(info.disabledDrops)) +
                  (loaderProcessor.session.warmRecoveryAttempted() ? " | Warm boot tried"
                                                                   : " | Warm boot available");
    }
    juce::String cardInfo;
    for (unsigned i = 0; i < displayedCards.size(); ++i) {
        const auto& card = displayedCards[i];
        if (!card.path.empty())
            cardInfo += "\nSlot " + juce::String(i + 1) + ": " + cardNumber(card.number) + " | " +
                        (card.mounted ? card.layout() : "unavailable - Config > Locate Missing Files");
    }
    // Keep paths, device names, raw error strings and project data out of clipboard reports.
    const auto revision = loaderProcessor.session.firmwareSelection().firmwareVersion;
    static const juce::String host = juce::PluginHostType().getHostDescription();
   #if JUCE_ARM
    constexpr auto architecture = "arm64";
   #else
    constexpr auto architecture = "x86_64";
   #endif
    const auto hostName = loaderProcessor.wrapperType == juce::AudioProcessor::wrapperType_Standalone
                              ? juce::String("Standalone")
                              : host + " / " + juce::AudioProcessor::getWrapperTypeDescription(loaderProcessor.wrapperType);
    supportReport = juce::String("U-110 Emulator ") + JucePlugin_VersionString + " (" U110_BUILD_ID ") | " +
        juce::SystemStats::getOperatingSystemName() + " " + architecture + " | " + hostName +
        "\nAudio " + juce::String(rate) + " Hz | Max block " + juce::String(frames) +
        " | Late blocks " + juce::String(late) + " | Lock deferrals " + juce::String(deferred) +
        "\nFirmware " + (u110::supportedFirmware(revision) ? juce::String(revision) : "unavailable") +
        " | Fault " + juce::String(fault) + " | Loader " + juce::String(int(current.failure)) +
        (current.loaded ? " | ROMs loaded" : " | ROMs unavailable - Config > Locate Missing Files") +
        (current.unresolved ? " | Recovery pending" : "") +
        "\nOutput " + outputSummary + " | " + routing +
        "\nDeferred " + juce::String(deferred) + " | Stale " + juce::String(stale) +
        " | Overflows " + juce::String(overflows) + " | Buffer waits/growth " +
        juce::String(waits) + "/" + juce::String(growths) +
        "\nSysEx received/sent/dropped " + juce::String(juce::int64(ports.received)) + "/" +
        juce::String(juce::int64(ports.sent)) + "/" + juce::String(audioDrops) +
        " | Submitted " + juce::String(submitted) + " | Captured bytes " + juce::String(juce::int64(captured)) +
        "\nDirect input " + (ports.inputOpen ? "open" : "off") +
        " | Safe pacing " + (sysex.safePacing() ? "on" : "off") +
        (ports.inputError ? " | Stop sender, reset input and resend" : "") +
        (receivingFile ? " | Receiving file" : "") +
        (interruption ? " | Interrupted transfer - verify bank before saving" : "") +
        (overflows ? "\nMIDI overflow - reduce input density and replay" : "") + cardInfo;
    mediaReport.setEnabled(current.loaded && !current.busy && !current.unresolved);
    diagnostics.setTooltip(supportReport);
    diagnostics.setText(
        juce::String("U-110 Emulator ") + JucePlugin_VersionString + " (" U110_BUILD_ID ") | " +
            juce::String(rate) + " Hz | " + juce::String(frames) + " frames | Late " + juce::String(late) + "\nNative U-110 firmware | " +
            (current.loaded ? "ROMs loaded" : "ROMs not loaded") +
            "\nAudio fault: " + u110::faultDescription(static_cast<u110::AudioFault>(fault)) + detail +
            "\nOutput: " + outputSummary + "\nDry buses: " + routing +
            "\nDeferred blocks: " + juce::String(deferred) + " | Stale batches: " + juce::String(stale) +
            "\nOverflows: " + juce::String(overflows) + " (SysEx: " + juce::String(sysexOverflows) +
            ") | Buffer waits/growth: " + juce::String(waits) + "/" + juce::String(growths) +
            "\nDirect SysEx packets received: " + juce::String(juce::int64(ports.received)) +
            "\nFirmware SysEx packets sent: " + juce::String(juce::int64(ports.sent)) +
            "\nHost SysEx frames dropped: " + juce::String(audioDrops) + " | Submitted: " + juce::String(submitted) + (interruption ? " | Interrupted" : "") + cardInfo,
        juce::dontSendNotification);
}
void U110Editor::updateStatus(int fault) {
    const bool ready = current.loaded && !current.restoringState && !current.busy && !fault &&
                       !current.unresolved && current.failure == LoaderFailure::None && !receivingFile;
    if (ready && readyRevision == current.completed)
        return;
    readyRevision = ready ? current.completed : UINT64_MAX;
    juce::String text;
    if (current.restoringState)
        text = "Restoring saved session...";
    else if (current.busy || fault || current.failure != LoaderFailure::None) {
        text = juce::String::fromUTF8(current.message.c_str());
        if (!current.busy && !fault && current.loaded && current.failure != LoaderFailure::None &&
            !(current.failure == LoaderFailure::Restore && current.previousState &&
              current.previousState->kind == RestoreOrigin::Kind::UserDefault))
            text += " | Current sounds remain playable";
    } else if (current.unresolved)
        text = "State restore unresolved. Original project data retained. Check ROMs or reload the project.";
    else if (!current.loaded)
        text = "Choose your ROM folder in Config";
    else if (receivingFile)
        text = "Receiving SysEx…";
    else {
        text = "U110 Ready | Firmware and sound ROMs Running";
        const auto& previous = current.previousState;
        if (!previous || previous->kind == RestoreOrigin::Kind::InvalidDefault) {
            text += " | Initialised Memory";
            if (previous) {
                text += " | User default invalid";
                if (!previous->detail.empty())
                    text += ": " + juce::String::fromUTF8(previous->detail.c_str());
            }
        } else if (previous->kind == RestoreOrigin::Kind::UserDefault) {
            text += " | Loaded User Default";
        } else {
            juce::String loaded = "Loaded Previous state";
            if (!previous->detail.empty())
                loaded += " from " + juce::String::fromUTF8(previous->detail.c_str());
            else if (previous->savedAtMs > 0)
                loaded += " from " + juce::Time(previous->savedAtMs).formatted("%d %b %Y %H:%M:%S");
            text += " | " + loaded;
        }
        for (unsigned slot = 0; slot < displayedCards.size(); ++slot) {
            const auto& card = displayedCards[slot];
            if (!card.path.empty() && !card.mounted)
                text += " | PCM slot " + juce::String(slot + 1) + " unavailable";
        }
    }
    status.setColour(juce::Label::textColourId, current.loaded ? accent : juce::Colours::lightgrey);
    if (text != status.getText()) {
        status.setText(text, juce::dontSendNotification);
        status.setTooltip(text);
    }
}
void U110Editor::resized() {
    const int right = U110FrontPanel::panelWidth - 20;
    configMenu.setBounds(right - 545, 12, 125, 30);
    sysexMenu.setBounds(right - 410, 12, 125, 30);
    audition.setBounds(right - 275, 12, 125, 30);
    toolsMenu.setBounds(right - 140, 12, 140, 30);
    panel.setBounds(0, headerHeight, U110FrontPanel::panelWidth, U110FrontPanel::panelHeight);
    settings.setBounds(0, 0, U110FrontPanel::panelWidth, settingsHeight);
    status.setBounds(20, headerHeight + U110FrontPanel::panelHeight + 7, U110FrontPanel::panelWidth - 140,
                     22);
    const auto scale = juce::AffineTransform::scale(float(loaderProcessor.editorZoom) * .01f);
    for (auto* child : getChildren())
        child->setTransform(scale);
    romHeading.setBounds(0, 0, 338, 20);
    choose.setBounds(0, 26, 338, 32);
    paths.setBounds(0, 70, 338, 30);
    firmwareLabel.setBounds(0, 104, 112, 32);
    firmwareChoice.setBounds(124, 104, 170, 32);
    powerHeading.setBounds(0, 150, 338, 20);
    cold.setBounds(0, 178, 161, 32);
    warm.setBounds(177, 178, 161, 32);
    powerHelp.setBounds(0, 226, 338, 42);
    zoomLabel.setBounds(0, 278, 64, 32);
    zoom.setBounds(72, 278, 170, 32);
    cardHeading.setBounds(358, 0, 334, 20);
    for (unsigned slot = 0; slot < cardButtons.size(); ++slot)
        cardButtons[slot].setBounds(358, 26 + int(slot) * 44, 334, 34);
    portHeading.setBounds(0, 0, 692, 20);
    input.setBounds(0, 26, 692, 34);
    output.setBounds(0, 70, 692, 34);
    safePacing.setBounds(0, 110, 692, 30);
    sysexHelp.setBounds(0, 148, 692, 62);
    refresh.setBounds(0, 220, 160, 32);
    resetInput.setBounds(176, 220, 160, 32);
    resumeSaving.setBounds(526, 264, 166, 30);
    loadSysex.setBounds(0, 264, 160, 30);
    saveSysex.setBounds(176, 264, 160, 30);
    clearCapture.setBounds(352, 264, 160, 30);
    portStatus.setBounds(0, 296, 692, 22);
    toolsHeading.setBounds(0, 0, 692, 20);
    diagnostics.setBounds(0, 30, 692, 206);
    copyDiagnostics.setBounds(0, 238, 210, 32);
    mediaReport.setBounds(224, 238, 230, 32);
    about.setBounds(468, 238, 150, 32);
    contrast.setBounds(712, 278, 334, 32);
    locate.setBounds(358, 278, 334, 32);
}
void U110Editor::paint(juce::Graphics& g) {
    g.fillAll(background);
    g.addTransform(juce::AffineTransform::scale(float(loaderProcessor.editorZoom) * .01f));
    const int width = U110FrontPanel::panelWidth;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff252c32), 0, 0, background, 0, 53, false));
    g.fillRect(0, 0, width, 53);
    g.setColour(juce::Colour(0xff657078).withAlpha(.35f));
    g.drawHorizontalLine(53, 0, float(width));
    g.setColour(juce::Colours::whitesmoke);
    g.setFont(juce::FontOptions(22.f));
    g.drawText("U-110 Emulator", 20, 10, 700, 30, juce::Justification::centredLeft);
    g.setColour(juce::Colours::lightgrey);
    g.setFont(juce::FontOptions(12.f));
    g.drawText(JucePlugin_VersionString, width - 100, headerHeight + U110FrontPanel::panelHeight + 7, 80, 22,
               juce::Justification::centredRight);
}

void U110Editor::bindDefaults() {
    auto& config = settings.page(0);
    const auto place = [](juce::Component& page, juce::Component& control, const char* id,
                          juce::Rectangle<int> bounds) {
        page.addAndMakeVisible(control);
        if (id)
            control.setComponentID(id);
        control.setBounds(bounds);
    };
    place(config, discardProject, "restore.discard", {358, 234, 334, 32});
    discardProject.setVisible(false);
    discardProject.setTooltip(
        "Stop preserving the unavailable project state. Future saves use this instance's current sounds.");
    discardProject.onClick = [this] {
        const auto revision = statusRevision;
        choosing = true;
        timerCallback();
        juce::Component::SafePointer<U110Editor> safe(this);
        juce::AlertWindow::showOkCancelBox(
            juce::MessageBoxIconType::WarningIcon, "Discard Unresolved State",
            "Discard the original project data held for recovery? Future saves will use the current "
            "instrument state.",
            "Discard", "Cancel", this, juce::ModalCallbackFunction::create([safe, revision](int ok) {
                if (!safe)
                    return;
                safe->choosing = false;
                if (ok && !safe->loaderProcessor.session.discardUnresolved(revision))
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::MessageBoxIconType::WarningIcon, "State changed",
                        "The project changed. Review its current state before discarding.", "OK",
                        safe.getComponent());
                safe->timerCallback();
            }));
    };
    heading(defaultHeading, "Startup default");
    place(config, defaultHeading, nullptr, {712, 0, 334, 20});
    place(config, startupMode, "default.mode", {712, 26, 334, 30});
    place(config, defaultSummary, "default.summary", {712, 68, 334, 43});
    place(config, saveDefault, "default.save", {712, 122, 334, 32});
    place(config, restoreDefault, "default.restore", {712, 166, 185, 32});
    place(config, clearDefault, "default.clear", {905, 166, 141, 32});
    startupMode.addItem("Initialised Memory (Ac.Piano)", 1);
    startupMode.addItem("User Default State", 2);
    startupMode.setTooltip(
        "Shared by new AU and VST3 instances and standalone startup. DAW project recall takes priority.");
    saveDefault.setTooltip(
        "Save sound memory, volume and card references for this firmware and enable the default.");
    restoreDefault.setTooltip(
        "Load the saved default into this instance, even when automatic loading is off.");
    using Action = U110Processor::DefaultAction;
    startupMode.onChange = [this] {
        defaultAction(startupMode.getSelectedId() == 2 ? Action::enable : Action::disable);
    };
    saveDefault.onClick = [this] { defaultAction(Action::save); };
    restoreDefault.onClick = [this] { defaultAction(Action::restore); };
    clearDefault.onClick = [this] { defaultAction(Action::clear); };
    if (loaderProcessor.wrapperType == juce::AudioProcessor::wrapperType_Standalone) {
        place(config, standaloneMode, "default.standalone", {712, 234, 334, 30});
        standaloneMode.addItem("On launch: Resume previous session", 1);
        standaloneMode.addItem("On launch: Use startup default", 2);
        standaloneMode.onChange = [this] {
            if (!loaderProcessor.setResumeOnLaunch(standaloneMode.getSelectedId() == 1)) {
                standaloneMode.setSelectedId(loaderProcessor.resumeOnLaunch() ? 1 : 2,
                                             juce::dontSendNotification);
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       "Standalone startup",
                                                       "Could not save the startup preference.", "OK", this);
            }
        };
    }
}

void U110Editor::refreshDefaults(const std::string& rev, const u110::startup::DefaultInfo* verified) {
    refreshDefaultInfo = false;
    defaultRevision = rev;
    defaultState = verified ? *verified : loaderProcessor.defaultInfo(rev);
    startupMode.setSelectedId(defaultState.enabled ? 2 : 1, juce::dontSendNotification);
    standaloneMode.setSelectedId(loaderProcessor.resumeOnLaunch() ? 1 : 2, juce::dontSendNotification);
    juce::String text = "Firmware " + juce::String(rev.empty() ? "-" : rev.c_str()) + "   |   ";
    if (defaultState.valid)
        text += "Saved " + juce::Time(defaultState.savedAt).formatted("%d %b %Y %H:%M");
    else
        text += defaultState.exists ? "Invalid user default" : "No user default saved";
    defaultSummary.setText(text + "\nShared by AU, VST3 and standalone.", juce::dontSendNotification);
    defaultSummary.setTooltip(defaultState.problem.isEmpty() ? text : defaultState.problem);
}

juce::String U110Editor::defaultQuestion(U110Processor::DefaultAction action, bool exists) {
    using Action = U110Processor::DefaultAction;
    if (action == Action::save && exists)
        return "Replace the shared default for this firmware with the current sound memory?";
    if (action == Action::restore)
        return "Replace this instance's current sound memory and volume with the saved user default?";
    if (action == Action::clear)
        return "Delete the shared default for this firmware? Existing instances and projects keep their "
               "sounds.";
    return {};
}

void U110Editor::defaultAction(U110Processor::DefaultAction action) {
    using Action = U110Processor::DefaultAction;
    const auto rev = defaultRevision;
    const auto question = defaultQuestion(action, defaultState.exists);
    juce::Component::SafePointer<U110Editor> safe(this);
    const auto apply = [safe, rev, action, expected = defaultState,
                        confirmed = question.isNotEmpty()](int result) {
        if (!safe)
            return;
        safe->choosing = false;
        juce::String error;
        u110::startup::DefaultInfo updated;
        if (result)
            error = safe->loaderProcessor.changeDefault(action, rev, confirmed, &expected, &updated);
        safe->refreshDefaults(rev, result && error.isEmpty() ? &updated : nullptr);
        safe->refreshDefaultInfo = safe->loaderProcessor.session.firmwareSelection().firmwareVersion != rev;
        safe->lastConfig = {};
        safe->timerCallback();
        if (error.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Startup default",
                                                   error, "OK", safe.getComponent());
    };
    if (question.isEmpty())
        return apply(1);
    choosing = true;
    timerCallback();
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon, "Startup default", question,
                                       action == Action::clear ? "Delete" : "Replace", "Cancel", this,
                                       juce::ModalCallbackFunction::create(apply));
}

void U110Editor::locateMissing() {
    juce::PopupMenu menu;
    menu.addItem(1, "Choose firmware and wave ROM folder", current.unresolved || !current.loaded);
    for (unsigned slot = 0; slot < displayedCards.size(); ++slot) {
        const auto& card = displayedCards[slot];
        if (!card.mounted && !card.sha256.empty())
            menu.addItem(int(slot) + 2, "Slot " + juce::String(slot + 1) + "   " + cardNumber(card.number),
                         current.loaded && !current.unresolved);
    }
    juce::Component::SafePointer<U110Editor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&locate), [safe](int action) {
        if (!safe || safe->choosing || safe->current.busy)
            return;
        if (action == 1)
            safe->chooseRoms();
        else if (action >= 2 && action <= 5)
            safe->chooseCard(unsigned(action - 2), true);
    });
}

void U110Editor::showPatchMedia() {
    const auto saved = loaderProcessor.session.projectSave(loaderProcessor.masterGain);
    if (!saved.memory || current.unresolved || current.busy)
        return;
    const auto missing = u110::missingMedia(*saved.memory, saved.cards);
    juce::PopupMenu menu;
    menu.addSectionHeader("Stored patches requiring unavailable Tone Media");
    int id = 1;
    for (unsigned media = 1; media < missing.size(); ++media) {
        if (!missing[media].any())
            continue;
        juce::StringArray patches;
        for (unsigned patch = 0; patch < 64; ++patch)
            if (missing[media][patch])
                patches.add("P-" + juce::String(patch + 1).paddedLeft('0', 2));
        juce::PopupMenu list;
        for (const auto& patch : patches)
            list.addItem(++id, patch, false);
        menu.addSubMenu("Media " + juce::String(media).paddedLeft('0', 2) + "   (" +
                        juce::String(patches.size()) + " patches)", list);
    }
    if (id == 1)
        menu.addItem(1, "All referenced media available", false);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&mediaReport));
}

namespace {
class AboutPanel final : public juce::Component {
    juce::Label details;
    juce::HyperlinkButton project{"GitHub project", juce::URL("https://github.com/rjburrows/U110-Emulator")};
    juce::HyperlinkButton licences{"Licences and notices",
        juce::URL("https://github.com/rjburrows/U110-Emulator/blob/main/docs/licensing.md")};

  public:
    explicit AboutPanel(const std::string& revision) {
        setSize(408, 152);
        details.setBounds(8, 4, 392, 104);
        details.setJustificationType(juce::Justification::centred);
        details.setColour(juce::Label::textColourId, juce::Colours::white);
        details.setText(juce::String("U-110 Emulator ") + JucePlugin_VersionString +
                        "\nBuild " U110_BUILD_ID "   |   Firmware " +
                        (revision.empty() ? "not loaded" : revision) +
                        "\nIndependent emulator   |   GNU AGPL v3\nJUCE " +
                        juce::String(JUCE_MAJOR_VERSION) + "." + juce::String(JUCE_MINOR_VERSION) + "." +
                        juce::String(JUCE_BUILDNUMBER), juce::dontSendNotification);
        addAndMakeVisible(details);
        project.setBounds(12, 110, 160, 30);
        licences.setBounds(176, 110, 220, 30);
        for (auto* link : {&project, &licences}) {
            link->setColour(juce::HyperlinkButton::textColourId, accent);
            addAndMakeVisible(link);
        }
    }
};
} // namespace

void U110Editor::showAbout() {
    auto info = std::make_unique<AboutPanel>(loaderProcessor.session.firmwareSelection().firmwareVersion);
    juce::CallOutBox::launchAsynchronously(std::move(info), settings.getLocalArea(&about, about.getLocalBounds()),
                                          &settings);
}
