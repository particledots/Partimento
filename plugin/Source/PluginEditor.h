// The Partimento panel, in the "gold sections" look of Anamnesis 0.3.1 (draft approved 2026-12-05; the Extras 0.2.0). Laid out at
// 960 x 756 units and scaled to the window by the Zoom menu (75 to 200 %).
//
// Drawing is split so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs, flow lines) is a child component drawn once into a stored
//     picture (again only when the window opens or the zoom changes);
//   - 30 times a second only what has changed is redrawn: the chord display, each voice's note and the value texts.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

// A part of the panel that changes while it plays. It holds what it shows, and repaints itself only when that changes.
// Its draw() works in panel coordinates.
class PtLive : public juce::Component
{
public:
    PtLive (int x, int y, int w, int h) { place ({ x, y, w, h }); setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
protected:
    virtual void draw (juce::Graphics&) = 0;
    void write (juce::Graphics&, const juce::String&, float x, float y, juce::Colour, float size, float spacing = 0.0f,
                juce::Justification = juce::Justification::centred, bool medium = false);
    void place (juce::Rectangle<int> onPanel, juce::Point<int> parentAt = {}) { at = onPanel.getPosition(); setBounds (onPanel - parentAt); }
private:
    juce::Point<int> at;       // where it sits on the panel
};

// The current chord (large) and every chord of the scale in a row, the current one lit. The row is a stored picture,
// drawn again only when Key Root or Scale change; the lit chord is a small light on top of it.
class PtChordNow final : public juce::Component
{
public:
    static constexpr int X = 264, Y = 241, W = 456, H = 90;
    PtChordNow();
    struct State
    {
        bool have = false, running = false;
        int degree = 0, chordRoot = 0, chordScale = 0, root = 0, scale = 0;   // the chord's key; the key chosen now
        bool operator== (const State&) const;
    };
    void show (const State&);
    const State& state() const { return s; }
    int litDegree() const;                                          // -1: none
    juce::Component& getBig() { return big; }
    juce::Component& getRow() { return row; }
    juce::Component& getLight() { return light; }
    static juce::String chordName (int scale, int degree, int root);   // "G", "Dm", "Bdim", "Caug"; empty: no such name
    static juce::StringArray chordNotes (int scale, int degree, int root);
    static juce::String numeral (int degree);                        // I to XII
    static juce::String scaleShown (int scale);                      // the scale's name as the chord display writes it
private:
    struct Big final : public PtLive
    {
        explicit Big (PtChordNow& o) : PtLive (X, Y, 120, H), owner (o) { place ({ X, Y, 120, H }, { X, Y }); }
        void draw (juce::Graphics&) override;
        PtChordNow& owner;
    };
    struct Cell : public PtLive                  // writes one chord of the row
    {
        using PtLive::PtLive;
        void chord (juce::Graphics&, int scale, int root, int degree, bool lit);
        static float step (int scale);
        static float centre (int scale, int degree);
    };
    struct Row final : public Cell
    {
        explicit Row (PtChordNow& o) : Cell (RowX, Y, RowW, H), owner (o) { place ({ RowX, Y, RowW, H }, { X, Y }); setBufferedToImage (true); }
        void draw (juce::Graphics&) override;
        PtChordNow& owner;
    };
    struct Light final : public Cell
    {
        explicit Light (PtChordNow& o) : Cell (RowX, Y, 1, H), owner (o) {}
        void draw (juce::Graphics&) override;
        void moveTo (int degree);
        PtChordNow& owner;
    };
    static constexpr int RowX = 388, RowW = 332;
    State s;
    Big big { *this };
    Row row { *this };
    Light light { *this };
};

// One voice's row, right-hand end: the note it is playing, and HELD while frozen.
class PtVoiceNow final : public PtLive
{
public:
    explicit PtVoiceNow (int voice) : PtLive (812, 404 + voice * 54, 130, 32), v (voice) {}
    void show (int pitch, int keeps, bool frozen);
    static juce::String noteName (int pitch);                        // as Logic names notes (C3 = middle C)
    juce::String shownNote() const;
    bool isSounding() const { return pitch >= 0; }
    bool isHeld() const { return frozen && (pitch >= 0 || keeps >= 0); }
protected:
    void draw (juce::Graphics&) override;
private:
    int v, pitch = -1, keeps = -1;
    bool frozen = false;
};

// Everything that follows "MIDI Override Target": the captions, the mark under a voice's name and the flow line.
class PtTakes final : public PtLive
{
public:
    explicit PtTakes (int voice) : PtLive (50, 429 + voice * 54, 104, 12), v (voice) {}
    void show (bool takes, bool enabled);
    bool isShown() const { return takes; }
protected:
    void draw (juce::Graphics&) override;
private:
    int v;
    bool takes = false, enabled = true;
};

class PtTargetCaption final : public PtLive
{
public:
    PtTargetCaption() : PtLive (18, 288, 222, 40) {}
    void show (int target, bool enabled);
protected:
    void draw (juce::Graphics&) override;
private:
    int target = 0;
    bool enabled = true;
};

// The played note's flow line: to the chosen voice's row, or (None) up to Progression.
class PtRoute final : public PtLive
{
public:
    PtRoute() : PtLive (16, 200, 32, 400) {}
    void show (int target);
    int shownTarget() const { return target; }
protected:
    void draw (juce::Graphics&) override;
private:
    int target = -1;
};

// Under Harmonic Rhythm: the one setting that does not do what it says.
class PtRhythmNote final : public PtLive
{
public:
    PtRhythmNote() : PtLive (274, 183, 320, 14) {}
    void show (bool);
    bool isShown() const { return on; }
protected:
    void draw (juce::Graphics&) override;
private:
    bool on = false;
};

// Under Cycle Passes, Phrase Cadence and Loop Chords: what each is doing now.
class PtExtraLine final : public PtLive
{
public:
    explicit PtExtraLine (int which) : PtLive (which == 0 ? 364 : which == 1 ? 520 : 676, 718, which == 0 ? 152 : which == 1 ? 148 : 144, 16), i (which) {}
    void show (const juce::String& text, bool lit);
    const juce::String& shownText() const { return line; }
    bool isLit() const { return lit; }
    static juce::String cycleLine (const PartimentoDisplay::Snapshot&, bool repeat, bool& lit);
    static juce::String phraseLine (const PartimentoDisplay::Snapshot&, int size, bool& lit);
    static juce::String loopLine (const PartimentoDisplay::Snapshot&, int size, bool& lit);
protected:
    void draw (juce::Graphics&) override;
private:
    int i;
    juce::String line;
    bool lit = false;
};

class PartimentoPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = PtStyle::panelW, H = PtStyle::panelH;
    explicit PartimentoPanel (PartimentoAudioProcessor&);
    ~PartimentoPanel() override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program.
    juce::Component& getBackdrop() { return backdrop; }
    void setStored (bool on) { backdrop.setBufferedToImage (on); chordNow.getRow().setBufferedToImage (on); }
    PtChordNow& getChordNow() { return chordNow; }
    PtVoiceNow& getVoiceNow (int v) { return *voiceNow[(size_t) v]; }
    PtTakes& getTakes (int v) { return *takes[(size_t) v]; }
    PtRoute& getRoute() { return route; }
    PtRhythmNote& getRhythmNote() { return rhythmNote; }
    PtExtraLine& getExtraLine (int i) { return *extraLines[(size_t) i]; }
    PtSeedBox& getSeedBox() { return seed; }
    PtRoundButton& getNewProgression() { return *progression; }
    PtButton& getNewSeed() { return newSeed; }
    juce::Component* control (const juce::String& paramId);          // the control bound to a parameter (or nullptr)
    std::vector<juce::Component*> controls();                        // everything that takes the mouse
    std::vector<juce::ComboBox*> menus();
    juce::Array<juce::Rectangle<int>> liveAreas() const;             // big chord, lit chord, voice notes, values, extra lines
    static constexpr int kFirstValueArea = 6;                        // while a chord is lit
    bool isIdle (const juce::String& paramId) const;                 // a control that does nothing at the moment (dimmed)
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (PartimentoPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g, *this); }
        PartimentoPanel& owner;
    };
    struct Knob { std::unique_ptr<PtKnob> knob; std::unique_ptr<PtValue> value; juce::String id; };

    PartimentoAudioProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    PtLookAndFeel lnf;
    Backdrop backdrop { *this };
    PtRoute route;
    PtChordNow chordNow;
    PtTargetCaption caption;
    PtRhythmNote rhythmNote;
    std::array<std::unique_ptr<PtExtraLine>, 3> extraLines;
    std::array<std::unique_ptr<PtVoiceNow>, pt::kVoices> voiceNow;
    std::array<std::unique_ptr<PtTakes>, pt::kVoices> takes;
    std::array<std::unique_ptr<PtLamp>, pt::kVoices> enabled, freeze;
    std::unique_ptr<PtRoundButton> progression;
    PtSeedBox seed;
    PtButton newSeed { "NEW SEED" };
    std::unique_ptr<PtPill> onPlay, target, outputMode, cyclePasses;
    juce::ComboBox zoomMenu, rootMenu, scaleMenu, rhythmMenu, rateMenu, phraseMenu, loopMenu;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> menuAttachments;
    std::vector<Knob> knobs;
    PartimentoDisplay::Snapshot snap;

    void timerCallback() override;
    void paintBackdrop (juce::Graphics&, const juce::Component&);
    void menu (juce::ComboBox&, const char* id, juce::Rectangle<int>);
    void knob (const juce::String& id, float cx, float cy, int ring, juce::Rectangle<int> valueBox, juce::Justification);
    std::unique_ptr<PtPill> pill (const char* id, juce::StringArray labels, std::vector<int> widths, int x, int y);
    int value (const juce::String& id) const;
};

class PartimentoAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PartimentoAudioProcessorEditor (PartimentoAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    PartimentoPanel& getPanel() { return panel; }
    void applyZoom (int index);
private:
    PartimentoAudioProcessor& proc;
    PartimentoPanel panel;
};
