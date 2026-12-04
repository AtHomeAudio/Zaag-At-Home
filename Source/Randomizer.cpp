// Randomizer: musically constrained random patches, per category, plus "kick from key".
#include "PluginProcessor.h"

using namespace zaag;

juce::StringArray ZaagProcessor::getRandomCategoryNames()
{
    // order matches the RandomCat bits
    return { "Oscillators", "Osc envelopes", "Main EQ", "Pre / Post EQ", "Modulation (FX envs + routes)",
             "Waveshaper", "Space", "FX2 (flanger / phaser)", "Final clipper" };
}

namespace
{
    struct Rng
    {
        juce::Random r { juce::Time::currentTimeMillis() ^ (juce::int64) juce::Time::getHighResolutionTicks() };

        float uni (float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); }
        float logUni (float lo, float hi) { return lo * std::pow (hi / lo, r.nextFloat()); }
        int range (int lo, int hiInclusive) { return lo + r.nextInt (hiInclusive - lo + 1); }
        bool chance (float p) { return r.nextFloat() < p; }
        float sign() { return r.nextBool() ? 1.0f : -1.0f; }
    };

    // A falling envelope with a couple of random knees
    ShapePoints randomDecay (Rng& rng, float endLevel)
    {
        ShapePoints pts { { 0.0f, 1.0f, 0.0f } };
        const int knees = rng.range (0, 2);
        float x = 0.0f, y = 1.0f;

        for (int i = 0; i < knees; ++i)
        {
            x = rng.uni (x + 0.08f, std::min (0.9f, x + 0.5f));
            y = rng.uni (std::max (endLevel, y * 0.25f), y * 0.9f);
            pts.push_back ({ x, y, 0.0f });
        }

        pts.push_back ({ 1.0f, endLevel, 0.0f });

        for (size_t i = 0; i + 1 < pts.size(); ++i)
            pts[i].curve = rng.uni (-0.2f, 0.7f);

        return pts;
    }

    // Repeating saw-tooth / stepped patterns for looped FX envelopes
    ShapePoints randomPattern (Rng& rng)
    {
        const int steps = rng.chance (0.5f) ? 4 : rng.range (2, 8);
        ShapePoints pts;
        const float lo = rng.uni (0.0f, 0.4f);

        for (int s = 0; s < steps; ++s)
        {
            const float x0 = (float) s / (float) steps, x1 = (float) (s + 1) / (float) steps;
            pts.push_back ({ x0, 1.0f, rng.uni (0.0f, 0.6f) });
            pts.push_back ({ x1 - 0.01f, lo + rng.uni (0.0f, 0.2f), 0.0f });
        }

        pts.back().x = 1.0f;
        return pts;
    }

    ShapePoints randomShaperCurve (Rng& rng)
    {
        switch (rng.range (0, 3))
        {
            case 0:  return { { 0, 0, 0 }, { 1, 1, 0 } };                                                    // clean
            case 1:  return { { 0, 0, 0 }, { rng.uni (0.3f, 0.6f), rng.uni (0.65f, 0.9f), -0.3f }, { 1, 1, 0 } }; // soft knee
            case 2:  return { { 0, 0, rng.uni (-0.8f, -0.3f) }, { 1, 1, 0 } };                                // saturating bend
            default:
            {
                // folded: a dip in the middle adds harmonics
                const float mx = rng.uni (0.4f, 0.7f);
                return { { 0, 0, -0.3f }, { mx * 0.7f, rng.uni (0.7f, 0.95f), 0.2f }, { mx, rng.uni (0.4f, 0.7f), -0.2f }, { 1, 1, 0 } };
            }
        }
    }
}

void ZaagProcessor::randomize (juce::uint32 cats, int key)
{
    (void) apvts.copyState(); // flush pending parameter changes so they don't land in this undo step
    undoManager.beginNewTransaction ("Randomize");
    Rng rng;

    const bool fromKey = key >= 0 && key < 12;
    const int rootNote = 36 + (fromKey ? key : 0);                  // C2..B2, the usual zaag register
    const float f0 = (float) juce::MidiMessage::getMidiNoteInHertz (rootNote);

    if (fromKey)
        cats = RndAll;

    auto set = [this] (const juce::String& id, float v) { setParam (id, v); };
    auto bandOff = [&] (int eq, int b) { set (bandId (eq, b, "on"), 0.0f); };
    auto band = [&] (int eq, int b, EqType t, float f, float g, float q)
    {
        set (bandId (eq, b, "on"), 1.0f);
        set (bandId (eq, b, "type"), (float) (int) t);
        set (bandId (eq, b, "freq"), f);
        set (bandId (eq, b, "gain"), g);
        set (bandId (eq, b, "q"), q);
        set (bandId (eq, b, "kt"), 0.0f);
        set (bandId (eq, b, "mix"), 1.0f);
    };

    //--- oscillators
    if (cats & RndOsc)
    {
        set ("osc_gain", rng.uni (9.0f, 18.0f));
        set ("pitch_amt", rng.chance (0.75f) ? rng.uni (12.0f, 40.0f) : 0.0f);
        set ("pitch_time", rng.logUni (15.0f, 120.0f));
        set ("pitch_curve", rng.uni (0.3f, 0.9f));
        set ("release", rng.logUni (8.0f, 40.0f));

        set ("sub_on", 1.0f);
        set ("sub_shape", rng.chance (0.6f) ? 0.0f : (float) rng.range (1, 4));
        set ("sub_oct", rng.chance (0.7f) ? -2.0f : -1.0f);
        set ("sub_level", rng.uni (0.45f, 0.8f));
        set ("sub_hicut", rng.chance (0.5f) ? 20000.0f : rng.logUni (150.0f, 2000.0f));

        const bool aOn = rng.chance (0.75f), bOn = ! aOn || rng.chance (0.6f);
        set ("osca_on", aOn ? 1.0f : 0.0f);
        set ("osca_oct", rng.chance (0.7f) ? 0.0f : 1.0f);
        set ("osca_semi", fromKey ? 0.0f : (rng.chance (0.8f) ? 0.0f : (float) (rng.chance (0.5f) ? 7 : 12)));
        set ("osca_fine", fromKey ? 0.0f : rng.uni (-8.0f, 8.0f));
        set ("osca_level", rng.uni (0.2f, 0.55f));
        set ("osca_blend", rng.uni (1.2f, 3.0f));

        set ("oscb_on", bOn ? 1.0f : 0.0f);
        set ("oscb_table", (float) rng.range (0, WavetableBank::names().size() - 1));
        set ("oscb_oct", rng.chance (0.7f) ? 0.0f : 1.0f);
        set ("oscb_semi", fromKey ? 0.0f : (rng.chance (0.85f) ? 0.0f : 7.0f));
        set ("oscb_fine", fromKey ? 0.0f : rng.uni (-6.0f, 6.0f));
        set ("oscb_level", rng.uni (0.15f, 0.45f));
        set ("oscb_wtpos", rng.uni (0.0f, 1.0f));
    }

    //--- per-oscillator level envelopes
    if (cats & RndOscEnv)
    {
        const char* envs[] = { "env_sub", "env_a", "env_b" };
        for (int k = 0; k < 3; ++k)
        {
            const bool on = rng.chance (0.45f);
            set (juce::String (envs[k]) + "_on", on ? 1.0f : 0.0f);
            set (juce::String (envs[k]) + "_len", (float) rng.range (2, 4));
            set (juce::String (envs[k]) + "_loop", 0.0f);
            setShape (ShpEnvSub + k, on ? randomDecay (rng, rng.uni (0.1f, 0.6f)) : defaultShape (ShpEnvSub + k));
        }
    }

    //--- main EQ: low cut, 2-4 resonant peaks (the zaag), maybe a comb, a high cut
    std::vector<int> peakBands;
    if (cats & RndMainEq)
    {
        for (int b = 0; b < eqDefs()[MainEq].numBands; ++b)
            bandOff (MainEq, b);

        band (MainEq, 0, EqType::LowCut, rng.uni (25.0f, 45.0f), 0.0f, 0.71f);
        set (bandId (MainEq, 0, "slope"), (float) rng.range (1, 2));

        const int numPeaks = rng.range (2, 4);
        std::vector<float> freqs;

        for (int i = 0; i < numPeaks; ++i)
        {
            float f = rng.logUni (250.0f, 4500.0f);
            if (fromKey)
                f = f0 * std::max (2.0f, std::round (f / f0)); // snap to a harmonic of the root
            freqs.push_back (f);
        }

        std::sort (freqs.begin(), freqs.end());

        for (int i = 0; i < numPeaks; ++i)
        {
            const int b = 2 + i;
            const float r = rng.r.nextFloat();
            const EqType t = r < 0.6f ? EqType::Bell : r < 0.8f ? EqType::TriplePeak : EqType::CombBell;
            band (MainEq, b, t, freqs[(size_t) i], rng.uni (8.0f, 20.0f), rng.logUni (1.5f, 9.0f));

            if (t == EqType::TriplePeak || t == EqType::CombBell)
            {
                set (bandId (MainEq, b, "spread"), rng.uni (0.3f, 0.9f));
                set (bandId (MainEq, b, "q"), rng.logUni (1.0f, 5.0f));
            }
            if (t == EqType::CombBell)
                set (bandId (MainEq, b, "teeth"), rng.uni (0.3f, 0.75f));

            if (fromKey)
                set (bandId (MainEq, b, "kt"), 1.0f);

            peakBands.push_back (b);
        }

        if (rng.chance (fromKey ? 0.6f : 0.35f))
        {
            const float combF = fromKey ? f0 * (float) rng.range (1, 2) : rng.logUni (70.0f, 220.0f);
            band (MainEq, 6, EqType::Comb, combF, rng.uni (8.0f, 16.0f), 0.71f);
            set (bandId (MainEq, 6, "teeth"), rng.uni (0.3f, 0.65f));
            set (bandId (MainEq, 6, "mix"), rng.uni (0.4f, 1.0f));
            if (fromKey)
                set (bandId (MainEq, 6, "kt"), 1.0f);
        }

        if (rng.chance (0.35f))
            band (MainEq, 1, EqType::Bell, rng.logUni (120.0f, 260.0f), rng.uni (-8.0f, -2.0f), rng.uni (0.7f, 2.0f));

        band (MainEq, 7, EqType::HighCut, rng.logUni (9000.0f, 17000.0f), 0.0f, 0.71f);
        clearMotion();
    }
    else
    {
        for (int b = 0; b < eqDefs()[MainEq].numBands; ++b)
        {
            const auto t = (EqType) (int) getParam (bandId (MainEq, b, "type"));
            if (getParam (bandId (MainEq, b, "on")) > 0.5f && typeUsesGain (t) && getParam (bandId (MainEq, b, "gain")) > 3.0f)
                peakBands.push_back (b);
        }
    }

    //--- pre / post EQ: gentle tone shaping
    if (cats & RndPrePostEq)
    {
        for (int b = 0; b < eqDefs()[PreEq].numBands; ++b)
            bandOff (PreEq, b);

        if (rng.chance (0.4f))
            band (PreEq, 1, EqType::Bell, rng.logUni (200.0f, 800.0f), rng.uni (-6.0f, 6.0f), rng.uni (0.7f, 2.0f));

        for (int b = 0; b < eqDefs()[PostEq].numBands; ++b)
            bandOff (PostEq, b);

        band (PostEq, 0, EqType::LowCut, rng.uni (25.0f, 35.0f), 0.0f, 0.71f);
        if (rng.chance (0.6f))
            band (PostEq, 2, EqType::Bell, rng.logUni (300.0f, 900.0f), rng.uni (-6.0f, -1.0f), rng.uni (0.5f, 1.5f));
        if (rng.chance (0.4f))
            band (PostEq, 3, EqType::Bell, rng.logUni (2000.0f, 5000.0f), rng.uni (-3.0f, 3.0f), rng.uni (0.7f, 2.0f));
        if (rng.chance (0.6f))
            band (PostEq, 4, EqType::HighShelf, rng.logUni (7000.0f, 12000.0f), rng.uni (-5.0f, 0.0f), 0.71f);
    }

    //--- modulation: FX envelopes + routes
    if (cats & RndMod)
    {
        for (int k = 0; k < numFxEnvs; ++k)
        {
            const bool loop = rng.chance (0.3f);
            set ("fxenv" + juce::String (k + 1) + "_len", (float) (loop ? rng.range (2, 3) : rng.range (2, 4)));
            set ("fxenv" + juce::String (k + 1) + "_loop", loop ? 1.0f : 0.0f);
            setShape (ShpFx1 + k, loop ? randomPattern (rng) : randomDecay (rng, rng.uni (0.0f, 0.3f)));
        }

        for (int r = 0; r < numRoutes; ++r)
            removeRoute (r);

        const int numR = rng.range (2, 5);
        for (int i = 0; i < numR; ++i)
        {
            const int env = rng.range (0, numFxEnvs - 1);

            if (! peakBands.empty() && rng.chance (0.75f))
            {
                const int b = peakBands[(size_t) rng.range (0, (int) peakBands.size() - 1)];
                if (rng.chance (0.55f))
                    addRoute (env, findDest (DestKind::EqGain, MainEq, b), rng.uni (0.3f, 0.9f) * (rng.chance (0.8f) ? 1.0f : -1.0f));
                else
                    addRoute (env, findDest (DestKind::EqFreq, MainEq, b), rng.uni (0.1f, 0.45f) * rng.sign());
            }
            else
            {
                const DestKind kinds[] = { DestKind::ShaperIn, DestKind::BWtPos, DestKind::ABlend, DestKind::ClipDrive };
                addRoute (env, findDest (kinds[rng.range (0, 3)]), rng.uni (0.15f, 0.5f) * rng.sign());
            }
        }
    }

    //--- waveshaper
    if (cats & RndShaper)
    {
        set ("shp_bypass", 0.0f);
        set ("shp_input", rng.uni (-3.0f, 9.0f));
        set ("shp_mix", rng.uni (0.5f, 1.0f));
        set ("shp_curve", rng.uni (-0.3f, 0.5f));
        setShape (ShpShaper, randomShaperCurve (rng));
    }

    //--- space
    if (cats & RndSpace)
    {
        set ("sp_amount", rng.chance (0.25f) ? 0.0f : rng.uni (0.1f, 0.45f));
        set ("sp_size", rng.uni (0.2f, 0.8f));
        set ("sp_damp", rng.uni (0.2f, 0.8f));
        set ("sp_predelay", rng.chance (0.5f) ? 0.0f : rng.uni (0.0f, 40.0f));
        set ("sp_sidecut", rng.logUni (200.0f, 600.0f));
    }

    //--- FX2
    if (cats & RndFx2)
    {
        set ("fx2_flanger", rng.chance (0.6f) ? 0.0f : rng.uni (0.1f, 0.6f));
        set ("fx2_delay", rng.logUni (0.3f, 8.0f));
        set ("fx2_phaser", rng.chance (0.6f) ? 0.0f : rng.uni (0.1f, 0.6f));
        set ("fx2_phfreq", rng.logUni (300.0f, 4000.0f));
    }

    //--- final clipper (never bypassed, so random patches stay under the ceiling)
    if (cats & RndClipper)
    {
        set ("clip_bypass", 0.0f);
        set ("clip_drive", rng.uni (0.0f, 8.0f));
        set ("clip_tube", rng.chance (0.5f) ? 0.0f : rng.uni (0.05f, 0.4f));
        set ("clip_ceiling", rng.uni (-1.0f, -0.1f));
        set ("clip_gate", 0.0f);
        set ("clip_post", 1.0f);
    }

    if (fromKey)
    {
        set ("kt_ref", (float) rootNote);
        currentPresetName = "Random kick in " + juce::MidiMessage::getMidiNoteName (rootNote, true, false, 3);
    }
    else
    {
        currentPresetName = "Random";
    }

    (void) apvts.copyState(); // push everything into the tree now, inside the "Randomize" transaction
}
