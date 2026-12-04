#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace zaag
{

enum class EqType
{
    Bell = 0,
    LowCut,
    HighCut,
    LowShelf,
    HighShelf,
    Notch,
    TriplePeak,
    Comb,
    CombBell
};

inline const juce::StringArray& eqTypeNames()
{
    static const juce::StringArray names { "Bell", "Low cut", "High cut", "Low shelf", "High shelf",
                                           "Notch", "Triple peak", "Comb", "Comb bell" };
    return names;
}

inline const juce::StringArray& eqSlopeNames()
{
    static const juce::StringArray names { "12 dB/oct", "24 dB/oct", "48 dB/oct", "96 dB/oct" };
    return names;
}

inline bool typeUsesGain (EqType t) noexcept
{
    return t != EqType::LowCut && t != EqType::HighCut && t != EqType::Notch;
}

inline bool typeIsExperimental (EqType t) noexcept
{
    return t == EqType::TriplePeak || t == EqType::Comb || t == EqType::CombBell;
}

struct BandSettings
{
    bool on = true;
    int type = 0;
    float freq = 1000.0f, gainDb = 0.0f, q = 0.71f;
    int slope = 1;
    float spread = 0.5f, teeth = 0.4f, mix = 1.0f;

    bool operator== (const BandSettings& o) const noexcept
    {
        return on == o.on && type == o.type && freq == o.freq && gainDb == o.gainDb && q == o.q
            && slope == o.slope && spread == o.spread && teeth == o.teeth && mix == o.mix;
    }
};

struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

struct Biquad
{
    BiquadCoeffs c;
    double z1 = 0, z2 = 0;

    inline float process (float xf) noexcept
    {
        const double x = xf;
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }

    void reset() noexcept { z1 = z2 = 0; }
};

namespace rbj
{
    inline BiquadCoeffs norm (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    inline double w0 (double f, double sr) { return juce::MathConstants<double>::twoPi * juce::jlimit (5.0, sr * 0.49, f) / sr; }

    inline BiquadCoeffs peak (double f, double q, double gDb, double sr)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = w0 (f, sr), cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        return norm (1 + al * A, -2 * cs, 1 - al * A, 1 + al / A, -2 * cs, 1 - al / A);
    }

    inline BiquadCoeffs lowShelf (double f, double q, double gDb, double sr)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = w0 (f, sr), cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double sA = 2.0 * std::sqrt (A) * al;
        return norm (A * ((A + 1) - (A - 1) * cs + sA), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - sA),
                     (A + 1) + (A - 1) * cs + sA, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - sA);
    }

    inline BiquadCoeffs highShelf (double f, double q, double gDb, double sr)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = w0 (f, sr), cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double sA = 2.0 * std::sqrt (A) * al;
        return norm (A * ((A + 1) + (A - 1) * cs + sA), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - sA),
                     (A + 1) - (A - 1) * cs + sA, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - sA);
    }

    inline BiquadCoeffs lowPass (double f, double q, double sr)
    {
        const double w = w0 (f, sr), cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        return norm ((1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + al, -2 * cs, 1 - al);
    }

    inline BiquadCoeffs highPass (double f, double q, double sr)
    {
        const double w = w0 (f, sr), cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        return norm ((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + al, -2 * cs, 1 - al);
    }

    inline BiquadCoeffs notch (double f, double q, double sr)
    {
        const double w = w0 (f, sr), cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        return norm (1, -2 * cs, 1, 1 + al, -2 * cs, 1 - al);
    }
} // namespace rbj

// The concrete filter structure a band turns into for a given set of settings.
struct BandDesign
{
    int numSections = 0;
    std::array<BiquadCoeffs, 8> s {};
    bool comb = false;
    double combDelay = 0, combFb = 0, combWet = 0;
};

inline BandDesign designBand (const BandSettings& b, double sr)
{
    BandDesign d;

    if (! b.on)
        return d;

    const auto type = (EqType) b.type;
    const double f = juce::jlimit (10.0, sr * 0.48, (double) b.freq);
    const double q = juce::jlimit (0.05, 60.0, (double) b.q);
    const double g = b.gainDb;

    switch (type)
    {
        case EqType::Bell:
            if (std::abs (g) > 1.0e-3)
            {
                d.numSections = 1;
                d.s[0] = rbj::peak (f, q, g, sr);
            }
            break;

        case EqType::LowShelf:  d.numSections = 1; d.s[0] = rbj::lowShelf (f, q, g, sr); break;
        case EqType::HighShelf: d.numSections = 1; d.s[0] = rbj::highShelf (f, q, g, sr); break;
        case EqType::Notch:     d.numSections = 1; d.s[0] = rbj::notch (f, q, sr); break;

        case EqType::LowCut:
        case EqType::HighCut:
        {
            static constexpr int sectionsForSlope[] = { 1, 2, 4, 8 };
            const int m = sectionsForSlope[juce::jlimit (0, 3, b.slope)];
            const int order = 2 * m;
            d.numSections = m;

            for (int k = 0; k < m; ++k)
            {
                double qk = 1.0 / (2.0 * std::sin ((2.0 * k + 1.0) * juce::MathConstants<double>::pi / (2.0 * order)));

                if (k == 0) // highest-Q section carries the resonance
                    qk *= q / 0.7071;

                d.s[(size_t) k] = type == EqType::LowCut ? rbj::highPass (f, qk, sr) : rbj::lowPass (f, qk, sr);
            }
            break;
        }

        case EqType::TriplePeak:
        {
            const double gg = g * b.mix;

            if (std::abs (gg) > 1.0e-3)
            {
                d.numSections = 3;
                d.s[0] = rbj::peak (f * std::pow (2.0, -b.spread), q, gg, sr);
                d.s[1] = rbj::peak (f, q, gg, sr);
                d.s[2] = rbj::peak (f * std::pow (2.0, (double) b.spread), q, gg, sr);
            }
            break;
        }

        case EqType::CombBell:
        {
            const double gg = g * b.mix;

            if (std::abs (gg) > 1.0e-3)
            {
                static constexpr double window[] = { 0.45, 0.8, 1.0, 0.8, 0.45 };
                const double qq = q * (1.0 + b.teeth * 7.0);
                d.numSections = 5;

                for (int k = 0; k < 5; ++k)
                    d.s[(size_t) k] = rbj::peak (f * std::pow (2.0, b.spread * (k - 2) * 0.5), qq, gg * window[k], sr);
            }
            break;
        }

        case EqType::Comb:
        {
            const double gl = std::pow (10.0, g / 20.0);
            d.comb = true;
            d.combDelay = juce::jlimit (2.0, sr / 12.0, sr / f);
            d.combFb = 0.3 + 0.68 * juce::jlimit (0.0f, 1.0f, b.teeth);
            d.combWet = b.mix * (gl - 1.0);
            break;
        }
    }

    return d;
}

inline double biquadMagnitude (const BiquadCoeffs& c, double w)
{
    const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
    const auto num = c.b0 + c.b1 * z1 + c.b2 * z2;
    const auto den = 1.0 + c.a1 * z1 + c.a2 * z2;
    return std::abs (num) / std::max (1.0e-12, std::abs (den));
}

inline double bandMagnitude (const BandDesign& d, double freq, double sr)
{
    const double w = juce::MathConstants<double>::twoPi * freq / sr;
    double m = 1.0;

    for (int i = 0; i < d.numSections; ++i)
        m *= biquadMagnitude (d.s[(size_t) i], w);

    if (d.comb)
    {
        const auto e = std::polar (1.0, -w * d.combDelay);
        const auto h = 1.0 + d.combWet * (1.0 - d.combFb) / (1.0 - d.combFb * e);
        m *= std::abs (h);
    }

    return m;
}

// Mono multi-band EQ. Coefficients are recomputed only when a band's settings change,
// so it is cheap to call setBand() every few samples with modulated values.
class ParamEq
{
public:
    void prepare (double sampleRate, int numBands)
    {
        sr = sampleRate;
        bands.clear();
        bands.resize ((size_t) numBands);

        for (auto& b : bands)
            b.combBuf.assign ((size_t) (sr / 10.0) + 8, 0.0f);
    }

    void reset()
    {
        for (auto& b : bands)
        {
            for (auto& q : b.bq)
                q.reset();

            std::fill (b.combBuf.begin(), b.combBuf.end(), 0.0f);
        }
    }

    void setBand (int index, const BandSettings& s)
    {
        auto& b = bands[(size_t) index];

        if (b.valid && b.last == s)
            return;

        const bool structureChanged = ! b.valid || b.last.type != s.type || b.last.slope != s.slope || b.last.on != s.on;
        b.last = s;
        b.valid = true;
        b.d = designBand (s, sr);

        for (int i = 0; i < b.d.numSections; ++i)
            b.bq[(size_t) i].c = b.d.s[(size_t) i];

        if (structureChanged)
        {
            for (auto& q : b.bq)
                q.reset();

            std::fill (b.combBuf.begin(), b.combBuf.end(), 0.0f);
        }
    }

    void process (float* x, int n) noexcept
    {
        for (auto& b : bands)
        {
            for (int s = 0; s < b.d.numSections; ++s)
            {
                auto& q = b.bq[(size_t) s];

                for (int i = 0; i < n; ++i)
                    x[i] = q.process (x[i]);
            }

            if (b.d.comb)
                processComb (b, x, n);
        }
    }

private:
    struct Band
    {
        BandSettings last;
        bool valid = false;
        BandDesign d;
        std::array<Biquad, 8> bq {};
        std::vector<float> combBuf;
        int combPos = 0;
    };

    void processComb (Band& b, float* x, int n) noexcept
    {
        const int size = (int) b.combBuf.size();
        const double delay = b.d.combDelay, fb = b.d.combFb, wet = b.d.combWet;
        const int di = (int) delay;
        const float frac = (float) (delay - di);

        for (int i = 0; i < n; ++i)
        {
            int r0 = b.combPos - di;
            if (r0 < 0) r0 += size;
            int r1 = r0 - 1;
            if (r1 < 0) r1 += size;

            const float delayed = b.combBuf[(size_t) r0] + (b.combBuf[(size_t) r1] - b.combBuf[(size_t) r0]) * frac;
            const float c = x[i] + (float) fb * delayed;
            b.combBuf[(size_t) b.combPos] = juce::jlimit (-1.0e4f, 1.0e4f, c);

            if (++b.combPos >= size)
                b.combPos = 0;

            x[i] = x[i] + (float) (wet * (1.0 - fb)) * c;
        }
    }

    double sr = 44100.0;
    std::vector<Band> bands;
};

} // namespace zaag
