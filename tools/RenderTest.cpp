// Offline test: renders every factory preset to a WAV and snapshots the editor pages to PNG.
// Usage: ZaagRender <outputDir>
#include <thread>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static void renderCurrent (ZaagProcessor& proc, int note, const juce::File& file)
{
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    proc.prepareToPlay (sr, block);

    const int total = (int) (sr * 3.2);
    juce::AudioBuffer<float> out (2, total);
    juce::AudioBuffer<float> buf (2, block);

    // 150 bpm quarter-note kicks on C3 (MIDI 48), 0.3 s long
    const int beat = (int) (sr * 0.4);
    const int len = (int) (sr * 0.3);

    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        juce::MidiBuffer midi;

        for (int i = 0; i < n; ++i)
        {
            const int t = pos + i;
            if (t % beat == 0 && t < beat * 8)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 110), i);
            if (t % beat == len)
                midi.addEvent (juce::MidiMessage::noteOff (1, note), i);
        }

        proc.processBlock (buf, midi);

        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, buf, ch, 0, n);
    }

    file.deleteFile();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

    if (auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
        writer->writeFromAudioSampleBuffer (out, 0, total);

    bool finite = true;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < total; ++i)
            finite = finite && std::isfinite (out.getSample (ch, i));

    std::cout << "rendered " << file.getFileName() << "  '" << proc.currentPresetName << "'  peak " << out.getMagnitude (0, total)
              << "  rms " << juce::Decibels::gainToDecibels (out.getRMSLevel (0, 0, total)) << " dB" << (finite ? "" : "  NON-FINITE!") << std::endl;
}

static void renderPreset (ZaagProcessor& proc, int index, const juce::File& outDir)
{
    proc.loadFactoryPreset (index);
    const auto name = ZaagProcessor::getFactoryPresetNames()[index].replace (" ", "_");
    renderCurrent (proc, 48, outDir.getChildFile (juce::String (index) + "_" + name + ".wav"));
}

static float gapDb (ZaagProcessor& proc)
{
    constexpr double sr = 48000.0;
    proc.prepareToPlay (sr, 256);
    juce::AudioBuffer<float> buf (2, 256);
    double gapE = 0; int gapN = 0;
    for (int pos = 0; pos < (int) (sr * 0.4); pos += 256)
    {
        buf.clear();
        juce::MidiBuffer midi;
        if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 110), 0);
        if (pos == 256 * 56) midi.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
        proc.processBlock (buf, midi);
        if (pos > (int) (sr * 0.34))
            for (int i = 0; i < 256; ++i) { gapE += buf.getSample (0, i) * buf.getSample (0, i); ++gapN; }
    }
    return 10.0f * std::log10 ((float) (gapE / gapN) + 1.0e-12f);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc > 2 && juce::String (argv[2]) == "state")
    {
        ZaagProcessor a, b;
        a.loadFactoryPreset (3);
        a.motion[3].freqOct[10].store (0.5f);
        a.motion[3].has.store (true);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        int diffs = 0;
        for (auto* prm : a.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (std::abs (r->getValue() - b.apvts.getParameter (r->getParameterID())->getValue()) > 1.0e-5f)
                    ++diffs;
        const bool shapeOk = zaag::shapeToString (a.getShape (zaag::ShpFx1)) == zaag::shapeToString (b.getShape (zaag::ShpFx1));
        const bool motionOk = b.motion[3].has.load() && std::abs (b.motion[3].freqOct[10].load() - 0.5f) < 1.0e-3f;
        std::cout << "state roundtrip: param diffs " << diffs << ", shape " << (shapeOk ? "ok" : "MISMATCH")
                  << ", motion " << (motionOk ? "ok" : "MISMATCH") << ", name '" << b.currentPresetName << "'" << std::endl;

        a.switchAB (1);              // B starts as a copy of A
        a.setParam ("clip_drive", 20.0f);
        a.switchAB (0);
        const float driveA = a.getParam ("clip_drive");
        a.switchAB (1);
        std::cout << "A/B: A drive " << driveA << ", B drive " << a.getParam ("clip_drive") << std::endl;

        // wavetable import: 4 frames morphing saw -> square, written as a temp WAV
        {
            auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("zaag_test_wt.wav");
            wav.deleteFile();
            {
                juce::AudioBuffer<float> wt (1, 4 * 2048);
                for (int f = 0; f < 4; ++f)
                    for (int i = 0; i < 2048; ++i)
                    {
                        const float t = (float) i / 2048.0f, m = (float) f / 3.0f;
                        wt.setSample (0, f * 2048 + i, 0.8f * ((1.0f - m) * (2.0f * t - 1.0f) + m * (t < 0.5f ? 1.0f : -1.0f)));
                    }
                auto os = std::unique_ptr<juce::OutputStream> (wav.createOutputStream().release());
                juce::WavAudioFormat fmt;
                auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24));
                w->writeFromAudioSampleBuffer (wt, 0, wt.getNumSamples());
            }

            auto cp = std::make_unique<ZaagProcessor>(), dp = std::make_unique<ZaagProcessor>();
            auto& c = *cp;
            auto& d = *dp;
            juce::String err;
            const bool ok = c.importWavetable (wav, err);
            c.setParam ("oscb_table", (float) zaag::WavetableBank::userIndex());
            juce::MemoryBlock m2;
            c.getStateInformation (m2);
            d.setStateInformation (m2.getData(), (int) m2.getSize());
            const auto& tc = c.getOscBTable (zaag::WavetableBank::userIndex());
            const auto& td = d.getOscBTable (zaag::WavetableBank::userIndex());
            float maxDiff = 0.0f;
            for (int i = 0; i < 64; ++i)
                maxDiff = std::max (maxDiff, std::abs (tc.preview (0.7f, i / 64.0f) - td.preview (0.7f, i / 64.0f)));
            std::cout << "wavetable import: " << (ok ? "ok" : err) << ", frames " << tc.getNumFrames() << ", restored '" << d.getUserTableName()
                      << "' frames " << td.getNumFrames() << ", max diff " << maxDiff << ", state " << m2.getSize() / 1024 << " KB" << std::endl;
            wav.deleteFile();
        }

        // key tracking: a 100%-tracked band should move one octave for a note 12 above the reference
        {
            auto kp = std::make_unique<ZaagProcessor>();
            auto& k = *kp;
            k.setPlayConfigDetails (0, 2, 48000.0, 256);
            k.prepareToPlay (48000.0, 256);
            k.setParam (zaag::bandId (zaag::MainEq, 3, "kt"), 1.0f);
            k.setParam (zaag::bandId (zaag::MainEq, 3, "freq"), 500.0f);
            k.setParam ("kt_ref", 48.0f);
            juce::AudioBuffer<float> buf (2, 256);
            for (int note : { 48, 60, 41 })
            {
                juce::MidiBuffer midi;
                midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
                k.processBlock (buf, midi);
                std::cout << "key track note " << note << ": band freq " << k.live[zaag::MainEq][3].freq.load() << " Hz" << std::endl;
                juce::MidiBuffer off;
                off.addEvent (juce::MidiMessage::noteOff (1, note), 0);
                k.processBlock (buf, off);
            }
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "random")
    {
        const juce::File outDir { juce::String (argv[1]) };
        outDir.createDirectory();
        auto procPtr = std::make_unique<ZaagProcessor>();
        auto& proc = *procPtr;
        proc.setPlayConfigDetails (0, 2, 48000.0, 256);

        for (int i = 0; i < 12; ++i)
        {
            proc.loadFactoryPreset (1);
            proc.randomize (ZaagProcessor::RndAll);
            renderCurrent (proc, 48, outDir.getChildFile ("random_" + juce::String (i) + ".wav"));
        }

        for (int key : { 0, 3, 5, 6, 9, 11 })
        {
            proc.randomize (ZaagProcessor::RndAll, key);
            renderCurrent (proc, (int) proc.getParam ("kt_ref"), outDir.getChildFile ("key_" + juce::String (key) + ".wav"));
        }

        // partial: only the space category should change
        proc.loadFactoryPreset (1);
        const float eqBefore = proc.getParam ("main_b4_freq"), spBefore = proc.getParam ("sp_size");
        proc.randomize (ZaagProcessor::RndSpace);
        std::cout << "space-only: main EQ untouched " << (proc.getParam ("main_b4_freq") == eqBefore ? "yes" : "NO")
                  << ", space changed " << (proc.getParam ("sp_size") != spBefore ? "yes" : "no") << std::endl;
        proc.undoManager.undo();
        std::cout << "undo restores space: " << (std::abs (proc.getParam ("sp_size") - spBefore) < 1.0e-4f ? "yes" : "NO") << std::endl;
        return 0;
    }

    if (argc > 3 && juce::String (argv[2]) == "preset")
    {
        // ZaagRender <outDir> preset <file.zaag | folder> [midiNote]: render user preset files to WAV
        const juce::File outDir { juce::String (argv[1]) };
        outDir.createDirectory();
        const juce::File src { juce::String (argv[3]) };
        const int note = argc > 4 ? juce::String (argv[4]).getIntValue() : 53;
        auto files = src.isDirectory() ? src.findChildFiles (juce::File::findFiles, false, "*.zaag") : juce::Array<juce::File> { src };
        files.sort();

        auto procPtr = std::make_unique<ZaagProcessor>();
        auto& proc = *procPtr;
        proc.setPlayConfigDetails (0, 2, 48000.0, 256);

        for (auto& f : files)
        {
            if (! proc.loadUserPreset (f))
            {
                std::cout << "FAILED to load " << f.getFileName() << std::endl;
                continue;
            }
            renderCurrent (proc, note, outDir.getChildFile (f.getFileNameWithoutExtension() + ".wav"));
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "pack")
    {
        // every built-in pack preset; key versions play their own note (F = 53), the rest play F
        const juce::File outDir { juce::String (argv[1]) };
        outDir.createDirectory();
        auto procPtr = std::make_unique<ZaagProcessor>();
        auto& proc = *procPtr;
        proc.setPlayConfigDetails (0, 2, 48000.0, 256);
        const juce::StringArray keys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const auto& packs = ZaagProcessor::getPackPresets();

        for (int i = 0; i < (int) packs.size(); ++i)
        {
            const auto& name = packs[(size_t) i].name;
            const int k = keys.indexOf (name.fromLastOccurrenceOf (" ", false, false));
            const juce::Array<int> notes = k >= 0 ? juce::Array<int> { 48 + k } : name.endsWith ("Any Key") ? juce::Array<int> { 48, 53, 59 } : juce::Array<int> { 53 };

            for (int note : notes)
            {
                if (! proc.loadPackPreset (i))
                {
                    std::cout << "FAILED " << name << std::endl;
                    continue;
                }
                renderCurrent (proc, note, outDir.getChildFile (juce::String (i + 1).paddedLeft ('0', 2) + " " + name + " @" + juce::String (note) + ".wav"));
            }
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "live")
    {
        // editor on screen, message loop running, an audio thread playing kicks: exercises the VFX timers
        const juce::File outDir { juce::String (argv[1]) };
        auto procPtr = std::make_unique<ZaagProcessor>();
        auto& proc = *procPtr;
        proc.setPlayConfigDetails (0, 2, 48000.0, 256);
        proc.loadFactoryPreset (1);
        proc.prepareToPlay (48000.0, 256);
        proc.uiScale = 0.85f;

        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditorAndMakeActive());
        ed->setTopLeftPosition (40, 40);
        ed->addToDesktop (juce::ComponentPeer::windowHasTitleBar);
        ed->setVisible (true);

        std::atomic<bool> run { true };
        std::thread audio ([&]
        {
            juce::AudioBuffer<float> buf (2, 256);
            for (int n = 0; run; ++n)
            {
                juce::MidiBuffer m;
                if (n % 75 == 0)  m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 110), 0);
                if (n % 75 == 55) m.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
                proc.processBlock (buf, m);
                juce::Thread::sleep (5);
            }
        });

        double paintMs = 0.0;
        for (int k = 0; k < 4; ++k)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (700 + k * 53);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            auto file = outDir.getChildFile ("live_" + juce::String (k) + ".png");
            file.deleteFile();
            juce::FileOutputStream fos (file);
            juce::PNGImageFormat().writeImageToStream (img, fos);
        }
        juce::ignoreUnused (paintMs);

        run = false;
        audio.join();
        proc.editorBeingDeleted (ed.get());
        ed.reset();
        std::cout << "live run finished" << std::endl;
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "debug")
    {
        ZaagProcessor proc;
        proc.setPlayConfigDetails (0, 2, 48000.0, 256);
        const char* tests[][2] = { { "", "" }, { "clip_bypass", "1" }, { "shp_bypass", "1" }, { "main_b5_on", "0" }, { "main_b4_on", "0" },
                                   { "main_b1_on", "0" }, { "post_b1_on", "0" }, { "mod1_src", "0" }, { "mod2_src", "0" }, { "osca_on", "0" }, { "sub_on", "0" }, { "osc_gain", "-24" }, { "release", "1" }, { "osca_level", "0.45" }, { "sp_amount", "0.3" }, { "main_b1_type", "1" }, { "main_b4_gain", "16" }, { "main_b5_type", "7" } };
        for (auto& t : tests)
        {
            proc.loadFactoryPreset (argc > 3 ? juce::String (argv[3]).getIntValue() : 2);
            if (juce::String (t[0]).isNotEmpty())
                proc.setParam (t[0], juce::String (t[1]).getFloatValue());
            std::cout << "Comb Saw with " << (juce::String (t[0]).isEmpty() ? "nothing" : t[0]) << " changed: gap " << gapDb (proc) << " dB" << std::endl;
        }
        return 0;
    }
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();

    ZaagProcessor proc;
    proc.setPlayConfigDetails (0, 2, 48000.0, 256);

    for (int i = 0; i < ZaagProcessor::getFactoryPresetNames().size(); ++i)
        renderPreset (proc, i, outDir);

    // leave the "Zaag Starter" state loaded and mid-note for the screenshots
    renderPreset (proc, 1, outDir);
    {
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 110), 0);
        for (int i = 0; i < 30; ++i)
        {
            proc.processBlock (buf, midi);
            midi.clear();
        }
    }

    proc.uiScale = 1.0f;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditorAndMakeActive());
    auto* editor = dynamic_cast<ZaagEditor*> (ed.get());

    for (int page = 0; page < 2; ++page)
    {
        editor->showPageForTest (page);
        auto img = editor->createComponentSnapshot (editor->getLocalBounds());
        auto file = outDir.getChildFile ("ui_page" + juce::String (page + 1) + ".png");
        file.deleteFile();
        juce::FileOutputStream fos (file);
        juce::PNGImageFormat().writeImageToStream (img, fos);
        std::cout << "snapshot " << file.getFullPathName() << std::endl;
    }

    proc.editorBeingDeleted (ed.get());
    ed.reset();

    // every built-in theme, page 2 (the settings file is not touched: look() is set in memory)
    if (argc > 2 && juce::String (argv[2]) == "themes")
    {
        auto& lk = zaag::ui::look();
        lk.loaded = true;
        for (auto& t : zaag::ui::builtinThemes())
        {
            lk.theme = t;
            std::unique_ptr<juce::AudioProcessorEditor> te (proc.createEditorAndMakeActive());
            auto* e = dynamic_cast<ZaagEditor*> (te.get());
            for (int page = 0; page < 2; ++page)
            {
                e->showPageForTest (page);
                auto img = e->createComponentSnapshot (e->getLocalBounds());
                auto file = outDir.getChildFile ("theme_" + t.name.replace (" ", "_") + "_p" + juce::String (page + 1) + ".png");
                file.deleteFile();
                juce::FileOutputStream fos (file);
                juce::PNGImageFormat().writeImageToStream (img, fos);
            }
            proc.editorBeingDeleted (te.get());
            std::cout << "theme " << t.name << std::endl;
        }

        lk.theme = zaag::ui::builtinThemes().front();
        std::unique_ptr<juce::AudioProcessorEditor> te (proc.createEditorAndMakeActive());
        {
            juce::Image soft (juce::Image::ARGB, te->getWidth(), te->getHeight(), true, juce::SoftwareImageType());
            juce::Graphics g (soft);
            te->paintEntireComponent (g, true);   // warm-up
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 10; ++i)
                te->paintEntireComponent (g, true);
            std::cout << "full editor repaint (software, 85% size): " << (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0 << " ms" << std::endl;
        }

        zaag::ui::LookPanel lp;
        lp.setLookAndFeel (&te->getLookAndFeel());
        auto img = lp.createComponentSnapshot (lp.getLocalBounds());
        auto file = outDir.getChildFile ("look_panel.png");
        file.deleteFile();
        juce::FileOutputStream fos (file);
        juce::PNGImageFormat().writeImageToStream (img, fos);
        lp.setLookAndFeel (nullptr);
        proc.editorBeingDeleted (te.get());
    }
    return 0;
}
