#pragma once

#include "EqEditor.h"
#include "ShapeEditor.h"
#include "Widgets.h"

namespace zaag::ui
{

//==============================================================================
// Draws one cycle of a waveform given by a function.
class WaveDisplay : public juce::Component, private juce::Timer
{
public:
    std::function<float (float)> fn;
    std::function<bool()> isOn;
    juce::Colour colour = col::cyan;

    WaveDisplay() { startTimerHz (15); }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        g.setColour (col::bg);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col::grid);
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());

        if (! fn) return;
        const bool on = ! isOn || isOn();
        r = r.reduced (8.0f, 10.0f);
        Path path;
        const int n = (int) r.getWidth();

        for (int i = 0; i <= n; ++i)
        {
            const float ph = (float) i / (float) n;
            const float v = jlimit (-1.2f, 1.2f, fn (ph));
            const float y = r.getCentreY() - v * r.getHeight() * 0.45f;
            if (i == 0) path.startNewSubPath (r.getX(), y);
            else        path.lineTo (r.getX() + (float) i, y);
        }

        g.setColour ((on ? colour : col::dim).withAlpha (on ? 1.0f : 0.5f));
        g.strokePath (path, PathStrokeType (2.0f));
    }

private:
    void timerCallback() override { repaint(); }
};

//==============================================================================
// Grid of sub oscillator shapes bound to the sub_shape parameter.
class ShapeSelector : public juce::Component
{
public:
    explicit ShapeSelector (ZaagProcessor& p)
        : attachment (*p.apvts.getParameter ("sub_shape"), [this] (float v) { current = (int) v; repaint(); }, &p.undoManager)
    {
        attachment.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        for (int i = 0; i < 6; ++i)
        {
            auto cell = cellBounds (i);
            g.setColour (i == current ? col::cyan.withAlpha (0.18f) : col::bg);
            g.fillRoundedRectangle (cell, 4.0f);
            g.setColour (i == current ? col::cyan : col::edge);
            g.drawRoundedRectangle (cell, 4.0f, i == current ? 1.5f : 1.0f);

            auto r = cell.reduced (8.0f, 7.0f);
            Path path;
            for (int x = 0; x <= (int) r.getWidth(); ++x)
            {
                const float ph = (float) x / r.getWidth();
                const float v = jlimit (-1.0f, 1.0f, subWave (i, ph, 0.0f));
                const float y = r.getCentreY() - v * r.getHeight() * 0.5f;
                if (x == 0) path.startNewSubPath (r.getX(), y);
                else        path.lineTo (r.getX() + (float) x, y);
            }
            g.setColour (i == current ? col::cyan : col::dim);
            g.strokePath (path, PathStrokeType (1.5f));
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 6; ++i)
            if (cellBounds (i).contains (e.position))
                attachment.setValueAsCompleteGesture ((float) i);
    }

private:
    juce::Rectangle<float> cellBounds (int i) const
    {
        const float w = (float) getWidth() / 2.0f, h = (float) getHeight() / 3.0f;
        return juce::Rectangle<float> ((float) (i % 2) * w, (float) (i / 2) * h, w, h).reduced (2.0f);
    }

    juce::ParameterAttachment attachment;
    int current = 0;
};

//==============================================================================
// Level envelope under each oscillator.
class OscEnvPanel : public Panel
{
public:
    OscEnvPanel (ZaagProcessor& p, int index, const juce::String& prefix, const juce::String& target, juce::Colour c)
        : Panel ("ENV " + juce::String (index + 1), c),
          onBtn (p.apvts, prefix + "_on", "ON", c.darker (0.3f)),
          loopBtn (p.apvts, prefix + "_loop", "LOOP", c.darker (0.3f)),
          len (p.apvts, prefix + "_len"),
          editor (p, index, c),
          prefixId (prefix), proc (p)
    {
        linked.setText ("LINKED > " + target, juce::dontSendNotification);
        linked.setFont (uiFont (9.5f, true));
        linked.setColour (juce::Label::textColourId, col::dim);
        resetBtn.onClick = [this] { editor.resetToDefault(); };

        for (auto* comp : { (juce::Component*) &onBtn, (juce::Component*) &loopBtn, (juce::Component*) &len,
                            (juce::Component*) &editor, (juce::Component*) &linked, (juce::Component*) &resetBtn })
            addAndMakeVisible (comp);

        onBtn.onStateChange = [this] { editor.setActive (onBtn.getToggleState()); };
        editor.setActive (onBtn.getToggleState());
        hint.setText ("Double-click: add   Right-click: remove   Drag diamonds: curve   Shift-drag: snap", juce::dontSendNotification);
        hint.setFont (uiFont (9.0f));
        hint.setColour (juce::Label::textColourId, col::dim.withAlpha (0.7f));
        addAndMakeVisible (hint);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (20);
        top.removeFromLeft (56);
        linked.setBounds (top.removeFromLeft (130));
        onBtn.setBounds (top.removeFromRight (40));
        auto row = r.removeFromTop (26).withTrimmedTop (4);
        len.setBounds (row.removeFromLeft (70));
        row.removeFromLeft (6);
        loopBtn.setBounds (row.removeFromLeft (52));
        resetBtn.setBounds (row.removeFromRight (56));
        hint.setBounds (r.removeFromBottom (14));
        r.removeFromTop (4);
        editor.setBounds (r);
    }

private:
    ParamToggle onBtn, loopBtn;
    ParamCombo len;
    ShapeEditor editor;
    juce::Label linked, hint;
    juce::TextButton resetBtn { "RESET" };
    juce::String prefixId;
    ZaagProcessor& proc;
};

//==============================================================================
// One of the four looping FX envelopes, with a button to add a destination.
class FxEnvPanel : public Panel
{
public:
    FxEnvPanel (ZaagProcessor& p, int index)
        : Panel ("ENV " + juce::String (index + 1), envColour (index)),
          loopBtn (p.apvts, "fxenv" + juce::String (index + 1) + "_loop", "LOOP", envColour (index).darker (0.4f)),
          len (p.apvts, "fxenv" + juce::String (index + 1) + "_len"),
          editor (p, ShpFx1 + index, envColour (index)),
          proc (p), envIndex (index)
    {
        addBtn.setTooltip ("Add a modulation destination for this envelope");
        addBtn.onClick = [this]
        {
            juce::Component::SafePointer<FxEnvPanel> safe (this);
            buildDestinationMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn), [safe] (int r)
            {
                if (safe != nullptr && r > 0)
                    safe->proc.addRoute (safe->envIndex, r - 1, 0.5f);
            });
        };
        resetBtn.onClick = [this] { editor.resetToDefault(); };

        for (auto* comp : { (juce::Component*) &loopBtn, (juce::Component*) &len, (juce::Component*) &editor,
                            (juce::Component*) &addBtn, (juce::Component*) &resetBtn })
            addAndMakeVisible (comp);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (20);
        top.removeFromLeft (46);
        resetBtn.setBounds (top.removeFromRight (46));
        top.removeFromRight (3);
        addBtn.setBounds (top.removeFromRight (44));
        top.removeFromRight (3);
        loopBtn.setBounds (top.removeFromRight (44));
        top.removeFromRight (3);
        len.setBounds (top.removeFromRight (64));
        r.removeFromTop (4);
        editor.setBounds (r);
    }

private:
    ParamToggle loopBtn;
    ParamCombo len;
    ShapeEditor editor;
    juce::TextButton addBtn { "+ DST" }, resetBtn { "RESET" };
    ZaagProcessor& proc;
    int envIndex;
};

//==============================================================================
// List of active modulation routes.
class RoutesPanel : public Panel, private juce::Timer
{
public:
    explicit RoutesPanel (ZaagProcessor& p) : Panel ("DESTINATIONS", col::cyan), proc (p)
    {
        empty.setText ("No routes yet.\n\nUse \"+ DST\" on an envelope, or right-click an EQ band > Modulate with.",
                       juce::dontSendNotification);
        empty.setFont (uiFont (11.0f));
        empty.setColour (juce::Label::textColourId, col::dim);
        empty.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (empty);
        viewport.setViewedComponent (&holder, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (6);
        addAndMakeVisible (viewport);
        startTimerHz (8);
        timerCallback();
    }

    void resized() override
    {
        auto r = content();
        empty.setBounds (r);
        viewport.setBounds (r);
        holder.setSize (r.getWidth() - 8, (int) rows.size() * 38);

        auto hr = holder.getLocalBounds();
        for (auto& row : rows)
            row->setBounds (hr.removeFromTop (38));
    }

private:
    struct Row : public juce::Component
    {
        Row (ZaagProcessor& p, int s) : proc (p), slot (s),
              amount (p.apvts, routeId (s, "amt"), "", envColour ((int) p.getParam (routeId (s, "src")) - 1), 0)
        {
            const int src = (int) p.getParam (routeId (s, "src"));
            const int dst = (int) p.getParam (routeId (s, "dst"));
            env = src - 1;
            name.setText ("E" + juce::String (src) + "  >  " + getDests()[(size_t) juce::jlimit (0, (int) getDests().size() - 1, dst)].name,
                          juce::dontSendNotification);
            name.setFont (uiFont (10.5f, true));
            name.setColour (juce::Label::textColourId, envColour (env));
            remove.onClick = [this] { proc.undoManager.beginNewTransaction(); proc.removeRoute (slot); };
            addAndMakeVisible (name);
            addAndMakeVisible (amount);
            addAndMakeVisible (remove);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 1);
            auto top = r.removeFromTop (16);
            remove.setBounds (top.removeFromRight (18));
            name.setBounds (top);
            amount.setBounds (r);
        }

        ZaagProcessor& proc;
        int slot, env = 0;
        juce::Label name;
        HSlider amount;
        juce::TextButton remove { "x" };
    };

    void timerCallback() override
    {
        juce::String sig;
        for (int s = 0; s < numRoutes; ++s)
            sig << (int) proc.getParam (routeId (s, "src")) << ":" << (int) proc.getParam (routeId (s, "dst")) << ",";

        if (sig == signature)
            return;

        signature = sig;
        rows.clear();

        for (int s = 0; s < numRoutes; ++s)
            if ((int) proc.getParam (routeId (s, "src")) > 0)
                holder.addAndMakeVisible (*rows.emplace_back (std::make_unique<Row> (proc, s)));

        empty.setVisible (rows.empty());
        resized();
    }

    ZaagProcessor& proc;
    juce::String signature;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Label empty;
    juce::Viewport viewport;
    juce::Component holder;
};

} // namespace zaag::ui
