# Overlay the already prepared JUCE header so each app keeps its state-file loader.
function(write_mac_standalone_header input output)
    file(READ "${input}" window)
    function(window_replace original replacement)
        string(REPLACE "${original}" "${replacement}" changed "${window}")
        if(changed STREQUAL window)
            message(FATAL_ERROR "Unexpected JUCE standalone window in ${input}: ${original}")
        endif()
        set(window "${changed}" PARENT_SCOPE)
    endfunction()

    window_replace([=[class StandaloneFilterWindow    : public DocumentWindow,
                                  private Button::Listener]=]
                   [=[class StandaloneFilterWindow    : public DocumentWindow,
                                  private MenuBarModel]=])
    window_replace([=[pluginHolder (std::move (pluginHolderIn)),
          optionsButton ("Options")]=] "pluginHolder (std::move (pluginHolderIn))")
    window_replace("    TextButton optionsButton;" "")
    window_replace([=[        setTitleBarButtonsRequired (DocumentWindow::minimiseButton | DocumentWindow::closeButton, false);

        Component::addAndMakeVisible (optionsButton);
        optionsButton.addListener (this);
        optionsButton.setTriggeredOnMouseDown (true);]=]
                   [=[        setUsingNativeTitleBar (true);
        MenuBarModel::setMacMainMenu (this);]=])
    window_replace([=[    ~StandaloneFilterWindow() override
    {]=]
                   [=[    ~StandaloneFilterWindow() override
    {
        if (MenuBarModel::getMacMainMenu() == this)
            MenuBarModel::setMacMainMenu (nullptr);
]=])

    # Keep JUCE's item labels, IDs and dispatch, including the audio settings dialog.
    window_replace([=[    static void menuCallback (int result, StandaloneFilterWindow* button)
    {
        if (button != nullptr && result != 0)
            button->handleMenuResult (result);
    }

    void resized() override
    {
        DocumentWindow::resized();
        optionsButton.setBounds (8, 6, 60, getTitleBarHeight() - 8);
    }]=]
                   [=[    StringArray getMenuBarNames() override { return { TRANS ("Options") }; }

    void menuItemSelected (int itemID, int) override
    {
        if (! isCurrentlyBlockedByAnotherModalComponent())
            handleMenuResult (itemID);
    }]=])
    window_replace([=[    void buttonClicked (Button* button) override
    {
        PopupMenu m;]=]
                   [=[    PopupMenu getMenuForIndex (int, const String&) override
    {
        PopupMenu m;]=])
    window_replace([=[        m.showMenuAsync (PopupMenu::Options().withTargetComponent (button),
                         ModalCallbackFunction::forComponent (menuCallback, this));]=]
                   "        return m;")
    file(CONFIGURE OUTPUT "${output}" CONTENT "@window@" @ONLY)
endfunction()

function(use_mac_standalone_window target modules)
    if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        set(header "juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h")
        set(overlay "${CMAKE_CURRENT_BINARY_DIR}/mac-standalone-include")
        write_mac_standalone_header("${modules}/${header}" "${overlay}/${header}")
        target_include_directories(${target} BEFORE PRIVATE "${overlay}")
    endif()
endfunction()
