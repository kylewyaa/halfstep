#pragma once

#include "Look.h"
#include "PluginProcessor.h"

/** Flat button: outlined, or filled when it's switched on. */
class FlatButton final : public juce::Button
{
public:
    FlatButton (const juce::String& label, const juce::String& description, const look::Fonts&);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    const look::Fonts& fonts;
};

/** Everything on screen, laid out at a fixed 680 x 400 and scaled by the editor. */
class Display final : public juce::Component, private juce::Timer
{
public:
    static constexpr int width = 680, height = 400;

    explicit Display (HalfstepProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setDropHover (bool);

private:
    void timerCallback() override;
    void paintKey (juce::Graphics&);
    void paintNotes (juce::Graphics&, juce::Rectangle<float>);
    void paintTempo (juce::Graphics&);
    void paintTuning (juce::Graphics&);
    void setTempoFactor (float);
    juce::String statusText() const;

    HalfstepProcessor& processor;
    juce::SharedResourcePointer<look::Fonts> fonts;

    Listener::Snapshot now;
    std::array<float, 12> bars {};
    juce::Colour background = look::noKey;
    bool dropHover = false;

    FlatButton half, twice, startOver;
};

struct CornerLook final : juce::LookAndFeel_V4
{
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
};

class HalfstepEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
{
public:
    explicit HalfstepEditor (HalfstepProcessor&);
    ~HalfstepEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { display.setDropHover (true); }
    void fileDragExit (const juce::StringArray&) override            { display.setDropHover (false); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    HalfstepProcessor& halfstep;
    CornerLook cornerLook;
    Display display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HalfstepEditor)
};
