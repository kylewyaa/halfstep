#include "Listener.h"

namespace
{
constexpr float silence = 0.0005f;              // -66 dBFS
constexpr juce::uint32 gapBeforeRestart = 2000; // ms of silence that means "something new"
constexpr juce::uint32 analysisInterval = 500;  // ms
constexpr float firstAnswerAfter = 4.0f;        // s
constexpr double longestFile = 15.0 * 60.0;     // s

/** A loop is a whole number of beats long. If the tempo nearly says so already,
    its length gives the exact answer. */
float matchToLoopLength (float bpm, double seconds)
{
    if (bpm <= 0.0f || seconds > 40.0) return bpm;

    for (int beats = 4; beats <= 64; beats *= 2)
    {
        const double exact = 60.0 * beats / seconds;
        if (std::abs (exact / bpm - 1.0) < 0.02) return (float) exact;
    }
    return bpm;
}
}

Listener::Listener() : juce::Thread ("Halfstep analysis")
{
    startThread (juce::Thread::Priority::low);
}

Listener::~Listener() { stopThread (4000); }

//==============================================================================
void Listener::push (const juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    const int n = buffer.getNumSamples();
    if (numChannels < 1 || fifo.getFreeSpace() < n) return;

    int start1, size1, start2, size2;
    fifo.prepareToWrite (n, start1, size1, start2, size2);
    const float gain = 1.0f / (float) numChannels;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* in = buffer.getReadPointer (ch);
        auto mix = [&] (int start, int offset, int size)
        {
            float* out = fifoData.data() + start;
            if (ch == 0) juce::FloatVectorOperations::copyWithMultiply (out, in + offset, gain, size);
            else         juce::FloatVectorOperations::addWithMultiply  (out, in + offset, gain, size);
        };
        mix (start1, 0, size1);
        mix (start2, size1, size2);
    }
    fifo.finishedWrite (size1 + size2);
}

void Listener::setSampleRate (double newRate) { sampleRate = newRate; }

void Listener::startOver()
{
    const juce::ScopedLock sl (lock);
    pendingFile = juce::File();
    current = {};
    restart = true;
}

void Listener::readFile (const juce::File& file)
{
    const juce::ScopedLock sl (lock);
    pendingFile = file;
    restart = false;
    current = { State::readingFile, {}, file.getFileName() };
    notify();
}

void Listener::restore (const Snapshot& s)
{
    const juce::ScopedLock sl (lock);
    current = s;
}

Listener::Snapshot Listener::get() const
{
    const juce::ScopedLock sl (lock);
    return current;
}

bool Listener::canRead (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"
                                              #if JUCE_MAC
                                               ";m4a;caf"
                                              #endif
                                               );
}

//==============================================================================
void Listener::run()
{
    while (! threadShouldExit())
    {
        juce::File file;
        {
            const juce::ScopedLock sl (lock);
            std::swap (file, pendingFile);
        }

        if (file != juce::File()) analyseFile (file);
        else                      takeLiveAudio();

        wait (40);
    }
}

void Listener::takeLiveAudio()
{
    const int available = fifo.getNumReady();
    chunk.resize ((size_t) available);
    int start1, size1, start2, size2;
    fifo.prepareToRead (available, start1, size1, start2, size2);
    std::copy_n (fifoData.data() + start1, size1, chunk.data());
    std::copy_n (fifoData.data() + start2, size2, chunk.data() + size1);
    fifo.finishedRead (size1 + size2);

    const auto now = juce::Time::getMillisecondCounter();
    const auto state = get().state;
    const bool showingFile = state == State::readingFile || state == State::fileDone || state == State::fileFailed;
    const double rate = sampleRate;

    bool fresh = restart.exchange (false) || ! juce::approximatelyEqual (rate, liveRate);

    // A dropped file stays on screen until "Start over"
    if (showingFile) { heardAnything = false; return; }

    float peak = 0.0f;
    for (float x : chunk) peak = std::max (peak, std::abs (x));
    const bool sound = peak > silence;
    const bool longGap = heardAnything && now - lastSound > gapBeforeRestart;

    if (sound && (longGap || ! heardAnything)) fresh = true;
    if (fresh)
    {
        live.prepare (rate, 60.0f);
        liveRate = rate;
        shown = {};
        disagreements = 0;
        heardAnything = false;
    }

    if (sound) { lastSound = now; heardAnything = true; }
    if (! heardAnything) return;

    if (longGap && ! sound)
    {
        if (state == State::listening) publish (State::holding, get().result);
        return;
    }

    live.push (chunk.data(), (int) chunk.size());

    if (now - lastAnalysis >= analysisInterval)
    {
        lastAnalysis = now;
        auto r = live.analyse();
        if (r.secondsHeard < firstAnswerAfter)
        {
            Analyser::Result early;
            early.secondsHeard = r.secondsHeard;
            early.notes = r.notes;
            r = early;
        }
        publish (State::listening, steady (r));
    }
}

/** Keeps the display from flickering between two answers. A new key or tempo has
    to come up three times running before it replaces the one on screen. */
Analyser::Result Listener::steady (Analyser::Result r)
{
    const bool keyChanged   = shown.key.tonic >= 0 && ! (r.key == shown.key);
    const bool tempoChanged = shown.bpm > 0 && std::abs (r.bpm / shown.bpm - 1.0f) > 0.02f;

    if ((keyChanged || tempoChanged) && ++disagreements < 3)
    {
        if (keyChanged)   { r.key = shown.key; r.runnerUp = shown.runnerUp; r.keyIsClose = shown.keyIsClose; }
        if (tempoChanged) r.bpm = shown.bpm;
        return r;
    }
    disagreements = 0;
    shown = r;
    return r;
}

void Listener::analyseFile (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate <= 0 || reader->lengthInSamples <= 0)
    {
        publish (State::fileFailed, {}, file.getFileName());
        return;
    }

    Analyser analyser;
    analyser.prepare (reader->sampleRate, 0.0f);

    constexpr int block = 16384;
    const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
    const auto length = std::min (reader->lengthInSamples, (juce::int64) (longestFile * reader->sampleRate));
    juce::AudioBuffer<float> buffer (channels, block);

    for (juce::int64 pos = 0; pos < length; pos += block)
    {
        // Stop if the plugin closes, another file arrives, or the user starts over
        if (threadShouldExit() || restart) return;
        {
            const juce::ScopedLock sl (lock);
            if (pendingFile != juce::File()) return;
        }

        const int n = (int) std::min ((juce::int64) block, length - pos);
        reader->read (&buffer, 0, n, pos, true, true);
        if (channels == 2)
        {
            buffer.addFrom (0, 0, buffer, 1, 0, n);
            buffer.applyGain (0, 0, n, 0.5f);
        }
        analyser.push (buffer.getReadPointer (0), n);
    }

    auto result = analyser.analyse();
    result.bpm = matchToLoopLength (result.bpm, (double) reader->lengthInSamples / reader->sampleRate);
    publish (State::fileDone, result, file.getFileName());
}

void Listener::publish (State state, const Analyser::Result& result, const juce::String& file)
{
    const juce::ScopedLock sl (lock);
    if (restart || pendingFile != juce::File()) return;     // already out of date
    current = { state, result, file };
}
