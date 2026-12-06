// The panel's own controls: knobs, menus, pill switches, lamp switches, buttons, the Seed box and the look of menus.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Style.h"
#include <functional>
#include <vector>

// Every text the panel writes goes through say(), so the check program can prove that every text fits and none touches
// another: while a TextLog is open, each one is noted with the box it covers (in its component's coordinates).
struct TextLog
{
    struct Entry { const juce::Component* owner; juce::String text; juce::Rectangle<float> box; };
    static std::vector<Entry>*& open() { static std::vector<Entry>* log = nullptr; return log; }
};
void say (juce::Graphics&, const juce::Component& owner, const juce::String&, float x, float y, juce::Colour, float size,
          float spacing = 0.0f, juce::Justification = juce::Justification::centred, bool medium = false, bool title = false);
float widthOfSaid (const juce::String&, float size, float spacing = 0.0f, bool medium = false);

// Dimming (a control that does nothing at the moment). Not done with setAlpha: JUCE gives every see-through component a
// buffer the size of the whole area being redrawn, even when it is not in it, which made the moving update several times
// dearer. A dimmed control instead fades itself, inside its own paint.
void setDim (juce::Component&, bool);
bool isDim (const juce::Component&);
struct ScopedDim
{
    ScopedDim (juce::Graphics& graphics, const juce::Component& c) : g (graphics), dim (isDim (c)) { if (dim) g.beginTransparencyLayer (PtStyle::dimAlpha); }
    ~ScopedDim() { if (dim) g.endTransparencyLayer(); }
    juce::Graphics& g;
    const bool dim;
};

class PtLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PtLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return comboFont(); }
    juce::Font getPopupMenuFont() override { return PtStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return PtStyle::font (13.0f); }
    // The closed menu's text: its font, and the room it has inside a menu of this width (panel units).
    static juce::Font comboFont() { return PtStyle::font (11.0f, false, 1.0f); }
    static float comboRoom (int boxWidth) { return (float) boxWidth - 14.0f - 10.0f; }
    // The closed menu shows the name in capitals; without its bracket where the whole name does not fit.
    static juce::String shownName (const juce::String& name, int boxWidth, const juce::String& prefix = {});
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the arc's square (twice the ring radius), so the whole ring can be grabbed.
class PtKnob : public juce::Slider
{
public:
    PtKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
    void paint (juce::Graphics& g) override { const ScopedDim d (g, *this); juce::Slider::paint (g); }
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A knob's value as text. It repaints itself only when the text changes.
class PtValue : public juce::Component
{
public:
    PtValue (juce::RangedAudioParameter&, juce::Justification);
    void refresh();
    void paint (juce::Graphics&) override;
private:
    juce::RangedAudioParameter& param;
    juce::Justification just;
    juce::String text;
};

// A row of choices in a gold pill; the chosen one is lit by a blue lamp.
class PtPill : public juce::Component
{
public:
    PtPill (juce::RangedAudioParameter&, juce::StringArray labels, std::vector<int> widths);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int selectedIndex() const { return selected; }
private:
    juce::StringArray labels;
    std::vector<int> widths;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// An on/off lamp without a label (the label is the column's title).
class PtLamp : public juce::Component
{
public:
    explicit PtLamp (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isLit() const { return on; }
private:
    bool on = false;
    juce::ParameterAttachment attachment;
};

// New Progression: a round button bound to a momentary parameter. It is lit while held, and briefly after automation
// or one of Logic's controls presses it.
class PtRoundButton : public juce::Component
{
public:
    PtRoundButton (juce::RangedAudioParameter&, juce::String label);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void tick();
    bool isLit() const { return down || value || flash > 0; }
private:
    juce::String label;
    bool down = false, value = false;
    int flash = 0;
    juce::ParameterAttachment attachment;
};

// A gold pill button that does something; lit blue while held.
class PtButton : public juce::Component
{
public:
    explicit PtButton (juce::String l) : label (std::move (l)) {}
    std::function<void()> onPress;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::String label;
    bool down = false;
};

// The Seed: drag up or down, or double-click and type a number.
class PtSeedBox : public juce::Component
{
public:
    explicit PtSeedBox (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void type (const juce::String&);          // what typing a number does (also used by the check)
    int shown() const { return value; }
private:
    juce::RangedAudioParameter& param;
    int value = 1, dragStart = 1;
    bool dragging = false;
    juce::TextEditor editor;
    juce::ParameterAttachment attachment;
};
