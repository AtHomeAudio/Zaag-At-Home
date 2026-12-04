#pragma once

#include "../PluginProcessor.h"
#include "Theme.h"

namespace zaag::ui
{

juce::PopupMenu buildDestinationMenu();

//==============================================================================
// Interactive EQ curve: drag bands, wheel for Q, right-click for type / modulation.
class EqEditor : public juce::Component, private juce::Timer
{
public:
    EqEditor (ZaagProcessor& p, int eqIndex, int tapIndex);
    ~EqEditor() override;

    void setEq (int eqIndex);
    int getEq() const { return eq; }
    int getSelected() const { return selected; }
    void select (int band);

    std::function<void (int)> onBandSelected;

    bool showSpectrum = true;
    bool range48 = true;
    bool harmonicMode = false;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    void timerCallback() override;

    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (4.0f).withTrimmedLeft (26.0f).withTrimmedBottom (14.0f); }
    float xForFreq (float f) const;
    float freqForX (float x) const;
    float yForDb (float db) const;
    float dbForY (float y) const;
    float dbRange() const { return range48 ? 48.0f : 24.0f; }

    int numBands() const { return eqDefs()[(size_t) eq].numBands; }
    BandSettings liveSettings (int b) const;
    juce::Point<float> bandPos (int b) const;
    int hitBand (juce::Point<float>) const;
    juce::RangedAudioParameter* param (int b, const char* field) const;
    float paramValue (int b, const char* field) const;
    void setParamValue (int b, const char* field, float v);
    void showBandMenu (int b);
    void finishCapture();

    ZaagProcessor& proc;
    int eq;
    int tap;
    int selected = 0, hover = -1;

    // drag state
    int dragBand = -1;
    bool dragQ = false;
    float dragStartFreq = 0, dragStartGain = 0, dragStartQ = 0;
    juce::Point<float> dragStartPos;

    // capture motion
    bool capturing = false;
    float capBaseFreq = 0, capBaseGain = 0;
    int capLastStep = -1;

    // spectrum
    juce::dsp::FFT fft { 11 };
    std::vector<float> fftData, window, specDb, peakDb;

    // fancy visuals
    struct TrailPoint { float freq, db; };
    std::array<std::array<TrailPoint, 16>, maxBands> trails {};
    std::array<int, maxBands> trailHead {}, trailCount {};
    float hitFlash = 0.0f;
    int lastHit = 0;
};

//==============================================================================
// EQ curve + header buttons + controls for the selected band.
class EqPanel : public Panel, private juce::Timer
{
public:
    EqPanel (ZaagProcessor& p, int eqIndex, int tapIndex, bool withPreToggle, juce::String title);

    void resized() override;

private:
    void rebuildBandControls();
    void timerCallback() override;

    ZaagProcessor& proc;
    EqEditor editor;
    bool hasPre;

    juce::TextButton preBtn { "PRE EQ" }, mainBtn { "MAIN EQ" }, hmBtn { "HM" }, rangeBtn { "48 dB" }, specBtn { "SPEC" },
        captureBtn { "CAPTURE MOTION" }, clearBtn { "CLEAR" }, resetBtn { "RESET" };
    std::unique_ptr<ParamToggle> motionToggle;

    juce::Label bandLabel;
    std::unique_ptr<Knob> freq, gain, q, spread, teeth, mix, keyTrack;
    juce::Rectangle<int> knobStrip;
    void layoutKnobs();
    std::unique_ptr<ParamCombo> type, slope;
    std::unique_ptr<ParamToggle> on;
    int boundEq = -1, boundBand = -1;
};

} // namespace zaag::ui
