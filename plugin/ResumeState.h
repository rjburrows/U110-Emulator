#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace u110 {
bool canSaveResume(juce::AudioProcessor&);
void restoreResume(juce::AudioProcessor&, const juce::String&);
}
