#include "PluginEditor.h"

using State = Listener::State;

namespace
{
constexpr float split = 344.0f;         // where the key block ends
constexpr float margin = 26.0f;
constexpr float left = split + margin, right = (float) Display::width - margin;
const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");
const juce::String dash  = juce::String::fromUTF8 ("\xe2\x80\x93");

void drawText (juce::Graphics& g, const juce::String& text, const juce::Font& font, float x, float baseline)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, x, baseline);
    glyphs.draw (g);
}

float widthOf (const juce::String& text, const juce::Font& font)
{
    return juce::GlyphArrangement::getStringWidth (font, text);
}
}

//==============================================================================
FlatButton::FlatButton (const juce::String& label, const juce::String& description, const look::Fonts& f)
    : juce::Button (label), fonts (f)
{
    setTitle (description);
    setWantsKeyboardFocus (false);      // leave the space bar to the host
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void FlatButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setOpacity (1.0f);
    g.setColour (on ? look::ink : look::ink.withAlpha (down ? 0.16f : over ? 0.08f : 0.0f));
    g.fillRoundedRectangle (area, 5.0f);
    if (! on)
    {
        g.setColour (isEnabled() ? look::quiet : look::line);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);
    }
    g.setColour (on ? look::panel : isEnabled() ? look::ink : look::quiet.withAlpha (0.55f));
    g.setFont (fonts.strong (14.0f));
    g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
Display::Display (HalfstepProcessor& p)
    : processor (p),
      half      (juce::String::fromUTF8 ("\xc3\xb7" "2"), "Halve the tempo", *fonts),
      twice     (juce::String::fromUTF8 ("\xc3\x97" "2"), "Double the tempo", *fonts),
      startOver ("Start over", "Clear the results and listen again", *fonts)
{
    addAndMakeVisible (half);
    addAndMakeVisible (twice);
    addAndMakeVisible (startOver);
    half.onClick      = [this] { setTempoFactor (0.5f); };
    twice.onClick     = [this] { setTempoFactor (2.0f); };
    startOver.onClick = [this] { processor.startOver(); timerCallback(); };

    now = processor.listener.get();
    background = look::colourFor (now.result.key);
    bars = now.result.notes;
    setSize (width, height);
    timerCallback();
    startTimerHz (30);
}

void Display::resized()
{
    half.setBounds      ((int) right - 88, 24, 40, 28);
    twice.setBounds     ((int) right - 40, 24, 40, 28);
    startOver.setBounds ((int) right - 92, 349, 92, 30);
}

void Display::setDropHover (bool hover)
{
    dropHover = hover;
    repaint();
}

void Display::setTempoFactor (float factor)
{
    // Clicking the one that's on switches it off
    processor.tempoFactor = juce::approximatelyEqual (processor.tempoFactor.load(), factor) ? 1.0f : factor;
    timerCallback();
    repaint();
}

void Display::timerCallback()
{
    now = processor.listener.get();
    const float factor = processor.tempoFactor;
    const bool hasTempo = now.result.bpm > 0;
    half.setEnabled (hasTempo);
    twice.setEnabled (hasTempo);
    half.setToggleState  (hasTempo && factor < 1.0f, juce::dontSendNotification);
    twice.setToggleState (hasTempo && factor > 1.0f, juce::dontSendNotification);
    startOver.setEnabled (now.state != State::idle);

    // Ease towards the new colour and note levels
    background = background.interpolatedWith (look::colourFor (now.result.key), 0.25f);
    for (size_t i = 0; i < 12; ++i) bars[i] += 0.25f * (now.result.notes[i] - bars[i]);

    const auto& r = now.result;
    setTitle (r.key.tonic < 0 ? statusText()
                              : look::fullName (r.key) + ", " + juce::String (r.bpm * factor, 1) + " BPM, "
                                    + juce::String (juce::roundToInt (r.cents)) + " cents");
    repaint();
}

//==============================================================================
void Display::paint (juce::Graphics& g)
{
    g.fillAll (look::panel);

    if (dropHover)
    {
        g.fillAll (look::ink);
        g.setColour (look::panel);
        g.setFont (fonts->strong (34.0f));
        g.drawText ("Drop to analyse", getLocalBounds(), juce::Justification::centred, false);
        return;
    }

    paintKey (g);
    paintTempo (g);
    paintTuning (g);

    g.setColour (look::quiet);
    g.setFont (fonts->text (14.0f));
    g.drawText (statusText(), juce::Rectangle<float> (left, 349.0f, (float) startOver.getX() - left - 12.0f, 30.0f),
                juce::Justification::centredLeft, true);
}

juce::String Display::statusText() const
{
    switch (now.state)
    {
        case State::idle:        return "Waiting for audio";
        case State::holding:     return "Stopped";
        case State::readingFile: return "Reading " + now.fileName;
        case State::fileDone:    return now.fileName;
        case State::fileFailed:  return "Can't read " + now.fileName;
        case State::listening:   break;
    }
    return "Listening";
}

void Display::paintKey (juce::Graphics& g)
{
    const auto& r = now.result;
    const auto block = juce::Rectangle<float> (0, 0, split, (float) height);
    g.setColour (background);
    g.fillRect (block);

    g.setColour (look::ink);
    drawText (g, "Key", fonts->strong (15.0f), margin, 43.0f);

    if (r.key.tonic >= 0)
    {
        const auto code = "Camelot " + look::camelot (r.key);
        const auto font = fonts->strong (15.0f);
        drawText (g, code, font, split - margin - widthOf (code, font), 43.0f);

        // The letter's side bearing would push it off the margin, so pull it back
        const float w = look::drawMusic (g, look::tonicName (r.key), fonts->strong (150.0f), margin - 9.0f, 182.0f);
        drawText (g, r.key.minor ? "minor" : "major", fonts->strong (34.0f), margin + w + 2.0f, 182.0f);

        if (r.keyIsClose && r.runnerUp.tonic >= 0)
            look::drawMusic (g, "or " + look::fullName (r.runnerUp) + ", too close to call", fonts->text (16.0f), margin, 218.0f);
    }
    else
    {
        juce::String message;
        if (now.state == State::idle)             message = "Play a track,\nor drop a file here";
        else if (now.state == State::fileFailed)  message = "Try a WAV, AIFF,\nFLAC, OGG or MP3";
        else if (now.state == State::readingFile || r.secondsHeard < 4.0f) message = "Listening";
        else                                      message = "No clear key";

        const auto font = fonts->strong (30.0f);
        float y = 128.0f;
        for (const auto& row : juce::StringArray::fromLines (message)) { drawText (g, row, font, margin, y); y += 37.0f; }
    }

    paintNotes (g, { margin, 262.0f, split - 2 * margin, 112.0f });
}

/** How strongly each note of the octave sounds. Notes in the key are solid. */
void Display::paintNotes (juce::Graphics& g, juce::Rectangle<float> area)
{
    static constexpr int majorScale[] { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };
    static constexpr int minorScale[] { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
    static const char* const sharps[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* const flats[]  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

    const auto key = now.result.key;
    const int wheel = key.tonic >= 0 ? look::camelotNumber (key) : 0;
    const bool useFlats = (wheel >= 3 && wheel <= 7) || look::tonicName (key).endsWithChar ('b');
    const float step = area.getWidth() / 12.0f, barWidth = step - 5.0f, base = area.getBottom() - 22.0f;

    for (int i = 0; i < 12; ++i)
    {
        const bool inKey = key.tonic < 0 || (key.minor ? minorScale : majorScale)[(i - key.tonic + 12) % 12] != 0;
        const float x = area.getX() + step * (float) i;
        const float h = std::max (2.0f, bars[(size_t) i] * (base - area.getY()));

        g.setColour (look::ink.withAlpha (inKey ? 1.0f : 0.32f));
        g.fillRect (x, base - h, barWidth, h);

        const juce::String name = (useFlats ? flats : sharps)[i];
        const auto font = i == key.tonic ? fonts->strong (13.0f) : fonts->text (13.0f);
        const float w = look::drawMusic (g, name, font, 0, 0, true);
        g.setColour (look::ink.withAlpha (inKey ? 1.0f : 0.62f));
        look::drawMusic (g, name, font, x + (barWidth - w) / 2, area.getBottom() - 2.0f);
    }
}

void Display::paintTempo (juce::Graphics& g)
{
    const auto& r = now.result;
    g.setColour (look::ink);
    drawText (g, "Tempo", fonts->strong (15.0f), left, 43.0f);

    const auto big = fonts->strong (72.0f);
    const auto value = r.bpm > 0 ? juce::String (r.bpm * processor.tempoFactor, 1) : dash;
    drawText (g, value, big, left - 4.0f, 128.0f);

    g.setColour (look::quiet);
    const bool noBeat = r.bpm <= 0 && (now.state == State::fileDone || r.secondsHeard >= 4.0f);
    drawText (g, noBeat ? "No steady beat" : "BPM", fonts->text (16.0f), left + widthOf (value, big) + 4.0f, 128.0f);

    g.setColour (look::line);
    g.fillRect (left, 158.0f, right - left, 1.0f);
}

void Display::paintTuning (juce::Graphics& g)
{
    const auto& r = now.result;
    const int cents = juce::roundToInt (r.cents);

    g.setColour (look::ink);
    drawText (g, "Tuning", fonts->strong (15.0f), left, 191.0f);

    const auto big = fonts->strong (40.0f);
    const auto value = ! r.tuningKnown ? dash : cents == 0 ? juce::String ("0") : (cents > 0 ? "+" : minus) + juce::String (std::abs (cents));
    drawText (g, value, big, left - 2.0f, 238.0f);

    g.setColour (look::quiet);
    const auto small = fonts->text (16.0f);
    drawText (g, "cents", small, left + widthOf (value, big) + 5.0f, 238.0f);

    if (r.tuningKnown)
    {
        const auto hz = "A = " + juce::String (440.0 * std::pow (2.0, r.cents / 1200.0), 1) + " Hz";
        drawText (g, hz, small, right - widthOf (hz, small), 238.0f);
    }

    // Ruler, a tick every 10 cents
    const float y = 268.0f, middle = (left + right) / 2, perCent = (right - left - 2.0f) / 100.0f;
    for (int c = -50; c <= 50; c += 10)
    {
        g.setColour (c == 0 ? look::ink : look::quiet.withAlpha (0.6f));
        g.fillRect (middle + (float) c * perCent - 0.5f, y, 1.0f, c % 50 == 0 ? 18.0f : 10.0f);
    }
    g.setColour (look::quiet);
    const auto tiny = fonts->text (13.0f);
    drawText (g, minus + "50", tiny, left, y + 34.0f);
    drawText (g, "0", tiny, middle - widthOf ("0", tiny) / 2, y + 34.0f);
    drawText (g, "+50", tiny, right - widthOf ("+50", tiny), y + 34.0f);

    if (r.tuningKnown)
    {
        g.setColour (look::ink);
        g.fillRect (middle + r.cents * perCent - 2.0f, y - 8.0f, 4.0f, 26.0f);
    }

    g.setColour (look::line);
    g.fillRect (left, 328.0f, right - left, 1.0f);
}

//==============================================================================
void CornerLook::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging)
{
    g.setColour (look::quiet.withAlpha (over || dragging ? 1.0f : 0.5f));
    for (float inset : { 5.0f, 9.0f })
        g.drawLine ((float) w - inset - 1.0f, (float) h - 3.0f, (float) w - 3.0f, (float) h - inset - 1.0f, 1.0f);
}

HalfstepEditor::HalfstepEditor (HalfstepProcessor& p)
    : AudioProcessorEditor (p), halfstep (p), display (p)
{
    addAndMakeVisible (display);
    setWantsKeyboardFocus (false);
    const int startWidth = p.editorWidth;
    setLookAndFeel (&cornerLook);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) Display::width / Display::height);
    getConstrainer()->setSizeLimits (510, 300, 1360, 800);
    setSize (startWidth, juce::roundToInt (startWidth * (double) Display::height / Display::width));
}

HalfstepEditor::~HalfstepEditor() { setLookAndFeel (nullptr); }

void HalfstepEditor::paint (juce::Graphics& g) { g.fillAll (look::panel); }

void HalfstepEditor::resized()
{
    display.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Display::width));
    halfstep.editorWidth = getWidth();
}

bool HalfstepEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && Listener::canRead (files[0]);
}

void HalfstepEditor::filesDropped (const juce::StringArray& files, int, int)
{
    display.setDropHover (false);
    halfstep.readFile (juce::File (files[0]));
}
