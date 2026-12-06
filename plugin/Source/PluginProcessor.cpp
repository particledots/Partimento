#include "PluginProcessor.h"
#include "PluginEditor.h"

PartimentoDisplay::PartimentoDisplay()
{
    for (int v = 0; v < pt::kVoices; ++v) { pitch[v] = -1; keeps[v] = -1; }
}

void PartimentoDisplay::write (const pt::Status& s)
{
    seq.fetch_add (1, std::memory_order_acq_rel);
    running = s.running ? 1 : 0; haveChord = s.haveChord ? 1 : 0; degree = s.degree; root = s.root; scale = s.scale;
    for (int v = 0; v < pt::kVoices; ++v) { pitch[v] = s.pitch[v]; keeps[v] = s.keeps[v]; }
    cycleOn = s.cycleOn ? 1 : 0; passKept = s.passKept ? 1 : 0; phraseSize = s.phraseSize; phrasePlace = s.phrasePlace;
    cadence = s.cadence; loopSize = s.loopSize; loopHave = s.loopHave; loopPlace = s.loopPlace;
    seq.fetch_add (1, std::memory_order_acq_rel);
}

bool PartimentoDisplay::read (Snapshot& s) const
{
    const uint32_t a = seq.load (std::memory_order_acquire);
    if (a & 1u) return false;
    s.running = running.load(); s.haveChord = haveChord.load(); s.degree = degree.load(); s.root = root.load(); s.scale = scale.load();
    for (int v = 0; v < pt::kVoices; ++v) { s.pitch[v] = pitch[v].load(); s.keeps[v] = keeps[v].load(); }
    s.cycleOn = cycleOn.load(); s.passKept = passKept.load(); s.phraseSize = phraseSize.load(); s.phrasePlace = phrasePlace.load();
    s.cadence = cadence.load(); s.loopSize = loopSize.load(); s.loopHave = loopHave.load(); s.loopPlace = loopPlace.load();
    return seq.load (std::memory_order_acquire) == a;
}

bool PartimentoDisplay::Snapshot::operator== (const Snapshot& o) const
{
    return running == o.running && haveChord == o.haveChord && degree == o.degree && root == o.root && scale == o.scale
           && std::equal (std::begin (pitch), std::end (pitch), std::begin (o.pitch))
           && std::equal (std::begin (keeps), std::end (keeps), std::begin (o.keeps))
           && cycleOn == o.cycleOn && passKept == o.passKept && phraseSize == o.phraseSize && phrasePlace == o.phrasePlace
           && cadence == o.cadence && loopSize == o.loopSize && loopHave == o.loopHave && loopPlace == o.loopPlace;
}

PartimentoAudioProcessor::PartimentoAudioProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "Partimento", PtParams::createLayout()),
      reader (apvts)
{
    newSeed();                              // each new copy of the plugin gets its own music; a saved project brings its Seed back
    apvts.addParameterListener (PtParams::newProgression, this);
    out.ensureSize (8192);
}

PartimentoAudioProcessor::~PartimentoAudioProcessor()
{
    apvts.removeParameterListener (PtParams::newProgression, this);
}

void PartimentoAudioProcessor::newSeed()
{
    if (auto* p = apvts.getParameter (PtParams::seed))
    {
        const int now = juce::roundToInt (p->convertFrom0to1 (p->getValue()));
        int next = now;
        while (next == now) next = 1 + juce::Random::getSystemRandom().nextInt (PtParams::kMaxSeed);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) next));
        p->endChangeGesture();
    }
}

// New Progression acts each time it switches on (a click on the panel, Logic's controls or automation).
void PartimentoAudioProcessor::parameterChanged (const juce::String&, float value)
{
    const bool down = value > 0.5f;
    if (down && ! progressionDown.exchange (down) && ! loading) ++pendingProgressions;
    progressionDown = down;
}

bool PartimentoAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so
// the next block starts by switching off every note the plugin has sent.
void PartimentoAudioProcessor::prepareToPlay (double, int) { engine.reset(); out.ensureSize (8192); }
void PartimentoAudioProcessor::releaseResources()          { engine.reset(); }
void PartimentoAudioProcessor::reset()                     { engine.reset(); }

void PartimentoAudioProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void PartimentoAudioProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void PartimentoAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void PartimentoAudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

pt::Block PartimentoAudioProcessor::transport (int numSamples)
{
    pt::Block b;
    b.numSamples = numSamples;
    b.sampleRate = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            b.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) b.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { b.ppq = *ppq; b.havePosition = true; }
            if (auto loop = pos->getLoopPoints())
            {
                b.looping = pos->getIsLooping();
                b.loopStart = loop->ppqStart;
                b.loopEnd = loop->ppqEnd;
            }
        }
    return b;
}

namespace
{
    struct BufferSink final : pt::Sink
    {
        juce::MidiBuffer& buffer;
        explicit BufferSink (juce::MidiBuffer& b) : buffer (b) {}
        void note (int offset, double, bool on, int channel, int pitch, int velocity) override
        {
            buffer.addEvent (on ? juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) velocity)
                                : juce::MidiMessage::noteOff (channel, pitch), offset);
        }
    };
}

// The whole MIDI path.
//   Notes played in       -> used by the quartet (a new progression, or the voice the Override Target names); neither
//                            the note nor its release is passed on
//   All Notes Off / All Sound Off -> every note the plugin sent is switched off; the message passes on
//   Everything else (controllers, sustain pedal, pitch bend, pressure, program changes, ...) passes on unchanged, in
//   order, on its own channel
//   Bypassed              -> every note the plugin sent is switched off; everything passes through
void PartimentoAudioProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    out.clear();
    const int last = juce::jmax (0, numSamples - 1);
    BufferSink sink (out);
    const pt::Block block = transport (numSamples);

    {
        const juce::SpinLock::ScopedTryLockType lock (heldLock);
        if (lock.isLocked() && heldLoaded)
        {
            engine.restoreHeld (held);
            engine.restoreLoop (keptLoop);
            heldLoaded = false;
        }
    }
    const pt::Params params = reader.read();     // after the above: a project being loaded has set its controls first

    pt::Command commands[pt::kMaxCommands];
    int count = 0;
    bool full = false;
    auto add = [&] (pt::Command::Type type, int at, int channel = 0, int key = 0, int velocity = 0)
    {
        if (count < pt::kMaxCommands) commands[count++] = { type, at, channel, key, velocity };
        else full = true;
    };
    for (int i = juce::jmin (16, pendingProgressions.exchange (0)); i > 0; --i) add (pt::Command::Type::NewProgression, 0);

    if (bypassed) engine.bypass (block, sink);       // first: nothing of the quartet's may follow a key pressed in this block

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = juce::jlimit (0, last, meta.samplePosition);
        if (m.isNoteOnOrOff())
        {
            const int ch = m.getChannel() - 1, key = m.getNoteNumber();
            const bool down = m.isNoteOn();           // velocity 1..127 (JUCE counts velocity 0 as a note-off)
            auto& used = swallowed[ch][key];
            if (bypassed)
            {
                used = 0;
                out.addEvent (m, at);
            }
            else if (down)
            {
                if (used < 255) ++used;
                add (pt::Command::Type::KeyDown, at, ch, key, m.getVelocity());
            }
            else if (used > 0)
            {
                --used;
                add (pt::Command::Type::KeyUp, at, ch, key);
            }
            else
                out.addEvent (m, at);          // a release whose press the plugin never saw: harmless to pass on
        }
        else
        {
            if (! bypassed && (m.isAllNotesOff() || m.isAllSoundOff())) add (pt::Command::Type::AllOff, at);
            out.addEvent (m, at);
        }
    }

    if (! bypassed)
    {
        engine.process (params, block, commands, count, sink);
        if (full) engine.reset();              // more keys than a block can hold: start the next block clean
    }

    {
        const juce::SpinLock::ScopedTryLockType lock (heldLock);
        if (lock.isLocked() && ! heldLoaded)
        {
            engine.heldNotes (held);
            keptLoop = engine.loopMemory();
        }
    }

    midi.swapWith (out);
    display.write (engine.status());
}

int PartimentoAudioProcessor::getZoom() const
{
    return juce::jlimit (0, kZoomCount - 1, (int) apvts.state.getProperty ("zoom", 1));
}
void PartimentoAudioProcessor::setZoom (int i) { apvts.state.setProperty ("zoom", juce::jlimit (0, kZoomCount - 1, i), nullptr); }

void PartimentoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        int notes[pt::kVoices];
        pt::LoopMemory loop;
        {
            const juce::SpinLock::ScopedLockType lock (heldLock);
            std::copy (std::begin (held), std::end (held), std::begin (notes));
            loop = keptLoop;
        }
        juce::StringArray list;
        bool any = false;
        for (int v = 0; v < pt::kVoices; ++v)
        {
            const bool frozen = apvts.getRawParameterValue (PtParams::voice[v].freeze)->load() > 0.5f;
            list.add (juce::String (frozen ? notes[v] : -1));
            any = any || (frozen && notes[v] >= 0);
        }
        if (any) xml->setAttribute ("heldNotes", list.joinIntoString (","));
        if (loop.count > 0 && apvts.getRawParameterValue (PtParams::loopChords)->load() > 0.5f)
        {
            // "keptLoop": a chord place at which it is at its first chord, then its chords as scale steps
            juce::StringArray chords { juce::String ((juce::int64) loop.anchor) };
            for (int i = 0; i < loop.count; ++i) chords.add (juce::String (loop.degree[i]));
            xml->setAttribute ("keptLoop", chords.joinIntoString (","));
        }
        copyXmlToBinary (*xml, destData);
    }
}

void PartimentoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            loading = true;                // opening a project never presses a button
            const auto list = juce::StringArray::fromTokens (xml->getStringAttribute ("heldNotes"), ",", "");
            int notes[pt::kVoices];
            for (int v = 0; v < pt::kVoices; ++v)
                notes[v] = v < list.size() && list[v].trim().isNotEmpty() ? juce::jlimit (-1, 127, list[v].getIntValue()) : -1;
            const auto chords = juce::StringArray::fromTokens (xml->getStringAttribute ("keptLoop"), ",", "");
            pt::LoopMemory loop;
            loop.count = juce::jlimit (0, pt::kMaxLoop, chords.size() - 1);
            if (loop.count > 0) loop.anchor = chords[0].getLargeIntValue();
            for (int i = 0; i < loop.count; ++i) loop.degree[i] = juce::jlimit (0, 11, chords[i + 1].getIntValue());
            xml->removeAttribute ("heldNotes");
            xml->removeAttribute ("keptLoop");
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            if (auto* p = apvts.getParameter (PtParams::newProgression)) p->setValueNotifyingHost (0.0f);
            progressionDown = false;
            pendingProgressions = 0;
            {
                const juce::SpinLock::ScopedLockType lock (heldLock);
                std::copy (std::begin (notes), std::end (notes), std::begin (held));
                keptLoop = loop;
                heldLoaded = true;
            }
            loading = false;
        }
}

juce::AudioProcessorEditor* PartimentoAudioProcessor::createEditor() { return new PartimentoAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PartimentoAudioProcessor(); }
