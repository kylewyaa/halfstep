#include "PluginProcessor.h"
#include "PluginEditor.h"

HalfstepProcessor::HalfstepProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo())
                                       .withOutput ("Output", juce::AudioChannelSet::stereo()))
{
}

void HalfstepProcessor::prepareToPlay (double sampleRate, int) { listener.setSampleRate (sampleRate); }

bool HalfstepProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto in = layout.getMainInputChannelSet();
    return in == layout.getMainOutputChannelSet()
        && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void HalfstepProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // The audio is left exactly as it came in. Bounces run faster than the
    // analysis needs to, so they're skipped.
    if (! isNonRealtime())
        listener.push (buffer, getMainBusNumInputChannels());
}

juce::AudioProcessorEditor* HalfstepProcessor::createEditor() { return new HalfstepEditor (*this); }

void HalfstepProcessor::startOver()
{
    tempoFactor = 1.0f;
    listener.startOver();
}

void HalfstepProcessor::readFile (const juce::File& file)
{
    tempoFactor = 1.0f;
    listener.readFile (file);
}

//==============================================================================
void HalfstepProcessor::getStateInformation (juce::MemoryBlock& data)
{
    const auto s = listener.get();
    juce::ValueTree tree ("Halfstep");
    tree.setProperty ("tempoFactor", tempoFactor.load(), nullptr);
    tree.setProperty ("editorWidth", editorWidth.load(), nullptr);

    const bool finished = s.state == Listener::State::listening || s.state == Listener::State::holding
                       || s.state == Listener::State::fileDone;
    if (finished)
    {
        const auto& r = s.result;
        tree.setProperty ("file", s.fileName, nullptr);
        tree.setProperty ("tonic", r.key.tonic, nullptr);
        tree.setProperty ("minor", r.key.minor, nullptr);
        tree.setProperty ("tonic2", r.runnerUp.tonic, nullptr);
        tree.setProperty ("minor2", r.runnerUp.minor, nullptr);
        tree.setProperty ("close", r.keyIsClose, nullptr);
        tree.setProperty ("bpm", r.bpm, nullptr);
        tree.setProperty ("tuned", r.tuningKnown, nullptr);
        tree.setProperty ("cents", r.cents, nullptr);

        juce::StringArray notes;
        for (float n : r.notes) notes.add (juce::String (n, 3));
        tree.setProperty ("notes", notes.joinIntoString (" "), nullptr);
    }

    if (const auto xml = tree.createXml()) copyXmlToBinary (*xml, data);
}

void HalfstepProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    const auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType ("Halfstep")) return;

    const auto factor = (float) tree.getProperty ("tempoFactor", 1.0f);
    tempoFactor = factor > 1.5f ? 2.0f : factor < 0.75f ? 0.5f : 1.0f;
    editorWidth = juce::jlimit (510, 1360, (int) tree.getProperty ("editorWidth", 680));
    if (! tree.hasProperty ("tonic")) return;

    Listener::Snapshot s;
    auto& r = s.result;
    s.fileName   = tree["file"].toString();
    s.state      = s.fileName.isNotEmpty() ? Listener::State::fileDone : Listener::State::holding;
    r.key        = { juce::jlimit (-1, 11, (int) tree["tonic"]),  (bool) tree["minor"] };
    r.runnerUp   = { juce::jlimit (-1, 11, (int) tree["tonic2"]), (bool) tree["minor2"] };
    r.keyIsClose = tree["close"];
    r.bpm        = juce::jlimit (0.0f, 400.0f, (float) tree["bpm"]);
    r.tuningKnown = tree["tuned"];
    r.cents      = juce::jlimit (-50.0f, 50.0f, (float) tree["cents"]);

    const auto notes = juce::StringArray::fromTokens (tree["notes"].toString(), " ", "");
    for (int i = 0; i < 12; ++i) r.notes[(size_t) i] = juce::jlimit (0.0f, 1.0f, notes[i].getFloatValue());
    listener.restore (s);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HalfstepProcessor(); }
