#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "dsp/Effects.h"
#include "dsp/Oscillators.h"
#include "dsp/ParamEq.h"
#include "dsp/Shape.h"

namespace zaag
{

// Lock-free sample ring the audio thread writes and the UI reads for the spectrum view.
struct AnalyzerTap
{
    static constexpr int size = 16384;
    std::array<float, size> buf {};
    std::atomic<int> writePos { 0 };

    void push (const float* x, int n) noexcept
    {
        int w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
            buf[(size_t) ((w + i) & (size - 1))] = x[i];
        writePos.store ((w + n) & (size - 1), std::memory_order_release);
    }

    void read (float* dest, int n) const noexcept
    {
        const int w = writePos.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            dest[i] = buf[(size_t) ((w - n + i) & (size - 1))];
    }
};

// Recorded EQ band movement over one beat ("capture motion"), stored as offsets from the band's base.
struct MotionLane
{
    static constexpr int steps = 128;
    std::array<std::atomic<float>, steps> freqOct {};
    std::array<std::atomic<float>, steps> gainDb {};
    std::atomic<bool> has { false };

    void clear()
    {
        for (int i = 0; i < steps; ++i)
        {
            freqOct[(size_t) i].store (0.0f);
            gainDb[(size_t) i].store (0.0f);
        }
        has.store (false);
    }
};

struct LiveBand
{
    std::atomic<float> freq { 1000.0f }, gain { 0.0f }, q { 0.71f };
};

} // namespace zaag

//==============================================================================
class ZaagProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    ZaagProcessor();
    ~ZaagProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Zaag At Home"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return currentPresetName; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    // Drawn shapes
    zaag::ShapePoints getShape (int id) const;
    void setShape (int id, const zaag::ShapePoints& pts, bool undoable = true);
    juce::ValueTree getShapesTree() { return apvts.state.getOrCreateChildWithName ("SHAPES", nullptr); }

    // Mod routes
    int addRoute (int envIndex, int destIndex, float amount);
    void removeRoute (int slot);
    float getParam (const juce::String& id) const;
    void setParam (const juce::String& id, float realValue);

    // Capture motion (main EQ)
    std::array<zaag::MotionLane, zaag::maxBands> motion;
    std::atomic<int> capturingBand { -1 };
    std::atomic<bool> captureArmed { false };
    void clearMotion();

    // Presets & A/B
    static juce::StringArray getFactoryPresetNames();
    void loadFactoryPreset (int index);
    juce::File getPresetFolder() const;
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::File& f);
    bool loadUserPreset (const juce::File& f);

    // Preset packs compiled into the plugin
    struct PackPreset { juce::String pack, name; const char* data = nullptr; int size = 0; };
    static const std::vector<PackPreset>& getPackPresets();
    bool loadPackPreset (int index);
    void switchAB (int slot);
    int getABSlot() const { return abSlot; }
    juce::String currentPresetName { "Init" };
    float uiScale = 0.85f;

    // UI feedback (written by the audio thread)
    std::array<zaag::AnalyzerTap, 2> taps;   // 0 = after main EQ, 1 = final output
    std::array<std::atomic<float>, zaag::NumShapes> envPlayhead {};
    std::atomic<float> motionPhase { 0.0f };
    std::atomic<float> lastNoteHz { 65.406f };
    std::atomic<bool> noteActive { false };
    std::array<std::array<zaag::LiveBand, zaag::maxBands>, zaag::NumEqs> live {};
    std::atomic<float> outputPeak { 0.0f };

    double getCurrentSampleRate() const { return sr; }

    // Wavetables (Osc B). The user table is imported from a WAV and saved with the state.
    bool importWavetable (const juce::File& f, juce::String& error);
    const zaag::Wavetable& getOscBTable (int index) const noexcept;
    juce::String getUserTableName() const { return userTableName; }
    bool hasUserTable() const noexcept { return userTable.load() != nullptr; }

    // Kick-reactive visuals: bumped on every (re)trigger, plus the output since the latest hit.
    std::atomic<int> hitCounter { 0 };
    static constexpr int hitBufSize = 1 << 16;
    std::vector<float> hitBuf = std::vector<float> ((size_t) hitBufSize);
    std::atomic<int> hitLen { 0 };

    // Randomizer / init preset
    enum RandomCat
    {
        RndOsc = 1 << 0, RndOscEnv = 1 << 1, RndMainEq = 1 << 2, RndPrePostEq = 1 << 3, RndMod = 1 << 4,
        RndShaper = 1 << 5, RndSpace = 1 << 6, RndFx2 = 1 << 7, RndClipper = 1 << 8,
        RndAll = (1 << 9) - 1
    };
    static juce::StringArray getRandomCategoryNames();
    void randomize (juce::uint32 categories, int key = -1); // key 0..11 = kick from key (C..B)
    juce::File getInitPresetFile() const;
    bool hasCustomInit() const { return getInitPresetFile().existsAsFile(); }
    bool saveCustomInit();
    void resetCustomInit();

private:
    juce::AudioProcessorEditor* createEditor() override;

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { rebuildAllShapes(); }
    void rebuildAllShapes();
    void rebuildShape (int id);
    void resetToDefaults();

    void handleMidi (const juce::MidiMessage& m);
    void triggerNote();
    void renderSubBlock (float* outL, float* outR, int n, double samplesPerBeat);

    struct BandPtrs
    {
        std::atomic<float>* on {}, *type {}, *freq {}, *gain {}, *q {}, *slope {}, *spread {}, *teeth {}, *mix {}, *kt {};
    };

    std::atomic<float>* p (const char* id) { return apvts.getRawParameterValue (id); }

    // cached parameter pointers
    std::array<std::array<BandPtrs, zaag::maxBands>, zaag::NumEqs> bandPtrs {};
    std::array<std::atomic<float>*, zaag::numRoutes> routeSrc {}, routeDst {}, routeAmt {};
    std::array<std::atomic<float>*, 3> oscEnvOn {}, oscEnvLen {}, oscEnvLoop {};
    std::array<std::atomic<float>*, zaag::numFxEnvs> fxEnvLen {}, fxEnvLoop {};

    std::atomic<float>* pOscGain {}, *pPhaseSync {}, *pRetrig {}, *pPitchAmt {}, *pPitchTime {}, *pPitchCurve {},
        *pAttack {}, *pRelease {}, *pBpm {}, *pOutGain {},
        *pSubOn {}, *pSubShape {}, *pSubOct {}, *pSubLevel {}, *pSubHicut {},
        *pAOn {}, *pAOct {}, *pASemi {}, *pAFine {}, *pAPhase {}, *pALevel {}, *pABlend {},
        *pBOn {}, *pBOct {}, *pBSemi {}, *pBFine {}, *pBPhase {}, *pBLevel {}, *pBTable {}, *pBWtPos {},
        *pMotionOn {},
        *pShpBypass {}, *pShpInput {}, *pShpMix {}, *pShpCurve {},
        *pSpAmount {}, *pSpSize {}, *pSpDamp {}, *pSpPre {}, *pSpSideCut {},
        *pFlanger {}, *pFlDelay {}, *pPhaser {}, *pPhFreq {},
        *pClipBypass {}, *pClipDrive {}, *pClipTube {}, *pClipCeil {}, *pClipGate {}, *pClipGateThr {}, *pClipPost {}, *pClipStop {}, *pKtRef {};

    // DSP
    double sr = 44100.0;
    static constexpr int subBlock = 32;
    std::array<zaag::ShapeTable<512>, zaag::NumShapes - 1> envTables;
    std::array<zaag::ParamEq, zaag::NumEqs> eqs;
    zaag::Waveshaper shaper;
    zaag::Fx2 fx2;
    zaag::Space space;
    zaag::FinalClipper clipper;
    zaag::Svf subFilter;

    std::array<float, subBlock> mono {}, bufL {}, bufR {}, voiceOn {};
    float stopGain = 0.0f;
    std::array<float, 2> dcX {}, dcY {};

    // voice
    std::vector<int> heldNotes;
    int currentNote = -1;
    bool gate = false;
    float amp = 0.0f;
    double trigTime = 0.0;   // samples since last (re)trigger
    float phSub = 0, phA = 0, phB = 0;
    float outGainSmoothed = 1.0f;

    // A/B
    std::array<juce::ValueTree, 2> abStates;
    int abSlot = 0;

    juce::ValueTree buildFullState();
    void applyFullState (juce::ValueTree tree);
    void setUserTable (std::vector<float> frames, int numFrames, const juce::String& name);

    std::atomic<const zaag::Wavetable*> userTable { nullptr };
    std::vector<std::unique_ptr<zaag::Wavetable>> userTableStore; // keeps recent tables alive for the audio thread
    std::vector<float> userTableRaw;
    int userTableFrames = 0;
    juce::String userTableName;
    int hitWrite = 0;

    juce::ValueTree motionToTree() const;
    void motionFromTree (const juce::ValueTree& t);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZaagProcessor)
};
