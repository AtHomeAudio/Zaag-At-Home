#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ParamEq.h"
#include "dsp/Oscillators.h"
#include "dsp/Shape.h"

namespace zaag
{

//==============================================================================
// EQs
enum EqId { PreEq = 0, MainEq = 1, PostEq = 2, NumEqs = 3 };

struct EqDef
{
    const char* prefix;
    const char* name;
    int numBands;
    std::array<float, 8> defaultFreqs;
};

inline const std::array<EqDef, NumEqs>& eqDefs()
{
    static const std::array<EqDef, NumEqs> d { {
        { "pre",  "Pre EQ",  4, { 60.0f, 250.0f, 1000.0f, 4000.0f } },
        { "main", "Main EQ", 8, { 40.0f, 90.0f, 200.0f, 450.0f, 1000.0f, 2200.0f, 5000.0f, 11000.0f } },
        { "post", "Post EQ", 5, { 40.0f, 150.0f, 600.0f, 2500.0f, 10000.0f } },
    } };
    return d;
}

constexpr int maxBands = 8;

inline juce::String bandId (int eq, int band, const char* field)
{
    return juce::String (eqDefs()[(size_t) eq].prefix) + "_b" + juce::String (band + 1) + "_" + field;
}

//==============================================================================
// Drawn shapes (stored in the state tree, not as parameters)
enum ShapeId { ShpEnvSub = 0, ShpEnvA, ShpEnvB, ShpFx1, ShpFx2, ShpFx3, ShpFx4, ShpShaper, NumShapes };
constexpr int numFxEnvs = 4;

inline const char* shapeKey (int id)
{
    static const char* keys[] = { "envSub", "envA", "envB", "fx1", "fx2", "fx3", "fx4", "shaper" };
    return keys[id];
}

inline ShapePoints defaultShape (int id)
{
    switch (id)
    {
        case ShpEnvSub:
        case ShpEnvA:
        case ShpEnvB:   return { { 0, 1, 0 }, { 1, 1, 0 } };
        case ShpFx1:    return { { 0, 1, 0 }, { 0.35f, 0.35f, 0 }, { 1, 0, 0 } };
        case ShpFx2:    return { { 0, 1, 0 }, { 0.3f, 0.55f, 0 }, { 1, 0, 0 } };
        case ShpFx3:    return { { 0, 1, 0 }, { 0.4f, 0.25f, 0 }, { 1, 0, 0 } };
        case ShpFx4:    return { { 0, 1, 0 }, { 0.5f, 0.4f, 0 }, { 1, 0, 0 } };
        case ShpShaper: return { { 0, 0, 0 }, { 1, 1, 0 } };
        default:        return { { 0, 0, 0 }, { 1, 1, 0 } };
    }
}

//==============================================================================
// Tempo-synced lengths
inline const juce::StringArray& syncNames()
{
    static const juce::StringArray n { "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars" };
    return n;
}

inline double syncBeats (int index)
{
    static constexpr double b[] = { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 };
    return b[juce::jlimit (0, 6, index)];
}

inline const juce::StringArray& retrigNames()
{
    static const juce::StringArray n { "Off", "1/16", "1/8", "1/4", "1/2", "1 bar" };
    return n;
}

inline double retrigBeats (int index)
{
    static constexpr double b[] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0 };
    return b[juce::jlimit (0, 5, index)];
}

//==============================================================================
// Modulation destinations
enum class DestKind
{
    EqFreq, EqGain, EqQ,
    ShaperIn, ShaperMix, ShaperCurve,
    OscGain, SubLevel, ALevel, BLevel, ABlend, BWtPos, Pitch,
    Flanger, Phaser, Space, ClipDrive
};

struct Dest
{
    DestKind kind;
    int eq = -1, band = -1;
    juce::String name;
};

inline const std::vector<Dest>& getDests()
{
    static const std::vector<Dest> dests = []
    {
        std::vector<Dest> d;

        for (int eq : { MainEq, PreEq, PostEq })
            for (int b = 0; b < eqDefs()[(size_t) eq].numBands; ++b)
            {
                const juce::String base = juce::String (eqDefs()[(size_t) eq].name) + " " + juce::String (b + 1);
                d.push_back ({ DestKind::EqFreq, eq, b, base + " / Freq" });
                d.push_back ({ DestKind::EqGain, eq, b, base + " / Gain" });
                d.push_back ({ DestKind::EqQ,    eq, b, base + " / Q" });
            }

        d.push_back ({ DestKind::ShaperIn,    -1, -1, "Shaper / Input" });
        d.push_back ({ DestKind::ShaperMix,   -1, -1, "Shaper / Dry-Wet" });
        d.push_back ({ DestKind::ShaperCurve, -1, -1, "Shaper / Curve" });
        d.push_back ({ DestKind::OscGain,     -1, -1, "Osc / Output" });
        d.push_back ({ DestKind::SubLevel,    -1, -1, "Sub / Level" });
        d.push_back ({ DestKind::ALevel,      -1, -1, "Osc A / Level" });
        d.push_back ({ DestKind::BLevel,      -1, -1, "Osc B / Level" });
        d.push_back ({ DestKind::ABlend,      -1, -1, "Osc A / Blend" });
        d.push_back ({ DestKind::BWtPos,      -1, -1, "Osc B / WT Pos" });
        d.push_back ({ DestKind::Pitch,       -1, -1, "Pitch" });
        d.push_back ({ DestKind::Flanger,     -1, -1, "FX2 / Flanger" });
        d.push_back ({ DestKind::Phaser,      -1, -1, "FX2 / Phaser" });
        d.push_back ({ DestKind::Space,       -1, -1, "Space / Amount" });
        d.push_back ({ DestKind::ClipDrive,   -1, -1, "Clipper / Drive" });
        return d;
    }();

    return dests;
}

inline int findDest (DestKind kind, int eq = -1, int band = -1)
{
    const auto& d = getDests();
    for (size_t i = 0; i < d.size(); ++i)
        if (d[i].kind == kind && d[i].eq == eq && d[i].band == band)
            return (int) i;
    return -1;
}

constexpr int numRoutes = 16;

inline juce::String routeId (int slot, const char* field) { return "mod" + juce::String (slot + 1) + "_" + field; }

//==============================================================================
inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pid = [] (const String& id) { return ParameterID { id, 1 }; };

    auto fmt = [] (const String& unit, int decimals)
    {
        return AudioParameterFloatAttributes().withStringFromValueFunction ([unit, decimals] (float v, int)
        {
            return String (v, decimals) + (unit.isEmpty() ? "" : " " + unit);
        });
    };

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v * 100.0f, 1) + " %"; });

    auto hz = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
    {
        return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (v, 1) + " Hz";
    });

    auto freqRange = [] (float lo, float hi)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    };

    auto addF = [&] (const String& id, const String& name, NormalisableRange<float> r, float def, AudioParameterFloatAttributes a)
    {
        layout.add (std::make_unique<AudioParameterFloat> (pid (id), name, r, def, a));
    };

    auto addB = [&] (const String& id, const String& name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (pid (id), name, def));
    };

    auto addC = [&] (const String& id, const String& name, const StringArray& choices, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (pid (id), name, choices, def));
    };

    //--- global / synth
    addF ("osc_gain", "Osc Output", { -24.0f, 36.0f, 0.01f }, 14.5f, fmt ("dB", 1));
    addB ("phase_sync", "Phase Sync", true);
    addC ("retrig", "Retrig", retrigNames(), 0);
    addF ("pitch_amt", "Pitch Env Amount", { -48.0f, 48.0f, 0.01f }, 0.0f, fmt ("st", 2));
    addF ("pitch_time", "Pitch Env Time", NormalisableRange<float> (1.0f, 1000.0f, 0.0f, 0.4f), 40.0f, fmt ("ms", 1));
    addF ("pitch_curve", "Pitch Env Curve", { 0.0f, 1.0f }, 0.5f, pct);
    addF ("attack", "Attack", NormalisableRange<float> (0.0f, 50.0f, 0.0f, 0.5f), 0.5f, fmt ("ms", 2));
    addF ("release", "Release", NormalisableRange<float> (1.0f, 2000.0f, 0.0f, 0.4f), 15.0f, fmt ("ms", 1));
    layout.add (std::make_unique<AudioParameterInt> (pid ("kt_ref"), "Key Track Ref", 0, 127, 48,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return MidiMessage::getMidiNoteName (v, true, true, 3); })));
    addF ("fallback_bpm", "Fallback BPM", { 60.0f, 300.0f, 0.1f }, 150.0f, fmt ("bpm", 1));
    addF ("out_gain", "Output", { -36.0f, 12.0f, 0.01f }, -3.0f, fmt ("dB", 1));

    //--- sub
    addB ("sub_on", "Sub On", true);
    addC ("sub_shape", "Sub Shape", subShapeNames(), 0);
    layout.add (std::make_unique<AudioParameterInt> (pid ("sub_oct"), "Sub Octave", -4, 2, -2));
    addF ("sub_level", "Sub Level", { 0.0f, 1.0f }, 0.67f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 3); }));
    addF ("sub_hicut", "Sub High Cut", freqRange (20.0f, 20000.0f), 20000.0f, hz);

    //--- osc A / B
    for (auto [p, nm, on, lvl] : { std::tuple<const char*, const char*, bool, float> { "a", "Osc A", true, 0.3f },
                                   std::tuple<const char*, const char*, bool, float> { "b", "Osc B", false, 0.25f } })
    {
        const String pre = String ("osc") + p + "_";
        addB (pre + "on", String (nm) + " On", on);
        layout.add (std::make_unique<AudioParameterInt> (pid (pre + "oct"), String (nm) + " Octave", -3, 3, 0));
        layout.add (std::make_unique<AudioParameterInt> (pid (pre + "semi"), String (nm) + " Semitone", -12, 12, 0));
        addF (pre + "fine", String (nm) + " Fine", { -100.0f, 100.0f, 0.1f }, 0.0f, fmt ("ct", 1));
        addF (pre + "phase", String (nm) + " Phase", { 0.0f, 360.0f, 0.1f }, 0.0f, fmt ("deg", 1));
        addF (pre + "level", String (nm) + " Level", { 0.0f, 1.0f }, lvl, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 3); }));
    }

    addF ("osca_blend", "Osc A Blend", { 0.0f, 3.0f }, 2.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
    {
        static const char* n[] = { "Sine", "Tri", "Saw", "Square" };
        const int i = (int) std::round (v);
        return std::abs (v - (float) i) < 0.02f ? String (n[i]) : String (v, 2);
    }));
    addC ("oscb_table", "Osc B Table", WavetableBank::choiceNames(), 0);
    addF ("oscb_wtpos", "Osc B WT Pos", { 0.0f, 1.0f }, 0.35f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 3); }));

    //--- osc level envelopes
    for (auto [p, nm] : { std::pair<const char*, const char*> { "env_sub", "Sub Env" },
                          std::pair<const char*, const char*> { "env_a", "Osc A Env" },
                          std::pair<const char*, const char*> { "env_b", "Osc B Env" } })
    {
        addB (String (p) + "_on", String (nm) + " On", false);
        addC (String (p) + "_len", String (nm) + " Length", syncNames(), 3);
        addB (String (p) + "_loop", String (nm) + " Loop", false);
    }

    //--- FX envelopes
    for (int i = 0; i < numFxEnvs; ++i)
    {
        const String p = "fxenv" + String (i + 1) + "_";
        addC (p + "len", "FX Env " + String (i + 1) + " Length", syncNames(), 3);
        addB (p + "loop", "FX Env " + String (i + 1) + " Loop", true);
    }

    //--- mod routes
    StringArray srcNames { "None" };
    for (int i = 0; i < numFxEnvs; ++i)
        srcNames.add ("Env " + String (i + 1));

    StringArray destNames;
    for (auto& d : getDests())
        destNames.add (d.name);

    for (int r = 0; r < numRoutes; ++r)
    {
        addC (routeId (r, "src"), "Route " + String (r + 1) + " Source", srcNames, 0);
        addC (routeId (r, "dst"), "Route " + String (r + 1) + " Dest", destNames, 0);
        addF (routeId (r, "amt"), "Route " + String (r + 1) + " Amount", { -2.0f, 2.0f, 0.001f }, 0.5f, pct);
    }

    //--- EQs
    for (int eq = 0; eq < NumEqs; ++eq)
    {
        const auto& def = eqDefs()[(size_t) eq];

        for (int b = 0; b < def.numBands; ++b)
        {
            const String nm = String (def.name) + " " + String (b + 1) + " ";
            addB (bandId (eq, b, "on"), nm + "On", true);
            addC (bandId (eq, b, "type"), nm + "Type", eqTypeNames(), 0);
            addF (bandId (eq, b, "freq"), nm + "Freq", freqRange (20.0f, 20000.0f), def.defaultFreqs[(size_t) b], hz);
            addF (bandId (eq, b, "gain"), nm + "Gain", { -48.0f, 48.0f, 0.01f }, 0.0f, fmt ("dB", 2));
            addF (bandId (eq, b, "q"), nm + "Q", NormalisableRange<float> (0.1f, 40.0f, 0.0f, 0.3f), 0.71f, fmt ("Q", 2));
            addC (bandId (eq, b, "slope"), nm + "Slope", eqSlopeNames(), 1);
            addF (bandId (eq, b, "spread"), nm + "Spread", { 0.05f, 3.0f, 0.001f }, 0.5f, fmt ("oct", 3));
            addF (bandId (eq, b, "teeth"), nm + "Teeth", { 0.0f, 1.0f }, 0.4f, pct);
            addF (bandId (eq, b, "mix"), nm + "Mix", { 0.0f, 1.0f }, 1.0f, pct);
            addF (bandId (eq, b, "kt"), nm + "Key Track", { 0.0f, 1.0f }, 0.0f, pct);
        }
    }

    addB ("motion_on", "EQ Motion", true);

    //--- waveshaper
    addB ("shp_bypass", "Shaper Bypass", false);
    addF ("shp_input", "Shaper Input", { -24.0f, 36.0f, 0.01f }, 0.0f, fmt ("dB", 1));
    addF ("shp_mix", "Shaper Dry/Wet", { 0.0f, 1.0f }, 1.0f, pct);
    addF ("shp_curve", "Shaper Curve", { -1.0f, 1.0f }, 0.0f, pct);

    //--- space
    addF ("sp_amount", "Space", { 0.0f, 1.0f }, 0.0f, pct);
    addF ("sp_size", "Space Size", { 0.0f, 1.0f }, 0.5f, pct);
    addF ("sp_damp", "Space Damping", { 0.0f, 1.0f }, 0.5f, pct);
    addF ("sp_predelay", "Space Pre-delay", { 0.0f, 200.0f, 0.1f }, 0.0f, fmt ("ms", 1));
    addF ("sp_sidecut", "Side Low Cut", freqRange (20.0f, 2000.0f), 300.0f, hz);

    //--- FX2
    addF ("fx2_flanger", "Static Flanger", { 0.0f, 1.0f }, 0.0f, pct);
    addF ("fx2_delay", "Flanger Delay", NormalisableRange<float> (0.05f, 20.0f, 0.0f, 0.5f), 2.0f, fmt ("ms", 2));
    addF ("fx2_phaser", "Static Phaser", { 0.0f, 1.0f }, 0.0f, pct);
    addF ("fx2_phfreq", "Phaser Freq", freqRange (40.0f, 12000.0f), 800.0f, hz);

    //--- final clipper
    addB ("clip_bypass", "Clipper Bypass", false);
    addF ("clip_drive", "Clip Drive", { 0.0f, 36.0f, 0.01f }, 0.0f, fmt ("dB", 1));
    addF ("clip_tube", "Tube Drive", { 0.0f, 1.0f }, 0.0f, pct);
    addF ("clip_ceiling", "Ceiling", { -24.0f, 0.0f, 0.01f }, 0.0f, fmt ("dB", 1));
    addB ("clip_gate", "Gate", false);
    addF ("clip_gate_thr", "Gate Threshold", { -80.0f, 0.0f, 0.1f }, -40.0f, fmt ("dB", 1));
    addF ("clip_post", "Post Gain", { 0.0f, 2.0f }, 1.0f, pct);
    addB ("clip_stop", "Stop", true);

    return layout;
}

} // namespace zaag
