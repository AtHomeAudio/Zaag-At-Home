#pragma once

#include "../PluginProcessor.h"
#include "Widgets.h"

namespace zaag::ui
{

// Breakpoint editor for envelopes and the waveshaper transfer curve.
//   double-click: add point   right-click: remove point
//   drag point: move           drag diamond: bend segment
class ShapeEditor : public juce::Component, private juce::ValueTree::Listener, private juce::Timer
{
public:
    ShapeEditor (ZaagProcessor& p, int id, juce::Colour c, bool shaperMode = false)
        : proc (p), shapeId (id), colour (c), isShaper (shaperMode)
    {
        tree = proc.getShapesTree();
        tree.addListener (this);
        pts = proc.getShape (shapeId);
        startTimerHz (30);
    }

    ~ShapeEditor() override { tree.removeListener (this); }

    void setActive (bool a)
    {
        active = a;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const auto area = plotArea();

        g.setColour (col::bg);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);

        g.setColour (col::grid);
        for (int i = 1; i < 4; ++i)
        {
            const float gx = area.getX() + area.getWidth() * (float) i / 4.0f;
            const float gy = area.getY() + area.getHeight() * (float) i / 4.0f;
            g.drawVerticalLine ((int) gx, area.getY(), area.getBottom());
            g.drawHorizontalLine ((int) gy, area.getX(), area.getRight());
        }

        if (isShaper)
        {
            g.setColour (col::dim.withAlpha (0.35f));
            g.drawLine ({ area.getBottomLeft(), area.getTopRight() }, 1.0f);
        }

        const auto c = active ? colour : colour.withSaturation (0.15f).withAlpha (0.6f);

        Path line;
        const int steps = jmax (32, (int) area.getWidth());
        for (int i = 0; i <= steps; ++i)
        {
            const float x = (float) i / (float) steps;
            const auto pt = toScreen ({ x, evalShape (pts, x) });
            if (i == 0) line.startNewSubPath (pt);
            else        line.lineTo (pt);
        }

        if (! isShaper)
        {
            Path fill (line);
            fill.lineTo (area.getBottomRight());
            fill.lineTo (area.getBottomLeft());
            fill.closeSubPath();
            g.setGradientFill (ColourGradient (c.withAlpha (0.35f), area.getX(), area.getY(), c.withAlpha (0.02f), area.getX(), area.getBottom(), false));
            g.fillPath (fill);
        }

        g.setColour (c);
        g.strokePath (line, PathStrokeType (2.0f));

        // segment curve handles
        for (size_t i = 0; i + 1 < pts.size(); ++i)
        {
            const auto d = diamondPos ((int) i);
            Path dm;
            dm.addRectangle (-3.0f, -3.0f, 6.0f, 6.0f);
            dm.applyTransform (AffineTransform::rotation (MathConstants<float>::pi / 4.0f).translated (d));
            g.setColour (col::text.withAlpha ((int) i == hoverDiamond ? 0.9f : 0.35f));
            g.fillPath (dm);
        }

        for (size_t i = 0; i < pts.size(); ++i)
        {
            const auto sp = toScreen ({ pts[i].x, pts[i].y });
            const bool hl = (int) i == hoverPoint || (int) i == dragPoint;
            g.setColour (col::bg);
            g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (sp));
            g.setColour (hl ? Colours::white : c);
            g.drawEllipse (Rectangle<float> (hl ? 10.0f : 8.0f, hl ? 10.0f : 8.0f).withCentre (sp), 2.0f);
        }

        const float ph = shapeId < (int) proc.envPlayhead.size() && ! isShaper ? proc.envPlayhead[(size_t) shapeId].load() : -1.0f;
        if (ph >= 0.0f && active)
        {
            const float px = area.getX() + ph * area.getWidth();
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawVerticalLine ((int) px, area.getY(), area.getBottom());
            g.setColour (Colours::white);
            g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (toScreen ({ ph, evalShape (pts, ph) })));
        }

        if (isShaper)
        {
            g.setColour (col::dim);
            g.setFont (uiFont (9.5f));
            g.drawText ("INPUT LEVEL", getLocalBounds().removeFromBottom (12), Justification::centred);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        hoverPoint = hitPoint (e.position);
        hoverDiamond = hoverPoint < 0 ? hitDiamond (e.position) : -1;
        repaint();
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hoverPoint = hoverDiamond = -1;
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        proc.undoManager.beginNewTransaction();
        dragPoint = hitPoint (e.position);
        dragDiamond = dragPoint < 0 ? hitDiamond (e.position) : -1;

        if (e.mods.isPopupMenu())
        {
            if (dragPoint > 0 && dragPoint < (int) pts.size() - 1)
            {
                pts.erase (pts.begin() + dragPoint);
                commit();
            }
            dragPoint = dragDiamond = -1;
            return;
        }

        if (dragDiamond >= 0)
            dragStartCurve = pts[(size_t) dragDiamond].curve;

        dragStartY = e.position.y;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragPoint >= 0)
        {
            auto v = fromScreen (e.position);
            auto& pt = pts[(size_t) dragPoint];
            const bool endpoint = dragPoint == 0 || dragPoint == (int) pts.size() - 1;

            if (! endpoint)
            {
                const float lo = pts[(size_t) dragPoint - 1].x + 0.001f;
                const float hi = pts[(size_t) dragPoint + 1].x - 0.001f;
                pt.x = juce::jlimit (lo, juce::jmax (lo, hi), v.x);
            }

            pt.y = juce::jlimit (0.0f, 1.0f, v.y);

            if (e.mods.isShiftDown()) // snap to 1/8 grid
            {
                pt.y = std::round (pt.y * 8.0f) / 8.0f;
                if (! endpoint)
                    pt.x = juce::jlimit (pts[(size_t) dragPoint - 1].x + 0.001f, pts[(size_t) dragPoint + 1].x - 0.001f, std::round (pt.x * 16.0f) / 16.0f);
            }

            commit();
        }
        else if (dragDiamond >= 0)
        {
            const auto& a = pts[(size_t) dragDiamond];
            const auto& b = pts[(size_t) dragDiamond + 1];
            const float delta = (dragStartY - e.position.y) / (float) juce::jmax (40, getHeight()) * 2.5f;
            const float dir = b.y >= a.y ? -1.0f : 1.0f;
            pts[(size_t) dragDiamond].curve = juce::jlimit (-1.0f, 1.0f, dragStartCurve + delta * dir);
            commit();
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragPoint = dragDiamond = -1;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int hp = hitPoint (e.position);

        if (hp >= 0)
            return;

        const int hd = hitDiamond (e.position);
        if (hd >= 0) // reset bend
        {
            pts[(size_t) hd].curve = 0.0f;
            commit();
            return;
        }

        auto v = fromScreen (e.position);
        ShapePoint np { juce::jlimit (0.001f, 0.999f, v.x), juce::jlimit (0.0f, 1.0f, v.y), 0.0f };
        pts.push_back (np);
        sanitiseShape (pts);
        commit();
    }

    void resetToDefault()
    {
        proc.undoManager.beginNewTransaction();
        pts = defaultShape (shapeId);
        commit();
    }

private:
    juce::Rectangle<float> plotArea() const
    {
        auto r = getLocalBounds().toFloat().reduced (7.0f);
        if (isShaper)
            r.removeFromBottom (10.0f);
        return r;
    }

    juce::Point<float> toScreen (juce::Point<float> v) const
    {
        const auto a = plotArea();
        return { a.getX() + v.x * a.getWidth(), a.getBottom() - v.y * a.getHeight() };
    }

    juce::Point<float> fromScreen (juce::Point<float> s) const
    {
        const auto a = plotArea();
        return { (s.x - a.getX()) / a.getWidth(), (a.getBottom() - s.y) / a.getHeight() };
    }

    juce::Point<float> diamondPos (int i) const
    {
        const float mx = 0.5f * (pts[(size_t) i].x + pts[(size_t) i + 1].x);
        return toScreen ({ mx, evalShape (pts, mx) });
    }

    int hitPoint (juce::Point<float> pos) const
    {
        for (int i = (int) pts.size() - 1; i >= 0; --i)
            if (toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y }).getDistanceFrom (pos) < 8.0f)
                return i;
        return -1;
    }

    int hitDiamond (juce::Point<float> pos) const
    {
        for (int i = 0; i + 1 < (int) pts.size(); ++i)
            if (diamondPos (i).getDistanceFrom (pos) < 7.0f)
                return i;
        return -1;
    }

    void commit()
    {
        proc.setShape (shapeId, pts);
        repaint();
    }

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& prop) override
    {
        if (prop.toString() == shapeKey (shapeId) && dragPoint < 0 && dragDiamond < 0)
        {
            pts = proc.getShape (shapeId);
            repaint();
        }
    }

    void valueTreeRedirected (juce::ValueTree&) override
    {
        pts = proc.getShape (shapeId);
        repaint();
    }

    void timerCallback() override
    {
        // reload after state changes (preset load replaces the tree)
        if (tree != proc.getShapesTree())
        {
            tree.removeListener (this);
            tree = proc.getShapesTree();
            tree.addListener (this);
            pts = proc.getShape (shapeId);
        }

        if (! isShaper)
            repaint();
    }

    ZaagProcessor& proc;
    int shapeId;
    juce::Colour colour;
    bool isShaper;
    bool active = true;
    juce::ValueTree tree;
    ShapePoints pts;

    int hoverPoint = -1, hoverDiamond = -1, dragPoint = -1, dragDiamond = -1;
    float dragStartCurve = 0.0f, dragStartY = 0.0f;
};

} // namespace zaag::ui
