#pragma once

#include "PluginProcessor.h"
#include <juce_opengl/juce_opengl.h>
#include "ui/Pages.h"
#include "ui/LookPanel.h"
#include "ui/Vfx.h"

//==============================================================================
class OscPage : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit OscPage (ZaagProcessor& p);
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    ZaagProcessor& proc;
    zaag::ui::Panel globalPanel { "VOICE", zaag::ui::col::pink },
                    subPanel { "SUB", zaag::ui::col::cyan },
                    aPanel { "OSC A / BASIC", zaag::ui::envColour (1) },
                    bPanel { "OSC B / WAVETABLE", zaag::ui::col::pink };

    std::vector<std::unique_ptr<juce::Component>> owned;
    template <typename T, typename... Args>
    T* make (Args&&... args)
    {
        auto c = std::make_unique<T> (std::forward<Args> (args)...);
        auto* raw = c.get();
        addAndMakeVisible (*raw);
        owned.push_back (std::move (c));
        return raw;
    }

    // global
    zaag::ui::Knob *oscGain {}, *attack {}, *release {}, *pitchAmt {}, *pitchTime {}, *pitchCurve {}, *bpm {}, *outGain {}, *ktRef {};
    zaag::ui::ParamToggle* phaseSync {};
    zaag::ui::ParamCombo* retrig {};
    juce::Label retrigLabel;

    // sub
    zaag::ui::ParamToggle* subOn {};
    zaag::ui::ShapeSelector* subShape {};
    zaag::ui::Knob *subOct {}, *subLevel {}, *subCut {};

    // A
    zaag::ui::ParamToggle* aOn {};
    zaag::ui::WaveDisplay* aWave {};
    zaag::ui::Knob *aOct {}, *aSemi {}, *aFine {}, *aPhase {}, *aBlend {}, *aLevel {};

    // B
    zaag::ui::ParamToggle* bOn {};
    zaag::ui::ParamCombo* bTable {};
    zaag::ui::WaveDisplay* bWave {};
    zaag::ui::Knob *bOct {}, *bSemi {}, *bFine {}, *bPhase {}, *bPos {}, *bLevel {};
    juce::TextButton bImport { "IMPORT" };
    juce::Label bUserName;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragOver = false;
    void importWavetable (const juce::File& f);
    void timerCallback() override;

    zaag::ui::OscEnvPanel *envSub {}, *envA {}, *envB {};
};

//==============================================================================
class ZaagPage : public juce::Component
{
public:
    explicit ZaagPage (ZaagProcessor& p);
    void resized() override;

private:
    ZaagProcessor& proc;

    std::vector<std::unique_ptr<juce::Component>> owned;
    template <typename T, typename... Args>
    T* make (Args&&... args)
    {
        auto c = std::make_unique<T> (std::forward<Args> (args)...);
        auto* raw = c.get();
        addAndMakeVisible (*raw);
        owned.push_back (std::move (c));
        return raw;
    }

    zaag::ui::Panel spacePanel { "STEREO SPACE", zaag::ui::col::cyan },
                    shaperPanel { "WAVESHAPER", zaag::ui::col::pink },
                    fxPanel { "FX2", zaag::ui::envColour (1) },
                    clipPanel { "FINAL CLIPPER", zaag::ui::col::pink };

    zaag::ui::Knob *spAmount {}, *spSize {}, *spDamp {}, *spPre {}, *spCut {};
    zaag::ui::EqPanel *mainEq {}, *postEq {};
    zaag::ui::ShapeEditor* shaper {};
    zaag::ui::Knob *shpIn {}, *shpMix {}, *shpCurve {};
    zaag::ui::ParamToggle* shpBypass {};
    juce::TextButton shpReset { "RESET" };
    std::array<zaag::ui::FxEnvPanel*, zaag::numFxEnvs> envs {};
    zaag::ui::RoutesPanel* routes {};
    zaag::ui::Knob *flanger {}, *flDelay {}, *phaser {}, *phFreq {};
    zaag::ui::Knob *drive {}, *tube {}, *ceiling {}, *gateThr {}, *post {};
    zaag::ui::ParamToggle *gateOn {}, *clipBypass {}, *stopBtn {};
};

//==============================================================================
class ZaagEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ZaagEditor (ZaagProcessor&);
    ~ZaagEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int baseW = 1280, baseH = 860;

    void showPageForTest (int page)
    {
        (page == 0 ? page1Btn : page2Btn).setToggleState (true, juce::dontSendNotification);
        showPage (page);
    }

private:
    void timerCallback() override;
    void vfxTick();
    void showPage (int page);
    void showPresetMenu();
    void showRandomMenu();
    void showLookPanel();
    void stepPreset (int delta);
    void setScale (float s);
    void refreshPresetLabel();
    void buildPages();
    void applyColours();
    void applyLook();
    void layoutContent();

    struct LambdaTimer : juce::Timer
    {
        std::function<void()> fn;
        void timerCallback() override { if (fn) fn(); }
    };

    struct ArrowButton : juce::Button
    {
        ArrowButton() : juce::Button ("more") {}
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            getLookAndFeel().drawButtonBackground (g, *this, {}, over, down);
            const auto c = getLocalBounds().toFloat().getCentre();
            juce::Path p;
            p.addTriangle (c.x - 4.0f, c.y - 2.0f, c.x + 4.0f, c.y - 2.0f, c.x, c.y + 3.0f);
            g.setColour (zaag::ui::col::text.withAlpha (0.8f));
            g.fillPath (p);
        }
    };

    ZaagProcessor& proc;
    zaag::ui::ZaagLnF lnf;
    juce::TooltipWindow tooltips { this, 600 };
    juce::OpenGLContext glContext;

    juce::Component content;
    zaag::ui::VfxBackground background;
    zaag::ui::GlowOverlay glow;
    juce::Label titleA, titleB;
    juce::TextButton presetBtn, prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" }, initBtn { "INIT" },
        randomBtn { "RANDOM" }, undoBtn { "UNDO" }, redoBtn { "REDO" }, aBtn { "A" }, bBtn { "B" }, lookBtn { "LOOK" },
        sizeBtn { "SIZE" }, page1Btn { "01 OSCILLATORS" }, page2Btn { "02 ZAAG" };
    ArrowButton randomMenuBtn;

    std::unique_ptr<OscPage> oscPage;
    std::unique_ptr<ZaagPage> zaagPage;
    juce::MidiKeyboardComponent keyboard;
    juce::Label footer;
    zaag::ui::HitScope scope;

    std::unique_ptr<juce::FileChooser> chooser;
    LambdaTimer vfxTimer;
    float scale = 0.85f;
    int presetIndex = 0, currentPage = 1;
    juce::uint32 randomMask = ZaagProcessor::RndAll;

    // effects state
    int lastHit = 0;
    double lastTickMs = 0.0;
    float hitEnergy = 0.0f, shakeX = 0.0f, shakeY = 0.0f;
    bool lookDirty = false, glAttached = false;
    double lookDirtyAt = 0.0;
    juce::String appliedTheme;
};
