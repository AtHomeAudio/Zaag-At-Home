#include "PluginEditor.h"

using namespace zaag;
using namespace zaag::ui;

//==============================================================================
OscPage::OscPage (ZaagProcessor& p) : proc (p)
{
    for (auto* panel : { &globalPanel, &subPanel, &aPanel, &bPanel })
        addAndMakeVisible (panel);

    auto& s = p.apvts;

    oscGain = make<Knob> (s, "osc_gain", "Osc Output", col::pink);
    oscGain->setTooltip ("Oscillator level into the EQ / waveshaper chain");
    attack = make<Knob> (s, "attack", "Attack", col::pink);
    release = make<Knob> (s, "release", "Release", col::pink);
    pitchAmt = make<Knob> (s, "pitch_amt", "Pitch Env", col::yellow);
    pitchTime = make<Knob> (s, "pitch_time", "Pitch Time", col::yellow);
    pitchCurve = make<Knob> (s, "pitch_curve", "Pitch Curve", col::yellow);
    bpm = make<Knob> (s, "fallback_bpm", "BPM (no host)", col::cyan);
    bpm->setTooltip ("Tempo used for synced envelopes when the host does not report one (e.g. standalone)");
    outGain = make<Knob> (s, "out_gain", "Output", col::pink);
    ktRef = make<Knob> (s, "kt_ref", "Key Ref", col::yellow);
    ktRef->setTooltip ("Key tracking reference: EQ bands with Key Trk sit at their set frequency on this note and follow the keyboard from there");
    phaseSync = make<ParamToggle> (s, "phase_sync", "PHASE: SYNC");
    phaseSync->setTooltip ("Restart oscillator phases on every note so every kick sounds identical");
    retrig = make<ParamCombo> (s, "retrig");
    retrig->setTooltip ("Retrigger the kick (envelopes + phase) at this rate while a note is held");
    retrigLabel.setText ("RETRIG", juce::dontSendNotification);
    retrigLabel.setFont (uiFont (10.0f, true));
    retrigLabel.setColour (juce::Label::textColourId, col::dim);
    retrigLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (retrigLabel);

    // sub
    subOn = make<ParamToggle> (s, "sub_on", "ON", col::cyan.darker (0.3f));
    subShape = make<ShapeSelector> (p);
    subOct = make<Knob> (s, "sub_oct", "Octave", col::cyan);
    subLevel = make<Knob> (s, "sub_level", "Level", col::cyan);
    subCut = make<Knob> (s, "sub_hicut", "Sub High Cut", col::cyan);

    // A
    aOn = make<ParamToggle> (s, "osca_on", "ON", envColour (1).darker (0.3f));
    aWave = make<WaveDisplay>();
    aWave->colour = envColour (1);
    aWave->fn = [&p] (float ph) { return blendWave (p.getParam ("osca_blend"), wrap01 (ph + p.getParam ("osca_phase") / 360.0f), 0.0f); };
    aWave->isOn = [&p] { return p.getParam ("osca_on") > 0.5f; };
    aOct = make<Knob> (s, "osca_oct", "Octave", envColour (1));
    aSemi = make<Knob> (s, "osca_semi", "Semitone", envColour (1));
    aFine = make<Knob> (s, "osca_fine", "Fine", envColour (1));
    aPhase = make<Knob> (s, "osca_phase", "Phase", envColour (1));
    aBlend = make<Knob> (s, "osca_blend", "Blend", envColour (1));
    aBlend->setTooltip ("Morph: sine > triangle > saw > square");
    aLevel = make<Knob> (s, "osca_level", "Level", envColour (1));

    // B
    bOn = make<ParamToggle> (s, "oscb_on", "ON", col::pink.darker (0.3f));
    bTable = make<ParamCombo> (s, "oscb_table");
    bWave = make<WaveDisplay>();
    bWave->colour = col::pink;
    bWave->fn = [&p] (float ph)
    {
        return p.getOscBTable ((int) p.getParam ("oscb_table")).preview (p.getParam ("oscb_wtpos"), wrap01 (ph + p.getParam ("oscb_phase") / 360.0f));
    };
    bWave->isOn = [&p] { return p.getParam ("oscb_on") > 0.5f; };
    bOct = make<Knob> (s, "oscb_oct", "Octave", col::pink);
    bSemi = make<Knob> (s, "oscb_semi", "Semitone", col::pink);
    bFine = make<Knob> (s, "oscb_fine", "Fine", col::pink);
    bPhase = make<Knob> (s, "oscb_phase", "Phase", col::pink);
    bPos = make<Knob> (s, "oscb_wtpos", "WT Position", col::pink);
    bLevel = make<Knob> (s, "oscb_level", "Level", col::pink);

    addAndMakeVisible (bImport);
    bImport.setTooltip ("Import a wavetable WAV (2048-sample frames, Serum/Vital style) or a single-cycle waveform. You can also drag a file onto this page.");
    bImport.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import wavetable", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().existsAsFile())
                                      importWavetable (fc.getResult());
                              });
    };
    bUserName.setFont (uiFont (10.0f, true));
    bUserName.setColour (juce::Label::textColourId, col::dim);
    bUserName.setJustificationType (juce::Justification::bottomLeft);
    bUserName.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (bUserName);

    envSub = make<OscEnvPanel> (p, (int) ShpEnvSub, "env_sub", "SUB LEVEL", col::cyan);
    envA = make<OscEnvPanel> (p, (int) ShpEnvA, "env_a", "OSC A LEVEL", envColour (1));
    envB = make<OscEnvPanel> (p, (int) ShpEnvB, "env_b", "OSC B LEVEL", col::pink);

    timerCallback();
    startTimerHz (4);
}

void OscPage::timerCallback()
{
    const bool user = (int) proc.getParam ("oscb_table") == WavetableBank::userIndex();
    juce::String txt;
    if (user)
        txt = proc.hasUserTable() ? proc.getUserTableName() + "  (" + juce::String (proc.getOscBTable (WavetableBank::userIndex()).getNumFrames()) + " frames)"
                                  : "no table imported - using Velvet";
    if (bUserName.getText() != txt)
        bUserName.setText (txt, juce::dontSendNotification);
}

void OscPage::importWavetable (const juce::File& f)
{
    juce::String err;
    if (proc.importWavetable (f, err))
    {
        proc.setParam ("oscb_table", (float) WavetableBank::userIndex());
        proc.setParam ("oscb_on", 1.0f);
        timerCallback();
        repaint();
    }
    else
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Wavetable import", err);
    }
}

bool OscPage::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac"))
            return true;
    return false;
}

void OscPage::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    repaint();
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac"))
            return importWavetable (juce::File (f));
}

void OscPage::paintOverChildren (juce::Graphics& g)
{
    if (! dragOver)
        return;

    auto r = bPanel.getBounds().toFloat().reduced (2.0f);
    g.setColour (col::pink.withAlpha (0.18f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::pink);
    g.drawRoundedRectangle (r, 6.0f, 2.0f);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("DROP TO IMPORT WAVETABLE", r, juce::Justification::centred);
}

void OscPage::resized()
{
    auto r = getLocalBounds().reduced (6);

    auto top = r.removeFromTop (100);
    globalPanel.setBounds (top);
    {
        auto c = globalPanel.content().translated (top.getX(), top.getY());
        auto right = c.removeFromRight (250);
        layoutRow (c, { oscGain, attack, release, pitchAmt, pitchTime, pitchCurve, ktRef, bpm, outGain }, 6);
        right.removeFromTop (10);
        phaseSync->setBounds (right.removeFromLeft (120).withSizeKeepingCentre (116, 26));
        right.removeFromLeft (8);
        retrigLabel.setBounds (right.removeFromTop (14));
        retrig->setBounds (right.removeFromTop (26).reduced (4, 0));
    }

    r.removeFromTop (6);
    const int colW = (r.getWidth() - 12) / 3;
    std::array<juce::Rectangle<int>, 3> cols;
    for (int i = 0; i < 3; ++i)
    {
        cols[(size_t) i] = r.removeFromLeft (colW);
        r.removeFromLeft (6);
    }

    auto oscArea = [&] (int i, Panel& panel, juce::Component* onBtn)
    {
        auto c = cols[(size_t) i];
        auto pr = c.removeFromTop (310);
        panel.setBounds (pr);
        onBtn->setBounds (pr.getRight() - 52, pr.getY() + 8, 42, 20);
        return panel.content().translated (pr.getX(), pr.getY());
    };

    {
        auto c = oscArea (0, subPanel, subOn);
        c.removeFromTop (6);
        subShape->setBounds (c.removeFromTop (150).withSizeKeepingCentre (juce::jmin (300, c.getWidth()), 150));
        c.removeFromTop (12);
        layoutRow (c.removeFromTop (100), { subOct, subLevel, subCut }, 8);
    }
    {
        auto c = oscArea (1, aPanel, aOn);
        c.removeFromTop (6);
        aWave->setBounds (c.removeFromTop (104));
        c.removeFromTop (8);
        layoutRow (c.removeFromTop (76), { aOct, aSemi, aFine }, 6);
        c.removeFromTop (4);
        layoutRow (c.removeFromTop (76), { aPhase, aBlend, aLevel }, 6);
    }
    {
        auto c = oscArea (2, bPanel, bOn);
        c.removeFromTop (6);
        auto tr = c.removeFromTop (24);
        bImport.setBounds (tr.removeFromRight (64));
        tr.removeFromRight (4);
        bTable->setBounds (tr);
        c.removeFromTop (6);
        bWave->setBounds (c.removeFromTop (74));
        bUserName.setBounds (bWave->getBounds().reduced (6, 3));
        c.removeFromTop (8);
        layoutRow (c.removeFromTop (76), { bOct, bSemi, bFine }, 6);
        c.removeFromTop (4);
        layoutRow (c.removeFromTop (76), { bPhase, bPos, bLevel }, 6);
    }

    for (int i = 0; i < 3; ++i)
    {
        auto c = cols[(size_t) i];
        c.removeFromTop (316);
        OscEnvPanel* panels[] = { envSub, envA, envB };
        panels[i]->setBounds (c);
    }
}

//==============================================================================
ZaagPage::ZaagPage (ZaagProcessor& p) : proc (p)
{
    for (auto* panel : { &spacePanel, &shaperPanel, &fxPanel, &clipPanel })
        addAndMakeVisible (panel);

    auto& s = p.apvts;

    spAmount = make<Knob> (s, "sp_amount", "Space", col::cyan);
    spAmount->setTooltip ("Reverb that only feeds the side channel, so the kick body stays mono");
    spSize = make<Knob> (s, "sp_size", "Size", col::cyan);
    spDamp = make<Knob> (s, "sp_damp", "Damping", col::cyan);
    spPre = make<Knob> (s, "sp_predelay", "Pre-delay", col::cyan);
    spCut = make<Knob> (s, "sp_sidecut", "Side Low Cut", col::cyan);

    mainEq = make<EqPanel> (p, (int) MainEq, 0, true, "MAIN EQ");
    postEq = make<EqPanel> (p, (int) PostEq, 1, false, "POST EQ");

    shaper = make<ShapeEditor> (p, (int) ShpShaper, col::pink, true);
    shpIn = make<Knob> (s, "shp_input", "Input", col::pink);
    shpMix = make<Knob> (s, "shp_mix", "Dry / Wet", col::pink);
    shpCurve = make<Knob> (s, "shp_curve", "Curve", col::pink);
    shpBypass = make<ParamToggle> (s, "shp_bypass", "BYPASS", col::dim);
    addAndMakeVisible (shpReset);
    shpReset.onClick = [this] { shaper->resetToDefault(); };

    for (int i = 0; i < numFxEnvs; ++i)
        envs[(size_t) i] = make<FxEnvPanel> (p, i);

    routes = make<RoutesPanel> (p);

    flanger = make<Knob> (s, "fx2_flanger", "Flanger", envColour (1));
    flDelay = make<Knob> (s, "fx2_delay", "Fl. Delay", envColour (1));
    phaser = make<Knob> (s, "fx2_phaser", "Phaser", envColour (1));
    phFreq = make<Knob> (s, "fx2_phfreq", "Ph. Freq", envColour (1));

    drive = make<Knob> (s, "clip_drive", "Drive", col::pink);
    tube = make<Knob> (s, "clip_tube", "Tube", col::pink);
    ceiling = make<Knob> (s, "clip_ceiling", "Ceiling", col::pink);
    gateThr = make<Knob> (s, "clip_gate_thr", "Gate Thr", col::pink);
    post = make<Knob> (s, "clip_post", "Post Gain", col::pink);
    gateOn = make<ParamToggle> (s, "clip_gate", "GATE");
    clipBypass = make<ParamToggle> (s, "clip_bypass", "BYPASS", col::dim);
    stopBtn = make<ParamToggle> (s, "clip_stop", "STOP", col::pink);
    stopBtn->setTooltip ("Silence the output a few ms after the note ends, cutting the ringing that heavy EQ + clipping leaves behind");
    gateOn->setTooltip ("Gate the output when it falls below the threshold");
}

void ZaagPage::resized()
{
    auto r = getLocalBounds().reduced (6);
    auto row1 = r.removeFromTop (384);
    r.removeFromTop (6);
    auto row2 = r;

    // --- row 1: space | main EQ | shaper
    auto sp = row1.removeFromLeft (124);
    spacePanel.setBounds (sp);
    {
        auto c = spacePanel.content().translated (sp.getX(), sp.getY());
        const int h = c.getHeight() / 5;
        for (auto* k : { spAmount, spSize, spDamp, spPre, spCut })
            k->setBounds (c.removeFromTop (h).reduced (6, 2));
    }

    row1.removeFromLeft (6);
    auto sh = row1.removeFromRight (340);
    row1.removeFromRight (6);
    mainEq->setBounds (row1);

    shaperPanel.setBounds (sh);
    {
        auto c = shaperPanel.content().translated (sh.getX(), sh.getY());
        auto bottom = c.removeFromBottom (74);
        auto btns = bottom.removeFromRight (72);
        layoutRow (bottom, { shpIn, shpMix, shpCurve }, 4);
        btns.removeFromTop (10);
        shpBypass->setBounds (btns.removeFromTop (24).reduced (2, 0));
        btns.removeFromTop (6);
        shpReset.setBounds (btns.removeFromTop (24).reduced (2, 0));
        c.removeFromBottom (4);
        const int side = juce::jmin (c.getWidth(), c.getHeight());
        shaper->setBounds (c.withSizeKeepingCentre (side, side));
    }

    // --- row 2: envelopes | destinations | post EQ + fx/clipper
    auto envArea = row2.removeFromLeft (500);
    {
        const int w = (envArea.getWidth() - 6) / 2, h = (envArea.getHeight() - 6) / 2;
        for (int i = 0; i < numFxEnvs; ++i)
            envs[(size_t) i]->setBounds (envArea.getX() + (i % 2) * (w + 6), envArea.getY() + (i / 2) * (h + 6), w, h);
    }

    row2.removeFromLeft (6);
    routes->setBounds (row2.removeFromLeft (230));
    row2.removeFromLeft (6);

    auto bottom = row2.removeFromBottom (118);
    row2.removeFromBottom (6);
    postEq->setBounds (row2);

    auto fx = bottom.removeFromLeft (210);
    fxPanel.setBounds (fx);
    layoutRow (fxPanel.content().translated (fx.getX(), fx.getY()), { flanger, flDelay, phaser, phFreq }, 2);

    bottom.removeFromLeft (6);
    clipPanel.setBounds (bottom);
    {
        auto c = clipPanel.content().translated (bottom.getX(), bottom.getY());
        auto btns = c.removeFromRight (66);
        layoutRow (c, { drive, tube, ceiling, gateThr, post }, 2);
        for (auto* b : { gateOn, stopBtn, clipBypass })
        {
            b->setBounds (btns.removeFromTop (22).reduced (2, 0));
            btns.removeFromTop (4);
        }
    }
}

//==============================================================================
ZaagEditor::ZaagEditor (ZaagProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      keyboard (p.keyboardState, juce::KeyboardComponentBase::horizontalKeyboard), scope (p)
{
    look().load();
    applyTheme (look().theme);
    appliedTheme = look().theme.toString();
    lnf.refresh();
    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (false);
    randomMask = (juce::uint32) (int) settings::get ("randomMask", (int) ZaagProcessor::RndAll);

    addAndMakeVisible (content);
    content.addAndMakeVisible (background);

    titleA.setText ("ZAAG", juce::dontSendNotification);
    titleA.setFont (uiFont (30.0f, true));
    titleB.setText ("at home", juce::dontSendNotification);
    titleB.setFont (uiFont (15.0f, true));
    for (auto* l : { &titleA, &titleB })
        l->setInterceptsMouseClicks (false, false);

    for (auto* c : { (juce::Component*) &titleA, (juce::Component*) &titleB, (juce::Component*) &presetBtn,
                     (juce::Component*) &prevBtn, (juce::Component*) &nextBtn, (juce::Component*) &saveBtn,
                     (juce::Component*) &initBtn, (juce::Component*) &randomBtn, (juce::Component*) &randomMenuBtn,
                     (juce::Component*) &undoBtn, (juce::Component*) &redoBtn, (juce::Component*) &aBtn,
                     (juce::Component*) &bBtn, (juce::Component*) &lookBtn, (juce::Component*) &sizeBtn,
                     (juce::Component*) &page1Btn, (juce::Component*) &page2Btn, (juce::Component*) &keyboard,
                     (juce::Component*) &footer, (juce::Component*) &scope })
        content.addAndMakeVisible (c);

    presetBtn.onClick = [this] { showPresetMenu(); };
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (1); };
    saveBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Save preset", proc.getPresetFolder().getChildFile (proc.currentPresetName + ".zaag"), "*.zaag");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f != juce::File())
                                      proc.saveUserPreset (f.withFileExtension (".zaag"));
                              });
    };
    initBtn.onClick = [this] { presetIndex = 0; proc.loadFactoryPreset (0); };
    initBtn.setTooltip ("Load the Init sound (set your own from the preset menu: \"Save current sound as Init\")");
    randomBtn.onClick = [this] { proc.randomize (randomMask); };
    randomBtn.setTooltip ("Randomize the ticked sections (choose them with the arrow next to this button)");
    randomMenuBtn.onClick = [this] { showRandomMenu(); };
    randomMenuBtn.setTooltip ("Pick what RANDOM changes, or roll a kick in a key");
    undoBtn.onClick = [this] { proc.undoManager.undo(); };
    redoBtn.onClick = [this] { proc.undoManager.redo(); };
    lookBtn.onClick = [this] { showLookPanel(); };
    lookBtn.setTooltip ("Theme, colours and visual effects");

    for (auto* b : { &aBtn, &bBtn })
        b->setClickingTogglesState (false);
    aBtn.onClick = [this] { proc.switchAB (0); };
    bBtn.onClick = [this] { proc.switchAB (1); };
    aBtn.setTooltip ("A/B compare: switch between two independent versions of the patch");

    sizeBtn.onClick = [this]
    {
        static constexpr float sizes[] = { 0.7f, 0.85f, 1.0f, 1.15f, 1.3f };
        int i = 0;
        while (i < 4 && sizes[i] < scale - 0.01f) ++i;
        setScale (sizes[(i + 1) % 5]);
    };

    for (auto* b : { &page1Btn, &page2Btn })
    {
        b->setRadioGroupId (99);
        b->setClickingTogglesState (true);
    }
    page1Btn.onClick = [this] { showPage (0); };
    page2Btn.onClick = [this] { showPage (1); };

    keyboard.setAvailableRange (24, 96);
    keyboard.setKeyPressBaseOctave (4);
    keyboard.setWantsKeyboardFocus (true);

    footer.setText ("MONO / LAST NOTE\nclick keys or type A-W-S-E-D...", juce::dontSendNotification);
    footer.setFont (uiFont (10.5f, true));
    footer.setJustificationType (juce::Justification::centredRight);

    content.addAndMakeVisible (glow);

    buildPages();
    applyColours();
    page2Btn.setToggleState (true, juce::dontSendNotification);
    showPage (1);

    juce::Desktop::getInstance().addGlobalMouseListener (this);

    scale = proc.uiScale;
    setScale (scale);
    refreshPresetLabel();
    lastHit = proc.hitCounter.load();
    applyLook();
    startTimerHz (10);

    vfxTimer.fn = [this] { vfxTick(); };
    vfxTimer.startTimerHz (60);
}

ZaagEditor::~ZaagEditor()
{
    vfxTimer.stopTimer();
    juce::Desktop::getInstance().removeGlobalMouseListener (this);
    if (glAttached)
        glContext.detach();
    setLookAndFeel (nullptr);
}

void ZaagEditor::buildPages()
{
    oscPage.reset();
    zaagPage.reset();
    oscPage = std::make_unique<OscPage> (proc);
    zaagPage = std::make_unique<ZaagPage> (proc);
    content.addChildComponent (*oscPage);
    content.addChildComponent (*zaagPage);
    glow.toFront (false);
    showPage (currentPage);
    layoutContent();
}

void ZaagEditor::applyColours()
{
    titleA.setColour (juce::Label::textColourId, col::pink);
    titleB.setColour (juce::Label::textColourId, col::text);
    footer.setColour (juce::Label::textColourId, col::dim);

    for (auto* b : { &aBtn, &bBtn })
        b->setColour (juce::TextButton::buttonOnColourId, col::pink);

    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, col::text.interpolatedWith (col::bg, 0.1f));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, col::panel);
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, col::dim.darker (0.3f));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, col::pink.withAlpha (0.8f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, col::pink.withAlpha (0.25f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
}

void ZaagEditor::applyLook()
{
    auto& lk = look();
    const auto themeStr = lk.theme.toString();
    if (themeStr != appliedTheme)
    {
        appliedTheme = themeStr;
        applyTheme (lk.theme);
        lnf.refresh();
        buildPages();
        applyColours();
        sendLookAndFeelChange();
    }

    scope.setVisible (lk.scope);
    footer.setVisible (! lk.scope);
    glow.setVisible (lk.glow);
    layoutContent();

    if (lk.gpu != glAttached)
    {
        if (lk.gpu)
            glContext.attachTo (*this);
        else
            glContext.detach();
        glAttached = lk.gpu;
    }

    repaint();
}

void ZaagEditor::setScale (float s)
{
    scale = s;
    proc.uiScale = s;
    content.setTransform (juce::AffineTransform::scale (s));
    setSize (juce::roundToInt (baseW * s), juce::roundToInt (baseH * s));
}

void ZaagEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
}

void ZaagEditor::resized()
{
    layoutContent();
}

void ZaagEditor::layoutContent()
{
    content.setBounds (0, 0, baseW, baseH);

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH);
    background.setBounds (r);
    glow.setBounds (r);

    auto headerArea = r.removeFromTop (60);
    auto header = headerArea.reduced (12, 10);

    titleA.setBounds (header.removeFromLeft (90));
    titleB.setBounds (header.removeFromLeft (80).withTrimmedTop (10));
    header.removeFromLeft (10);
    background.bladeCentre = { (float) titleA.getX() + 34.0f, (float) titleA.getBounds().getCentreY() };

    page2Btn.setBounds (header.removeFromRight (100));
    header.removeFromRight (6);
    page1Btn.setBounds (header.removeFromRight (130));
    header.removeFromRight (16);

    auto row = header.withSizeKeepingCentre (header.getWidth(), 28);
    auto place = [&row] (juce::Component& c, int w, int gapAfter) { c.setBounds (row.removeFromLeft (w)); row.removeFromLeft (gapAfter); };

    // right-hand group first so the preset name gets whatever is left
    sizeBtn.setBounds (row.removeFromRight (50)); row.removeFromRight (4);
    lookBtn.setBounds (row.removeFromRight (52)); row.removeFromRight (10);
    bBtn.setBounds (row.removeFromRight (30)); row.removeFromRight (3);
    aBtn.setBounds (row.removeFromRight (30)); row.removeFromRight (10);
    redoBtn.setBounds (row.removeFromRight (52)); row.removeFromRight (4);
    undoBtn.setBounds (row.removeFromRight (52)); row.removeFromRight (10);
    randomMenuBtn.setBounds (row.removeFromRight (22)); row.removeFromRight (1);
    randomBtn.setBounds (row.removeFromRight (72)); row.removeFromRight (10);
    initBtn.setBounds (row.removeFromRight (44)); row.removeFromRight (4);
    saveBtn.setBounds (row.removeFromRight (50)); row.removeFromRight (8);

    place (prevBtn, 28, 3);
    nextBtn.setBounds (row.removeFromRight (28)); row.removeFromRight (3);
    presetBtn.setBounds (row);

    auto footArea = r.removeFromBottom (68);
    auto foot = footArea.reduced (8, 4);
    if (look().scope)
    {
        scope.setBounds (foot.removeFromRight (300));
        foot.removeFromRight (8);
    }
    else
    {
        footer.setBounds (foot.removeFromRight (190));
    }
    keyboard.setBounds (foot);
    keyboard.setKeyWidth ((float) foot.getWidth() / 43.0f);

    background.header = headerArea;
    background.footer = footArea;

    if (oscPage != nullptr)
    {
        oscPage->setBounds (r);
        zaagPage->setBounds (r);
    }
}

void ZaagEditor::showPage (int page)
{
    currentPage = page;
    if (oscPage != nullptr)
    {
        oscPage->setVisible (page == 0);
        zaagPage->setVisible (page == 1);
    }
}

void ZaagEditor::mouseDown (const juce::MouseEvent&)
{
    // each click starts a new undo step
    proc.undoManager.beginNewTransaction();
}

void ZaagEditor::refreshPresetLabel()
{
    presetBtn.setButtonText (proc.currentPresetName);
}

void ZaagEditor::timerCallback()
{
    undoBtn.setEnabled (proc.undoManager.canUndo());
    redoBtn.setEnabled (proc.undoManager.canRedo());
    aBtn.setToggleState (proc.getABSlot() == 0, juce::dontSendNotification);
    bBtn.setToggleState (proc.getABSlot() == 1, juce::dontSendNotification);
    refreshPresetLabel();
}

void ZaagEditor::vfxTick()
{
    auto& lk = look();
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = lastTickMs > 0.0 ? (float) juce::jlimit (0.001, 0.1, (now - lastTickMs) * 0.001) : 1.0f / 60.0f;
    lastTickMs = now;

    if (lookDirty && now - lookDirtyAt > 120.0)
    {
        lookDirty = false;
        look().save();
        applyLook();
    }

    const int hits = proc.hitCounter.load (std::memory_order_acquire);
    const bool newHit = hits != lastHit;
    lastHit = hits;

    if (newHit)
        hitEnergy = 1.0f;
    hitEnergy *= std::exp (-dt / 0.12f);

    // shake: a quick decaying jolt, paused while the mouse is held so drags stay precise
    const bool mouseHeld = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown();
    if (lk.shake && newHit && ! mouseHeld)
    {
        auto& rng = juce::Random::getSystemRandom();
        const float amt = 1.0f + 5.0f * lk.intensity;
        shakeX = (rng.nextFloat() * 2.0f - 1.0f) * amt;
        shakeY = (rng.nextFloat() * 0.6f + 0.4f) * amt;
    }

    if (! lk.shake || mouseHeld)
        shakeX = shakeY = 0.0f;

    const float decay = std::exp (-dt / 0.045f);
    const float sx = shakeX, sy = shakeY;
    shakeX *= -decay;   // alternate sides as it settles
    shakeY *= -decay;
    if (std::abs (shakeX) < 0.05f && std::abs (shakeY) < 0.05f)
        shakeX = shakeY = 0.0f;

    const auto t = juce::AffineTransform::translation (std::round (sx * 2.0f) * 0.5f, std::round (sy * 2.0f) * 0.5f).scaled (scale);
    if (content.getTransform() != t)
        content.setTransform (t);

    if (lk.glow)
    {
        const float level = juce::jlimit (0.0f, 1.0f, proc.outputPeak.load() * 0.6f + hitEnergy * 0.6f);
        glow.setLevel (level * (0.25f + 0.75f * lk.intensity) * (proc.noteActive.load() || hitEnergy > 0.02f ? 1.0f : 0.0f));
    }

    background.tick (dt, hitEnergy, newHit);

    if (lk.scope)
        scope.poll();
}

void ZaagEditor::showLookPanel()
{
    auto panel = std::make_unique<LookPanel>();
    juce::Component::SafePointer<ZaagEditor> safe (this);
    panel->onChange = [safe]
    {
        if (safe != nullptr)
        {
            safe->lookDirty = true;
            safe->lookDirtyAt = juce::Time::getMillisecondCounterHiRes();
        }
    };

    auto area = content.getLocalArea (&lookBtn, lookBtn.getLocalBounds());
    juce::CallOutBox::launchAsynchronously (std::move (panel), getLocalArea (&content, area), this);
}

void ZaagEditor::showRandomMenu()
{
    juce::PopupMenu m, keys;
    m.addSectionHeader ("RANDOM changes:");
    const auto names = ZaagProcessor::getRandomCategoryNames();
    for (int i = 0; i < names.size(); ++i)
        m.addItem (1 + i, names[i], true, (randomMask & (1u << i)) != 0);

    m.addItem (50, "Tick all");
    m.addItem (51, "Untick all");
    m.addSeparator();
    m.addItem (60, "Randomize now");

    for (int k = 0; k < 12; ++k)
        keys.addItem (100 + k, juce::MidiMessage::getMidiNoteName (k, true, false, 3));
    m.addSubMenu ("Kick from key (whole patch, peaks tuned + key-tracked)", keys);

    juce::Component::SafePointer<ZaagEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&randomMenuBtn), [safe] (int r)
    {
        if (safe == nullptr || r <= 0)
            return;

        auto& self = *safe;
        bool reopen = false;

        if (r >= 1 && r < 50)
        {
            self.randomMask ^= 1u << (r - 1);
            reopen = true;
        }
        else if (r == 50) { self.randomMask = ZaagProcessor::RndAll; reopen = true; }
        else if (r == 51) { self.randomMask = 0; reopen = true; }
        else if (r == 60) self.proc.randomize (self.randomMask);
        else if (r >= 100 && r < 112) self.proc.randomize (ZaagProcessor::RndAll, r - 100);

        settings::set ("randomMask", (int) self.randomMask);
        self.randomBtn.setEnabled (self.randomMask != 0);

        if (reopen)
            self.showRandomMenu(); // keep the list open while ticking boxes
    });
}

void ZaagEditor::showPresetMenu()
{
    juce::PopupMenu m, factory, user;
    const auto names = ZaagProcessor::getFactoryPresetNames();
    for (int i = 0; i < names.size(); ++i)
        factory.addItem (1 + i, i == 0 && proc.hasCustomInit() ? "Init (yours)" : names[i]);
    m.addSubMenu ("Factory", factory);

    juce::PopupMenu pack;
    const auto& packs = ZaagProcessor::getPackPresets();
    static const juce::StringArray keyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    auto isKeyVersion = [] (const juce::String& n) { return keyNames.contains (n.fromLastOccurrenceOf (" ", false, false)); };
    for (int i = 0; i < (int) packs.size(); ++i)
    {
        if (i > 0 && isKeyVersion (packs[(size_t) i - 1].name) && ! isKeyVersion (packs[(size_t) i].name))
            pack.addSeparator(); // keys first, then the variations
        pack.addItem (2000 + i, packs[(size_t) i].name);
    }
    if (! packs.empty())
        m.addSubMenu (packs.front().pack, pack);

    const auto files = proc.getUserPresets();
    for (int i = 0; i < files.size(); ++i)
        user.addItem (100 + i, files[i].getFileNameWithoutExtension());
    if (files.isEmpty())
        user.addItem (-1, "(none saved yet)", false);
    m.addSubMenu ("User", user);

    m.addSeparator();
    m.addItem (1000, "Load preset file...");
    m.addItem (1001, "Open preset folder");
    m.addSeparator();
    m.addItem (1002, "Save current sound as Init");
    m.addItem (1003, "Reset Init to factory", proc.hasCustomInit());
    m.addSeparator();
    m.addItem (-2, "Zaag At Home v" JucePlugin_VersionString " - At Home Audio", false);

    juce::Component::SafePointer<ZaagEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [safe, files] (int r)
    {
        if (safe == nullptr || r <= 0)
            return;

        auto& self = *safe;

        if (r >= 1 && r < 100)
        {
            self.presetIndex = r - 1;
            self.proc.loadFactoryPreset (r - 1);
        }
        else if (r >= 2000 && r < 3000)
        {
            self.presetIndex = ZaagProcessor::getFactoryPresetNames().size() + (r - 2000);
            self.proc.loadPackPreset (r - 2000);
        }
        else if (r >= 100 && r < 1000)
        {
            self.presetIndex = ZaagProcessor::getFactoryPresetNames().size() + (int) ZaagProcessor::getPackPresets().size() + (r - 100);
            self.proc.loadUserPreset (files[r - 100]);
        }
        else if (r == 1000)
        {
            self.chooser = std::make_unique<juce::FileChooser> ("Load preset", self.proc.getPresetFolder(), "*.zaag");
            self.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                       [safe] (const juce::FileChooser& fc)
                                       {
                                           if (safe != nullptr && fc.getResult().existsAsFile())
                                               safe->proc.loadUserPreset (fc.getResult());
                                       });
        }
        else if (r == 1001)
        {
            self.proc.getPresetFolder().startAsProcess();
        }
        else if (r == 1002)
        {
            const bool ok = self.proc.saveCustomInit();
            juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon, "Init",
                                                    ok ? "Saved. INIT and every new instance of Zaag At Home now start from this sound."
                                                       : "Couldn't write " + self.proc.getInitPresetFile().getFullPathName());
        }
        else if (r == 1003)
        {
            self.proc.resetCustomInit();
        }
    });
}

void ZaagEditor::stepPreset (int delta)
{
    const auto names = ZaagProcessor::getFactoryPresetNames();
    const int numPack = (int) ZaagProcessor::getPackPresets().size();
    const auto files = proc.getUserPresets();
    const int total = names.size() + numPack + files.size();
    presetIndex = ((presetIndex + delta) % total + total) % total;

    if (presetIndex < names.size())
        proc.loadFactoryPreset (presetIndex);
    else if (presetIndex < names.size() + numPack)
        proc.loadPackPreset (presetIndex - names.size());
    else
        proc.loadUserPreset (files[presetIndex - names.size() - numPack]);
}
