#pragma once

#include "Widgets.h"

namespace zaag::ui
{

//==============================================================================
// Persistent UI preferences (theme, visual effects, randomizer categories), shared by every
// instance of the plugin and the standalone app. Stored in the user's app-data folder.
namespace settings
{
    inline juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "ZaagAtHome";
        o.folderName = "ZaagAtHome";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        return o;
    }

    inline juce::var get (const juce::String& key, const juce::var& fallback)
    {
        juce::PropertiesFile f (options());
        return f.containsKey (key) ? juce::var (f.getValue (key)) : fallback;
    }

    inline void set (const juce::String& key, const juce::var& value)
    {
        juce::PropertiesFile f (options());
        f.setValue (key, value);
        f.saveIfNeeded();
    }
} // namespace settings

//==============================================================================
struct Theme
{
    juce::String name;
    juce::Colour bg, panel, accent, accent2, accent3, text;
    float bandSaturation = 1.0f;

    static constexpr int numColours = 6;
    static const char* colourName (int i)
    {
        static const char* n[] = { "Backdrop", "Panels", "Accent", "Accent 2", "Accent 3", "Text" };
        return n[i];
    }

    juce::Colour& colour (int i)
    {
        juce::Colour* c[] = { &bg, &panel, &accent, &accent2, &accent3, &text };
        return *c[juce::jlimit (0, numColours - 1, i)];
    }

    juce::String toString()
    {
        juce::StringArray s;
        for (int i = 0; i < numColours; ++i)
            s.add (colour (i).toDisplayString (false));
        s.add (juce::String (bandSaturation, 3));
        return s.joinIntoString (",");
    }

    bool fromString (const juce::String& str)
    {
        const auto s = juce::StringArray::fromTokens (str, ",", "");
        if (s.size() < numColours)
            return false;
        for (int i = 0; i < numColours; ++i)
            colour (i) = juce::Colour::fromString ("ff" + s[i].trim());
        bandSaturation = s.size() > numColours ? juce::jlimit (0.0f, 1.0f, s[numColours].getFloatValue()) : 1.0f;
        return true;
    }
};

inline const std::vector<Theme>& builtinThemes()
{
    using C = juce::Colour;
    static const std::vector<Theme> t {
        { "Saw Pink",     C (0xff110e14), C (0xff1a161f), C (0xffff4fa3), C (0xff3fe0d0), C (0xffffe14f), C (0xffece4f2), 1.0f },
        { "Hard Acid",    C (0xff0b0f09), C (0xff141a11), C (0xffb6ff3b), C (0xffffd23b), C (0xff3bd2ff), C (0xffe6f2de), 0.9f },
        { "Rawstyle Red", C (0xff120a0a), C (0xff1d1212), C (0xffff3b3b), C (0xffff9a3b), C (0xffffe14f), C (0xfff2e4e4), 0.85f },
        { "Ice",          C (0xff0a0f16), C (0xff111a25), C (0xff4fc3ff), C (0xffa6f0ff), C (0xffc79bff), C (0xffe4eef7), 0.75f },
        { "Candy",        C (0xff1b1024), C (0xff261734), C (0xffff7ad9), C (0xff7affd4), C (0xfffff07a), C (0xfffff0fb), 1.0f },
        { "Toxic Purple", C (0xff0f0a16), C (0xff181022), C (0xffa64fff), C (0xff4fff8a), C (0xffff4f7a), C (0xffeee4f7), 0.9f },
        { "Mono",         C (0xff0e0e0e), C (0xff191919), C (0xffe6e6e6), C (0xff9c9c9c), C (0xffffffff), C (0xffededed), 0.12f },
    };
    return t;
}

inline void applyTheme (const Theme& t)
{
    col::bg = t.bg;
    col::panel = t.panel;
    col::text = t.text;
    col::panelHi = t.panel.interpolatedWith (t.text, 0.038f);
    col::edge = t.panel.interpolatedWith (t.text, 0.095f);
    col::grid = t.bg.interpolatedWith (t.text, 0.095f);
    col::dim = t.panel.interpolatedWith (t.text, 0.54f);
    col::pink = t.accent;
    col::cyan = t.accent2;
    col::yellow = t.accent3;
    col::bandSaturation = t.bandSaturation;
}

//==============================================================================
// Visual-effect switches
struct Look
{
    Theme theme = builtinThemes().front();
    bool glow = true, shake = true, background = true, scope = true, fancyEq = true, gpu = false;
    float intensity = 0.6f;
    bool loaded = false;

    // reads the settings file once per process; afterwards the in-memory copy is the truth
    void load()
    {
        if (loaded)
            return;
        loaded = true;

        const auto name = settings::get ("theme", "Saw Pink").toString();
        theme = builtinThemes().front();
        for (auto& t : builtinThemes())
            if (t.name == name)
                theme = t;

        if (name == "Custom")
        {
            theme.name = "Custom";
            theme.fromString (settings::get ("themeColours", theme.toString()).toString());
        }

        glow = settings::get ("vfxGlow", true);
        shake = settings::get ("vfxShake", true);
        background = settings::get ("vfxBackground", true);
        scope = settings::get ("vfxScope", true);
        fancyEq = settings::get ("vfxFancyEq", true);
        gpu = settings::get ("gpu", false);
        intensity = juce::jlimit (0.0f, 1.0f, (float) (double) settings::get ("vfxIntensity", 0.6));
    }

    void save()
    {
        juce::PropertiesFile f (settings::options());
        f.setValue ("theme", theme.name);
        f.setValue ("themeColours", theme.toString());
        f.setValue ("vfxGlow", glow);
        f.setValue ("vfxShake", shake);
        f.setValue ("vfxBackground", background);
        f.setValue ("vfxScope", scope);
        f.setValue ("vfxFancyEq", fancyEq);
        f.setValue ("gpu", gpu);
        f.setValue ("vfxIntensity", intensity);
        f.saveIfNeeded();
    }
};

inline Look& look()
{
    static Look l;
    return l;
}

} // namespace zaag::ui
