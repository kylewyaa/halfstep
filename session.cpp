// Uses the plugin the way a host would: plays audio through it in blocks, checks
// the audio comes out untouched, drops files on it, saves and reloads, takes pictures.
//   session_test <output folder> <audio file>...
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

#include <iostream>

static void picture (HalfstepProcessor& p, const juce::File& to, float scale = 2.0f)
{
    const std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    to.deleteFile();
    juce::FileOutputStream out (to);
    juce::PNGImageFormat().writeImageToStream (image, out);
}

static void print (const char* what, const HalfstepProcessor& p)
{
    const auto s = p.listener.get();
    std::cout << what << ": state " << (int) s.state << ", " << look::fullName (s.result.key) << (s.result.keyIsClose ? " (close)" : "")
              << ", " << s.result.bpm << " BPM, " << s.result.cents << " cents, heard " << s.result.secondsHeard << " s\n";
}

static int failures = 0;
static void check (bool ok, const char* what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n"; if (! ok) ++failures; }

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argv[1]);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    HalfstepProcessor p;
    picture (p, out.getChildFile ("idle.png"));

    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (argv[2])));
    const int block = 480;
    p.setRateAndBufferSizeDetails (reader->sampleRate, block);
    p.prepareToPlay (reader->sampleRate, block);

    // Live, at 8x speed. The plugin only cares about the samples, not the clock.
    juce::AudioBuffer<float> audio (2, block), original (2, block);
    juce::MidiBuffer midi;
    bool untouched = true;
    auto play = [&] (double seconds, float gain)
    {
        const int blocks = (int) (seconds * reader->sampleRate / block);
        for (int i = 0; i < blocks; ++i)
        {
            reader->read (&audio, 0, block, (juce::int64) i * block, true, true);
            audio.applyGain (gain);
            original.makeCopyOf (audio);
            p.processBlock (audio, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < block; ++s)
                    untouched = untouched && juce::exactlyEqual (audio.getSample (ch, s), original.getSample (ch, s));
            if (i % 8 == 7) juce::Thread::sleep (10);
        }
        juce::Thread::sleep (700);
    };

    play (2.5, 1.0f);
    picture (p, out.getChildFile ("early.png"));
    play (24.0, 1.0f);
    print ("live", p);
    picture (p, out.getChildFile ("live.png"));
    check (untouched, "audio passes through unchanged");
    const auto heard = p.listener.get().result;
    check (heard.key.tonic >= 0 && heard.bpm > 0, "live audio gives a key and a tempo");

    juce::Thread::sleep (2300);
    check (p.listener.get().state == Listener::State::holding, "keeps the result when playback stops");

    juce::MemoryBlock state;
    p.getStateInformation (state);
    {
        HalfstepProcessor reloaded;
        reloaded.setStateInformation (state.getData(), (int) state.getSize());
        const auto r = reloaded.listener.get().result;
        check (r.key == heard.key && std::abs (r.bpm - heard.bpm) < 0.01f, "result survives save and reload");
        reloaded.setStateInformation ("junk", 4);
    }

    p.startOver();
    juce::Thread::sleep (150);
    check (p.listener.get().state == Listener::State::idle, "start over clears it");

    for (int i = 3; i < argc; ++i)
    {
        const juce::File f (argv[i]);
        if (i == 3) p.startOver();          // straight before a drop: must not cancel it
        p.readFile (f);
        const auto began = juce::Time::getMillisecondCounter();
        while (p.listener.get().state == Listener::State::readingFile && juce::Time::getMillisecondCounter() - began < 20000)
            juce::Thread::sleep (10);
        std::cout << juce::Time::getMillisecondCounter() - began << " ms  ";
        print (argv[i], p);
        picture (p, out.getChildFile ("file" + juce::String (i - 2) + ".png"));
    }

    // Screens that are hard to reach with real audio
    for (int k = 0; k < 24; ++k)
    {
        Listener::Snapshot s;
        s.state = Listener::State::holding;
        s.result.key = { k % 12, k >= 12 };
        s.result.runnerUp = { (k + 3) % 12, k < 12 };
        s.result.keyIsClose = true;
        s.result.secondsHeard = 20.0f;
        s.result.bpm = k % 2 ? 0.0f : 174.5f;
        s.result.tuningKnown = true;
        s.result.cents = (float) (k * 4 - 46);
        s.result.notes.fill (0.6f);
        HalfstepProcessor q;
        q.tempoFactor = 0.5f;
        q.listener.restore (s);
        picture (q, out.getChildFile ("key" + juce::String (k).paddedLeft ('0', 2) + ".png"), 1.0f);
    }

    p.readFile (juce::File (argv[2]));      // close while a file is being read
    juce::Thread::sleep (5);
    return failures;
}
