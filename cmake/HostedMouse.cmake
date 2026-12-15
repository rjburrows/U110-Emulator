# JUCE 8.0.15 checks the global window number even for mouse events AppKit
# delivered to an embedded NSView. A remote host can own the visible window.
# Overlay only this project's GUI translation unit, leaving shared JUCE intact.
set(gui "${u110_juce_build_source}/modules/juce_gui_basics")
set(peer "${gui}/native/juce_NSViewComponentPeer_mac.mm")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${peer}")
file(READ "${peer}" source)
function(replace_host_code before after)
    string(FIND "${source}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Review hosted mouse workaround for this JUCE revision")
    endif()
    string(REPLACE "${before}" "${after}" result "${source}")
    set(source "${result}" PARENT_SCOPE)
endfunction()

# Keep bounds and local NSView hit-testing. Scope the exception to the exact
# embedded peer and synchronous dispatch. A callback may delete the peer.
replace_host_code("    void sendMouseEvent (NSEvent* ev)\n    {"
[=[    inline static thread_local const NSViewComponentPeer* hostedClick = nullptr;

    void sendMouseEvent (NSEvent* ev)
    {
        const auto type = [ev type];
        const bool delivered = isSharedWindow && [view window] != nil && [ev windowNumber] == [[view window] windowNumber]
                            && (type == NSEventTypeLeftMouseDown || type == NSEventTypeLeftMouseUp);
        const ScopedValueSetter<const NSViewComponentPeer*> scope (hostedClick, delivered ? this : nullptr);]=])
replace_host_code("if (! isWindowAtPoint (viewWindow, screenPoint))"
                  "if (hostedClick != this && ! isWindowAtPoint (viewWindow, screenPoint))")

set(copy "${CMAKE_CURRENT_BINARY_DIR}/HostedPeer.mm")
# An attachment queues a fake move. JUCE normally cancels that on a
# position change, but a press at the same coordinates leaves it queued.
# A real plug-in press supersedes the older refresh before drag begins.
set(mouse "${gui}/detail/juce_MouseInputSourceImpl.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mouse}")
file(CONFIGURE OUTPUT "${copy}" CONTENT "@source@" @ONLY)
file(READ "${mouse}" source)
replace_host_code("            Desktop::getInstance().incrementMouseClickCounter();"
[=[            if (! JUCEApplicationBase::isStandaloneApp() && newButtonState.isLeftButtonDown())
                cancelPendingUpdate();

            Desktop::getInstance().incrementMouseClickCounter();]=])
set(mouseCopy "${CMAKE_CURRENT_BINARY_DIR}/HostedMouseInput.h")
file(CONFIGURE OUTPUT "${mouseCopy}" CONTENT "@source@" @ONLY)
set(overlay "${CMAKE_CURRENT_BINARY_DIR}/HostedPeer.json")
file(CONFIGURE OUTPUT "${overlay}" CONTENT
[=[{"version":0,"roots":[{"type":"file","name":"@peer@","external-contents":"@copy@"},{"type":"file","name":"@mouse@","external-contents":"@mouseCopy@"}]}]=] @ONLY)
set_property(SOURCE "${gui}/juce_gui_basics.mm" APPEND PROPERTY
             COMPILE_OPTIONS -ivfsoverlay "${overlay}")
set_property(SOURCE "${gui}/juce_gui_basics.mm" APPEND PROPERTY
             OBJECT_DEPENDS "${copy};${mouseCopy};${overlay}")

# The AU view can attach while Logic's New Track sheet is still being
# dismissed. Leave the initial responder with the host for mouse-only AUs.
set(au "${u110_juce_build_source}/modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${au}")
file(READ "${au}" source)
replace_host_code([=[                    if (EditorCompHolder* const editorComp = getEditor (self))
                        [w makeFirstResponder: (NSView*) editorComp->getWindowHandle()];]=]
[=[                   #if JucePlugin_EditorRequiresKeyboardFocus
                    if (EditorCompHolder* const editorComp = getEditor (self))
                        [w makeFirstResponder: (NSView*) editorComp->getWindowHandle()];
                   #endif]=])
set(auCopy "${CMAKE_CURRENT_BINARY_DIR}/HostedAU.mm")
set(auOverlay "${CMAKE_CURRENT_BINARY_DIR}/HostedAU.json")
file(CONFIGURE OUTPUT "${auCopy}" CONTENT "@source@" @ONLY)
file(CONFIGURE OUTPUT "${auOverlay}" CONTENT
[=[{"version":0,"roots":[{"type":"file","name":"@au@","external-contents":"@auCopy@"}]}]=] @ONLY)
set_property(SOURCE "${au}" APPEND PROPERTY COMPILE_OPTIONS -ivfsoverlay "${auOverlay}")
set_property(SOURCE "${au}" APPEND PROPERTY OBJECT_DEPENDS "${auCopy};${auOverlay}")
