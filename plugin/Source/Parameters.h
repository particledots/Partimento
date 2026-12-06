// Every control of Partimento, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. The first 31 are the script's, in its order and with its names. Seed and
// On Play are the plugin's own. The last eight are reserved for milestone 2: they do nothing yet, and their defaults mean
// "as the script". If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "pt/Engine.h"

namespace PtParams
{
    // the script's controls
    inline constexpr const char* newProgression = "newProgression";
    inline constexpr const char* keyRoot        = "keyRoot";
    inline constexpr const char* scale          = "scale";
    inline constexpr const char* harmonicRhythm = "harmonicRhythm";
    inline constexpr const char* cadence        = "cadenceStrength";
    inline constexpr const char* rate           = "figurationRate";
    inline constexpr const char* activity       = "voiceActivity";
    inline constexpr const char* ornament       = "ornamentation";
    inline constexpr const char* spread         = "registerSpread";
    inline constexpr const char* outputMode     = "outputMode";
    inline constexpr const char* target         = "overrideTarget";

    // per voice: 0 soprano, 1 alto, 2 tenor, 3 bass
    struct VoiceIds { const char* enabled; const char* freeze; const char* velocity; const char* variance; const char* gate; };
    inline constexpr VoiceIds voice[pt::kVoices] = {
        { "sopranoEnabled", "sopranoFreeze", "sopranoVelocity", "sopranoVariance", "sopranoGate" },
        { "altoEnabled",    "altoFreeze",    "altoVelocity",    "altoVariance",    "altoGate" },
        { "tenorEnabled",   "tenorFreeze",   "tenorVelocity",   "tenorVariance",   "tenorGate" },
        { "bassEnabled",    "bassFreeze",    "bassVelocity",    "bassVariance",    "bassGate" } };

    // the plugin's own
    inline constexpr const char* seed           = "seed";
    inline constexpr const char* onPlay         = "onPlay";             // From Seed / Carry On

    // reserved for milestone 2
    inline constexpr const char* cyclePasses    = "cyclePasses";
    inline constexpr const char* phraseCadence  = "phraseCadence";
    inline constexpr const char* loopChords     = "loopChords";
    inline constexpr const char* swing          = "swing";
    inline constexpr const char* octave[pt::kVoices] = { "sopranoOctave", "altoOctave", "tenorOctave", "bassOctave" };

    inline constexpr int kNumControls = 41;
    inline constexpr int kMaxSeed = 9999;

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::StringArray allIds();                       // in the order Logic sees them

    // The current values, for the engine.
    class Reader
    {
    public:
        explicit Reader (juce::AudioProcessorValueTreeState&);
        pt::Params read() const;
    private:
        std::atomic<float>* v[kNumControls] {};
    };
}
