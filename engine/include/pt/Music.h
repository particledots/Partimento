// The script's tables: scales, rates, harmonic rhythms and voice ranges, and the names the panel shows.
// Plain C++, no plugin code.

#pragma once

namespace pt
{
    inline constexpr int kVoices = 4;                      // 0 soprano, 1 alto, 2 tenor, 3 bass
    inline constexpr int kNumScales = 28, kNumRates = 8, kNumRhythms = 6;

    struct Scale { int size; int step[12]; };

    inline constexpr Scale kScales[kNumScales] = {
        { 7, { 0, 2, 4, 5, 7, 9, 11 } },  { 7, { 0, 2, 3, 5, 7, 9, 10 } },  { 7, { 0, 1, 3, 5, 7, 8, 10 } },
        { 7, { 0, 2, 4, 6, 7, 9, 11 } },  { 7, { 0, 2, 4, 5, 7, 9, 10 } },  { 7, { 0, 2, 3, 5, 7, 8, 10 } },
        { 7, { 0, 1, 3, 5, 6, 8, 10 } },  { 7, { 0, 2, 3, 5, 7, 8, 11 } },  { 7, { 0, 2, 3, 5, 7, 9, 11 } },
        { 7, { 0, 2, 4, 5, 7, 8, 11 } },  { 7, { 0, 2, 3, 6, 7, 8, 11 } },  { 7, { 0, 1, 4, 5, 7, 8, 10 } },
        { 7, { 0, 1, 4, 5, 7, 8, 11 } },  { 7, { 0, 1, 3, 5, 7, 8, 11 } },  { 7, { 0, 1, 3, 5, 7, 9, 11 } },
        { 7, { 0, 1, 4, 6, 8, 10, 11 } },
        { 5, { 0, 2, 4, 7, 9 } },         { 5, { 0, 3, 5, 7, 10 } },        { 6, { 0, 3, 5, 6, 7, 10 } },
        { 5, { 0, 2, 3, 7, 8 } },         { 5, { 0, 1, 5, 7, 10 } },        { 5, { 0, 2, 3, 7, 9 } },
        { 5, { 0, 1, 5, 6, 10 } },        { 6, { 0, 2, 4, 6, 8, 10 } },     { 8, { 0, 2, 3, 5, 6, 8, 9, 11 } },
        { 8, { 0, 1, 3, 4, 6, 7, 9, 10 } }, { 6, { 0, 2, 4, 6, 9, 10 } },
        { 12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } } };

    inline constexpr const char* kScaleNames[kNumScales] = {
        "Major (Ionian)", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Aeolian (Natural Minor)", "Locrian",
        "Harmonic Minor", "Melodic Minor", "Harmonic Major", "Hungarian Minor", "Phrygian Dominant",
        "Double Harmonic (Byzantine)", "Neapolitan Minor", "Neapolitan Major", "Enigmatic",
        "Major Pentatonic", "Minor Pentatonic", "Blues", "Hirajoshi", "In Sen", "Kumoi", "Iwato",
        "Whole Tone", "Octatonic (Whole-Half)", "Octatonic (Half-Whole)", "Prometheus", "Chromatic" };

    inline constexpr const char* kRootNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    inline constexpr const char* kRateNames[kNumRates] = { "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64" };
    inline constexpr double kRateBeats[kNumRates] = { 2.0, 1.0, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125, 0.0625 };
    inline constexpr int kRateTicks[kNumRates] = { 96, 48, 24, 16, 12, 8, 6, 3 };       // in 48ths of a beat

    inline constexpr const char* kRhythmNames[kNumRhythms] = { "1 beat", "2 beats", "4 beats", "8 beats", "16 beats", "32 beats" };
    inline constexpr int kRhythmBeats[kNumRhythms] = { 1, 2, 4, 8, 16, 32 };

    inline constexpr const char* kVoiceNames[kVoices] = { "Soprano", "Alto", "Tenor", "Bass" };
    inline constexpr int kVoiceCentre[kVoices] = { 72, 65, 57, 48 };

    // A triad on a scale step, as the script builds it: the step, two steps up and four steps up.
    struct Triad { int root, third, fifth; };                 // pitch classes
    Triad triadOn (int scale, int degree, int keyRoot);

    // The scale step nearest a fifth above the key note (the lower of two equally near: the tritone step).
    int dominantDegree (int scale);

    // A pitch moved by whole octaves, brought back by octaves into 0..127 if need be.
    int shifted (int pitch, int octaves);

    inline constexpr bool isTripletRate (int rate) { return rate == 3 || rate == 5; }
    inline constexpr int kPhraseChords[4] = { 0, 4, 8, 16 };           // Phrase Cadence: Off, every 4, 8, 16 chords
    inline constexpr int kLoopChords[5] = { 0, 2, 4, 8, 16 };          // Loop Chords: Off, 2, 4, 8, 16
    inline constexpr int kMaxLoop = 16;

    enum class Quality { Major, Minor, Diminished, Augmented, Other };
    Quality qualityOf (const Triad&);
}
