#pragma once

#include "Theme.h"

namespace zaag::ui
{

// Pop-up editor for the theme and visual effects. Changes are applied live through onChange and
// saved to the settings file.
class LookPanel : public juce::Component, private juce::ChangeListener
{
public:
    std::function<void()> onChange;

    LookPanel()
    {
        auto& lk = look();

        title.setText ("LOOK", juce::dontSendNotification);
        title.setFont (uiFont (15.0f, true));
        title.setColour (juce::Label::textColourId, col::pink);
        addAndMakeVisible (title);

        for (auto& t : builtinThemes())
            themeBox.addItem (t.name, themeBox.getNumItems() + 1);
        themeBox.addItem ("Custom", themeBox.getNumItems() + 1);
        themeBox.setText (lk.theme.name, juce::dontSendNotification);
        themeBox.onChange = [this] { pickTheme (themeBox.getText()); };
        addAndMakeVisible (themeBox);

        for (int i = 0; i < Theme::numColours; ++i)
        {
            auto* b = swatches.add (new Swatch (i));
            b->onClick = [this, i] { selectSwatch (i); };
            addAndMakeVisible (b);
        }

        selector.addChangeListener (this);
        addAndMakeVisible (selector);

        sat.setSliderStyle (juce::Slider::LinearHorizontal);
        sat.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        sat.setRange (0.0, 1.0);
        sat.setValue (lk.theme.bandSaturation, juce::dontSendNotification);
        sat.onValueChange = [this] { look().theme.bandSaturation = (float) sat.getValue(); markCustom(); changed(); };
        addAndMakeVisible (sat);
        satLabel.setText ("BAND COLOURS", juce::dontSendNotification);
        satLabel.setFont (uiFont (10.0f, true));
        satLabel.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (satLabel);

        struct T { const char* text; bool Look::* flag; const char* tip; };
        const T toggles[] = {
            { "Kick glow", &Look::glow, "The window edge glows with every kick" },
            { "Kick shake", &Look::shake, "The interface jolts on every kick (paused while you drag)" },
            { "Background", &Look::background, "Spinning saw blade and sparks in the header / footer" },
            { "Hit scope", &Look::scope, "Waveform of the latest kick in the footer" },
            { "Fancy EQ", &Look::fancyEq, "Glowing EQ curve, peak-hold spectrum and band trails" },
            { "GPU drawing", &Look::gpu, "Render the interface with OpenGL (smoother effects, turn off if your host has trouble)" },
        };

        for (auto& t : toggles)
        {
            auto* b = toggleButtons.add (new juce::ToggleButton (t.text));
            b->setToggleState (lk.*(t.flag), juce::dontSendNotification);
            b->setTooltip (t.tip);
            auto flag = t.flag;
            b->onClick = [this, b, flag] { look().*flag = b->getToggleState(); changed(); };
            addAndMakeVisible (b);
        }

        intensity.setSliderStyle (juce::Slider::LinearHorizontal);
        intensity.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        intensity.setRange (0.0, 1.0);
        intensity.setValue (lk.intensity, juce::dontSendNotification);
        intensity.onValueChange = [this] { look().intensity = (float) intensity.getValue(); changed(); };
        addAndMakeVisible (intensity);
        intensityLabel.setText ("FX INTENSITY", juce::dontSendNotification);
        intensityLabel.setFont (uiFont (10.0f, true));
        intensityLabel.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (intensityLabel);

        selectSwatch (2);
        setSize (390, 520);
    }

    ~LookPanel() override { selector.removeChangeListener (this); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::panel);
        g.setColour (col::dim);
        g.setFont (uiFont (10.0f, true));
        g.drawText ("EFFECTS", effectsHeader, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (26);
        title.setBounds (top.removeFromLeft (70));
        themeBox.setBounds (top);

        r.removeFromTop (8);
        auto sw = r.removeFromTop (40);
        const int w = sw.getWidth() / Theme::numColours;
        for (auto* s : swatches)
            s->setBounds (sw.removeFromLeft (w).reduced (2, 0));

        r.removeFromTop (6);
        selector.setBounds (r.removeFromTop (190));
        r.removeFromTop (4);
        auto sr = r.removeFromTop (22);
        satLabel.setBounds (sr.removeFromLeft (100));
        sat.setBounds (sr);

        r.removeFromTop (10);
        effectsHeader = r.removeFromTop (16);
        auto grid = r.removeFromTop (3 * 26);
        const int cw = grid.getWidth() / 2;
        for (int i = 0; i < toggleButtons.size(); ++i)
            toggleButtons[i]->setBounds (grid.getX() + (i % 2) * cw, grid.getY() + (i / 2) * 26, cw, 24);

        r.removeFromTop (6);
        auto ir = r.removeFromTop (22);
        intensityLabel.setBounds (ir.removeFromLeft (100));
        intensity.setBounds (ir);
    }

private:
    struct Swatch : public juce::Button
    {
        explicit Swatch (int i) : juce::Button (Theme::colourName (i)), index (i) { setTooltip (Theme::colourName (i)); }

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            auto sw = r.removeFromTop (24.0f);
            g.setColour (look().theme.colour (index));
            g.fillRoundedRectangle (sw, 4.0f);
            g.setColour (getToggleState() ? col::text : (over ? col::dim : col::edge));
            g.drawRoundedRectangle (sw, 4.0f, getToggleState() ? 2.0f : 1.0f);
            g.setColour (col::dim);
            g.setFont (uiFont (8.5f, true));
            g.drawText (juce::String (Theme::colourName (index)).toUpperCase(), r, juce::Justification::centred);
        }

        int index;
    };

    void selectSwatch (int i)
    {
        selected = i;
        for (auto* s : swatches)
            s->setToggleState (s->index == i, juce::dontSendNotification);

        ignoreSelector = true;
        selector.setCurrentColour (look().theme.colour (i), juce::dontSendNotification);
        ignoreSelector = false;
        repaint();
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (ignoreSelector)
            return;

        look().theme.colour (selected) = selector.getCurrentColour().withAlpha (1.0f);
        markCustom();
        for (auto* s : swatches)
            s->repaint();
        changed();
    }

    void pickTheme (const juce::String& name)
    {
        for (auto& t : builtinThemes())
            if (t.name == name)
            {
                look().theme = t;
                sat.setValue (t.bandSaturation, juce::dontSendNotification);
                selectSwatch (selected);
                changed();
                return;
            }

        markCustom();
        changed();
    }

    void markCustom()
    {
        look().theme.name = "Custom";
        themeBox.setText ("Custom", juce::dontSendNotification);
    }

    void changed()
    {
        if (onChange)
            onChange();
    }

    juce::Label title, satLabel, intensityLabel;
    juce::ComboBox themeBox;
    juce::OwnedArray<Swatch> swatches;
    juce::ColourSelector selector { juce::ColourSelector::showColourAtTop | juce::ColourSelector::showSliders
                                    | juce::ColourSelector::showColourspace | juce::ColourSelector::editableColour };
    juce::Slider sat, intensity;
    juce::OwnedArray<juce::ToggleButton> toggleButtons;
    juce::Rectangle<int> effectsHeader;
    int selected = 2;
    bool ignoreSelector = false;
};

} // namespace zaag::ui
