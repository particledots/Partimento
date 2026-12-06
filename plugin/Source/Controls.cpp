#include "Controls.h"
#include <PtFontData.h>

using namespace PtStyle;

// ------------------------------------------------------------------------------------------------ fonts

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (PtFontData::SpaceGroteskRegular_ttf, PtFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (PtFontData::SpaceGroteskMedium_ttf, PtFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (PtFontData::MarcellusRegular_ttf, PtFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font PtStyle::font (float size, bool medium, float spacing)
{
    return make (medium ? faces().medium : faces().regular, size, spacing);
}

juce::Font PtStyle::titleFont()
{
    return make (faces().title, titleSize, 8.0f);
}

void say (juce::Graphics& g, const juce::Component& owner, const juce::String& s, float x, float y, juce::Colour c, float size,
          float spacing, juce::Justification just, bool medium, bool title)
{
    const auto f = title ? titleFont() : font (size, medium, spacing);
    textIn (g, s, f, x, y, c, just);
    if (auto* log = TextLog::open())
    {
        const float w = widthOf (s, f);
        const float left = just == juce::Justification::centredLeft ? x : just == juce::Justification::centredRight ? x - w : x - w * 0.5f;
        log->push_back ({ &owner, s, { left, y - size * 0.72f, w, size * 0.92f } });
    }
}

float widthOfSaid (const juce::String& s, float size, float spacing, bool medium) { return widthOf (s, font (size, medium, spacing)); }

void setDim (juce::Component& c, bool dim)
{
    if (isDim (c) == dim) return;
    c.getProperties().set ("dim", dim);
    c.repaint();
}
bool isDim (const juce::Component& c) { return (bool) c.getProperties().getWithDefault ("dim", false); }

// ------------------------------------------------------------------------------------------------ look

PtLookAndFeel::PtLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    // The closed menu's own label stays invisible: drawComboBox writes the (shortened) name itself.
    setColour (juce::ComboBox::textColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

juce::String PtLookAndFeel::shownName (const juce::String& name, int boxWidth, const juce::String& prefix)
{
    auto s = prefix + name.toUpperCase();
    if (widthOf (s, comboFont()) > comboRoom (boxWidth))
    {
        const int i = s.indexOfChar ('(');
        if (i > 0) s = s.substring (0, i).trim();
    }
    return s;
}

void PtLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                      juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one unit of a ring of radius 31
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (fill);
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line);
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.1f);
    disc (16.0f * u, cap(), capLine(), 0.8f);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (pointer());
    g.strokePath (p, juce::PathStrokeType (juce::jmax (1.6f, 2.0f * u), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// A menu's component ID is its parameter's; "zoom" is the header's.
void PtLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const ScopedDim d (g, box);
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 2.5f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
    const juce::String prefix = box.getComponentID() == "zoom" ? "ZOOM " : "";
    say (g, box, shownName (box.getText(), w, prefix), (float) (w - 14) * 0.5f, (float) h * 0.5f + 4.0f, text(), 11.0f, 1.0f);
}

void PtLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setFont (comboFont());
}

// ------------------------------------------------------------------------------------------------ knob and value

PtKnob::PtKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setMouseDragSensitivity (180);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}

PtValue::PtValue (juce::RangedAudioParameter& p, juce::Justification j) : param (p), just (j)
{
    setInterceptsMouseClicks (false, false);
    refresh();
}

void PtValue::refresh()
{
    const auto t = param.getCurrentValueAsText();
    if (t != text) { text = t; repaint(); }
}

void PtValue::paint (juce::Graphics& g)
{
    const ScopedDim d (g, *this);
    const bool left = just == juce::Justification::centredLeft;
    say (g, *this, text, left ? 1.0f : (float) getWidth() * 0.5f, (float) getHeight() - 4.0f, muted(), 11.0f, left ? 0.6f : 0.0f, just);
}

// ------------------------------------------------------------------------------------------------ pill

PtPill::PtPill (juce::RangedAudioParameter& p, juce::StringArray l, std::vector<int> w)
    : labels (std::move (l)), widths (std::move (w)),
      attachment (p, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
{
    jassert ((int) widths.size() == labels.size());
    attachment.sendInitialUpdate();
}

void PtPill::paint (juce::Graphics& g)
{
    const ScopedDim d (g, *this);
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
    float x = 0.0f;
    for (int i = 0; i < labels.size(); ++i)
    {
        const float cw = (float) widths[(size_t) i];
        if (i > 0) { g.setColour (gold()); g.fillRect (x - 0.35f, r.getY() + 0.5f, 0.7f, r.getHeight() - 1.0f); }
        const bool on = selected == i;
        const float cx = x + cw * 0.5f + (on ? 5.0f : 0.0f), cy = (float) getHeight() * 0.5f;
        say (g, *this, labels[i], cx, cy + 4.0f, on ? text() : muted(), 11.0f, 1.0f);
        if (on) drawLamp (g, cx - widthOfSaid (labels[i], 11.0f, 1.0f) * 0.5f - 7.5f, cy, true, 2.2f);
        x += cw;
    }
}

void PtPill::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    int i = 0;
    for (float x = (float) widths[0]; i < labels.size() - 1 && (float) e.x >= x; x += (float) widths[(size_t) ++i]) {}
    attachment.setValueAsCompleteGesture ((float) i);
}

// ------------------------------------------------------------------------------------------------ lamp

PtLamp::PtLamp (juce::RangedAudioParameter& p)
    : attachment (p, [this] (float v) { on = v > 0.5f; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void PtLamp::paint (juce::Graphics& g)
{
    const ScopedDim d (g, *this);
    drawLamp (g, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, on, 4.5f);
}

void PtLamp::mouseDown (const juce::MouseEvent&)
{
    if (isEnabled()) attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

// ------------------------------------------------------------------------------------------------ buttons

PtRoundButton::PtRoundButton (juce::RangedAudioParameter& p, juce::String l)
    : label (std::move (l)),
      attachment (p, [this] (float v) { const bool on = v > 0.5f; if (on && ! value) flash = 6; value = on; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void PtRoundButton::paint (juce::Graphics& g)
{
    const float cx = 20.0f, cy = (float) getHeight() * 0.5f, r = 13.0f;
    if (isLit())
    {
        g.setColour (lamp().withAlpha (0.18f));
        g.fillEllipse (cx - 19.0f, cy - 19.0f, 38.0f, 38.0f);
        g.setColour (lampFill());
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (lamp());
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.4f);
    }
    else
    {
        g.setColour (skirt());
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (gold());
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.1f);
    }
    say (g, *this, label, cx + r + 9.0f, cy + 4.0f, text(), 11.0f, 1.6f, juce::Justification::centredLeft);
}

void PtRoundButton::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled() || down) return;
    down = true;
    attachment.beginGesture();
    if (value) attachment.setValueAsPartOfGesture (0.0f);     // left on by automation: a click still presses it
    attachment.setValueAsPartOfGesture (1.0f);
    repaint();
}

void PtRoundButton::mouseUp (const juce::MouseEvent&)
{
    if (! down) return;
    down = false;
    attachment.setValueAsPartOfGesture (0.0f);
    attachment.endGesture();
    repaint();
}

void PtRoundButton::tick() { if (flash > 0 && --flash == 0) repaint(); }

void PtButton::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    if (down)
    {
        g.setColour (lampFill());
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    }
    g.setColour (down ? lamp() : gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, down ? 1.1f : 0.7f);
    say (g, *this, label, r.getCentreX(), r.getCentreY() + 4.0f, text(), 11.0f, 1.0f);
}

void PtButton::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    down = true;
    repaint();
    if (onPress) onPress();
}

void PtButton::mouseUp (const juce::MouseEvent&)
{
    if (! down) return;
    down = false;
    repaint();
}

// ------------------------------------------------------------------------------------------------ seed

PtSeedBox::PtSeedBox (juce::RangedAudioParameter& p)
    : param (p), attachment (p, [this] (float v) { value = juce::roundToInt (v); repaint(); }, nullptr)
{
    addChildComponent (editor);
    editor.setJustification (juce::Justification::centred);
    editor.setInputRestrictions (4, "0123456789");
    editor.setFont (font (12.0f));
    editor.setBorder (juce::BorderSize<int> (0));
    editor.setColour (juce::TextEditor::backgroundColourId, panel());
    editor.setColour (juce::TextEditor::textColourId, text());
    editor.setColour (juce::TextEditor::outlineColourId, gold());
    editor.setColour (juce::TextEditor::focusedOutlineColourId, lamp());
    editor.onReturnKey = [this] { type (editor.getText()); };
    editor.onFocusLost = [this] { if (editor.isVisible()) type (editor.getText()); };
    editor.onEscapeKey = [this] { editor.setVisible (false); repaint(); };
    attachment.sendInitialUpdate();
}

void PtSeedBox::resized() { editor.setBounds (getLocalBounds()); }

void PtSeedBox::type (const juce::String& s)
{
    editor.setVisible (false);
    if (s.getIntValue() > 0) attachment.setValueAsCompleteGesture ((float) juce::jlimit (1, 9999, s.getIntValue()));
    repaint();
}

void PtSeedBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, 5.0f, 0.7f);
    if (! editor.isVisible())
        say (g, *this, juce::String (value), r.getCentreX(), r.getCentreY() + 4.0f, text(), 12.0f, 1.5f);
}

void PtSeedBox::mouseDown (const juce::MouseEvent&) { dragStart = value; dragging = false; }

void PtSeedBox::mouseDrag (const juce::MouseEvent& e)
{
    const int steps = -e.getDistanceFromDragStartY() / 2;
    if (! dragging && steps == 0) return;
    if (! dragging) { dragging = true; attachment.beginGesture(); }
    attachment.setValueAsPartOfGesture ((float) juce::jlimit (1, 9999, dragStart + steps));
}

void PtSeedBox::mouseUp (const juce::MouseEvent&)
{
    if (dragging) attachment.endGesture();
    dragging = false;
}

void PtSeedBox::mouseDoubleClick (const juce::MouseEvent&)
{
    editor.setText (juce::String (value), false);
    editor.setVisible (true);
    editor.grabKeyboardFocus();
    editor.selectAll();
    repaint();
}
