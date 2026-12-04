#pragma once

#include "../PluginProcessor.h"
#include "Theme.h"

namespace zaag::ui
{

// Path of a circular saw blade (own artwork): toothed rim, arbour hole and a few gullet slots.
inline juce::Path sawBladePath (juce::Point<float> c, float radius, int teeth = 24)
{
    juce::Path p;
    const float inner = radius * 0.86f;

    for (int i = 0; i < teeth; ++i)
    {
        const float a0 = juce::MathConstants<float>::twoPi * (float) i / (float) teeth;
        const float a1 = a0 + juce::MathConstants<float>::twoPi * 0.62f / (float) teeth;
        const float a2 = a0 + juce::MathConstants<float>::twoPi / (float) teeth;
        auto pt = [&] (float r, float a) { return c + juce::Point<float> (r * std::sin (a), -r * std::cos (a)); };

        if (i == 0) p.startNewSubPath (pt (inner, a0));
        else        p.lineTo (pt (inner, a0));
        p.lineTo (pt (radius, a1));
        p.lineTo (pt (inner, a2));
    }

    p.closeSubPath();
    p.addEllipse (juce::Rectangle<float> (radius * 0.36f, radius * 0.36f).withCentre (c));

    for (int i = 0; i < 4; ++i)
    {
        const float a = juce::MathConstants<float>::halfPi * (float) i + 0.4f;
        juce::Path slot;
        slot.addRoundedRectangle (-radius * 0.05f, -radius * 0.62f, radius * 0.1f, radius * 0.3f, radius * 0.05f);
        slot.applyTransform (juce::AffineTransform::rotation (a).translated (c));
        p.addPath (slot);
    }

    p.setUsingNonZeroWinding (false);
    return p;
}

//==============================================================================
// Animated backdrop. Only the header and footer strips are animated (they're where the backdrop
// is visible), which keeps the cost low: the panels in between are not repainted every frame.
class VfxBackground : public juce::Component
{
public:
    VfxBackground() { setInterceptsMouseClicks (false, false); }

    juce::Rectangle<int> header, footer;   // animated regions
    juce::Point<float> bladeCentre { 60.0f, 30.0f };

    void tick (float dt, float hitEnergy, bool newHit)
    {
        auto& lk = look();
        if (! lk.background)
            return;

        const float speed = 0.25f + 6.0f * hitEnergy * lk.intensity;
        angle += dt * speed;

        auto& rng = juce::Random::getSystemRandom();

        if (newHit)
            for (int i = 0; i < (int) (10 + 30 * lk.intensity); ++i)
            {
                const float a = rng.nextFloat() * juce::MathConstants<float>::twoPi;
                const float v = 120.0f + rng.nextFloat() * 420.0f;
                sparks.push_back ({ bladeCentre + juce::Point<float> (std::sin (a), -std::cos (a)) * 24.0f,
                                    { v * std::abs (std::cos (a)) + 60.0f, -v * 0.3f * std::sin (a) }, 1.0f, 1.0f + rng.nextFloat() * 2.0f, true });
            }

        // slow drifting dust in the footer
        if (rng.nextFloat() < dt * 6.0f * lk.intensity && footer.getWidth() > 0)
            sparks.push_back ({ { (float) footer.getX() + rng.nextFloat() * (float) footer.getWidth(), (float) footer.getBottom() },
                                { (rng.nextFloat() - 0.5f) * 20.0f, -15.0f - rng.nextFloat() * 25.0f }, 1.0f, 1.0f + rng.nextFloat() * 1.5f, false });

        for (auto& s : sparks)
        {
            s.pos += s.vel * dt;
            s.vel.y += (s.hot ? 260.0f : -2.0f) * dt;
            s.vel *= s.hot ? 0.985f : 1.0f;
            s.life -= dt * (s.hot ? 1.4f : 0.25f);
        }

        sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.life <= 0.0f; }), sparks.end());
        if (sparks.size() > 400)
            sparks.erase (sparks.begin(), sparks.begin() + (ptrdiff_t) (sparks.size() - 400));

        glowAmt = hitEnergy;
        repaint (header);
        repaint (footer);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto& lk = look();
        g.fillAll (col::bg);

        if (! lk.background)
            return;

        const auto b = getLocalBounds().toFloat();

        // faint accent wash from the bottom
        g.setGradientFill (ColourGradient (col::pink.withAlpha (0.05f + 0.08f * glowAmt * lk.intensity), b.getCentreX(), b.getBottom(),
                                           Colours::transparentBlack, b.getCentreX(), b.getBottom() - b.getHeight() * 0.6f, true));
        g.fillRect (b);

        // spinning blade behind the title
        const auto blade = sawBladePath ({ 0, 0 }, 26.0f);
        g.setColour (col::pink.withAlpha (0.16f + 0.3f * glowAmt * lk.intensity));
        g.fillPath (blade, AffineTransform::rotation (angle).translated (bladeCentre));
        g.setColour (col::pink.withAlpha (0.35f));
        g.strokePath (blade, PathStrokeType (1.0f), AffineTransform::rotation (angle).translated (bladeCentre));

        for (auto& s : sparks)
        {
            const auto c = s.hot ? col::yellow.interpolatedWith (col::pink, 1.0f - s.life) : col::dim;
            g.setColour (c.withAlpha (jlimit (0.0f, 1.0f, s.life) * (s.hot ? 0.9f : 0.35f)));
            if (s.hot)
                g.drawLine (s.pos.x, s.pos.y, s.pos.x - s.vel.x * 0.02f, s.pos.y - s.vel.y * 0.02f, s.size);
            else
                g.fillEllipse (Rectangle<float> (s.size, s.size).withCentre (s.pos));
        }
    }

private:
    struct Spark
    {
        juce::Point<float> pos, vel;
        float life, size;
        bool hot;
    };

    std::vector<Spark> sparks;
    float angle = 0.0f, glowAmt = 0.0f;
};

//==============================================================================
// Accent glow around the window edge that pumps with the kick. Only the edge strips are repainted.
class GlowOverlay : public juce::Component
{
public:
    GlowOverlay() { setInterceptsMouseClicks (false, false); }

    void setLevel (float l)
    {
        l = juce::jlimit (0.0f, 1.0f, l);
        if (std::abs (l - level) < 0.004f)
            return;

        level = l;
        const int t = thickness;
        repaint (0, 0, getWidth(), t);
        repaint (0, getHeight() - t, getWidth(), t);
        repaint (0, 0, t, getHeight());
        repaint (getWidth() - t, 0, t, getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        if (level < 0.005f)
            return;

        const auto b = getLocalBounds().toFloat();
        const float t = (float) thickness;
        const auto c = col::pink.withAlpha (0.55f * level);
        const auto z = col::pink.withAlpha (0.0f);

        g.setGradientFill (ColourGradient (c, 0, b.getY(), z, 0, b.getY() + t, false));
        g.fillRect (b.withHeight (t));
        g.setGradientFill (ColourGradient (c, 0, b.getBottom(), z, 0, b.getBottom() - t, false));
        g.fillRect (b.withTrimmedTop (b.getHeight() - t));
        g.setGradientFill (ColourGradient (c, b.getX(), 0, z, b.getX() + t, 0, false));
        g.fillRect (b.withWidth (t));
        g.setGradientFill (ColourGradient (c, b.getRight(), 0, z, b.getRight() - t, 0, false));
        g.fillRect (b.withTrimmedLeft (b.getWidth() - t));
    }

    int thickness = 22;

private:
    float level = 0.0f;
};

//==============================================================================
// Oscilloscope of the most recent kick, from the moment the note was triggered.
class HitScope : public juce::Component
{
public:
    explicit HitScope (ZaagProcessor& p) : proc (p) {}

    void poll()
    {
        const int len = proc.hitLen.load (std::memory_order_acquire);
        const int hits = proc.hitCounter.load (std::memory_order_acquire);
        if (len != lastLen || hits != lastHits)
        {
            lastLen = len;
            lastHits = hits;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (col::panel.withMultipliedAlpha (0.9f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);

        g.setColour (col::grid);
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 4.0f, r.getRight() - 4.0f);

        const double sr = proc.getCurrentSampleRate() > 0 ? proc.getCurrentSampleRate() : 44100.0;
        const int window = juce::jmin (ZaagProcessor::hitBufSize, (int) (sr * 0.45));
        const int len = juce::jmin (proc.hitLen.load (std::memory_order_acquire), window);

        g.setColour (col::dim);
        g.setFont (uiFont (9.0f, true));
        g.drawText ("LAST HIT", r.reduced (6.0f, 3.0f), Justification::topLeft);

        if (len < 8)
            return;

        auto plot = r.reduced (4.0f, 6.0f);
        const int cols = (int) plot.getWidth();
        const float spp = (float) window / (float) cols;
        const float mid = plot.getCentreY(), half = plot.getHeight() * 0.5f;

        Path wave;
        bool started = false;
        std::vector<std::pair<float, float>> mm;
        mm.reserve ((size_t) cols);

        for (int x = 0; x < cols; ++x)
        {
            const int s0 = (int) ((float) x * spp), s1 = juce::jmin (len, (int) ((float) (x + 1) * spp));
            if (s0 >= len)
                break;

            float lo = 1.0f, hi = -1.0f;
            for (int i = s0; i < juce::jmax (s0 + 1, s1); ++i)
            {
                const float v = proc.hitBuf[(size_t) i];
                lo = juce::jmin (lo, v);
                hi = juce::jmax (hi, v);
            }
            mm.push_back ({ lo, hi });
        }

        for (size_t x = 0; x < mm.size(); ++x)
        {
            const float px = plot.getX() + (float) x;
            const float y = mid - juce::jlimit (-1.0f, 1.0f, mm[x].second) * half;
            if (! started) { wave.startNewSubPath (px, y); started = true; }
            else           wave.lineTo (px, y);
        }
        for (size_t x = mm.size(); x-- > 0;)
            wave.lineTo (plot.getX() + (float) x, mid - juce::jlimit (-1.0f, 1.0f, mm[x].first) * half);
        wave.closeSubPath();

        if (look().fancyEq)
        {
            g.setColour (col::pink.withAlpha (0.18f));
            g.strokePath (wave, PathStrokeType (3.0f));
        }

        g.setGradientFill (ColourGradient (col::pink, plot.getX(), 0, col::yellow, plot.getRight(), 0, false));
        g.fillPath (wave);
    }

private:
    ZaagProcessor& proc;
    int lastLen = -1, lastHits = -1;
};

} // namespace zaag::ui
