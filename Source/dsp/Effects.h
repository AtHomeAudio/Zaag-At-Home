#pragma once

#include <juce_dsp/juce_dsp.h>
#include "Shape.h"
#include "Oscillators.h"

namespace zaag
{

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

//==============================================================================
// Drawn transfer curve, applied symmetrically, 4x oversampled.
class Waveshaper
{
public:
    static constexpr int tableSize = 2048;
    ShapeTable<tableSize> table;

    void prepare (double, int maxBlock)
    {
        os = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) maxBlock);
    }

    void reset() { if (os) os->reset(); }

    void process (float* x, int n, float inputDb, float mix, float curve, bool bypass) noexcept
    {
        if (bypass)
            return;

        float* chans[] = { x };
        juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
        auto up = os->processSamplesUp (block);
        float* u = up.getChannelPointer (0);
        const int un = (int) up.getNumSamples();

        const float gTarget = dbToGain (inputDb);
        const float expo = std::pow (2.0f, -juce::jlimit (-1.0f, 1.0f, curve) * 2.0f);
        const bool useCurve = std::abs (curve) > 1.0e-3f;
        mix = juce::jlimit (0.0f, 1.0f, mix);

        for (int i = 0; i < un; ++i)
        {
            gain += (gTarget - gain) * 0.002f;
            const float dry = u[i];
            const float v = dry * gain;
            const float a = std::abs (v);
            float y = table.lookup (std::min (a, 1.0f));

            if (useCurve)
                y = std::pow (std::max (0.0f, y), expo);

            y = v < 0.0f ? -y : y;
            u[i] = dry + (y - dry) * mix;
        }

        os->processSamplesDown (block);
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    float gain = 1.0f;
};

//==============================================================================
// FX2: static flanger (fixed comb) + static phaser (fixed allpass chain)
class Fx2
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        buf.assign ((size_t) (sr * 0.03) + 4, 0.0f);
        pos = 0;
        reset();
    }

    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (auto& s : ap) s = 0.0f;
        fbState = 0.0f;
    }

    void process (float* x, int n, float flanger, float delayMs, float phaser, float phaserHz) noexcept
    {
        flanger = juce::jlimit (0.0f, 1.0f, flanger);
        phaser = juce::jlimit (0.0f, 1.0f, phaser);

        if (flanger < 1.0e-4f && phaser < 1.0e-4f)
        {
            // keep the delay line fed so turning it up has no click
            for (int i = 0; i < n; ++i)
                push (x[i]);
            return;
        }

        const float d = juce::jlimit (1.0f, (float) buf.size() - 3.0f, delayMs * 0.001f * (float) sr);
        const int di = (int) d;
        const float fr = d - (float) di;
        const int size = (int) buf.size();

        const float tn = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) sr * 0.45f, phaserHz) / (float) sr);
        const float c = (tn - 1.0f) / (tn + 1.0f);

        for (int i = 0; i < n; ++i)
        {
            float in = x[i];

            int r0 = pos - di; if (r0 < 0) r0 += size;
            int r1 = r0 - 1;   if (r1 < 0) r1 += size;
            const float delayed = buf[(size_t) r0] + (buf[(size_t) r1] - buf[(size_t) r0]) * fr;
            push (in);

            float y = in + flanger * delayed;

            if (phaser > 1.0e-4f)
            {
                float a = y + fbState * 0.35f * phaser;
                for (auto& s : ap)
                {
                    const float out = c * a + s;
                    s = a - c * out;
                    a = out;
                }
                fbState = a;
                y = y + phaser * a;
            }

            x[i] = y;
        }
    }

private:
    inline void push (float v) noexcept
    {
        buf[(size_t) pos] = v;
        if (++pos >= (int) buf.size()) pos = 0;
    }

    double sr = 44100.0;
    std::vector<float> buf;
    int pos = 0;
    std::array<float, 6> ap {};
    float fbState = 0.0f;
};

//==============================================================================
// "Space": a reverb whose output only feeds the side channel, with a side low-cut,
// so the kick body stays mono.
class Space
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        reverb.setSampleRate (sr);
        pre.assign ((size_t) (sr * 0.25) + 4, 0.0f);
        wl.assign ((size_t) maxBlock, 0.0f);
        wr.assign ((size_t) maxBlock, 0.0f);
        reset();
    }

    void reset()
    {
        reverb.reset();
        std::fill (pre.begin(), pre.end(), 0.0f);
        sideHp.reset();
        sideHp2.reset();
        wp = 0;
    }

    void process (const float* mono, float* l, float* r, int n, float amount, float size, float damping,
                  float predelayMs, float sideCutHz) noexcept
    {
        if (amount < 1.0e-4f)
        {
            for (int i = 0; i < n; ++i)
                l[i] = r[i] = mono[i];
            return;
        }

        juce::Reverb::Parameters p;
        p.roomSize = juce::jlimit (0.0f, 1.0f, size);
        p.damping = juce::jlimit (0.0f, 1.0f, damping);
        p.wetLevel = 1.0f;
        p.dryLevel = 0.0f;
        p.width = 1.0f;
        reverb.setParameters (p);

        const int psize = (int) pre.size();
        const int pd = juce::jlimit (0, psize - 1, (int) (predelayMs * 0.001f * (float) sr));

        for (int i = 0; i < n; ++i)
        {
            pre[(size_t) wp] = mono[i];
            int rp = wp - pd; if (rp < 0) rp += psize;
            wl[(size_t) i] = wr[(size_t) i] = pre[(size_t) rp] * 0.5f;
            if (++wp >= psize) wp = 0;
        }

        reverb.processStereo (wl.data(), wr.data(), n);

        sideHp.set (sideCutHz, 0.7071f, sr);
        sideHp2.set (sideCutHz, 0.7071f, sr);
        const float amt = juce::jlimit (0.0f, 1.0f, amount) * 2.0f;

        for (int i = 0; i < n; ++i)
        {
            float side = (wl[(size_t) i] - wr[(size_t) i]) * 0.5f * amt;
            side = sideHp2.highpass (sideHp.highpass (side));
            l[i] = mono[i] + side;
            r[i] = mono[i] - side;
        }
    }

private:
    double sr = 44100.0;
    juce::Reverb reverb;
    std::vector<float> pre, wl, wr;
    int wp = 0;
    Svf sideHp, sideHp2;
};

//==============================================================================
// Final clipper: drive -> tube colour -> hard ceiling (4x oversampled), then gate + post gain.
class FinalClipper
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) maxBlock);
        reset();
    }

    void reset()
    {
        if (os) os->reset();
        env = 0.0f;
        gateGain = 1.0f;
    }

    void process (float* l, float* r, int n, float driveDb, float tube, float ceilingDb, bool gateOn,
                  float gateThreshDb, float postGain, bool bypass) noexcept
    {
        if (gateOn)
        {
            const float thr = dbToGain (gateThreshDb);
            const float rel = std::exp (-1.0f / (0.02f * (float) sr));
            const float openC = 1.0f - std::exp (-1.0f / (0.0005f * (float) sr));
            const float closeC = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));

            for (int i = 0; i < n; ++i)
            {
                const float a = std::max (std::abs (l[i]), std::abs (r[i]));
                env = a > env ? a : env * rel;
                const float target = env > thr ? 1.0f : 0.0f;
                gateGain += (target - gateGain) * (target > gateGain ? openC : closeC);
                l[i] *= gateGain;
                r[i] *= gateGain;
            }
        }
        else
        {
            gateGain = 1.0f;
        }

        if (! bypass)
        {
            float* chans[] = { l, r };
            juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
            auto up = os->processSamplesUp (block);
            const float drive = dbToGain (driveDb);
            const float ceil = dbToGain (ceilingDb);
            tube = juce::jlimit (0.0f, 1.0f, tube);

            for (size_t ch = 0; ch < 2; ++ch)
            {
                float* u = up.getChannelPointer (ch);

                for (size_t i = 0; i < up.getNumSamples(); ++i)
                {
                    float v = u[i] * drive;

                    if (tube > 1.0e-4f)
                    {
                        // asymmetric tube-ish saturation, normalised to unity slope
                        const float t = (std::tanh (1.3f * v + 0.25f) - std::tanh (0.25f)) / 1.3f;
                        v = v + (t * 1.35f - v) * tube;
                    }

                    u[i] = juce::jlimit (-ceil, ceil, v);
                }
            }

            os->processSamplesDown (block);

            // the IIR down-sampler rings past the ceiling on hard-clipped edges; hold the line
            for (int i = 0; i < n; ++i)
            {
                l[i] = juce::jlimit (-ceil, ceil, l[i]);
                r[i] = juce::jlimit (-ceil, ceil, r[i]);
            }
        }

        if (std::abs (postGain - 1.0f) > 1.0e-5f)
            for (int i = 0; i < n; ++i)
            {
                l[i] *= postGain;
                r[i] *= postGain;
            }
    }

private:
    double sr = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    float env = 0.0f, gateGain = 1.0f;
};

} // namespace zaag
