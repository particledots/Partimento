// The Partimento plugin: an AU MIDI effect (type aumi) for Logic's MIDI FX slot. No audio.
// The wrapper hands the engine the transport, the control values and the incoming notes; the engine hands notes back.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "pt/Engine.h"
#include <atomic>

// What the panel shows (written by the audio thread, read by the panel).
struct PartimentoDisplay
{
    std::atomic<uint32_t> seq { 0 };   // odd while being written
    std::atomic<int> running { 0 }, haveChord { 0 }, degree { 0 }, root { 0 }, scale { 0 };
    std::atomic<int> pitch[pt::kVoices] {}, keeps[pt::kVoices] {};
    std::atomic<int> cycleOn { 0 }, passKept { 0 }, phraseSize { 0 }, phrasePlace { 0 }, cadence { 0 }, loopSize { 0 },
                     loopHave { 0 }, loopPlace { 0 };

    struct Snapshot
    {
        int running = 0, haveChord = 0, degree = 0, root = 0, scale = 0;
        int pitch[pt::kVoices] = { -1, -1, -1, -1 }, keeps[pt::kVoices] = { -1, -1, -1, -1 };
        int cycleOn = 0, passKept = 0, phraseSize = 0, phrasePlace = 0, cadence = 0, loopSize = 0, loopHave = 0, loopPlace = 0;
        bool operator== (const Snapshot&) const;
    };
    PartimentoDisplay();
    void write (const pt::Status&);
    bool read (Snapshot&) const;       // false if it was being written (try again next frame)
};

class PartimentoAudioProcessor final : public juce::AudioProcessor,
                                       private juce::AudioProcessorValueTreeState::Listener
{
public:
    PartimentoAudioProcessor();
    ~PartimentoAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Partimento"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    const PartimentoDisplay& getDisplay() const { return display; }
    int  soundingCount() const { return engine.soundingCount(); }     // for the check program

    // The window size, saved with the project (not a control).
    static constexpr int kZoomCount = 6;
    static constexpr int kZoomPercent[kZoomCount] = { 75, 100, 125, 150, 175, 200 };
    int  getZoom() const;
    void setZoom (int index);

    void newSeed();                    // the panel's NEW SEED button: another random Seed

private:
    juce::AudioProcessorValueTreeState apvts;
    PtParams::Reader reader;
    pt::Engine engine;                 // used by the audio thread only
    juce::MidiBuffer out;
    std::atomic<int> pendingProgressions { 0 };
    std::atomic<bool> progressionDown { false }, loading { false };
    uint8_t swallowed[16][128] {};     // keys whose note-on the plugin used: so many releases are kept too

    // The notes the voices would hold if frozen, and the Loop Chords loop: copied here by the audio thread, saved with
    // the project (the notes for the voices that are frozen, the loop while Loop Chords is on).
    juce::SpinLock heldLock;
    int held[pt::kVoices] = { -1, -1, -1, -1 };
    pt::LoopMemory keptLoop;
    bool heldLoaded = false;           // a project brought them: to be given to the engine
    PartimentoDisplay display;

    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    pt::Block transport (int numSamples);
    void parameterChanged (const juce::String& id, float value) override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PartimentoAudioProcessor)
};
