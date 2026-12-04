#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace zaag::ui
{

// The live palette. Themes overwrite these (see Theme.h); "pink", "cyan" and "yellow" are the
// theme's three accent colours, named after the default theme.
namespace col
{
    inline juce::Colour bg       { 0xff110e14 };
    inline juce::Colour panel    { 0xff1a161f };
    inline juce::Colour panelHi  { 0xff221d29 };
    inline juce::Colour edge     { 0xff2e2736 };
    inline juce::Colour grid     { 0xff2a2431 };
    inline juce::Colour text     { 0xffece4f2 };
    inline juce::Colour dim      { 0xff8b8096 };
    inline juce::Colour pink     { 0xffff4fa3 };
    inline juce::Colour cyan     { 0xff3fe0d0 };
    inline juce::Colour yellow   { 0xffffe14f };
    inline float bandSaturation = 1.0f;   // < 1 tones down the band / envelope colour coding
    inline float panelAlpha = 1.0f;       // < 1 lets the animated background show through
} // namespace col

inline juce::Colour bandColour (int i)
{
    static const juce::uint32 c[] = { 0xffff4fa3, 0xffff8a4f, 0xff5fe07a, 0xffffe14f, 0xff3fd8e0, 0xff4f8bff, 0xffb06bff, 0xffff5f7a };
    if (i % 8 == 0)
        return col::pink;
    return juce::Colour (c[i % 8]).withMultipliedSaturation (col::bandSaturation);
}

inline juce::Colour envColour (int i)
{
    static const juce::uint32 c[] = { 0xff3fd8c8, 0xff9b7bff, 0xff4fd88a, 0xffffa24f };
    return juce::Colour (c[i % 4]).withMultipliedSaturation (col::bandSaturation);
}

inline juce::Font uiFont (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

//==============================================================================
class ZaagLnF : public juce::LookAndFeel_V4
{
public:
    ZaagLnF() { refresh(); }

    // re-read the palette (call after a theme change)
    void refresh()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, col::bg);
        setColour (Label::textColourId, col::text);
        setColour (Slider::textBoxTextColourId, col::text);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxBackgroundColourId, col::bg.withAlpha (0.6f));
        setColour (Slider::textBoxHighlightColourId, col::pink.withAlpha (0.4f));
        setColour (Slider::rotarySliderFillColourId, col::pink);
        setColour (Slider::rotarySliderOutlineColourId, col::edge);
        setColour (Slider::trackColourId, col::pink);
        setColour (Slider::backgroundColourId, col::edge);
        setColour (Slider::thumbColourId, col::text);
        setColour (TextButton::buttonColourId, col::panelHi);
        setColour (TextButton::buttonOnColourId, col::pink);
        setColour (TextButton::textColourOffId, col::text.withAlpha (0.8f));
        setColour (TextButton::textColourOnId, Colours::white);
        setColour (ComboBox::backgroundColourId, col::panelHi);
        setColour (ComboBox::outlineColourId, col::edge);
        setColour (ComboBox::textColourId, col::text);
        setColour (ComboBox::arrowColourId, col::dim);
        setColour (PopupMenu::backgroundColourId, col::panel.interpolatedWith (col::text, 0.03f));
        setColour (PopupMenu::textColourId, col::text);
        setColour (PopupMenu::highlightedBackgroundColourId, col::pink.withAlpha (0.35f));
        setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (PopupMenu::headerTextColourId, col::pink);
        setColour (TextEditor::backgroundColourId, col::bg);
        setColour (TextEditor::textColourId, col::text);
        setColour (TextEditor::highlightColourId, col::pink.withAlpha (0.4f));
        setColour (TextEditor::outlineColourId, col::edge);
        setColour (TextEditor::focusedOutlineColourId, col::pink);
        setColour (CaretComponent::caretColourId, col::pink);
        setColour (AlertWindow::backgroundColourId, col::panel);
        setColour (AlertWindow::textColourId, col::text);
        setColour (ScrollBar::thumbColourId, col::edge);
        setColour (ToggleButton::textColourId, col::text);
        setColour (ToggleButton::tickColourId, col::pink);
        setColour (ToggleButton::tickDisabledColourId, col::dim);
        setColour (ColourSelector::backgroundColourId, Colours::transparentBlack);
        setColour (ColourSelector::labelTextColourId, col::text);
        setColour (TooltipWindow::backgroundColourId, col::panelHi);
        setColour (TooltipWindow::textColourId, col::text);
        setColour (TooltipWindow::outlineColourId, col::edge);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s) override
    {
        using namespace juce;
        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float size = jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();
        const float rad = size * 0.5f;
        const float ang = start + pos * (end - start);
        const auto fill = s.findColour (Slider::rotarySliderFillColourId);

        Path track;
        track.addCentredArc (c.x, c.y, rad - 2.0f, rad - 2.0f, 0.0f, start, end, true);
        g.setColour (col::edge);
        g.strokePath (track, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float from = bipolar ? start + (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum())) * (end - start) : start;

        Path arc;
        arc.addCentredArc (c.x, c.y, rad - 2.0f, rad - 2.0f, 0.0f, jmin (from, ang), jmax (from, ang), true);
        g.setColour (fill);
        g.strokePath (arc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

        g.setColour (col::panelHi);
        g.fillEllipse (r.reduced (6.0f));
        g.setColour (col::edge.brighter (0.2f));
        g.drawEllipse (r.reduced (6.0f), 1.0f);

        const Point<float> tip (c.x + (rad - 8.0f) * std::sin (ang), c.y - (rad - 8.0f) * std::cos (ang));
        g.setColour (col::text);
        g.drawLine ({ c.getPointOnCircumference ((rad - 6.0f) * 0.35f, ang), tip }, 2.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        using namespace juce;

        if (style != Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
            return;
        }

        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        auto track = r.withSizeKeepingCentre (r.getWidth(), 4.0f);
        g.setColour (col::edge);
        g.fillRoundedRectangle (track, 2.0f);

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroX = bipolar ? (float) x + (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum())) * (float) w : (float) x;
        g.setColour (s.findColour (Slider::trackColourId));
        g.fillRoundedRectangle (Rectangle<float>::leftTopRightBottom (jmin (zeroX, pos), track.getY(), jmax (zeroX, pos), track.getBottom()), 2.0f);
        g.setColour (col::text);
        g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre ({ pos, r.getCentreY() }));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        auto base = on ? b.findColour (TextButton::buttonOnColourId) : b.findColour (TextButton::buttonColourId);

        if (over) base = base.brighter (0.12f);
        if (down) base = base.darker (0.1f);

        g.setColour (on ? base.withAlpha (0.85f) : base);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? base.brighter (0.3f) : col::edge);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    // text on a lit button picks dark or white depending on how bright the button colour is
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        using namespace juce;
        const bool on = b.getToggleState();
        const auto base = on ? b.findColour (TextButton::buttonOnColourId) : b.findColour (TextButton::buttonColourId);
        auto tc = on ? (base.getPerceivedBrightness() > 0.6f ? col::bg : Colours::white) : col::text.withAlpha (0.8f);
        if (! b.isEnabled())
            tc = tc.withMultipliedAlpha (0.45f);

        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (tc);
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), Justification::centred, 1, 0.7f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return uiFont (juce::jmin (12.0f, (float) h * 0.55f), true); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (12.0f); }
    juce::Font getPopupMenuFont() override { return uiFont (13.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace juce;
        auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.findColour (ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        Path arrow;
        const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (col::dim);
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (2, 1, box.getWidth() - 16, box.getHeight() - 2);
        label.setBorderSize (juce::BorderSize<int> (0, 3, 0, 0));
        label.setMinimumHorizontalScale (0.7f);
        label.setFont (getComboBoxFont (box));
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (uiFont (11.0f));
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        return l;
    }
};

//==============================================================================
// Rotary knob with a name above and the value below, bound to one parameter.
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name,
          juce::Colour colour = col::pink)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 14);
        slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
        addAndMakeVisible (slider);

        label.setText (name.toUpperCase(), juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (uiFont (10.0f, true));
        label.setColour (juce::Label::textColourId, col::dim);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);

        if (auto* prm = state.getParameter (paramId))
            slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    }

    void setTooltip (const juce::String& t) { slider.setTooltip (t); }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (12));
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, getWidth(), 14);
        slider.setBounds (r);
    }

    juce::Slider slider;
    juce::Label label;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Horizontal slider with a name on the left, bound to one parameter.
class HSlider : public juce::Component
{
public:
    HSlider (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name,
             juce::Colour colour = col::pink, int labelWidth = 60)
        : labelW (labelWidth)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 16);
        slider.setColour (juce::Slider::trackColourId, colour);
        addAndMakeVisible (slider);

        label.setText (name.toUpperCase(), juce::dontSendNotification);
        label.setFont (uiFont (10.0f, true));
        label.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (label);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);

        if (auto* prm = state.getParameter (paramId))
            slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromLeft (labelW));
        slider.setBounds (r);
    }

    juce::Slider slider;
    juce::Label label;

private:
    int labelW;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class ParamToggle : public juce::TextButton
{
public:
    ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text,
                 juce::Colour onColour = col::pink)
        : juce::TextButton (text)
    {
        setClickingTogglesState (true);
        setColour (juce::TextButton::buttonOnColourId, onColour);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

class ParamCombo : public juce::ComboBox
{
public:
    ParamCombo (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
            addItemList (choice->choices, 1);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, *this);
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

//==============================================================================
// A titled, rounded section background.
class Panel : public juce::Component
{
public:
    explicit Panel (juce::String t = {}, juce::Colour accent = col::pink) : title (std::move (t)), accentColour (accent)
    {
        setInterceptsMouseClicks (false, true);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (col::panel.withMultipliedAlpha (col::panelAlpha));
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);

        if (title.isNotEmpty())
        {
            g.setColour (accentColour);
            g.fillRoundedRectangle (r.getX() + 8.0f, r.getY() + 8.0f, 3.0f, 12.0f, 1.5f);
            g.setColour (col::text);
            g.setFont (uiFont (12.5f, true));
            g.drawText (title, (int) r.getX() + 16, (int) r.getY() + 5, 300, 18, juce::Justification::centredLeft);
        }
    }

    // area below the title row
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (8).withTrimmedTop (title.isNotEmpty() ? 20 : 0); }

    juce::String title;
    juce::Colour accentColour;
};

// Lay out components in a row with equal widths.
inline void layoutRow (juce::Rectangle<int> r, std::initializer_list<juce::Component*> comps, int gap = 4)
{
    const int n = (int) comps.size();
    if (n == 0) return;
    const int w = (r.getWidth() - gap * (n - 1)) / n;

    for (auto* c : comps)
    {
        if (c != nullptr)
            c->setBounds (r.removeFromLeft (w));
        r.removeFromLeft (gap);
    }
}

} // namespace zaag::ui
