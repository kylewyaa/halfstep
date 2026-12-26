#pragma once

#include "Analyser.h"

#include <BinaryData.h>
#include <juce_gui_basics/juce_gui_basics.h>

/** Colours, type and the way keys are written. */
namespace look
{
const juce::Colour ink    { 0xff16191c };
const juce::Colour panel  { 0xffe9ecee };
const juce::Colour line   { 0xffc6cbcf };
const juce::Colour quiet  { 0xff59626a };
const juce::Colour noKey  { 0xffc3c9ce };

struct Fonts
{
    juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::SchibstedGroteskRegular_ttf,
                                                                           BinaryData::SchibstedGroteskRegular_ttfSize);
    juce::Typeface::Ptr bold    = juce::Typeface::createSystemTypefaceFor (BinaryData::SchibstedGroteskSemiBold_ttf,
                                                                           BinaryData::SchibstedGroteskSemiBold_ttfSize);

    juce::Font text (float size) const   { return juce::FontOptions (regular).withPointHeight (size); }
    juce::Font strong (float size) const { return juce::FontOptions (bold).withPointHeight (size); }
};

//==============================================================================
/** Position on the Camelot wheel, 1 to 12. Neighbours mix well together. */
inline int camelotNumber (Analyser::Key k)
{
    const int relativeMajor = k.minor ? (k.tonic + 3) % 12 : k.tonic;
    return (relativeMajor * 7 + 7) % 12 + 1;        // C major is 8
}

inline juce::String camelot (Analyser::Key k) { return juce::String (camelotNumber (k)) + (k.minor ? "A" : "B"); }

/** Keys next to each other on the wheel get neighbouring hues. All are equally
    light (OKLCH), so ink text reads the same on every one. */
inline juce::Colour colourFor (Analyser::Key k)
{
    if (k.tonic < 0) return noKey;

    const double L = k.minor ? 0.73 : 0.82, C = k.minor ? 0.108 : 0.105;
    const double h = juce::degreesToRadians (20.0 + 30.0 * camelotNumber (k));
    const double a = C * std::cos (h), b = C * std::sin (h);
    const double l = std::pow (L + 0.3963377774 * a + 0.2158037573 * b, 3.0);
    const double m = std::pow (L - 0.1055613458 * a - 0.0638541728 * b, 3.0);
    const double s = std::pow (L - 0.0894841775 * a - 1.2914855480 * b, 3.0);

    auto channel = [] (double v)
    {
        v = juce::jlimit (0.0, 1.0, v);
        return (float) (v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow (v, 1.0 / 2.4) - 0.055);
    };
    return juce::Colour::fromFloatRGBA (channel ( 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
                                        channel (-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
                                        channel (-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s), 1.0f);
}

/** Tonic spelled the usual way for its key: # and b stand for the real signs. */
inline juce::String tonicName (Analyser::Key k)
{
    static const char* const major[] { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char* const minor[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
    return k.tonic < 0 ? "" : (k.minor ? minor : major)[k.tonic];
}

inline juce::String fullName (Analyser::Key k) { return tonicName (k) + (k.minor ? " minor" : " major"); }

/** Few typefaces have sharps and flats, so they're drawn. `size` is the font size. */
inline float accidentalWidth (bool sharp, float size) { return size * (sharp ? 0.42f : 0.36f); }

inline void drawAccidental (juce::Graphics& g, bool sharp, float x, float baseline, float size)
{
    auto at = [&] (float px, float py) { return juce::Point<float> (x + px * size, baseline - py * size); };
    juce::Path p;

    if (sharp)
    {
        p.addLineSegment ({ at (0.14f, -0.02f), at (0.14f, 0.70f) }, size * 0.045f);
        p.addLineSegment ({ at (0.28f,  0.04f), at (0.28f, 0.76f) }, size * 0.045f);
        p.addLineSegment ({ at (0.04f,  0.18f), at (0.38f, 0.28f) }, size * 0.085f);
        p.addLineSegment ({ at (0.04f,  0.44f), at (0.38f, 0.54f) }, size * 0.085f);
        g.fillPath (p);
        return;
    }
    p.startNewSubPath (at (0.07f, 0.78f));
    p.lineTo (at (0.07f, 0.02f));
    p.cubicTo (at (0.20f, 0.10f), at (0.31f, 0.20f), at (0.30f, 0.32f));
    p.cubicTo (at (0.29f, 0.44f), at (0.15f, 0.46f), at (0.07f, 0.36f));
    g.strokePath (p, juce::PathStrokeType (size * 0.058f, juce::PathStrokeType::mitered));
}

/** Draws text in which # and b after a note letter are musical signs. Returns the width. */
inline float drawMusic (juce::Graphics& g, const juce::String& text, const juce::Font& font,
                        float x, float baseline, bool measureOnly = false)
{
    const float start = x, size = font.getHeightInPoints();
    juce::String run;

    auto flush = [&]
    {
        if (run.isEmpty()) return;
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, run, x, baseline);
        if (! measureOnly) glyphs.draw (g);
        x += juce::GlyphArrangement::getStringWidth (font, run);
        run.clear();
    };

    for (int i = 0; i < text.length(); ++i)
    {
        const auto c = text[i], previous = i > 0 ? text[i - 1] : juce::juce_wchar (' ');
        if (c == '#' || (c == 'b' && previous >= 'A' && previous <= 'G'))
        {
            flush();
            if (! measureOnly) drawAccidental (g, c == '#', x, baseline, size);
            x += accidentalWidth (c == '#', size);
        }
        else run += c;
    }
    flush();
    return x - start;
}
}
