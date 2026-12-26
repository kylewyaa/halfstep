#pragma once

#include "Analyser.h"

#include <juce_audio_formats/juce_audio_formats.h>

/** Runs the detection on its own thread, on live audio or on a dropped file. */
class Listener final : private juce::Thread
{
public:
    enum class State { idle, listening, holding, readingFile, fileDone, fileFailed };

    struct Snapshot
    {
        State state = State::idle;
        Analyser::Result result;
        juce::String fileName;
    };

    Listener();
    ~Listener() override;

    // Audio thread
    void push (const juce::AudioBuffer<float>&, int numChannels) noexcept;

    // Any other thread
    void setSampleRate (double);
    void startOver();
    void readFile (const juce::File&);
    void restore (const Snapshot&);
    Snapshot get() const;

    static bool canRead (const juce::String& path);

private:
    void run() override;
    void takeLiveAudio();
    void analyseFile (const juce::File&);
    Analyser::Result steady (Analyser::Result);
    void publish (State, const Analyser::Result&, const juce::String& file = {});

    static constexpr int fifoSize = 1 << 17;
    juce::AbstractFifo fifo { fifoSize };
    std::vector<float> fifoData = std::vector<float> ((size_t) fifoSize);

    std::atomic<double> sampleRate { 44100.0 };
    std::atomic<bool> restart { false };

    // Worker thread only
    Analyser live;
    double liveRate = 0.0;
    std::vector<float> chunk;
    juce::uint32 lastSound = 0, lastAnalysis = 0;
    bool heardAnything = false;
    Analyser::Result shown;
    int disagreements = 0;

    juce::CriticalSection lock;     // never taken by the audio thread
    Snapshot current;
    juce::File pendingFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Listener)
};
