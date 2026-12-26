#pragma once

#include "Listener.h"

#include <juce_audio_processors/juce_audio_processors.h>

class HalfstepProcessor final : public juce::AudioProcessor
{
public:
    HalfstepProcessor();

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }

    const juce::String getName() const override              { return JucePlugin_Name; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 0.0; }
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void startOver();
    void readFile (const juce::File&);

    Listener listener;

    // Saved with the project
    std::atomic<float> tempoFactor { 1.0f };    // 0.5, 1 or 2, from the half and double buttons
    std::atomic<int> editorWidth { 680 };

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HalfstepProcessor)
};
