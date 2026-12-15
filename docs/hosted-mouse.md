# Hosted mouse input on macOS

JUCE 8.0.15 can reject an AppKit click delivered to an embedded view when
the host owns the globally visible window. The macOS build uses a Clang
file overlay for the project's GUI module. It skips the global window lookup
only during synchronous left-button down or up dispatch to the matching
embedded peer. Local view hit tests, bounds and enabled state still apply.
The shared JUCE checkout is unchanged. Review the overlay on JUCE updates.

A completed Command-click on PART/JUMP latches that switch. A following
normal press operates both switches until release. Hiding or detaching the
editor, disabling the panel, or losing a release before a new press cancels
unfinished input. Cancellation clears the held bit without generating a tap.
A previously completed tap remains queued while the host is paused.

Run these checks from a macOS plug-in build directory. The first uses a
simulated embedded NSView and requires no ROMs. The second uses an external
ROM folder and validates the LCD after interrupted and completed actions,
including when the host stops calling the audio processor.

```sh
ctest -R '^u110_hosted_click$' --repeat until-fail:10 --output-on-failure
./plugin/U110ShellTest --paused-panel "$ROM_DIRECTORY"
```

The AU wrapper normally makes the editor first responder as soon as it
joins a window. Logic can still be dismissing the New Track sheet at that
point. A separate AU-only overlay leaves the host's responder alone on
attachment when the editor does not request keyboard focus. Mouse movement
registration and subsequent user-initiated focus changes remain intact.

To check this in Logic, create an empty project with U-110 selected in the
New Track sheet. Click Config with a physical mouse before touching another
panel. Repeat with INC as the first click and check for a patch change.
A direct accessibility action can activate Config without testing AppKit
mouse delivery. The embedded-view test covers attachment and reattachment
but does not reproduce Logic's remote AU service.

Reattaching a view also queues a JUCE pointer refresh. If a new press
arrives at unchanged coordinates, that refresh can be interpreted as a
drag before release and cancel the button. The macOS plug-in build cancels
the pending synthetic refresh at the start of a left press. Real drag and
release events still go through JUCE. The regression test clicks the same
point immediately after reattachment, without pumping the run loop first.
