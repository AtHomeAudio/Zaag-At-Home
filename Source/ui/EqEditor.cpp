#include "EqEditor.h"

namespace zaag::ui
{

juce::PopupMenu buildDestinationMenu()
{
    juce::PopupMenu root;
    const auto& dests = getDests();

    for (int e : { MainEq, PreEq, PostEq })
    {
        juce::PopupMenu eqMenu;

        for (int b = 0; b < eqDefs()[(size_t) e].numBands; ++b)
        {
            juce::PopupMenu bandMenu;
            bandMenu.addItem (findDest (DestKind::EqFreq, e, b) + 1, "Freq");
            bandMenu.addItem (findDest (DestKind::EqGain, e, b) + 1, "Gain");
            bandMenu.addItem (findDest (DestKind::EqQ, e, b) + 1, "Q");
            eqMenu.addSubMenu ("Band " + juce::String (b + 1), bandMenu);
        }

        root.addSubMenu (eqDefs()[(size_t) e].name, eqMenu);
    }

    juce::PopupMenu other;
    for (size_t i = 0; i < dests.size(); ++i)
        if (dests[i].eq < 0)
            other.addItem ((int) i + 1, dests[i].name);

    root.addSubMenu ("Synth / FX", other);
    return root;
}

//==============================================================================
EqEditor::EqEditor (ZaagProcessor& p, int eqIndex, int tapIndex)
    : proc (p), eq (eqIndex), tap (tapIndex)
{
    fftData.assign (4096, 0.0f);
    window.resize (2048);
    for (size_t i = 0; i < window.size(); ++i)
        window[i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 2047.0f);
    specDb.assign (1025, -120.0f);
    peakDb.assign (1025, -120.0f);
    startTimerHz (60);
}

EqEditor::~EqEditor()
{
    if (capturing)
        proc.capturingBand.store (-1);
}

void EqEditor::setEq (int eqIndex)
{
    eq = eqIndex;
    selected = juce::jmin (selected, numBands() - 1);
    repaint();
    if (onBandSelected) onBandSelected (selected);
}

void EqEditor::select (int band)
{
    selected = band;
    repaint();
    if (onBandSelected) onBandSelected (band);
}

float EqEditor::xForFreq (float f) const
{
    const auto p = plot();
    return p.getX() + p.getWidth() * std::log (juce::jmax (1.0f, f) / 20.0f) / std::log (1000.0f);
}

float EqEditor::freqForX (float x) const
{
    const auto p = plot();
    return 20.0f * std::pow (1000.0f, (x - p.getX()) / p.getWidth());
}

float EqEditor::yForDb (float db) const
{
    const auto p = plot();
    return p.getCentreY() - db / dbRange() * p.getHeight() * 0.5f;
}

float EqEditor::dbForY (float y) const
{
    const auto p = plot();
    return (p.getCentreY() - y) / (p.getHeight() * 0.5f) * dbRange();
}

juce::RangedAudioParameter* EqEditor::param (int b, const char* field) const
{
    return proc.apvts.getParameter (bandId (eq, b, field));
}

float EqEditor::paramValue (int b, const char* field) const
{
    return proc.getParam (bandId (eq, b, field));
}

void EqEditor::setParamValue (int b, const char* field, float v)
{
    if (auto* prm = param (b, field))
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

BandSettings EqEditor::liveSettings (int b) const
{
    BandSettings s;
    s.on = paramValue (b, "on") > 0.5f;
    s.type = (int) paramValue (b, "type");
    s.slope = (int) paramValue (b, "slope");
    s.spread = paramValue (b, "spread");
    s.teeth = paramValue (b, "teeth");
    s.mix = paramValue (b, "mix");

    const auto& lv = proc.live[(size_t) eq][(size_t) b];
    s.freq = lv.freq.load();
    s.gainDb = lv.gain.load();
    s.q = lv.q.load();

    // when the user is dragging, show the parameter directly so it feels immediate
    if (b == dragBand || (capturing && b == proc.capturingBand.load()))
    {
        s.freq = paramValue (b, "freq");
        s.gainDb = paramValue (b, "gain");
        s.q = paramValue (b, "q");
    }

    return s;
}

juce::Point<float> EqEditor::bandPos (int b) const
{
    const auto s = liveSettings (b);
    const float db = typeUsesGain ((EqType) s.type) ? s.gainDb : 0.0f;
    const auto p = plot();
    return { xForFreq (s.freq), juce::jlimit (p.getY(), p.getBottom(), yForDb (db)) };
}

int EqEditor::hitBand (juce::Point<float> pos) const
{
    int best = -1;
    float bestD = 11.0f;

    for (int b = 0; b < numBands(); ++b)
    {
        const float d = bandPos (b).getDistanceFrom (pos);
        if (d < bestD)
        {
            bestD = d;
            best = b;
        }
    }

    return best;
}

//==============================================================================
void EqEditor::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto p = plot();
    const double sr = proc.getCurrentSampleRate() > 0 ? proc.getCurrentSampleRate() : 44100.0;

    g.setColour (col::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);

    // grid
    g.setFont (uiFont (9.5f));
    for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        const float x = xForFreq (f);
        g.setColour (col::grid);
        g.drawVerticalLine ((int) x, p.getY(), p.getBottom());
        g.setColour (col::dim);
        const String t = f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f);
        g.drawText (t, Rectangle<float> (x - 15.0f, p.getBottom() + 1.0f, 30.0f, 12.0f), Justification::centred);
    }

    float step = range48 ? 12.0f : 6.0f;
    if (p.getHeight() < 160.0f)
        step *= 2.0f;
    for (float db = -dbRange(); db <= dbRange() + 0.1f; db += step)
    {
        const float y = yForDb (db);
        g.setColour (std::abs (db) < 0.1f ? col::edge.brighter (0.25f) : col::grid);
        g.drawHorizontalLine ((int) y, p.getX(), p.getRight());
        g.setColour (col::dim);
        g.drawText ((db > 0 ? "+" : "") + String ((int) db), Rectangle<float> (2.0f, y - 6.0f, 26.0f, 12.0f), Justification::centredLeft);
    }

    // spectrum
    if (showSpectrum)
    {
        const float top = tap == 0 ? 30.0f : 6.0f, bottom = top - 96.0f;
        const float binHz = (float) sr / 2048.0f;
        Path spec;
        spec.startNewSubPath (p.getX(), p.getBottom());

        for (float x = p.getX(); x <= p.getRight(); x += 2.0f)
        {
            const float f = freqForX (x);
            const float bin = f / binHz;
            const int i0 = jlimit (0, 1023, (int) bin);
            const float fr = jlimit (0.0f, 1.0f, bin - (float) i0);
            const float db = specDb[(size_t) i0] * (1.0f - fr) + specDb[(size_t) i0 + 1] * fr;
            const float y = jmap (jlimit (bottom, top, db), bottom, top, p.getBottom(), p.getY());
            spec.lineTo (x, y);
        }

        spec.lineTo (p.getRight(), p.getBottom());
        spec.closeSubPath();
        g.setGradientFill (ColourGradient (col::yellow.withAlpha (0.22f), 0, p.getY(), col::pink.withAlpha (0.08f), 0, p.getBottom(), false));
        g.fillPath (spec);

        if (look().fancyEq)
        {
            Path hold;
            bool holdOpen = false;
            for (float x = p.getX(); x <= p.getRight(); x += 2.0f)
            {
                // max over the bins this step covers: a smooth envelope instead of picking random bins
                const float b0 = freqForX (x) / binHz, b1 = freqForX (x + 2.0f) / binHz;
                const int i0 = jlimit (0, 1024, (int) b0), i1 = jlimit (i0, 1024, (int) std::ceil (b1));
                float db = -200.0f;
                for (int i = i0; i <= i1; ++i)
                    db = jmax (db, peakDb[(size_t) i]);
                if (db <= bottom + 1.0f)
                {
                    holdOpen = false; // nothing there: don't draw along the floor
                    continue;
                }
                const float y = jmap (jlimit (bottom, top, db), bottom, top, p.getBottom(), p.getY());
                if (! holdOpen) hold.startNewSubPath (x, y);
                else            hold.lineTo (x, y);
                holdOpen = true;
            }
            g.setColour (col::yellow.withAlpha (0.3f));
            g.strokePath (hold, PathStrokeType (1.0f, PathStrokeType::curved));
        }
    }

    // band designs
    std::vector<BandDesign> designs;
    for (int b = 0; b < numBands(); ++b)
        designs.push_back (designBand (liveSettings (b), sr));

    auto curveFor = [&] (auto&& magAt)
    {
        Path path;
        for (float x = p.getX(); x <= p.getRight(); x += 1.5f)
        {
            const float db = (float) (20.0 * std::log10 (jmax (1.0e-9, (double) magAt (freqForX (x)))));
            const float y = jlimit (p.getY() - 2.0f, p.getBottom() + 2.0f, yForDb (db));
            if (x == p.getX()) path.startNewSubPath (x, y);
            else               path.lineTo (x, y);
        }
        return path;
    };

    // selected band fill
    if (selected >= 0 && selected < numBands())
    {
        auto path = curveFor ([&] (float f) { return bandMagnitude (designs[(size_t) selected], f, sr); });
        Path fill (path);
        fill.lineTo (p.getRight(), yForDb (0));
        fill.lineTo (p.getX(), yForDb (0));
        fill.closeSubPath();
        g.setColour (bandColour (selected).withAlpha (0.18f));
        g.fillPath (fill);
    }

    // composite
    {
        auto path = curveFor ([&] (float f)
        {
            double m = 1.0;
            for (auto& d : designs)
                m *= bandMagnitude (d, f, sr);
            return m;
        });

        ColourGradient grad (bandColour (0), p.getX(), 0, bandColour (6), p.getRight(), 0, false);
        grad.addColour (0.35, bandColour (2));
        grad.addColour (0.6, bandColour (3));
        grad.addColour (0.8, bandColour (4));

        if (look().fancyEq)
        {
            const float boost = 1.0f + 1.5f * hitFlash * look().intensity;

            Path fill (path);
            fill.lineTo (p.getRight(), yForDb (0));
            fill.lineTo (p.getX(), yForDb (0));
            fill.closeSubPath();
            auto fg = grad;
            fg.multiplyOpacity (jmin (1.0f, 0.07f * boost));
            g.setGradientFill (fg);
            g.fillPath (fill);

            static constexpr std::pair<float, float> glowPasses[] = { { 12.0f, 0.06f }, { 7.0f, 0.12f }, { 4.0f, 0.22f } }; // width, opacity
            for (auto [w, a] : glowPasses)
            {
                auto gg = grad;
                gg.multiplyOpacity (jmin (1.0f, a * boost));
                g.setGradientFill (gg);
                g.strokePath (path, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }

        g.setGradientFill (grad);
        g.strokePath (path, PathStrokeType (2.2f));
    }

    // trails of modulated bands
    if (look().fancyEq)
    {
        for (int b = 0; b < numBands(); ++b)
        {
            if (paramValue (b, "on") < 0.5f)
                continue;

            const int n = trailCount[(size_t) b];
            for (int k = 0; k < n; ++k)
            {
                const auto& tp = trails[(size_t) b][(size_t) ((trailHead[(size_t) b] - 1 - k + 16) % 16)];
                const float a = 0.5f * (1.0f - (float) k / 16.0f);
                const float rr = 6.0f * (1.0f - (float) k / 20.0f);
                g.setColour (bandColour (b).withAlpha (a * 0.6f));
                g.fillEllipse (Rectangle<float> (rr, rr).withCentre ({ xForFreq (tp.freq), jlimit (p.getY(), p.getBottom(), yForDb (tp.db)) }));
            }
        }
    }

    // band dots
    const bool isMain = eq == MainEq;
    for (int b = 0; b < numBands(); ++b)
    {
        const bool on = paramValue (b, "on") > 0.5f;
        const auto c = on ? bandColour (b) : col::dim;
        const auto pos = bandPos (b);
        const float r = (b == selected ? 8.5f : 7.0f) + (b == hover ? 1.0f : 0.0f);

        // ghost of the un-modulated position
        const float baseDb = typeUsesGain ((EqType) (int) paramValue (b, "type")) ? paramValue (b, "gain") : 0.0f;
        const Point<float> basePos (xForFreq (paramValue (b, "freq")), jlimit (p.getY(), p.getBottom(), yForDb (baseDb)));
        if (basePos.getDistanceFrom (pos) > 3.0f)
        {
            g.setColour (c.withAlpha (0.4f));
            g.drawEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (basePos), 1.0f);
            g.drawLine ({ basePos, pos }, 0.8f);
        }

        if (b == selected)
        {
            g.setColour (c.withAlpha (0.3f));
            g.fillEllipse (Rectangle<float> (r * 3.2f, r * 3.2f).withCentre (pos));
        }

        g.setColour (c);
        g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos));
        g.setColour (col::bg);
        g.setFont (uiFont (10.0f, true));
        g.drawText (String (b + 1), Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos), Justification::centred);

        if (isMain && proc.motion[(size_t) b].has.load())
        {
            g.setColour (col::yellow);
            g.setFont (uiFont (8.5f, true));
            g.drawText ("M", Rectangle<float> (12.0f, 10.0f).withCentre (pos.translated (r + 5.0f, -r)), Justification::centred);
        }
    }

    // readout
    if (selected >= 0)
    {
        const auto s = liveSettings (selected);
        const String txt = (s.freq >= 1000.0f ? String (s.freq / 1000.0f, 2) + " kHz" : String (s.freq, 1) + " Hz")
                         + "   " + String (s.gainDb, 2) + " dB   Q " + String (s.q, 2)
                         + "   " + eqTypeNames()[s.type];
        g.setColour (bandColour (selected));
        g.setFont (uiFont (10.5f, true));
        g.drawText (txt, p.reduced (6.0f, 3.0f).removeFromTop (14.0f), Justification::centred);
    }

    if (capturing)
    {
        g.setColour (Colours::red.withAlpha (0.85f));
        g.setFont (uiFont (11.0f, true));
        g.drawText ("REC MOTION", p.reduced (8.0f, 4.0f).removeFromTop (14.0f), Justification::topRight);
    }
}

//==============================================================================
void EqEditor::timerCallback()
{
    if (showSpectrum)
    {
        proc.taps[(size_t) tap].read (fftData.data(), 2048);
        for (int i = 0; i < 2048; ++i)
            fftData[(size_t) i] *= window[(size_t) i];
        std::fill (fftData.begin() + 2048, fftData.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        for (int i = 0; i <= 1024; ++i)
        {
            const float db = 20.0f * std::log10 (std::max (1.0e-7f, fftData[(size_t) i] * 2.0f / 1024.0f));
            auto& s = specDb[(size_t) i];
            s = db > s ? s + (db - s) * 0.6f : std::max (db, s - 1.2f);
            auto& pk = peakDb[(size_t) i];
            pk = std::max (s, pk - 0.25f);
        }
    }

    if (look().fancyEq)
    {
        for (int b = 0; b < numBands(); ++b)
        {
            const auto& lv = proc.live[(size_t) eq][(size_t) b];
            const float f = lv.freq.load (std::memory_order_relaxed);
            const float db = typeUsesGain ((EqType) (int) paramValue (b, "type")) ? lv.gain.load (std::memory_order_relaxed) : 0.0f;
            auto& tr = trails[(size_t) b];
            const auto& last = tr[(size_t) ((trailHead[(size_t) b] + 15) % 16)];
            const bool moved = trailCount[(size_t) b] == 0 || std::abs (std::log2 (f / std::max (1.0f, last.freq))) > 0.01f || std::abs (db - last.db) > 0.3f;

            if (moved)
            {
                tr[(size_t) trailHead[(size_t) b]] = { f, db };
                trailHead[(size_t) b] = (trailHead[(size_t) b] + 1) % 16;
                trailCount[(size_t) b] = std::min (16, trailCount[(size_t) b] + 1);
            }
            else if (trailCount[(size_t) b] > 0)
            {
                --trailCount[(size_t) b]; // fade out while the band sits still
            }
        }

        const int hits = proc.hitCounter.load (std::memory_order_relaxed);
        if (hits != lastHit)
        {
            lastHit = hits;
            hitFlash = 1.0f;
        }
        hitFlash *= 0.88f;
    }

    if (capturing)
    {
        const int b = proc.capturingBand.load();

        if (b >= 0)
        {
            auto& lane = proc.motion[(size_t) b];
            const int steps = MotionLane::steps;
            const int step = juce::jlimit (0, steps - 1, (int) (proc.motionPhase.load() * (float) steps));
            const float oct = std::log2 (juce::jmax (1.0f, paramValue (b, "freq")) / juce::jmax (1.0f, capBaseFreq));
            const float gd = paramValue (b, "gain") - capBaseGain;

            if (capLastStep < 0)
                capLastStep = (step + steps - 1) % steps;

            int s = (capLastStep + 1) % steps;
            for (int guard = 0; guard < steps; ++guard)
            {
                lane.freqOct[(size_t) s].store (oct);
                lane.gainDb[(size_t) s].store (gd);
                if (s == step) break;
                s = (s + 1) % steps;
            }

            capLastStep = step;
        }
    }

    repaint();
}

//==============================================================================
void EqEditor::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitBand (e.position);
    if (h != hover)
    {
        hover = h;
        repaint();
    }
}

void EqEditor::mouseDown (const juce::MouseEvent& e)
{
    proc.undoManager.beginNewTransaction();
    const int b = hitBand (e.position);

    if (b < 0)
        return;

    select (b);

    if (e.mods.isPopupMenu())
    {
        showBandMenu (b);
        return;
    }

    dragBand = b;
    dragQ = e.mods.isAltDown();
    dragStartPos = e.position;
    dragStartFreq = paramValue (b, "freq");
    dragStartGain = paramValue (b, "gain");
    dragStartQ = paramValue (b, "q");

    for (auto* f : { "freq", "gain", "q" })
        if (auto* prm = param (b, f))
            prm->beginChangeGesture();

    if (eq == MainEq && proc.captureArmed.load())
    {
        capturing = true;
        capBaseFreq = dragStartFreq;
        capBaseGain = dragStartGain;
        capLastStep = -1;
        proc.motion[(size_t) b].clear();
        proc.capturingBand.store (b);
    }
}

void EqEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand < 0)
        return;

    const auto delta = e.position - dragStartPos;

    if (dragQ)
    {
        setParamValue (dragBand, "q", dragStartQ * std::exp2 (-delta.y / 50.0f));
        return;
    }

    float f = juce::jlimit (20.0f, 20000.0f, freqForX (xForFreq (dragStartFreq) + delta.x));

    if (harmonicMode)
    {
        const float root = juce::jmax (8.0f, proc.lastNoteHz.load());
        f = juce::jmax (1.0f, std::round (f / root)) * root;
    }
    else if (e.mods.isShiftDown())
    {
        f = 440.0f * std::exp2 (std::round (12.0f * std::log2 (f / 440.0f)) / 12.0f);
    }

    setParamValue (dragBand, "freq", juce::jlimit (20.0f, 20000.0f, f));

    if (typeUsesGain ((EqType) (int) paramValue (dragBand, "type")))
    {
        const float dDb = dbForY (dragStartPos.y + delta.y) - dbForY (dragStartPos.y);
        setParamValue (dragBand, "gain", juce::jlimit (-48.0f, 48.0f, dragStartGain + dDb));
    }
}

void EqEditor::mouseUp (const juce::MouseEvent&)
{
    if (dragBand >= 0)
    {
        if (capturing)
            finishCapture();

        for (auto* f : { "freq", "gain", "q" })
            if (auto* prm = param (dragBand, f))
                prm->endChangeGesture();
    }

    dragBand = -1;
}

void EqEditor::finishCapture()
{
    const int b = proc.capturingBand.load();
    capturing = false;

    if (b >= 0)
    {
        setParamValue (b, "freq", capBaseFreq);
        setParamValue (b, "gain", capBaseGain);
        proc.motion[(size_t) b].has.store (true);
        proc.capturingBand.store (-1);
        proc.setParam ("motion_on", 1.0f);
    }
}

void EqEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int b = hitBand (e.position);

    if (b >= 0)
    {
        if (auto* prm = param (b, "gain"))
            prm->setValueNotifyingHost (prm->getDefaultValue());
        return;
    }

    // move the nearest flat bell band here
    const float f = freqForX (e.position.x);
    int best = -1;
    float bestDist = 1.0e9f;

    for (int i = 0; i < numBands(); ++i)
    {
        if ((int) paramValue (i, "type") != (int) EqType::Bell || std::abs (paramValue (i, "gain")) > 0.01f)
            continue;

        const float d = std::abs (std::log2 (paramValue (i, "freq") / f));
        if (d < bestDist)
        {
            bestDist = d;
            best = i;
        }
    }

    if (best >= 0)
    {
        setParamValue (best, "on", 1.0f);
        setParamValue (best, "freq", juce::jlimit (20.0f, 20000.0f, f));
        setParamValue (best, "gain", juce::jlimit (-48.0f, 48.0f, dbForY (e.position.y)));
        select (best);
    }
}

void EqEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int b = hover >= 0 ? hover : selected;
    if (b < 0)
        return;

    const auto type = (EqType) (int) paramValue (b, "type");

    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        if (type == EqType::LowCut || type == EqType::HighCut)
            setParamValue (b, "slope", (float) juce::jlimit (0, 3, (int) paramValue (b, "slope") + (w.deltaY > 0 ? 1 : -1)));
        return;
    }

    setParamValue (b, "q", paramValue (b, "q") * std::exp2 (w.deltaY * 2.0f));
}

void EqEditor::showBandMenu (int b)
{
    using namespace juce;
    PopupMenu m;
    m.addSectionHeader (String (eqDefs()[(size_t) eq].name) + " - Band " + String (b + 1));
    m.addItem (1, "Band on", true, paramValue (b, "on") > 0.5f);

    const int curType = (int) paramValue (b, "type");
    PopupMenu types;
    for (int t = 0; t < eqTypeNames().size(); ++t)
        types.addItem (100 + t, eqTypeNames()[t] + (typeIsExperimental ((EqType) t) ? " (exp)" : ""), true, curType == t);
    m.addSubMenu ("Type", types);

    if (curType == (int) EqType::LowCut || curType == (int) EqType::HighCut)
    {
        PopupMenu slopes;
        for (int s = 0; s < eqSlopeNames().size(); ++s)
            slopes.addItem (200 + s, eqSlopeNames()[s], true, (int) paramValue (b, "slope") == s);
        m.addSubMenu ("Slope", slopes);
    }

    PopupMenu modm;
    for (int env = 0; env < numFxEnvs; ++env)
    {
        PopupMenu em;
        em.addItem (300 + env * 3 + 0, "Freq");
        em.addItem (300 + env * 3 + 1, "Gain");
        em.addItem (300 + env * 3 + 2, "Q");
        modm.addSubMenu ("Env " + String (env + 1), em);
    }
    m.addSubMenu ("Modulate with", modm);

    if (eq == MainEq && proc.motion[(size_t) b].has.load())
        m.addItem (400, "Clear captured motion");

    m.addSeparator();
    m.addItem (500, "Reset band");

    SafePointer<EqEditor> safe (this);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe, b] (int r)
    {
        if (safe == nullptr || r == 0)
            return;

        auto& self = *safe;

        if (r == 1)
            self.setParamValue (b, "on", self.paramValue (b, "on") > 0.5f ? 0.0f : 1.0f);
        else if (r >= 100 && r < 200)
            self.setParamValue (b, "type", (float) (r - 100));
        else if (r >= 200 && r < 300)
            self.setParamValue (b, "slope", (float) (r - 200));
        else if (r >= 300 && r < 400)
        {
            const int env = (r - 300) / 3, field = (r - 300) % 3;
            const DestKind kinds[] = { DestKind::EqFreq, DestKind::EqGain, DestKind::EqQ };
            self.proc.addRoute (env, findDest (kinds[field], self.eq, b), field == 0 ? 0.25f : 0.5f);
        }
        else if (r == 400)
            self.proc.motion[(size_t) b].clear();
        else if (r == 500)
        {
            for (auto* f : { "on", "type", "freq", "gain", "q", "slope", "spread", "teeth", "mix" })
                if (auto* prm = self.param (b, f))
                    prm->setValueNotifyingHost (prm->getDefaultValue());

            if (self.eq == MainEq)
                self.proc.motion[(size_t) b].clear();
        }

        self.repaint();
    });
}

//==============================================================================
EqPanel::EqPanel (ZaagProcessor& p, int eqIndex, int tapIndex, bool withPreToggle, juce::String title)
    : Panel (withPreToggle ? juce::String() : title), proc (p), editor (p, eqIndex, tapIndex), hasPre (withPreToggle)
{
    addAndMakeVisible (editor);
    editor.onBandSelected = [this] (int) { rebuildBandControls(); };

    for (auto* b : { &hmBtn, &rangeBtn, &specBtn, &resetBtn })
        addAndMakeVisible (b);

    hmBtn.setClickingTogglesState (true);
    hmBtn.setTooltip ("Harmonic mode: dragging snaps band frequency to harmonics of the last played note");
    hmBtn.setColour (juce::TextButton::buttonOnColourId, col::yellow.darker (0.3f));
    hmBtn.onClick = [this] { editor.harmonicMode = hmBtn.getToggleState(); };

    rangeBtn.onClick = [this]
    {
        editor.range48 = ! editor.range48;
        rangeBtn.setButtonText (editor.range48 ? "48 dB" : "24 dB");
        editor.repaint();
    };

    specBtn.setClickingTogglesState (true);
    specBtn.setToggleState (true, juce::dontSendNotification);
    specBtn.setColour (juce::TextButton::buttonOnColourId, col::edge.brighter (0.3f));
    specBtn.onClick = [this] { editor.showSpectrum = specBtn.getToggleState(); };

    resetBtn.setTooltip ("Reset the selected band");
    resetBtn.onClick = [this]
    {
        proc.undoManager.beginNewTransaction();
        const int b = editor.getSelected();
        for (auto* f : { "on", "type", "freq", "gain", "q", "slope", "spread", "teeth", "mix" })
            if (auto* prm = proc.apvts.getParameter (bandId (editor.getEq(), b, f)))
                prm->setValueNotifyingHost (prm->getDefaultValue());
        if (editor.getEq() == MainEq)
            proc.motion[(size_t) b].clear();
    };

    if (hasPre)
    {
        for (auto* b : { &preBtn, &mainBtn })
        {
            addAndMakeVisible (b);
            b->setRadioGroupId (4711);
            b->setClickingTogglesState (true);
        }

        mainBtn.setToggleState (true, juce::dontSendNotification);
        preBtn.setTooltip ("EQ before the main EQ (\"before colour\")");
        preBtn.onClick = [this] { if (preBtn.getToggleState()) editor.setEq (PreEq); };
        mainBtn.onClick = [this] { if (mainBtn.getToggleState()) editor.setEq (MainEq); };

        addAndMakeVisible (captureBtn);
        captureBtn.setClickingTogglesState (true);
        captureBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colours::red.darker (0.2f));
        captureBtn.setTooltip ("Arm, then drag a Main EQ band while a note plays: the movement is recorded over one beat and looped");
        captureBtn.onClick = [this] { proc.captureArmed.store (captureBtn.getToggleState()); };

        motionToggle = std::make_unique<ParamToggle> (proc.apvts, "motion_on", "MOTION", col::yellow.darker (0.3f));
        addAndMakeVisible (*motionToggle);

        addAndMakeVisible (clearBtn);
        clearBtn.setTooltip ("Clear all captured motion");
        clearBtn.onClick = [this] { proc.clearMotion(); };
    }

    bandLabel.setFont (uiFont (12.0f, true));
    bandLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (bandLabel);

    rebuildBandControls();
    startTimerHz (10);
}

void EqPanel::rebuildBandControls()
{
    const int e = editor.getEq(), b = editor.getSelected();
    if (e == boundEq && b == boundBand)
        return;

    boundEq = e;
    boundBand = b;
    const auto c = bandColour (b);
    auto& s = proc.apvts;

    freq = std::make_unique<Knob> (s, bandId (e, b, "freq"), "Freq", c);
    gain = std::make_unique<Knob> (s, bandId (e, b, "gain"), "Gain", c);
    q = std::make_unique<Knob> (s, bandId (e, b, "q"), "Q", c);
    spread = std::make_unique<Knob> (s, bandId (e, b, "spread"), "Spread", c);
    teeth = std::make_unique<Knob> (s, bandId (e, b, "teeth"), "Teeth", c);
    mix = std::make_unique<Knob> (s, bandId (e, b, "mix"), "Mix", c);
    keyTrack = std::make_unique<Knob> (s, bandId (e, b, "kt"), "Key Trk", c);
    keyTrack->setTooltip ("Key tracking: 100% moves this band's frequency with the note you play (relative to Key Ref on the Oscillators page)");
    type = std::make_unique<ParamCombo> (s, bandId (e, b, "type"));
    slope = std::make_unique<ParamCombo> (s, bandId (e, b, "slope"));
    on = std::make_unique<ParamToggle> (s, bandId (e, b, "on"), "ON", c.darker (0.2f));

    for (juce::Component* comp : { (juce::Component*) freq.get(), (juce::Component*) gain.get(), (juce::Component*) q.get(),
                                   (juce::Component*) spread.get(), (juce::Component*) teeth.get(), (juce::Component*) mix.get(),
                                   (juce::Component*) keyTrack.get(), (juce::Component*) type.get(), (juce::Component*) slope.get(), (juce::Component*) on.get() })
        addAndMakeVisible (comp);

    bandLabel.setText ("BAND " + juce::String (b + 1), juce::dontSendNotification);
    bandLabel.setColour (juce::Label::textColourId, c);
    resized();
    timerCallback();
}

void EqPanel::timerCallback()
{
    rebuildBandControls();

    const auto t = (EqType) (int) proc.getParam (bandId (boundEq, boundBand, "type"));
    const bool isCut = t == EqType::LowCut || t == EqType::HighCut;
    const bool exp = typeIsExperimental (t);

    if (slope) slope->setVisible (isCut);
    if (gain) gain->setVisible (typeUsesGain (t));
    if (spread) spread->setVisible (t == EqType::TriplePeak || t == EqType::CombBell);
    if (teeth) teeth->setVisible (t == EqType::Comb || t == EqType::CombBell);
    if (mix) mix->setVisible (exp);
    layoutKnobs();

    if (hasPre)
        captureBtn.setToggleState (proc.captureArmed.load(), juce::dontSendNotification);
}

void EqPanel::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto header = r.removeFromTop (22);

    if (hasPre)
    {
        preBtn.setBounds (header.removeFromLeft (64));
        header.removeFromLeft (4);
        mainBtn.setBounds (header.removeFromLeft (72));
        header.removeFromLeft (12);
        captureBtn.setBounds (header.removeFromLeft (116));
        header.removeFromLeft (4);
        motionToggle->setBounds (header.removeFromLeft (62));
        header.removeFromLeft (4);
        clearBtn.setBounds (header.removeFromLeft (50));
    }
    else
    {
        header.removeFromLeft (110); // panel title
    }

    specBtn.setBounds (header.removeFromRight (46));
    header.removeFromRight (4);
    rangeBtn.setBounds (header.removeFromRight (50));
    header.removeFromRight (4);
    hmBtn.setBounds (header.removeFromRight (34));
    header.removeFromRight (4);
    resetBtn.setBounds (header.removeFromRight (52));

    r.removeFromTop (4);
    auto strip = r.removeFromBottom (64);
    r.removeFromBottom (4);
    editor.setBounds (r);

    if (freq == nullptr)
        return;

    auto left = strip.removeFromLeft (64);
    bandLabel.setBounds (left.removeFromTop (30));
    on->setBounds (left.removeFromTop (22).reduced (8, 0));

    strip.removeFromLeft (6);
    auto combos = strip.removeFromLeft (112);
    type->setBounds (combos.removeFromTop (30).reduced (0, 3));
    slope->setBounds (combos.removeFromTop (30).reduced (0, 3));
    strip.removeFromLeft (6);

    knobStrip = strip;
    layoutKnobs();
}

void EqPanel::layoutKnobs()
{
    if (freq == nullptr)
        return;

    auto strip = knobStrip;
    const int kw = juce::jmin (64, strip.getWidth() / 7);
    for (auto* k : { freq.get(), gain.get(), q.get(), spread.get(), teeth.get(), mix.get(), keyTrack.get() })
        if (k->isVisible())
            k->setBounds (strip.removeFromLeft (kw));
}

} // namespace zaag::ui
