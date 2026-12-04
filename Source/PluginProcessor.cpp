#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ZaagPresets.h"

using namespace zaag;

namespace
{
    struct DestIndex
    {
        std::array<std::array<std::array<int, 3>, maxBands>, NumEqs> eq {};
        int shaperIn = 0, shaperMix = 0, shaperCurve = 0, oscGain = 0, sub = 0, a = 0, b = 0,
            blend = 0, wt = 0, pitch = 0, flanger = 0, phaser = 0, space = 0, drive = 0;

        DestIndex()
        {
            for (int e = 0; e < NumEqs; ++e)
                for (int bd = 0; bd < eqDefs()[(size_t) e].numBands; ++bd)
                {
                    eq[(size_t) e][(size_t) bd][0] = findDest (DestKind::EqFreq, e, bd);
                    eq[(size_t) e][(size_t) bd][1] = findDest (DestKind::EqGain, e, bd);
                    eq[(size_t) e][(size_t) bd][2] = findDest (DestKind::EqQ, e, bd);
                }

            shaperIn = findDest (DestKind::ShaperIn);
            shaperMix = findDest (DestKind::ShaperMix);
            shaperCurve = findDest (DestKind::ShaperCurve);
            oscGain = findDest (DestKind::OscGain);
            sub = findDest (DestKind::SubLevel);
            a = findDest (DestKind::ALevel);
            b = findDest (DestKind::BLevel);
            blend = findDest (DestKind::ABlend);
            wt = findDest (DestKind::BWtPos);
            pitch = findDest (DestKind::Pitch);
            flanger = findDest (DestKind::Flanger);
            phaser = findDest (DestKind::Phaser);
            space = findDest (DestKind::Space);
            drive = findDest (DestKind::ClipDrive);
        }
    };

    const DestIndex& destIndex()
    {
        static const DestIndex d;
        return d;
    }

    constexpr int maxDests = 128;
} // namespace

//==============================================================================
ZaagProcessor::ZaagProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "ZAAG", createLayout())
{
    jassert ((int) getDests().size() <= maxDests);

    for (int e = 0; e < NumEqs; ++e)
        for (int b = 0; b < eqDefs()[(size_t) e].numBands; ++b)
        {
            auto& bp = bandPtrs[(size_t) e][(size_t) b];
            bp.on = apvts.getRawParameterValue (bandId (e, b, "on"));
            bp.type = apvts.getRawParameterValue (bandId (e, b, "type"));
            bp.freq = apvts.getRawParameterValue (bandId (e, b, "freq"));
            bp.gain = apvts.getRawParameterValue (bandId (e, b, "gain"));
            bp.q = apvts.getRawParameterValue (bandId (e, b, "q"));
            bp.slope = apvts.getRawParameterValue (bandId (e, b, "slope"));
            bp.spread = apvts.getRawParameterValue (bandId (e, b, "spread"));
            bp.teeth = apvts.getRawParameterValue (bandId (e, b, "teeth"));
            bp.mix = apvts.getRawParameterValue (bandId (e, b, "mix"));
            bp.kt = apvts.getRawParameterValue (bandId (e, b, "kt"));
        }

    for (int r = 0; r < numRoutes; ++r)
    {
        routeSrc[(size_t) r] = apvts.getRawParameterValue (routeId (r, "src"));
        routeDst[(size_t) r] = apvts.getRawParameterValue (routeId (r, "dst"));
        routeAmt[(size_t) r] = apvts.getRawParameterValue (routeId (r, "amt"));
    }

    const char* envPrefixes[] = { "env_sub", "env_a", "env_b" };
    for (int i = 0; i < 3; ++i)
    {
        oscEnvOn[(size_t) i] = apvts.getRawParameterValue (juce::String (envPrefixes[i]) + "_on");
        oscEnvLen[(size_t) i] = apvts.getRawParameterValue (juce::String (envPrefixes[i]) + "_len");
        oscEnvLoop[(size_t) i] = apvts.getRawParameterValue (juce::String (envPrefixes[i]) + "_loop");
    }

    for (int i = 0; i < numFxEnvs; ++i)
    {
        fxEnvLen[(size_t) i] = apvts.getRawParameterValue ("fxenv" + juce::String (i + 1) + "_len");
        fxEnvLoop[(size_t) i] = apvts.getRawParameterValue ("fxenv" + juce::String (i + 1) + "_loop");
    }

    pOscGain = p ("osc_gain"); pPhaseSync = p ("phase_sync"); pRetrig = p ("retrig");
    pPitchAmt = p ("pitch_amt"); pPitchTime = p ("pitch_time"); pPitchCurve = p ("pitch_curve");
    pAttack = p ("attack"); pRelease = p ("release"); pBpm = p ("fallback_bpm"); pOutGain = p ("out_gain");
    pSubOn = p ("sub_on"); pSubShape = p ("sub_shape"); pSubOct = p ("sub_oct"); pSubLevel = p ("sub_level"); pSubHicut = p ("sub_hicut");
    pAOn = p ("osca_on"); pAOct = p ("osca_oct"); pASemi = p ("osca_semi"); pAFine = p ("osca_fine"); pAPhase = p ("osca_phase");
    pALevel = p ("osca_level"); pABlend = p ("osca_blend");
    pBOn = p ("oscb_on"); pBOct = p ("oscb_oct"); pBSemi = p ("oscb_semi"); pBFine = p ("oscb_fine"); pBPhase = p ("oscb_phase");
    pBLevel = p ("oscb_level"); pBTable = p ("oscb_table"); pBWtPos = p ("oscb_wtpos");
    pMotionOn = p ("motion_on");
    pShpBypass = p ("shp_bypass"); pShpInput = p ("shp_input"); pShpMix = p ("shp_mix"); pShpCurve = p ("shp_curve");
    pSpAmount = p ("sp_amount"); pSpSize = p ("sp_size"); pSpDamp = p ("sp_damp"); pSpPre = p ("sp_predelay"); pSpSideCut = p ("sp_sidecut");
    pFlanger = p ("fx2_flanger"); pFlDelay = p ("fx2_delay"); pPhaser = p ("fx2_phaser"); pPhFreq = p ("fx2_phfreq");
    pClipBypass = p ("clip_bypass"); pClipDrive = p ("clip_drive"); pClipTube = p ("clip_tube"); pClipCeil = p ("clip_ceiling");
    pClipGate = p ("clip_gate"); pClipGateThr = p ("clip_gate_thr"); pClipPost = p ("clip_post"); pClipStop = p ("clip_stop");
    pKtRef = p ("kt_ref");

    auto shapes = getShapesTree();
    for (int id = 0; id < NumShapes; ++id)
        if (! shapes.hasProperty (shapeKey (id)))
            shapes.setProperty (shapeKey (id), shapeToString (defaultShape (id)), nullptr);

    for (auto& e : envPlayhead)
        e.store (-1.0f);

    for (auto& m : motion)
        m.clear();

    (void) WavetableBank::get(); // build tables up front, not on the audio thread
    (void) destIndex();

    apvts.state.addListener (this);
    rebuildAllShapes();

    if (hasCustomInit())
        loadFactoryPreset (0);
    undoManager.clearUndoHistory();
}

ZaagProcessor::~ZaagProcessor()
{
    apvts.state.removeListener (this);
}

bool ZaagProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

juce::AudioProcessorEditor* ZaagProcessor::createEditor()
{
    return new ZaagEditor (*this);
}

//==============================================================================
// Shapes

ShapePoints ZaagProcessor::getShape (int id) const
{
    auto shapes = apvts.state.getChildWithName ("SHAPES");
    const auto s = shapes.getProperty (shapeKey (id)).toString();
    return s.isEmpty() ? defaultShape (id) : shapeFromString (s);
}

void ZaagProcessor::setShape (int id, const ShapePoints& pts, bool undoable)
{
    auto copy = pts;
    sanitiseShape (copy);
    getShapesTree().setProperty (shapeKey (id), shapeToString (copy), undoable ? &undoManager : nullptr);
}

void ZaagProcessor::rebuildShape (int id)
{
    const auto pts = getShape (id);

    if (id == ShpShaper)
        shaper.table.build (pts);
    else
        envTables[(size_t) id].build (pts);
}

void ZaagProcessor::rebuildAllShapes()
{
    for (int id = 0; id < NumShapes; ++id)
        rebuildShape (id);
}

void ZaagProcessor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& prop)
{
    if (! tree.hasType ("SHAPES"))
        return;

    for (int id = 0; id < NumShapes; ++id)
        if (prop.toString() == shapeKey (id))
            rebuildShape (id);
}

//==============================================================================
// Params, routes, motion

float ZaagProcessor::getParam (const juce::String& id) const
{
    if (auto* v = apvts.getRawParameterValue (id))
        return v->load();
    return 0.0f;
}

void ZaagProcessor::setParam (const juce::String& id, float realValue)
{
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (realValue));
        prm->endChangeGesture();
    }
}

int ZaagProcessor::addRoute (int envIndex, int destIndexValue, float amount)
{
    if (destIndexValue < 0)
        return -1;

    // re-use an existing route for the same pair
    for (int r = 0; r < numRoutes; ++r)
        if ((int) routeSrc[(size_t) r]->load() == envIndex + 1 && (int) routeDst[(size_t) r]->load() == destIndexValue)
            return r;

    for (int r = 0; r < numRoutes; ++r)
    {
        if ((int) routeSrc[(size_t) r]->load() == 0)
        {
            setParam (routeId (r, "dst"), (float) destIndexValue);
            setParam (routeId (r, "amt"), amount);
            setParam (routeId (r, "src"), (float) (envIndex + 1));
            return r;
        }
    }

    return -1;
}

void ZaagProcessor::removeRoute (int slot)
{
    setParam (routeId (slot, "src"), 0.0f);
}

void ZaagProcessor::clearMotion()
{
    for (auto& m : motion)
        m.clear();
}

juce::ValueTree ZaagProcessor::motionToTree() const
{
    juce::ValueTree t ("MOTION");

    for (int b = 0; b < maxBands; ++b)
    {
        const auto& m = motion[(size_t) b];
        if (! m.has.load())
            continue;

        juce::StringArray f, g;
        for (int i = 0; i < MotionLane::steps; ++i)
        {
            f.add (juce::String (m.freqOct[(size_t) i].load(), 4));
            g.add (juce::String (m.gainDb[(size_t) i].load(), 3));
        }

        t.setProperty ("f" + juce::String (b), f.joinIntoString (","), nullptr);
        t.setProperty ("g" + juce::String (b), g.joinIntoString (","), nullptr);
    }

    return t;
}

void ZaagProcessor::motionFromTree (const juce::ValueTree& t)
{
    clearMotion();

    if (! t.isValid())
        return;

    for (int b = 0; b < maxBands; ++b)
    {
        const auto f = juce::StringArray::fromTokens (t.getProperty ("f" + juce::String (b)).toString(), ",", "");
        const auto g = juce::StringArray::fromTokens (t.getProperty ("g" + juce::String (b)).toString(), ",", "");

        if (f.size() != MotionLane::steps || g.size() != MotionLane::steps)
            continue;

        auto& m = motion[(size_t) b];
        for (int i = 0; i < MotionLane::steps; ++i)
        {
            m.freqOct[(size_t) i].store (f[i].getFloatValue());
            m.gainDb[(size_t) i].store (g[i].getFloatValue());
        }
        m.has.store (true);
    }
}

//==============================================================================
// State

juce::ValueTree ZaagProcessor::buildFullState()
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("MOTION"), nullptr);
    state.removeChild (state.getChildWithName ("USERWT"), nullptr);
    state.appendChild (motionToTree(), nullptr);
    state.setProperty ("presetName", currentPresetName, nullptr);

    if (userTableFrames > 0 && ! userTableRaw.empty())
    {
        juce::MemoryBlock mb (userTableRaw.data(), userTableRaw.size() * sizeof (float));
        juce::ValueTree wt ("USERWT");
        wt.setProperty ("name", userTableName, nullptr);
        wt.setProperty ("frames", userTableFrames, nullptr);
        wt.setProperty ("data", mb.toBase64Encoding(), nullptr);
        state.appendChild (wt, nullptr);
    }

    return state;
}

void ZaagProcessor::applyFullState (juce::ValueTree tree)
{
    motionFromTree (tree.getChildWithName ("MOTION"));
    tree.removeChild (tree.getChildWithName ("MOTION"), nullptr);

    const auto wt = tree.getChildWithName ("USERWT");
    if (wt.isValid())
    {
        juce::MemoryBlock mb;
        const int frames = (int) wt.getProperty ("frames", 0);
        if (mb.fromBase64Encoding (wt.getProperty ("data").toString()) && frames > 0
            && mb.getSize() == (size_t) frames * Wavetable::tableSize * sizeof (float))
        {
            std::vector<float> raw ((size_t) frames * Wavetable::tableSize);
            std::memcpy (raw.data(), mb.getData(), mb.getSize());
            setUserTable (std::move (raw), frames, wt.getProperty ("name", "User").toString());
        }
        tree.removeChild (wt, nullptr);
    }

    currentPresetName = tree.getProperty ("presetName", "Init").toString();

    auto shapes = tree.getOrCreateChildWithName ("SHAPES", nullptr);
    for (int id = 0; id < NumShapes; ++id)
        if (! shapes.hasProperty (shapeKey (id)))
            shapes.setProperty (shapeKey (id), shapeToString (defaultShape (id)), nullptr);

    apvts.replaceState (tree);
    rebuildAllShapes();
}

void ZaagProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = buildFullState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ZaagProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto tree = juce::ValueTree::fromXml (*xml);

        if (tree.hasType (apvts.state.getType()))
            applyFullState (tree);
    }
}

//==============================================================================
// Wavetables

const Wavetable& ZaagProcessor::getOscBTable (int index) const noexcept
{
    if (index == WavetableBank::userIndex())
        if (auto* u = userTable.load (std::memory_order_acquire))
            return *u;

    return WavetableBank::get().table (index);
}

void ZaagProcessor::setUserTable (std::vector<float> frames, int numFrames, const juce::String& name)
{
    auto wt = Wavetable::fromFrames (frames.data(), numFrames, false);
    userTable.store (wt.get(), std::memory_order_release);
    userTableStore.push_back (std::move (wt));

    // the audio thread only ever holds the pointer for one sub-block, so a few old tables is plenty
    while (userTableStore.size() > 4)
        userTableStore.erase (userTableStore.begin());

    userTableRaw = std::move (frames);
    userTableFrames = numFrames;
    userTableName = name;
}

bool ZaagProcessor::importWavetable (const juce::File& f, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));

    if (reader == nullptr)
    {
        error = "Couldn't read " + f.getFileName() + " (use a WAV/AIFF/FLAC file).";
        return false;
    }

    constexpr int N = Wavetable::tableSize;
    const auto total = reader->lengthInSamples;

    if (total < 32)
    {
        error = "That file is too short to be a wavetable.";
        return false;
    }

    const bool framed = total % N == 0;
    if (! framed && total > 8192)
    {
        error = "Wavetables need 2048-sample frames (Serum/Vital style), or a single cycle of 8192 samples or less.";
        return false;
    }

    const int len = (int) std::min<juce::int64> (total, (juce::int64) N * 256);
    juce::AudioBuffer<float> buf ((int) reader->numChannels, len);
    reader->read (&buf, 0, len, 0, true, true);

    std::vector<float> src ((size_t) len);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        for (int i = 0; i < len; ++i)
            src[(size_t) i] += buf.getSample (ch, i) / (float) buf.getNumChannels();

    std::vector<float> out;
    int frames = 1;

    if (framed)
    {
        const int avail = len / N;
        frames = std::min (avail, 64);
        out.resize ((size_t) frames * N);

        for (int k = 0; k < frames; ++k)
        {
            const int from = frames > 1 ? (int) std::lround ((double) k * (avail - 1) / (frames - 1)) : 0;
            std::copy (src.begin() + (ptrdiff_t) from * N, src.begin() + (ptrdiff_t) (from + 1) * N, out.begin() + (ptrdiff_t) k * N);
        }
    }
    else
    {
        // single cycle: resample to 2048 points with wrap-around linear interpolation
        out.resize ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const double x = (double) i * len / N;
            const int i0 = (int) x;
            const float fr = (float) (x - i0);
            out[(size_t) i] = src[(size_t) (i0 % len)] * (1.0f - fr) + src[(size_t) ((i0 + 1) % len)] * fr;
        }
    }

    float peak = 0.0f;
    for (auto v : out)
        peak = std::max (peak, std::abs (v));

    if (peak < 1.0e-5f)
    {
        error = "That file is silent.";
        return false;
    }

    setUserTable (std::move (out), frames, f.getFileNameWithoutExtension());
    return true;
}

//==============================================================================
// Presets

juce::StringArray ZaagProcessor::getFactoryPresetNames()
{
    return { "Init", "Zaag Starter", "Comb Saw", "Screech Loop", "Hollow Tail" };
}

void ZaagProcessor::resetToDefaults()
{
    for (auto* prm : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            ranged->beginChangeGesture();
            ranged->setValueNotifyingHost (ranged->getDefaultValue());
            ranged->endChangeGesture();
        }

    for (int id = 0; id < NumShapes; ++id)
        setShape (id, defaultShape (id));

    clearMotion();
}

void ZaagProcessor::loadFactoryPreset (int index)
{
    (void) apvts.copyState();
    undoManager.beginNewTransaction();

    if (index == 0 && hasCustomInit())
    {
        if (auto xml = juce::parseXML (getInitPresetFile()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasType (apvts.state.getType()))
            {
                applyFullState (tree);
                currentPresetName = "Init";
                return;
            }
        }
    }

    resetToDefaults();

    auto set = [this] (const juce::String& id, float v) { setParam (id, v); };

    auto band = [&] (int eq, int b, EqType type, float f, float g, float q, int slope = 1)
    {
        set (bandId (eq, b, "type"), (float) (int) type);
        set (bandId (eq, b, "freq"), f);
        set (bandId (eq, b, "gain"), g);
        set (bandId (eq, b, "q"), q);
        set (bandId (eq, b, "slope"), (float) slope);
    };

    auto route = [&] (int env, DestKind kind, int eq, int b, float amt) { addRoute (env, findDest (kind, eq, b), amt); };

    switch (index)
    {
        case 1: // Zaag Starter
            set ("oscb_on", 1); set ("oscb_level", 0.25f); set ("oscb_wtpos", 0.35f);
            band (MainEq, 0, EqType::LowCut, 30.0f, 0.0f, 0.71f, 1);
            band (MainEq, 3, EqType::Bell, 530.0f, 12.0f, 6.9f);
            band (MainEq, 4, EqType::Bell, 1140.0f, 10.0f, 1.9f);
            band (MainEq, 5, EqType::CombBell, 2600.0f, 8.0f, 1.2f);
            set (bandId (MainEq, 5, "spread"), 0.6f);
            band (MainEq, 7, EqType::HighCut, 14000.0f, 0.0f, 0.71f, 1);
            route (0, DestKind::EqGain, MainEq, 3, 0.75f);
            route (1, DestKind::EqFreq, MainEq, 4, 0.3f);
            route (2, DestKind::EqGain, MainEq, 5, -0.6f);
            route (3, DestKind::ShaperIn, -1, -1, 0.25f);
            band (PostEq, 0, EqType::LowCut, 28.0f, 0.0f, 0.71f, 1);
            band (PostEq, 2, EqType::Bell, 600.0f, -4.0f, 0.7f);
            band (PostEq, 4, EqType::HighShelf, 10000.0f, -3.0f, 0.71f);
            set ("clip_drive", 3.0f); set ("clip_tube", 0.15f); set ("clip_ceiling", -0.3f);
            set ("sp_amount", 0.25f);
            set ("release", 20.0f);
            break;

        case 2: // Comb Saw
            set ("osca_level", 0.45f); set ("sub_level", 0.6f); set ("osc_gain", 12.0f);
            band (MainEq, 0, EqType::LowCut, 35.0f, 0.0f, 0.71f, 1);
            band (MainEq, 3, EqType::Bell, 700.0f, 16.0f, 4.0f);
            band (MainEq, 4, EqType::Comb, 110.0f, 14.0f, 0.71f);
            set (bandId (MainEq, 4, "teeth"), 0.55f);
            route (0, DestKind::EqFreq, MainEq, 3, -0.35f);
            route (1, DestKind::EqGain, MainEq, 4, 0.4f);
            band (PostEq, 0, EqType::LowCut, 28.0f, 0.0f, 0.71f, 1);
            set ("clip_drive", 4.0f); set ("clip_ceiling", -0.3f);
            break;

        case 3: // Screech Loop
            set ("oscb_on", 1); set ("oscb_table", 1); set ("oscb_level", 0.3f); set ("oscb_wtpos", 0.5f);
            setShape (ShpFx1, { { 0, 1, 0 }, { 0.24f, 0.2f, 0 }, { 0.25f, 1, 0 }, { 0.49f, 0.2f, 0 }, { 0.5f, 1, 0 },
                                { 0.74f, 0.2f, 0 }, { 0.75f, 1, 0 }, { 1, 0.2f, 0 } });
            band (MainEq, 0, EqType::LowCut, 32.0f, 0.0f, 0.71f, 1);
            band (MainEq, 3, EqType::TriplePeak, 900.0f, 14.0f, 5.0f);
            set (bandId (MainEq, 3, "spread"), 0.45f);
            band (MainEq, 5, EqType::Bell, 3000.0f, 10.0f, 2.0f);
            route (0, DestKind::EqFreq, MainEq, 3, 0.25f);
            route (1, DestKind::EqGain, MainEq, 5, 0.5f);
            set ("shp_curve", 0.3f);
            band (PostEq, 0, EqType::LowCut, 28.0f, 0.0f, 0.71f, 1);
            set ("clip_drive", 2.0f); set ("clip_ceiling", -0.3f);
            set ("sp_amount", 0.3f);
            break;

        case 4: // Hollow Tail
            set ("oscb_on", 1); set ("oscb_table", 2); set ("oscb_level", 0.4f); set ("oscb_wtpos", 0.6f);
            set ("osca_level", 0.15f); set ("sub_level", 0.7f);
            band (MainEq, 0, EqType::LowCut, 30.0f, 0.0f, 0.71f, 1);
            band (MainEq, 2, EqType::Bell, 300.0f, -8.0f, 1.0f);
            band (MainEq, 4, EqType::CombBell, 1500.0f, 16.0f, 1.0f);
            set (bandId (MainEq, 4, "spread"), 0.8f);
            set (bandId (MainEq, 4, "teeth"), 0.7f);
            route (0, DestKind::EqFreq, MainEq, 4, -0.2f);
            setShape (ShpShaper, { { 0, 0, 0 }, { 0.45f, 0.75f, -0.3f }, { 1, 1, 0 } });
            band (PostEq, 0, EqType::LowCut, 28.0f, 0.0f, 0.71f, 1);
            set ("clip_drive", 3.0f); set ("clip_ceiling", -0.3f);
            set ("sp_amount", 0.35f);
            break;

        default:
            break;
    }

    currentPresetName = getFactoryPresetNames()[index];
    (void) apvts.copyState(); // flush parameter changes into this preset's undo step
}

juce::File ZaagProcessor::getPresetFolder() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ZaagAtHome").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

juce::Array<juce::File> ZaagProcessor::getUserPresets() const
{
    auto files = getPresetFolder().findChildFiles (juce::File::findFiles, false, "*.zaag");
    files.sort();
    return files;
}

bool ZaagProcessor::saveUserPreset (const juce::File& f)
{
    currentPresetName = f.getFileNameWithoutExtension();

    if (auto xml = buildFullState().createXml())
        return xml->writeTo (f);

    return false;
}

juce::File ZaagProcessor::getInitPresetFile() const
{
    return getPresetFolder().getParentDirectory().getChildFile ("init.zaag");
}

bool ZaagProcessor::saveCustomInit()
{
    const auto name = currentPresetName;
    currentPresetName = "Init";
    const bool ok = [&] { if (auto xml = buildFullState().createXml()) return xml->writeTo (getInitPresetFile()); return false; }();
    currentPresetName = name;
    return ok;
}

void ZaagProcessor::resetCustomInit()
{
    getInitPresetFile().deleteFile();
}

bool ZaagProcessor::loadUserPreset (const juce::File& f)
{
    if (auto xml = juce::parseXML (f))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (! tree.hasType (apvts.state.getType()))
            return false;

        if (auto bin = tree.createXml())
        {
            juce::MemoryBlock mb;
            copyXmlToBinary (*bin, mb);
            setStateInformation (mb.getData(), (int) mb.getSize());
        }

        currentPresetName = f.getFileNameWithoutExtension();
        return true;
    }

    return false;
}

const std::vector<ZaagProcessor::PackPreset>& ZaagProcessor::getPackPresets()
{
    static const std::vector<PackPreset> list = []
    {
        std::vector<std::pair<juce::String, int>> files; // original file name -> resource index
        for (int i = 0; i < ZaagPresetData::namedResourceListSize; ++i)
            files.push_back ({ ZaagPresetData::originalFilenames[i], i });

        // file names start with a number that sets the order
        std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.first.compareNatural (b.first) < 0; });

        std::vector<PackPreset> out;
        for (auto& [file, i] : files)
        {
            PackPreset p;
            p.data = ZaagPresetData::getNamedResource (ZaagPresetData::namedResourceList[i], p.size);
            if (p.data == nullptr)
                continue;

            p.pack = "Kneecapped V2";
            p.name = file.upToLastOccurrenceOf (".", false, false).fromFirstOccurrenceOf (" ", false, false);
            if (auto xml = juce::parseXML (juce::String::fromUTF8 (p.data, p.size)))
                p.name = xml->getStringAttribute ("presetName", p.name);
            out.push_back (p);
        }
        return out;
    }();

    return list;
}

bool ZaagProcessor::loadPackPreset (int index)
{
    const auto& packs = getPackPresets();
    if (index < 0 || index >= (int) packs.size())
        return false;

    const auto& p = packs[(size_t) index];
    if (auto xml = juce::parseXML (juce::String::fromUTF8 (p.data, p.size)))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (! tree.hasType (apvts.state.getType()))
            return false;

        (void) apvts.copyState();
        undoManager.beginNewTransaction();
        applyFullState (tree);
        currentPresetName = p.name;
        return true;
    }

    return false;
}

void ZaagProcessor::switchAB (int slot)
{
    if (slot == abSlot)
        return;

    juce::MemoryBlock current;
    getStateInformation (current);
    abStates[(size_t) abSlot] = juce::ValueTree ("AB").setProperty ("data", current.toBase64Encoding(), nullptr);

    if (abStates[(size_t) slot].isValid())
    {
        juce::MemoryBlock other;
        other.fromBase64Encoding (abStates[(size_t) slot]["data"].toString());
        setStateInformation (other.getData(), (int) other.getSize());
    }

    abSlot = slot;
}

//==============================================================================
// Audio

void ZaagProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;

    for (int e = 0; e < NumEqs; ++e)
    {
        eqs[(size_t) e].prepare (sr, eqDefs()[(size_t) e].numBands);
        eqs[(size_t) e].reset();
    }

    shaper.prepare (sr, subBlock);
    shaper.reset();
    fx2.prepare (sr);
    space.prepare (sr, subBlock);
    clipper.prepare (sr, subBlock);
    subFilter.reset();
    amp = 0.0f;
    gate = false;
    heldNotes.clear();
    heldNotes.reserve (128);
    outGainSmoothed = dbToGain (pOutGain->load());
}

void ZaagProcessor::triggerNote()
{
    trigTime = 0.0;

    if (pPhaseSync->load() > 0.5f)
    {
        phSub = 0.0f;
        phA = pAPhase->load() / 360.0f;
        phB = pBPhase->load() / 360.0f;
    }

    lastNoteHz.store ((float) juce::MidiMessage::getMidiNoteInHertz (currentNote));
    hitWrite = 0;
    hitLen.store (0, std::memory_order_relaxed);
    hitCounter.fetch_add (1, std::memory_order_release);
}

void ZaagProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), n), heldNotes.end());
        heldNotes.push_back (n);
        currentNote = n;
        gate = true;
        triggerNote();
    }
    else if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), n), heldNotes.end());

        if (n == currentNote)
        {
            if (! heldNotes.empty())
            {
                currentNote = heldNotes.back();
                lastNoteHz.store ((float) juce::MidiMessage::getMidiNoteInHertz (currentNote));
            }
            else
            {
                gate = false;
            }
        }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        heldNotes.clear();
        gate = false;

        if (m.isAllSoundOff())
            amp = 0.0f;
    }
}

void ZaagProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    double bpm = pBpm->load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;

    bpm = juce::jlimit (20.0, 999.0, bpm);
    const double spb = sr * 60.0 / bpm;

    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    int pos = 0;
    float peak = 0.0f;

    auto renderUntil = [&] (int end)
    {
        while (pos < end)
        {
            const int n = std::min (subBlock, end - pos);
            renderSubBlock (bufL.data(), bufR.data(), n, spb);

            for (int i = 0; i < n; ++i)
            {
                if (outR != nullptr)
                {
                    outL[pos + i] = bufL[(size_t) i];
                    outR[pos + i] = bufR[(size_t) i];
                }
                else
                {
                    outL[pos + i] = 0.5f * (bufL[(size_t) i] + bufR[(size_t) i]);
                }

                peak = std::max (peak, std::abs (bufL[(size_t) i]));
            }

            pos += n;
        }
    };

    for (const auto meta : midi)
    {
        renderUntil (juce::jlimit (0, numSamples, meta.samplePosition));
        handleMidi (meta.getMessage());
    }

    renderUntil (numSamples);
    outputPeak.store (std::max (peak, outputPeak.load() * 0.9f));
}

void ZaagProcessor::renderSubBlock (float* outL, float* outR, int n, double spb)
{
    const auto& di = destIndex();
    const bool active = gate || amp > 0.0f;
    noteActive.store (active);

    //--- modulation sources (FX envelopes), evaluated once per sub-block
    std::array<float, numFxEnvs> fxv {};
    for (int k = 0; k < numFxEnvs; ++k)
    {
        const double len = syncBeats ((int) fxEnvLen[(size_t) k]->load()) * spb;
        double ph = trigTime / len;
        ph = fxEnvLoop[(size_t) k]->load() > 0.5f ? ph - std::floor (ph) : std::min (ph, 1.0);
        fxv[(size_t) k] = active ? envTables[(size_t) (ShpFx1 + k)].lookup ((float) ph) : envTables[(size_t) (ShpFx1 + k)].lookup (0.0f);
        envPlayhead[(size_t) (ShpFx1 + k)].store (active ? (float) ph : -1.0f);
    }

    std::array<float, maxDests> mod {};
    for (int r = 0; r < numRoutes; ++r)
    {
        const int src = (int) routeSrc[(size_t) r]->load();
        if (src <= 0)
            continue;

        const int dst = (int) routeDst[(size_t) r]->load();
        if (dst >= 0 && dst < maxDests)
            mod[(size_t) dst] += routeAmt[(size_t) r]->load() * fxv[(size_t) (src - 1)];
    }

    //--- EQ bands (with modulation + captured motion)
    const bool motionOn = pMotionOn->load() > 0.5f;
    const double beatPh = trigTime / spb;
    const float mph = (float) (beatPh - std::floor (beatPh));
    motionPhase.store (mph);
    const int capBand = capturingBand.load();
    const float ktRef = pKtRef->load();
    const float ktSemis = (currentNote >= 0 ? (float) currentNote : ktRef) - ktRef;

    for (int e = 0; e < NumEqs; ++e)
    {
        for (int b = 0; b < eqDefs()[(size_t) e].numBands; ++b)
        {
            const auto& bp = bandPtrs[(size_t) e][(size_t) b];
            const auto& dix = di.eq[(size_t) e][(size_t) b];
            BandSettings s;
            s.on = bp.on->load() > 0.5f;
            s.type = (int) bp.type->load();
            s.slope = (int) bp.slope->load();
            s.spread = bp.spread->load();
            s.teeth = bp.teeth->load();
            s.mix = bp.mix->load();

            float oct = mod[(size_t) dix[0]] * 4.0f;
            float gainAdd = mod[(size_t) dix[1]] * 24.0f;
            const float qMul = std::exp2 (mod[(size_t) dix[2]] * 3.0f);

            if (e == MainEq && motionOn && b != capBand && motion[(size_t) b].has.load (std::memory_order_relaxed))
            {
                const auto& m = motion[(size_t) b];
                const float x = mph * (float) MotionLane::steps;
                const int i0 = (int) x % MotionLane::steps;
                const int i1 = (i0 + 1) % MotionLane::steps;
                const float fr = x - std::floor (x);
                oct += m.freqOct[(size_t) i0].load (std::memory_order_relaxed) * (1.0f - fr) + m.freqOct[(size_t) i1].load (std::memory_order_relaxed) * fr;
                gainAdd += m.gainDb[(size_t) i0].load (std::memory_order_relaxed) * (1.0f - fr) + m.gainDb[(size_t) i1].load (std::memory_order_relaxed) * fr;
            }

            oct += bp.kt->load() * ktSemis / 12.0f;
            s.freq = juce::jlimit (10.0f, (float) sr * 0.48f, bp.freq->load() * std::exp2 (oct));
            s.gainDb = juce::jlimit (-60.0f, 60.0f, bp.gain->load() + gainAdd);
            s.q = juce::jlimit (0.05f, 60.0f, bp.q->load() * qMul);
            eqs[(size_t) e].setBand (b, s);

            auto& lv = live[(size_t) e][(size_t) b];
            lv.freq.store (s.freq, std::memory_order_relaxed);
            lv.gain.store (s.gainDb, std::memory_order_relaxed);
            lv.q.store (s.q, std::memory_order_relaxed);
        }
    }

    //--- oscillators
    const bool subOn = pSubOn->load() > 0.5f, aOn = pAOn->load() > 0.5f, bOn = pBOn->load() > 0.5f;
    const float subLevel = juce::jlimit (0.0f, 2.0f, pSubLevel->load() + mod[(size_t) di.sub]);
    const float aLevel = juce::jlimit (0.0f, 2.0f, pALevel->load() + mod[(size_t) di.a]);
    const float bLevel = juce::jlimit (0.0f, 2.0f, pBLevel->load() + mod[(size_t) di.b]);
    const float blend = juce::jlimit (0.0f, 3.0f, pABlend->load() + mod[(size_t) di.blend] * 3.0f);
    const float wtpos = juce::jlimit (0.0f, 1.0f, pBWtPos->load() + mod[(size_t) di.wt]);
    const int subShape = (int) pSubShape->load();
    const int table = (int) pBTable->load();
    const float oscGain = dbToGain (pOscGain->load() + mod[(size_t) di.oscGain] * 24.0f);
    const float pitchMod = mod[(size_t) di.pitch] * 24.0f;

    const float subMul = std::exp2 (std::round (pSubOct->load()));
    const float aMul = std::exp2 (std::round (pAOct->load()) + (std::round (pASemi->load()) + pAFine->load() * 0.01f) / 12.0f);
    const float bMul = std::exp2 (std::round (pBOct->load()) + (std::round (pBSemi->load()) + pBFine->load() * 0.01f) / 12.0f);

    const float subHicut = pSubHicut->load();
    const bool subFilt = subHicut < 19500.0f;
    if (subFilt)
        subFilter.set (subHicut, 0.7071f, sr);

    std::array<bool, 3> envOn {};
    std::array<double, 3> envLen {};
    std::array<bool, 3> envLoop {};
    for (int k = 0; k < 3; ++k)
    {
        envOn[(size_t) k] = oscEnvOn[(size_t) k]->load() > 0.5f;
        envLen[(size_t) k] = syncBeats ((int) oscEnvLen[(size_t) k]->load()) * spb;
        envLoop[(size_t) k] = oscEnvLoop[(size_t) k]->load() > 0.5f;

        double ph = trigTime / envLen[(size_t) k];
        ph = envLoop[(size_t) k] ? ph - std::floor (ph) : std::min (ph, 1.0);
        envPlayhead[(size_t) k].store (active && envOn[(size_t) k] ? (float) ph : -1.0f);
    }

    auto envAt = [&] (int k, double t)
    {
        if (! envOn[(size_t) k])
            return 1.0f;

        double ph = t / envLen[(size_t) k];
        ph = envLoop[(size_t) k] ? ph - std::floor (ph) : std::min (ph, 1.0);
        return envTables[(size_t) k].lookup ((float) ph);
    };

    const float noteHz = currentNote >= 0 ? (float) juce::MidiMessage::getMidiNoteInHertz (currentNote) : lastNoteHz.load();
    const float pitchAmt = pPitchAmt->load();
    const double pitchTimeS = std::max (1.0, (double) pPitchTime->load() * sr * 0.001);
    const float pitchExp = 1.0f + pPitchCurve->load() * 6.0f;
    const double retrigS = retrigBeats ((int) pRetrig->load()) * spb;
    const bool phaseSync = pPhaseSync->load() > 0.5f;
    const float attackInc = 1.0f / (float) std::max (1.0, pAttack->load() * sr * 0.001);
    const float releaseDec = 1.0f / (float) std::max (1.0, pRelease->load() * sr * 0.001);
    const float fsr = (float) sr;
    const auto& wtab = getOscBTable (table);
    int retrigAt = -1;

    for (int i = 0; i < n; ++i)
    {
        if (retrigS > 0.0 && gate && trigTime >= retrigS)
        {
            trigTime -= retrigS;
            retrigAt = i;
            if (phaseSync)
            {
                phSub = 0.0f;
                phA = pAPhase->load() / 360.0f;
                phB = pBPhase->load() / 360.0f;
            }
        }

        amp = gate ? std::min (1.0f, amp + attackInc) : std::max (0.0f, amp - releaseDec);
        float s = 0.0f;

        if (amp > 0.0f)
        {
            const double t = trigTime;
            float pe = 0.0f;

            if (pitchAmt != 0.0f)
            {
                const float x = (float) std::min (1.0, t / pitchTimeS);
                pe = pitchAmt * std::pow (1.0f - x, pitchExp);
            }

            const float hz = noteHz * std::exp2 ((pe + pitchMod) / 12.0f);

            if (subOn)
            {
                const float f = hz * subMul;
                const float dt = std::min (0.5f, f / fsr);
                float v = subWave (subShape, phSub, dt);
                if (subFilt)
                    v = subFilter.lowpass (v);
                s += v * subLevel * envAt (0, t);
                phSub = wrap01 (phSub + dt);
            }

            if (aOn)
            {
                const float f = hz * aMul;
                const float dt = std::min (0.5f, f / fsr);
                s += blendWave (blend, phA, dt) * aLevel * envAt (1, t);
                phA = wrap01 (phA + dt);
            }

            if (bOn)
            {
                const float f = hz * bMul;
                s += wtab.sample (wtpos, phB, f, sr) * bLevel * envAt (2, t);
                phB = wrap01 (phB + std::min (0.5f, f / fsr));
            }

            s *= oscGain * amp;
        }

        mono[(size_t) i] = s;
        voiceOn[(size_t) i] = (gate || amp > 0.0f) ? 1.0f : 0.0f;
        trigTime += 1.0;
    }

    //--- effect chain
    eqs[PreEq].process (mono.data(), n);
    eqs[MainEq].process (mono.data(), n);
    taps[0].push (mono.data(), n);

    shaper.process (mono.data(), n,
                    pShpInput->load() + mod[(size_t) di.shaperIn] * 24.0f,
                    pShpMix->load() + mod[(size_t) di.shaperMix],
                    pShpCurve->load() + mod[(size_t) di.shaperCurve],
                    pShpBypass->load() > 0.5f);

    eqs[PostEq].process (mono.data(), n);
    fx2.process (mono.data(), n, pFlanger->load() + mod[(size_t) di.flanger], pFlDelay->load(),
                 pPhaser->load() + mod[(size_t) di.phaser], pPhFreq->load());

    space.process (mono.data(), outL, outR, n, pSpAmount->load() + mod[(size_t) di.space], pSpSize->load(),
                   pSpDamp->load(), pSpPre->load(), pSpSideCut->load());

    // DC blocker before the clipper, so the clipper's ceiling really is the last word on peaks
    const float dcR = 1.0f - (float) (juce::MathConstants<double>::twoPi * 5.0 / sr);
    {
        float* io[] = { outL, outR };
        for (size_t ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const float x = io[ch][i];
                dcY[ch] = x - dcX[ch] + dcR * dcY[ch];
                dcX[ch] = x;
                io[ch][i] = dcY[ch];
            }
    }

    clipper.process (outL, outR, n, pClipDrive->load() + mod[(size_t) di.drive] * 24.0f, pClipTube->load(),
                     pClipCeil->load(), pClipGate->load() > 0.5f, pClipGateThr->load(), pClipPost->load(),
                     pClipBypass->load() > 0.5f);

    const float og = dbToGain (pOutGain->load());
    const bool stop = pClipStop->load() > 0.5f;
    const float stopCoef = 1.0f - std::exp (-1.0f / (0.003f * (float) sr)); // ~3 ms fade
    bool bad = false;

    for (int i = 0; i < n; ++i)
    {
        outGainSmoothed += (og - outGainSmoothed) * 0.002f;
        stopGain += ((stop ? voiceOn[(size_t) i] : 1.0f) - stopGain) * stopCoef;
        const float g = outGainSmoothed * stopGain;
        outL[i] *= g;
        outR[i] *= g;

        if (! std::isfinite (outL[i]) || ! std::isfinite (outR[i]))
        {
            bad = true;
            outL[i] = outR[i] = 0.0f;
        }

        mono[(size_t) i] = 0.5f * (outL[i] + outR[i]);

        if (i == retrigAt)
        {
            hitWrite = 0;
            hitCounter.fetch_add (1, std::memory_order_release);
        }

        if (hitWrite < hitBufSize)
            hitBuf[(size_t) hitWrite++] = mono[(size_t) i];
    }

    hitLen.store (hitWrite, std::memory_order_release);
    taps[1].push (mono.data(), n);

    if (bad)
    {
        dcX = {}; dcY = {};
        for (auto& e : eqs) e.reset();
        shaper.reset(); fx2.reset(); space.reset(); clipper.reset(); subFilter.reset();
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ZaagProcessor();
}
