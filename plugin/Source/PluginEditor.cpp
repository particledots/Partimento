#include "PluginEditor.h"

using namespace PtStyle;

namespace
{
    constexpr float rowY (int v) { return 420.0f + (float) v * 54.0f; }
    const juce::String& middleDot() { static const juce::String d = juce::String::fromUTF8 ("  \xc2\xb7  "); return d; }

    // Knob arcs: where they sit, and their ring radius
    struct Arc { float x, y, r; };
    const Arc kTopArcs[] = { { 628, 115, 25 }, { 692, 115, 25 }, { 843, 156, 29 }, { 843, 259, 29 } };
    const float kVoiceKnobX[4] = { 322, 447, 572, 708 };          // velocity, variance, gate, octave
    constexpr float kSwingX = 880.0f, kSwingY = 695.0f;

    struct Frame { float x, y, w, h; const char* title; };
    const Frame kFrames[] = {
        { 14, 60, 230, 146, "PROGRESSION" },  { 260, 60, 464, 146, "KEY & HARMONY" }, { 740, 60, 206, 278, "FIGURATION" },
        { 14, 222, 230, 116, "PLAYED NOTES" }, { 260, 222, 464, 116, "CHORD NOW" },
        { 14, 360, 932, 266, "THE FOUR VOICES" },
        { 14, 648, 318, 94, "OUTPUT" },       { 348, 648, 598, 94, "EXTRAS" } };

    juce::RangedAudioParameter& param (juce::AudioProcessorValueTreeState& a, const juce::String& id)
    {
        auto* p = a.getParameter (id);
        jassert (p != nullptr);
        return *p;
    }

    void flowNode (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }
}

// ================================================================================================ live parts

void PtLive::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -at.x, (float) -at.y));     // panel coordinates
    draw (g);
}

void PtLive::write (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour c, float size, float spacing,
                    juce::Justification j, bool medium)
{
    const size_t before = TextLog::open() != nullptr ? TextLog::open()->size() : 0;
    say (g, *this, s, x, y, c, size, spacing, j, medium);
    if (auto* log = TextLog::open())
        if (log->size() > before) log->back().box.translate ((float) -at.x, (float) -at.y);
}

// ------------------------------------------------------------------------------------------------ chord now

bool PtChordNow::State::operator== (const State& o) const
{
    return have == o.have && running == o.running && degree == o.degree && chordRoot == o.chordRoot && chordScale == o.chordScale
           && root == o.root && scale == o.scale;
}

PtChordNow::PtChordNow()
{
    setBounds (X, Y, W, H);
    setInterceptsMouseClicks (false, false);
    addAndMakeVisible (big);
    addAndMakeVisible (row);
    addChildComponent (light);
}

void PtChordNow::show (const State& n)
{
    if (n == s) return;
    const bool newRow = n.root != s.root || n.scale != s.scale;
    const bool newBig = newRow || n.have != s.have || n.running != s.running || n.degree != s.degree || n.chordRoot != s.chordRoot
                        || n.chordScale != s.chordScale;
    s = n;
    if (newBig) big.repaint();
    if (newRow) row.repaint();
    light.moveTo (litDegree());
}

int PtChordNow::litDegree() const { return s.have && s.chordRoot == s.root && s.chordScale == s.scale ? s.degree : -1; }

juce::String PtChordNow::chordName (int scale, int degree, int root)
{
    const auto t = pt::triadOn (scale, degree, root);
    const juce::String r (pt::kRootNames[t.root]);
    switch (pt::qualityOf (t))
    {
        case pt::Quality::Major:      return r;
        case pt::Quality::Minor:      return r + "m";
        case pt::Quality::Diminished: return r + "dim";
        case pt::Quality::Augmented:  return r + "aug";
        case pt::Quality::Other:      break;
    }
    return {};
}

juce::StringArray PtChordNow::chordNotes (int scale, int degree, int root)
{
    const auto t = pt::triadOn (scale, degree, root);
    return { pt::kRootNames[t.root], pt::kRootNames[t.third], pt::kRootNames[t.fifth] };
}

juce::String PtChordNow::numeral (int degree)
{
    static const char* r[12] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII" };
    return r[juce::jlimit (0, 11, degree)];
}

juce::String PtChordNow::scaleShown (int scale)
{
    const juce::String full = juce::String (pt::kScaleNames[scale]).toUpperCase();
    if (full == "OCTATONIC (WHOLE-HALF)") return "OCTATONIC W-H";
    if (full == "OCTATONIC (HALF-WHOLE)") return "OCTATONIC H-W";
    const int i = full.indexOfChar ('(');
    return i > 0 ? full.substring (0, i).trim() : full;
}

void PtChordNow::Big::draw (juce::Graphics& g)
{
    const State& s = owner.s;
    constexpr float cx = 323.0f, room = 114.0f;
    const int chordScale = s.have ? s.chordScale : s.scale, chordRoot = s.have ? s.chordRoot : s.root;
    const juce::String key = juce::String ("IN ") + pt::kRootNames[chordRoot], scaleName = scaleShown (chordScale);
    const juce::String oneLine = key + " " + scaleName;
    const bool two = widthOfSaid (oneLine, 9.5f, 1.0f) > room;
    const float up = two ? -4.0f : 0.0f;
    if (s.have)
    {
        const auto name = chordName (s.chordScale, s.degree, s.chordRoot);
        const auto notes = chordNotes (s.chordScale, s.degree, s.chordRoot).joinIntoString (" ");
        const auto colour = s.running ? text() : muted();
        if (name.isNotEmpty())
        {
            write (g, name, cx, 280.0f + up, colour, 36.0f, 1.0f, juce::Justification::centred, true);
            write (g, numeral (s.degree) + middleDot() + notes, cx, 304.0f + up, muted(), 11.0f, 0.8f);
        }
        else
        {
            write (g, notes, cx, 276.0f + up, colour, 21.0f, 0.5f, juce::Justification::centred, true);
            write (g, numeral (s.degree), cx, 304.0f + up, muted(), 11.0f, 0.8f);
        }
    }
    else
    {
        write (g, "--", cx, 278.0f + up, muted(), 30.0f, 1.0f, juce::Justification::centred, true);
        write (g, "PRESS PLAY", cx, 304.0f + up, muted(), 10.0f, 1.2f);
    }
    if (two)
    {
        write (g, key, cx, 316.0f, muted(), 9.0f, 0.8f);
        write (g, scaleName, cx, 327.0f, muted(), 9.0f, 0.3f);
    }
    else
        write (g, oneLine, cx, 322.0f, muted(), 9.5f, 1.0f);
}

float PtChordNow::Cell::step (int scale) { return juce::jmin (45.5f, 312.0f / (float) pt::kScales[scale].size); }
float PtChordNow::Cell::centre (int scale, int degree)
{
    return 552.5f + step (scale) * ((float) degree - (float) (pt::kScales[scale].size - 1) * 0.5f);
}

void PtChordNow::Cell::chord (juce::Graphics& g, int scale, int root, int degree, bool lit)
{
    const float x = centre (scale, degree), room = step (scale);
    const bool tight = pt::kScales[scale].size > 8;
    const auto colour = lit ? text() : muted();
    write (g, numeral (degree), x, 257.0f, colour, tight ? 9.0f : 11.0f, tight ? 0.0f : 1.2f);
    drawLamp (g, x, 278.0f, lit, tight ? 4.0f : 5.0f);
    const auto name = chordName (scale, degree, root);
    if (name.isEmpty())
    {
        const auto notes = chordNotes (scale, degree, root);
        for (int k = 0; k < 3; ++k) write (g, notes[k], x, 300.0f + (float) k * 11.0f, colour, 9.5f);
    }
    else if (widthOfSaid (name, 11.0f, 0.4f) <= room - 4.0f)
        write (g, name, x, 309.0f, colour, 11.0f, 0.4f);
    else if (widthOfSaid (name, 9.5f) <= room - 3.0f)
        write (g, name, x, 309.0f, colour, 9.5f);
    else
    {
        const int cut = name.length() > 1 && name[1] == '#' ? 2 : 1;
        write (g, name.substring (0, cut), x, 305.0f, colour, 10.0f);
        write (g, name.substring (cut), x, 317.0f, colour, 9.0f);
    }
}

void PtChordNow::Row::draw (juce::Graphics& g)
{
    for (int i = 0; i < pt::kScales[owner.s.scale].size; ++i) chord (g, owner.s.scale, owner.s.root, i, false);
}

void PtChordNow::Light::moveTo (int degree)
{
    setVisible (degree >= 0);
    if (degree < 0) return;
    const int sc = owner.s.scale;
    const int left = (int) std::floor (centre (sc, degree) - step (sc) * 0.5f);
    const int right = (int) std::ceil (centre (sc, degree) + step (sc) * 0.5f);
    place ({ left, 246, right - left, 80 }, { X, Y });
    repaint();
}

void PtChordNow::Light::draw (juce::Graphics& g)
{
    const int degree = owner.litDegree();
    if (degree < 0) return;
    const int sc = owner.s.scale;
    g.setColour (panel());                                        // over the unlit chord in the stored row
    g.fillRect (juce::Rectangle<float> (centre (sc, degree) - step (sc) * 0.5f + 0.5f, 247.0f, step (sc) - 1.0f, 78.0f));
    chord (g, sc, owner.s.root, degree, true);
}

// ------------------------------------------------------------------------------------------------ voices

juce::String PtVoiceNow::noteName (int p) { return juce::String (pt::kRootNames[p % 12]) + juce::String (p / 12 - 2); }

void PtVoiceNow::show (int newPitch, int newKeeps, bool newFrozen)
{
    if (newPitch == pitch && newKeeps == keeps && newFrozen == frozen) return;
    pitch = newPitch; keeps = newKeeps; frozen = newFrozen;
    repaint();
}

juce::String PtVoiceNow::shownNote() const
{
    if (pitch >= 0) return noteName (pitch);
    return frozen && keeps >= 0 ? noteName (keeps) : juce::String ("--");
}

void PtVoiceNow::draw (juce::Graphics& g)
{
    const float y = rowY (v);
    drawLamp (g, 826.0f, y, pitch >= 0, 3.4f);
    write (g, shownNote(), 849.0f, y + 7.0f, pitch >= 0 ? text() : muted(), 20.0f, 0.3f, juce::Justification::centredLeft, true);
    if (isHeld()) write (g, "HELD", 902.0f, y + 4.0f, lampText(), 9.5f, 0.8f, juce::Justification::centredLeft);
}

void PtTakes::show (bool t, bool e)
{
    if (t == takes && e == enabled) return;
    takes = t; enabled = e;
    repaint();
}

void PtTakes::draw (juce::Graphics& g)
{
    if (takes) write (g, "TAKES YOUR NOTE", 52.0f, rowY (v) + 19.0f, enabled ? lampText() : muted(), 9.0f, 0.6f, juce::Justification::centredLeft);
}

void PtTargetCaption::show (int t, bool e)
{
    if (t == target && e == enabled) return;
    target = t; enabled = e;
    repaint();
}

void PtTargetCaption::draw (juce::Graphics& g)
{
    if (target == 0)
    {
        write (g, "A key starts a new progression", 129.0f, 301.0f, lampText(), 11.0f, 0.3f);
        write (g, "S, A, T or B: you play that voice", 129.0f, 321.0f, muted(), 10.0f, 0.3f);
        return;
    }
    const juce::String name (pt::kVoiceNames[target - 1]);
    if (enabled) write (g, name + " takes your note", 129.0f, 301.0f, lampText(), 11.0f, 0.3f);
    else         write (g, name + " is off: your note is silent", 129.0f, 301.0f, muted(), 11.0f, 0.2f);
    write (g, "None: a key starts a new progression", 129.0f, 321.0f, muted(), 10.0f, 0.3f);
}

void PtRoute::show (int t)
{
    if (t == target) return;
    target = t;
    repaint();
}

void PtRoute::draw (juce::Graphics& g)
{
    juce::Path p;
    if (target <= 0)
    {
        p.startNewSubPath (22.0f, 222.0f);
        p.lineTo (22.0f, 206.0f);
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f));
        flowNode (g, 22.0f, 221.5f);
        flowNode (g, 22.0f, 206.0f);
        return;
    }
    const float y = rowY (target - 1);
    p.startNewSubPath (22.0f, 338.0f);
    p.lineTo (22.0f, y - 4.0f);
    p.quadraticTo (22.0f, y, 26.0f, y);
    p.lineTo (43.0f, y);
    g.setColour (gold());
    g.strokePath (p, juce::PathStrokeType (0.9f));
    flowNode (g, 22.0f, 338.0f);
    flowNode (g, 44.5f, y);
}

void PtRhythmNote::show (bool b)
{
    if (b == on) return;
    on = b;
    repaint();
}

void PtRhythmNote::draw (juce::Graphics& g)
{
    if (on) write (g, "With 1/2, the chord changes every 2 beats", 278.0f, 193.0f, muted(), 10.0f, 0.3f, juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------------ extras

void PtExtraLine::show (const juce::String& t, bool l)
{
    if (t == line && l == lit) return;
    line = t; lit = l;
    repaint();
}

void PtExtraLine::draw (juce::Graphics& g)
{
    const float centre[3] = { 440.0f, 594.0f, 748.0f };
    if (line.isNotEmpty()) write (g, line, centre[i], 728.0f, lit ? lampText() : muted(), 10.0f, 0.3f);
}

juce::String PtExtraLine::cycleLine (const PartimentoDisplay::Snapshot& s, bool repeat, bool& lit)
{
    lit = false;
    if (! s.cycleOn) return "Logic's Cycle is off";
    if (! repeat) return {};
    if (! s.running) return "Passes will play the same";
    lit = true;
    return s.passKept ? "Passes play the same" : "Same from the next pass";
}

juce::String PtExtraLine::phraseLine (const PartimentoDisplay::Snapshot& s, int size, bool& lit)
{
    lit = s.running != 0;
    if (size == 0 || ! s.haveChord || s.phraseSize != size || s.phrasePlace == 0) return {};
    return "Chord " + juce::String (s.phrasePlace) + " of " + juce::String (size)
           + (s.cadence == 1 ? ": dominant" : s.cadence == 2 ? ": tonic" : "");
}

juce::String PtExtraLine::loopLine (const PartimentoDisplay::Snapshot& s, int size, bool& lit)
{
    lit = s.running != 0;
    if (size == 0 || s.loopSize != size || s.loopHave == 0) return {};
    if (s.loopHave < size) return "Collecting: " + juce::String (s.loopHave) + " of " + juce::String (size);
    if (! s.haveChord) { lit = false; return "Loop of " + juce::String (size) + " ready"; }
    return "Going round: " + juce::String (s.loopPlace) + " of " + juce::String (size);
}

// ================================================================================================ panel

PartimentoPanel::PartimentoPanel (PartimentoAudioProcessor& p)
    : proc (p), apvts (p.getValueTreeState()), seed (param (p.getValueTreeState(), PtParams::seed))
{
    setLookAndFeel (&lnf);

    backdrop.setBounds (0, 0, W, H);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    addAndMakeVisible (route);
    addAndMakeVisible (chordNow);
    addAndMakeVisible (caption);
    addAndMakeVisible (rhythmNote);

    // Header
    for (int i = 0; i < PartimentoAudioProcessor::kZoomCount; ++i)
        zoomMenu.addItem (juce::String (PartimentoAudioProcessor::kZoomPercent[i]) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.onChange = [this] { if (onZoomChosen) onZoomChosen (zoomMenu.getSelectedId() - 1); };
    zoomMenu.setBounds (842, 14, 104, 22);
    zoomMenu.setComponentID ("zoom");
    addAndMakeVisible (zoomMenu);

    // Progression
    progression = std::make_unique<PtRoundButton> (param (apvts, PtParams::newProgression), "NEW PROGRESSION");
    progression->setBounds (26, 71, 190, 38);
    progression->setComponentID (PtParams::newProgression);
    addAndMakeVisible (*progression);
    seed.setBounds (76, 115, 63, 22);
    seed.setComponentID (PtParams::seed);
    addAndMakeVisible (seed);
    newSeed.setBounds (146, 115, 84, 22);
    newSeed.setComponentID ("newSeed");
    newSeed.onPress = [this] { proc.newSeed(); };
    addAndMakeVisible (newSeed);
    onPlay = pill (PtParams::onPlay, { "FROM SEED", "CARRY ON" }, { 106, 98 }, 30, 164);

    // Key and harmony, figuration
    menu (rootMenu, PtParams::keyRoot, { 360, 82, 72, 22 });
    menu (scaleMenu, PtParams::scale, { 360, 118, 230, 22 });
    menu (rhythmMenu, PtParams::harmonicRhythm, { 418, 154, 104, 22 });
    menu (rateMenu, PtParams::rate, { 814, 82, 110, 22 });
    const auto mid = juce::Justification::centred;
    knob (PtParams::cadence,  628, 115, 25, { 604, 165, 48, 15 }, mid);
    knob (PtParams::spread,   692, 115, 25, { 668, 165, 48, 15 }, mid);
    knob (PtParams::activity, 843, 156, 29, { 813, 208, 60, 15 }, mid);
    knob (PtParams::ornament, 843, 259, 29, { 813, 311, 60, 15 }, mid);

    target = pill (PtParams::target, { "NONE", "S", "A", "T", "B" }, { 66, 35, 35, 35, 35 }, 26, 258);

    // The four voices
    for (int v = 0; v < pt::kVoices; ++v)
    {
        const auto& id = PtParams::voice[v];
        const int y = (int) rowY (v);
        auto lamp = [this] (const char* paramId, int x, int cy)
        {
            auto l = std::make_unique<PtLamp> (param (apvts, paramId));
            l->setBounds (x - 14, cy - 13, 28, 26);
            l->setComponentID (paramId);
            addAndMakeVisible (*l);
            return l;
        };
        enabled[(size_t) v] = lamp (id.enabled, 166, y);
        freeze[(size_t) v] = lamp (id.freeze, 232, y);
        const char* ids[4] = { id.velocity, id.variance, id.gate, PtParams::octave[v] };
        for (int k = 0; k < 4; ++k)
        {
            const int x = (int) kVoiceKnobX[k];
            knob (ids[k], (float) x, (float) y, 22, { x + 32, y - 7, 40, 15 }, juce::Justification::centredLeft);
        }
        voiceNow[(size_t) v] = std::make_unique<PtVoiceNow> (v);
        addAndMakeVisible (*voiceNow[(size_t) v]);
        takes[(size_t) v] = std::make_unique<PtTakes> (v);
        addAndMakeVisible (*takes[(size_t) v]);
    }

    outputMode = pill (PtParams::outputMode, { "SINGLE (MERGED)", "4 CHANNELS" }, { 150, 136 }, 30, 672);

    // Extras
    cyclePasses = pill (PtParams::cyclePasses, { "EVOLVE", "REPEAT" }, { 78, 78 }, 362, 688);
    menu (phraseMenu, PtParams::phraseCadence, { 526, 688, 136, 22 });
    menu (loopMenu, PtParams::loopChords, { 690, 688, 116, 22 });
    knob (PtParams::swing, kSwingX, kSwingY, 22, { 908, 688, 34, 15 }, juce::Justification::centredLeft);
    for (int i = 0; i < 3; ++i)
    {
        extraLines[(size_t) i] = std::make_unique<PtExtraLine> (i);
        addAndMakeVisible (*extraLines[(size_t) i]);
    }

    setSize (W, H);
    timerCallback();
    startTimerHz (30);
}

PartimentoPanel::~PartimentoPanel() { stopTimer(); setLookAndFeel (nullptr); }

void PartimentoPanel::menu (juce::ComboBox& b, const char* id, juce::Rectangle<int> r)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (&param (apvts, id))) b.addItemList (c->choices, 1);
    menuAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, id, b));
    b.setBounds (r);
    b.setComponentID (id);
    addAndMakeVisible (b);
}

void PartimentoPanel::knob (const juce::String& id, float cx, float cy, int ring, juce::Rectangle<int> box, juce::Justification j)
{
    Knob k;
    k.id = id;
    k.knob = std::make_unique<PtKnob> (apvts, id);
    k.knob->setBounds ((int) cx - ring, (int) cy - ring, ring * 2, ring * 2);
    k.knob->setComponentID (id);
    addAndMakeVisible (*k.knob);
    k.value = std::make_unique<PtValue> (param (apvts, id), j);
    k.value->setBounds (box);
    addAndMakeVisible (*k.value);
    knobs.push_back (std::move (k));
}

std::unique_ptr<PtPill> PartimentoPanel::pill (const char* id, juce::StringArray labels, std::vector<int> widths, int x, int y)
{
    int w = 0;
    for (int c : widths) w += c;
    auto p = std::make_unique<PtPill> (param (apvts, id), std::move (labels), std::move (widths));
    p->setBounds (x, y, w, 22);
    p->setComponentID (id);
    addAndMakeVisible (*p);
    return p;
}

int PartimentoPanel::value (const juce::String& id) const { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); }

std::vector<juce::ComboBox*> PartimentoPanel::menus()
{
    return { &zoomMenu, &rootMenu, &scaleMenu, &rhythmMenu, &rateMenu, &phraseMenu, &loopMenu };
}

std::vector<juce::Component*> PartimentoPanel::controls()
{
    std::vector<juce::Component*> v { progression.get(), &seed, &newSeed, onPlay.get(), target.get(), outputMode.get(), cyclePasses.get() };
    for (auto* m : menus()) v.push_back (m);
    for (int i = 0; i < pt::kVoices; ++i) { v.push_back (enabled[(size_t) i].get()); v.push_back (freeze[(size_t) i].get()); }
    for (auto& k : knobs) v.push_back (k.knob.get());
    return v;
}

juce::Component* PartimentoPanel::control (const juce::String& id)
{
    for (auto* c : controls())
        if (c->getComponentID() == id) return c;
    return nullptr;
}

juce::Array<juce::Rectangle<int>> PartimentoPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    auto& c = const_cast<PtChordNow&> (chordNow);
    a.add (c.getBig().getBounds() + c.getPosition());
    if (c.getLight().isVisible()) a.add (c.getLight().getBounds() + c.getPosition());
    for (const auto& v : voiceNow) a.add (v->getBounds());
    for (const auto& k : knobs) a.add (k.value->getBounds());
    for (const auto& l : extraLines) a.add (l->getBounds());
    return a;
}

// A control that does nothing at the moment is dimmed (it can still be moved): the settings of a voice that is switched
// off; Cycle Passes while Logic's Cycle is off; Swing at the triplet rates; Cadence Strength while chords are looping.
bool PartimentoPanel::isIdle (const juce::String& id) const
{
    if (id == PtParams::cyclePasses) return snap.cycleOn == 0;
    if (id == PtParams::swing) return pt::isTripletRate (value (PtParams::rate));
    if (id == PtParams::cadence)
        return value (PtParams::loopChords) != 0 && snap.loopSize == pt::kLoopChords[value (PtParams::loopChords)] && snap.loopHave >= snap.loopSize;
    for (int v = 0; v < pt::kVoices; ++v)
    {
        const auto& ids = PtParams::voice[v];
        if ((id == ids.freeze || id == ids.velocity || id == ids.variance || id == ids.gate || id == PtParams::octave[v])
            && value (ids.enabled) == 0) return true;
    }
    return false;
}

void PartimentoPanel::timerCallback()
{
    PartimentoDisplay::Snapshot now;
    if (proc.getDisplay().read (now)) snap = now;

    PtChordNow::State c;
    c.have = snap.haveChord != 0; c.running = snap.running != 0; c.degree = snap.degree; c.chordRoot = snap.root; c.chordScale = snap.scale;
    c.root = value (PtParams::keyRoot); c.scale = value (PtParams::scale);
    chordNow.show (c);

    const int t = value (PtParams::target);
    for (int v = 0; v < pt::kVoices; ++v)
    {
        const bool on = value (PtParams::voice[v].enabled) != 0, frozen = value (PtParams::voice[v].freeze) != 0;
        voiceNow[(size_t) v]->show (snap.pitch[v], snap.keeps[v], frozen);
        takes[(size_t) v]->show (t == v + 1, on);
        setDim (*freeze[(size_t) v], ! on);
    }
    caption.show (t, t == 0 || value (PtParams::voice[t - 1].enabled) != 0);
    route.show (t);
    rhythmNote.show (value (PtParams::harmonicRhythm) == 0 && value (PtParams::rate) == 0);

    progression->tick();
    for (auto& k : knobs)
    {
        k.value->refresh();
        const bool idle = isIdle (k.id);
        setDim (*k.knob, idle);
        setDim (*k.value, idle);
    }

    setDim (*cyclePasses, isIdle (PtParams::cyclePasses));
    bool lit = false;
    auto line = PtExtraLine::cycleLine (snap, value (PtParams::cyclePasses) == 1, lit);
    extraLines[0]->show (line, lit);
    line = PtExtraLine::phraseLine (snap, pt::kPhraseChords[value (PtParams::phraseCadence)], lit);
    extraLines[1]->show (line, lit);
    line = PtExtraLine::loopLine (snap, pt::kLoopChords[value (PtParams::loopChords)], lit);
    extraLines[2]->show (line, lit);

    if (zoomMenu.getSelectedId() != proc.getZoom() + 1)          // a project loaded while the window is open
    {
        zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        if (onZoomChosen) onZoomChosen (proc.getZoom());
    }
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void PartimentoPanel::paintBackdrop (juce::Graphics& g, const juce::Component& on)
{
    const auto left = juce::Justification::centredLeft;
    const auto mid = juce::Justification::centred;
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    say (g, on, "PARTIMENTO", titleX, titleBaseline, goldText(), titleSize, 0.0f, mid, false, true);
    g.setColour (gold());
    g.fillRect (206.0f, 24.6f, ornamentLeftEnd - 206.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 754.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (204.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (752.2f, 23.2f, 3.6f, 3.6f);
    say (g, on, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, 2.5f, left);

    // Section frames, each with its title set into the top line
    for (const auto& f : kFrames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x + 0.5f, f.y + 0.5f, f.w - 1.0f, f.h - 1.0f, 10.0f, 0.9f);
        const float tw = widthOfSaid (f.title, 11.0f, 2.0f);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, tw + 10.0f, 11.0f);
        say (g, on, f.title, f.x + 18.0f, f.y + 4.5f, goldText(), 11.0f, 2.0f, left);
    }

    // Knob arcs (7:30 round to 4:30) with a dot at each end
    auto arc = [&] (float x, float y, float r, float alpha = 1.0f)
    {
        juce::Path p;
        p.addCentredArc (x, y, r - 0.5f, r - 0.5f, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (0.9f));
        const float d = (r - 0.5f) * 0.70710678f;
        g.fillEllipse (x - d - 1.6f, y + d - 1.6f, 3.2f, 3.2f);
        g.fillEllipse (x + d - 1.6f, y + d - 1.6f, 3.2f, 3.2f);
    };
    for (const auto& a : kTopArcs) arc (a.x, a.y, a.r);

    // Progression
    say (g, on, "SEED", 30.0f, 130.0f, text(), 11.0f, 1.6f, left);
    say (g, on, "ON PLAY", 30.0f, 154.0f, text(), 11.0f, 1.6f, left);

    // Key and harmony
    say (g, on, "KEY ROOT", 278.0f, 97.0f, text(), 11.0f, 1.4f, left);
    say (g, on, "SCALE", 278.0f, 133.0f, text(), 11.0f, 1.4f, left);
    say (g, on, "HARMONIC RHYTHM", 278.0f, 169.0f, text(), 11.0f, 1.4f, left);
    say (g, on, "CADENCE", 628.0f, 160.0f, text(), 11.0f, 0.8f);
    say (g, on, "SPREAD", 692.0f, 160.0f, text(), 11.0f, 0.8f);

    // Figuration
    say (g, on, "RATE", 760.0f, 97.0f, text(), 11.0f, 1.4f, left);
    say (g, on, "VOICE ACTIVITY", 843.0f, 203.0f, text(), 11.0f, 1.4f);
    say (g, on, "ORNAMENTATION", 843.0f, 306.0f, text(), 11.0f, 1.4f);

    // Played notes, chord now
    say (g, on, "A KEY YOU PLAY GOES TO", 129.0f, 248.0f, text(), 11.0f, 1.2f);
    g.setColour (gold().withAlpha (0.6f));
    g.fillRect (386.0f, 244.0f, 0.7f, 82.0f);

    // The four voices
    const struct { const char* name; float x; float spacing; } heads[] = {
        { "ON", 166, 1.5f }, { "FREEZE", 232, 1.5f }, { "VELOCITY", 338, 1.5f }, { "VARIANCE", 463, 1.5f }, { "GATE", 588, 1.5f },
        { "NOW PLAYING", 862, 1.5f } };
    for (const auto& h : heads) say (g, on, h.name, h.x, 385.0f, goldText(), 11.0f, h.spacing);
    say (g, on, "OCTAVE", 724.0f, 385.0f, goldText(), 11.0f, 1.5f);
    for (int v = 0; v < pt::kVoices; ++v)
    {
        const float y = rowY (v);
        if (v > 0)
        {
            g.setColour (gold().withAlpha (0.28f));
            g.fillRect (46.0f, y - 27.0f, 884.0f, 0.6f);
        }
        say (g, on, juce::String (pt::kVoiceNames[v]).toUpperCase(), 52.0f, y + 4.0f, goldText(), 12.0f, 2.0f, left);
        for (int k = 0; k < 4; ++k) arc (kVoiceKnobX[k], y, 22.0f);
    }

    // Output
    say (g, on, "Single: all four voices on channel 1", 173.0f, 714.0f, muted(), 10.5f, 0.3f);
    say (g, on, juce::String::fromUTF8 ("4 channels: S 1 \xc2\xb7 A 2 \xc2\xb7 T 3 \xc2\xb7 B 4"), 173.0f, 730.0f, muted(), 10.5f, 0.3f);

    // Extras
    say (g, on, "CYCLE PASSES", 440.0f, 676.0f, text(), 11.0f, 1.2f);
    say (g, on, "PHRASE CADENCE", 594.0f, 676.0f, text(), 11.0f, 1.2f);
    say (g, on, "LOOP CHORDS", 748.0f, 676.0f, text(), 11.0f, 1.2f);
    say (g, on, "SWING", kSwingX, 732.0f, text(), 11.0f, 1.2f);
    arc (kSwingX, kSwingY, 22.0f);

    // Flow lines (only connections that are true; none crosses another). The played note's line is drawn by PtRoute.
    g.setColour (gold());
    juce::Path flows;
    flows.startNewSubPath (200.0f, 206.0f);                       // progression -> chord
    flows.lineTo (200.0f, 210.0f);
    flows.quadraticTo (200.0f, 214.0f, 204.0f, 214.0f);
    flows.lineTo (416.0f, 214.0f);
    flows.quadraticTo (420.0f, 214.0f, 420.0f, 218.0f);
    flows.lineTo (420.0f, 222.0f);
    flows.startNewSubPath (520.0f, 206.0f); flows.lineTo (520.0f, 222.0f);       // key and harmony -> chord
    flows.startNewSubPath (492.0f, 338.0f); flows.lineTo (492.0f, 360.0f);       // chord -> voices
    flows.startNewSubPath (843.0f, 338.0f); flows.lineTo (843.0f, 360.0f);       // figuration -> voices
    flows.startNewSubPath (96.0f, 626.0f);  flows.lineTo (96.0f, 648.0f);        // voices -> output
    g.strokePath (flows, juce::PathStrokeType (0.9f));
    for (const auto& n : std::initializer_list<juce::Point<float>> { { 200, 205.5f }, { 420, 222.5f }, { 520, 205.5f }, { 520, 222.5f },
                                                                     { 492, 337.5f }, { 492, 360.5f }, { 843, 337.5f }, { 843, 360.5f },
                                                                     { 96, 625.5f }, { 96, 648.5f } })
        flowNode (g, n.x, n.y);
}

// ================================================================================================ editor

PartimentoAudioProcessorEditor::PartimentoAudioProcessorEditor (PartimentoAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, PartimentoPanel::W, PartimentoPanel::H);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void PartimentoAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = (float) PartimentoAudioProcessor::kZoomPercent[proc.getZoom()] / 100.0f;
    setSize (juce::roundToInt ((float) PartimentoPanel::W * s), juce::roundToInt ((float) PartimentoPanel::H * s));
}

void PartimentoAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void PartimentoAudioProcessorEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) PartimentoPanel::W));
}
