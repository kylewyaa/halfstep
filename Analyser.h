#pragma once

#include <array>
#include <cstdint>
#include <vector>

/** Key, tempo and tuning detection. No JUCE in here, so it can be tested alone.

    Feed it mono audio with push(), ask for the current answer with analyse().
    Not thread-safe: use one instance per thread. Never call it on the audio thread.
*/
class Analyser
{
public:
    struct Key
    {
        int  tonic = -1;              // 0 = C ... 11 = B, -1 = not known
        bool minor = false;
        bool operator== (const Key&) const = default;
    };

    struct Result
    {
        Key   key, runnerUp;
        bool  keyIsClose = false;     // key and runnerUp scored about the same
        float bpm = 0.0f;             // 0 = not known
        bool  tuningKnown = false;
        float cents = 0.0f;           // -50..+50 from A = 440 Hz
        float focus = 0.0f;           // how tonal the audio is, 1 = noise
        std::array<float, 12> notes {};   // strength of each pitch class, strongest = 1
        float secondsHeard = 0.0f;    // audio analysed, silence not counted
    };

    Analyser();

    /** memorySeconds: how quickly older audio stops counting. 0 = never forget. */
    void prepare (double inputSampleRate, float memorySeconds);
    void reset();
    void push (const float* mono, int numSamples);
    Result analyse() const;

private:
    static constexpr double rate      = 22050.0;
    static constexpr int    pitchSize = 8192, pitchHop = 2048;
    static constexpr int    onsetSize = 1024, onsetHop = 256;
    static constexpr int    numBands  = 28;
    static constexpr double onsetRate = rate / onsetHop;

    struct FFT
    {
        explicit FFT (int size);
        /** Windows `in` (Hann) and writes size/2 magnitudes. */
        void magnitudes (const float* in, float* out);

        int size;
        std::vector<float> window, re, im, cosT, sinT;
        std::vector<int> bitrev;
    };

    void pushResampled (float x);
    void pitchFrame();
    void onsetFrame();

    void analyseKey (Result&) const;
    void analyseTempo (Result&) const;

    // Resampler (windowed sinc)
    static constexpr int sincHalf = 16, sincSteps = 256;
    std::vector<float> sincTable, inRing;
    double inStep = 1.0, inPos = 0.0;
    int inWrite = 0, inTaps = 0;
    int64_t inCount = 0;

    // Resampled history
    std::vector<float> ring;
    int ringWrite = 0, sincePitch = 0, sinceOnset = 0;
    std::vector<float> scratch;

    FFT pitchFFT { pitchSize }, onsetFFT { onsetSize };
    struct Peak { double hz, amp; };
    std::vector<Peak> peaks;
    std::vector<float> pitchMag, prevPitchMag, prevPrevPitchMag, onsetMag;

    // Energy per cent of the octave, all registers and bass only
    std::vector<double> cents, bassCents;
    std::array<double, 100> tuning {};
    double forget = 1.0;

    std::array<int, numBands + 1> bandEdges {};
    std::array<float, numBands> prevBands {};
    std::vector<float> onsets;
    size_t maxOnsets = 0;

    double activeSeconds = 0.0;
    int pitchFrames = 0;
};
