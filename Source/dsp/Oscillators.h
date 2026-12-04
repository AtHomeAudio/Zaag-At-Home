#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>

namespace zaag
{

inline float polyBlep (float t, float dt) noexcept
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }

    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }

    return 0.0f;
}

inline float wrap01 (float x) noexcept { return x - std::floor (x); }

namespace wave
{
    inline float sine (float t) noexcept { return std::sin (juce::MathConstants<float>::twoPi * t); }

    inline float triangle (float t) noexcept
    {
        if (t < 0.25f) return 4.0f * t;
        if (t < 0.75f) return 2.0f - 4.0f * t;
        return 4.0f * t - 4.0f;
    }

    inline float saw (float t, float dt) noexcept
    {
        // starts at 0 and rises, like the sine, so phase-synced layers line up
        const float s = wrap01 (t + 0.5f);
        return 2.0f * s - 1.0f - polyBlep (s, dt);
    }

    inline float pulse (float t, float dt, float width) noexcept
    {
        float v = t < width ? 1.0f : -1.0f;
        v += polyBlep (t, dt);
        v -= polyBlep (wrap01 (t + 1.0f - width), dt);
        return v - (2.0f * width - 1.0f);
    }

    inline float square (float t, float dt) noexcept { return pulse (t, dt, 0.5f); }
} // namespace wave

inline const juce::StringArray& subShapeNames()
{
    static const juce::StringArray n { "Sine", "Triangle", "Saw", "Square", "Half sine", "Pulse 25%" };
    return n;
}

inline float subWave (int shape, float t, float dt) noexcept
{
    switch (shape)
    {
        case 0:  return wave::sine (t);
        case 1:  return wave::triangle (t);
        case 2:  return wave::saw (t, dt);
        case 3:  return wave::square (t, dt);
        case 4:  return (t < 0.5f ? wave::sine (t) : 0.0f) * 1.4f - 0.445f; // half-wave, DC-centred
        case 5:  return wave::pulse (t, dt, 0.25f);
        default: return 0.0f;
    }
}

// Continuous morph: 0 sine -> 1 triangle -> 2 saw -> 3 square
inline float blendWave (float blend, float t, float dt) noexcept
{
    blend = juce::jlimit (0.0f, 3.0f, blend);
    const int seg = std::min (2, (int) blend);
    const float f = blend - (float) seg;

    auto w = [&] (int i)
    {
        switch (i)
        {
            case 0:  return wave::sine (t);
            case 1:  return wave::triangle (t);
            case 2:  return wave::saw (t, dt);
            default: return wave::square (t, dt);
        }
    };

    if (f < 1.0e-4f) return w (seg);
    if (f > 0.9999f) return w (seg + 1);
    return w (seg) * (1.0f - f) + w (seg + 1) * f;
}

// A mip-mapped, band-limited wavetable with any number of frames (2048 samples each).
// Each mip level keeps only the harmonics that fit below Nyquist for its octave.
class Wavetable
{
public:
    static constexpr int tableSize = 2048;
    static constexpr int numBins = tableSize / 2;
    static constexpr int numMips = 11;

    int getNumFrames() const noexcept { return numFrames; }

    // phase in [0,1), pos in [0,1]
    float sample (float pos, float phase, float freq, double sr) const noexcept
    {
        const float allowed = (float) (sr * 0.45) / std::max (1.0f, freq);
        int mip = (int) std::ceil (std::log2 ((float) numBins / std::max (1.0f, allowed)));
        mip = juce::jlimit (0, numMips - 1, mip);

        const float p = wrap01 (phase) * (float) tableSize;
        const int i0 = std::min ((int) p, tableSize - 1);
        const float pf = p - (float) i0;

        auto read = [&] (int frame)
        {
            const float* t = table (frame, mip);
            return t[i0] + (t[i0 + 1] - t[i0]) * pf;
        };

        if (numFrames == 1)
            return read (0);

        const float fp = juce::jlimit (0.0f, 1.0f, pos) * (float) (numFrames - 1);
        const int f0 = std::min ((int) fp, numFrames - 2);
        const float ff = fp - (float) f0;
        return read (f0) * (1.0f - ff) + read (f0 + 1) * ff;
    }

    float preview (float pos, float phase) const noexcept { return sample (pos, phase, 1.0f, 44100.0); }

    // Harmonic recipe: amp (h, pos) for h = 1..1023, sine phase. Each frame is normalised.
    template <typename Fn>
    static std::unique_ptr<Wavetable> fromHarmonics (int frames, Fn&& amp)
    {
        auto wt = std::unique_ptr<Wavetable> (new Wavetable (frames));
        std::vector<float> re ((size_t) numBins + 1), im ((size_t) numBins + 1);

        for (int f = 0; f < frames; ++f)
        {
            const float pos = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
            std::fill (re.begin(), re.end(), 0.0f);
            for (int h = 1; h < numBins; ++h)
                im[(size_t) h] = -amp (h, pos);
            wt->buildFrame (f, re.data(), im.data(), true);
        }

        return wt;
    }

    // Time-domain recipe: wave (t, pos) for t in [0,1). Each frame is normalised.
    template <typename Fn>
    static std::unique_ptr<Wavetable> fromFunction (int frames, Fn&& wave)
    {
        std::vector<float> data ((size_t) frames * tableSize);
        for (int f = 0; f < frames; ++f)
        {
            const float pos = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
            for (int i = 0; i < tableSize; ++i)
                data[(size_t) (f * tableSize + i)] = wave ((float) i / (float) tableSize, pos);
        }
        return fromFrames (data.data(), frames, true);
    }

    // Raw frames (frames * 2048 samples), e.g. from an imported WAV.
    // perFrameNorm = false keeps the relative level between frames.
    static std::unique_ptr<Wavetable> fromFrames (const float* samples, int frames, bool perFrameNorm)
    {
        auto wt = std::unique_ptr<Wavetable> (new Wavetable (frames));
        juce::dsp::FFT fft (11);
        std::vector<float> buf ((size_t) tableSize * 2);
        std::vector<float> re ((size_t) numBins + 1), im ((size_t) numBins + 1);

        for (int f = 0; f < frames; ++f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            std::copy (samples + (size_t) f * tableSize, samples + (size_t) (f + 1) * tableSize, buf.begin());
            fft.performRealOnlyForwardTransform (buf.data());

            for (int h = 0; h <= numBins; ++h)
            {
                re[(size_t) h] = buf[(size_t) (2 * h)];
                im[(size_t) h] = buf[(size_t) (2 * h + 1)];
            }

            wt->buildFrame (f, re.data(), im.data(), perFrameNorm);
        }

        if (! perFrameNorm)
            wt->normaliseWhole();

        return wt;
    }

private:
    explicit Wavetable (int frames) : numFrames (std::max (1, frames))
    {
        data.resize ((size_t) numFrames * numMips * (tableSize + 1));
    }

    void buildFrame (int frame, const float* re, const float* im, bool normalise)
    {
        juce::dsp::FFT fft (11);
        std::vector<float> buf ((size_t) tableSize * 2);
        float norm = 1.0f;

        for (int m = 0; m < numMips; ++m)
        {
            const int limit = std::max (1, numBins >> m);
            std::fill (buf.begin(), buf.end(), 0.0f);

            for (int h = 1; h < std::min (limit + 1, numBins); ++h) // bin 0 (DC) and Nyquist dropped
            {
                buf[(size_t) (2 * h)] = re[h];
                buf[(size_t) (2 * h + 1)] = im[h];
            }

            fft.performRealOnlyInverseTransform (buf.data());

            if (m == 0)
            {
                float peak = 1.0e-9f;
                for (int i = 0; i < tableSize; ++i)
                    peak = std::max (peak, std::abs (buf[(size_t) i]));
                norm = normalise ? 1.0f / peak : 1.0f;
            }

            float* dst = tableW (frame, m);
            for (int i = 0; i < tableSize; ++i)
                dst[i] = buf[(size_t) i] * norm;
            dst[tableSize] = dst[0];
        }
    }

    void normaliseWhole()
    {
        float peak = 1.0e-9f;
        for (int f = 0; f < numFrames; ++f)
        {
            const float* t = table (f, 0);
            for (int i = 0; i < tableSize; ++i)
                peak = std::max (peak, std::abs (t[i]));
        }
        for (auto& v : data)
            v /= peak;
    }

    size_t offset (int f, int m) const noexcept { return (size_t) ((f * numMips + m) * (tableSize + 1)); }
    const float* table (int f, int m) const noexcept { return data.data() + offset (f, m); }
    float* tableW (int f, int m) noexcept { return data.data() + offset (f, m); }

    int numFrames;
    std::vector<float> data;
};

// The built-in tables, generated once and shared by every instance.
class WavetableBank
{
public:
    static constexpr int framesPerTable = 16;

    static const juce::StringArray& names()
    {
        static const juce::StringArray n { "Velvet", "Formant", "Hollow", "Pulse Morph", "Fibonacci", "Sync Saw",
                                           "Wavefold", "FM Grit", "Squash", "Crush", "Harmonic Sweep", "Comb Saw" };
        return n;
    }

    // Choice list for the parameter: built-ins plus the imported slot
    static juce::StringArray choiceNames()
    {
        auto n = names();
        n.add ("User (imported)");
        return n;
    }

    static int userIndex() { return names().size(); }

    static const WavetableBank& get()
    {
        static const WavetableBank bank;
        return bank;
    }

    const Wavetable& table (int index) const noexcept
    {
        return *tables[(size_t) juce::jlimit (0, (int) tables.size() - 1, index)];
    }

private:
    WavetableBank()
    {
        using juce::MathConstants;
        constexpr float twoPi = MathConstants<float>::twoPi;
        const int F = framesPerTable;

        // 0 Velvet: sine opening up into a bright saw
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
            { return (1.0f / (float) h) * std::exp (-((float) h - 1.0f) / (0.4f + p * p * 90.0f)); }));

        // 1 Formant: two moving vowel-ish resonances
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
        {
            const float hf = (float) h, f1 = 2.0f + p * 8.0f, f2 = 6.0f + p * 24.0f;
            const float g1 = std::exp (-std::pow ((hf - f1) / 1.8f, 2.0f));
            const float g2 = 0.7f * std::exp (-std::pow ((hf - f2) / 3.0f, 2.0f));
            return (1.0f / std::sqrt (hf)) * (g1 + g2 + (h == 1 ? 0.6f : 0.0f));
        }));

        // 2 Hollow: odd harmonics, getting brighter
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
            { return (h % 2 == 1) ? std::pow ((float) h, -(2.2f - 1.4f * p)) : 0.0f; }));

        // 3 Pulse morph: 50% down to a thin pulse
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
        {
            const float w = 0.5f - 0.46f * p;
            return std::sin (MathConstants<float>::pi * (float) h * w) / (float) h;
        }));

        // 4 Fibonacci partials
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
        {
            static constexpr int fib[] = { 1, 2, 3, 5, 8, 13, 21, 34, 55, 89, 144, 233, 377, 610, 987 };
            for (int f : fib)
                if (f == h)
                    return std::pow ((float) h, -0.75f * (1.6f - p));
            return 0.25f * p / (float) h;
        }));

        // 5 Sync Saw: hard-synced saw, slave ratio 1 -> 8
        tables.push_back (Wavetable::fromFunction (F, [] (float t, float p)
        {
            const float ratio = 1.0f + p * 7.0f;
            return 2.0f * wrap01 (t * ratio) - 1.0f;
        }));

        // 6 Wavefold: sine folded harder and harder
        tables.push_back (Wavetable::fromFunction (F, [twoPi] (float t, float p)
        {
            const float g = 1.0f + p * 7.0f;
            return std::sin (MathConstants<float>::halfPi * g * std::sin (twoPi * t));
        }));

        // 7 FM Grit: 2:1 FM, index 0 -> 6
        tables.push_back (Wavetable::fromFunction (F, [twoPi] (float t, float p)
            { return std::sin (twoPi * t + p * 6.0f * std::sin (twoPi * 2.0f * t)); }));

        // 8 Squash: sine driven into a square
        tables.push_back (Wavetable::fromFunction (F, [twoPi] (float t, float p)
        {
            const float g = 1.0f + p * p * 30.0f;
            return std::tanh (g * std::sin (twoPi * t)) / std::tanh (g);
        }));

        // 9 Crush: saw with fewer and fewer steps
        tables.push_back (Wavetable::fromFunction (F, [] (float t, float p)
        {
            const float levels = 2.0f + (1.0f - p) * (1.0f - p) * 40.0f;
            const float saw = 2.0f * wrap01 (t + 0.5f) - 1.0f;
            return std::round (saw * levels) / levels;
        }));

        // 10 Harmonic Sweep: fundamental plus one partial sliding from 2 to 32
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
        {
            if (h == 1) return 1.0f;
            const float target = 2.0f + p * 30.0f;
            const float d = std::abs ((float) h - target);
            return d < 1.0f ? 0.9f * (1.0f - d) : 0.0f;
        }));

        // 11 Comb Saw: saw through a moving comb
        tables.push_back (Wavetable::fromHarmonics (F, [] (int h, float p)
        {
            const float c = std::cos (MathConstants<float>::pi * (float) h * (0.06f + p * 0.44f));
            return (1.0f / (float) h) * c * c;
        }));
    }

    std::vector<std::unique_ptr<Wavetable>> tables;
};

// Simple TPT state-variable filter (used for the sub high-cut and the side low-cut)
struct Svf
{
    float g = 0, k = 1.414f, a1 = 0, a2 = 0, a3 = 0;
    float ic1 = 0, ic2 = 0;

    void set (float freq, float q, double sr) noexcept
    {
        g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (5.0f, (float) sr * 0.49f, freq) / (float) sr);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() noexcept { ic1 = ic2 = 0; }

    inline void tick (float v0, float& lp, float& hp) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        hp = v0 - k * v1 - v2;
    }

    inline float lowpass (float x) noexcept { float lp, hp; tick (x, lp, hp); return lp; }
    inline float highpass (float x) noexcept { float lp, hp; tick (x, lp, hp); return hp; }
};

} // namespace zaag
