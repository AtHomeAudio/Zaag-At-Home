#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace zaag
{

// A breakpoint curve on [0,1] x [0,1]. Used for every drawable envelope and the waveshaper.
// `curve` bends the segment that starts at this point (-1..1, 0 = straight line).
struct ShapePoint
{
    float x = 0.0f, y = 0.0f, curve = 0.0f;
};

using ShapePoints = std::vector<ShapePoint>;

inline float applyCurve (float t, float c) noexcept
{
    if (std::abs (c) < 1.0e-4f)
        return t;

    const float k = 1.0f + std::abs (c) * 7.0f;
    return c > 0.0f ? std::pow (t, k) : 1.0f - std::pow (1.0f - t, k);
}

inline float evalShape (const ShapePoints& pts, float x) noexcept
{
    if (pts.empty())
        return 0.0f;

    if (x <= pts.front().x)
        return pts.front().y;

    for (size_t i = 0; i + 1 < pts.size(); ++i)
    {
        const auto& a = pts[i];
        const auto& b = pts[i + 1];

        if (x <= b.x)
        {
            const float w = b.x - a.x;
            const float t = w > 1.0e-6f ? (x - a.x) / w : 1.0f;
            return a.y + (b.y - a.y) * applyCurve (t, a.curve);
        }
    }

    return pts.back().y;
}

inline void sanitiseShape (ShapePoints& pts)
{
    for (auto& p : pts)
    {
        p.x = juce::jlimit (0.0f, 1.0f, p.x);
        p.y = juce::jlimit (0.0f, 1.0f, p.y);
        p.curve = juce::jlimit (-1.0f, 1.0f, p.curve);
    }

    std::stable_sort (pts.begin(), pts.end(), [] (const ShapePoint& a, const ShapePoint& b) { return a.x < b.x; });

    if (pts.size() < 2)
        pts = { { 0.0f, pts.empty() ? 1.0f : pts[0].y, 0.0f }, { 1.0f, pts.empty() ? 1.0f : pts[0].y, 0.0f } };

    pts.front().x = 0.0f;
    pts.back().x = 1.0f;
}

inline juce::String shapeToString (const ShapePoints& pts)
{
    juce::StringArray parts;

    for (const auto& p : pts)
        parts.add (juce::String (p.x, 5) + "," + juce::String (p.y, 5) + "," + juce::String (p.curve, 4));

    return parts.joinIntoString (";");
}

inline ShapePoints shapeFromString (const juce::String& s)
{
    ShapePoints pts;

    for (const auto& part : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto v = juce::StringArray::fromTokens (part, ",", "");

        if (v.size() >= 2)
            pts.push_back ({ v[0].getFloatValue(), v[1].getFloatValue(), v.size() > 2 ? v[2].getFloatValue() : 0.0f });
    }

    sanitiseShape (pts);
    return pts;
}

// Lock-free lookup table the audio thread reads while the UI rebuilds the other half.
template <int N>
class ShapeTable
{
public:
    void build (const ShapePoints& pts)
    {
        const int w = 1 - active.load (std::memory_order_acquire);

        for (int i = 0; i < N; ++i)
            tables[(size_t) w][(size_t) i] = evalShape (pts, (float) i / (float) (N - 1));

        active.store (w, std::memory_order_release);
    }

    float lookup (float x) const noexcept
    {
        const auto& t = tables[(size_t) active.load (std::memory_order_acquire)];
        const float p = juce::jlimit (0.0f, 1.0f, x) * (float) (N - 1);
        const int i = (int) p;
        const int j = std::min (i + 1, N - 1);
        const float f = p - (float) i;
        return t[(size_t) i] + (t[(size_t) j] - t[(size_t) i]) * f;
    }

private:
    std::array<std::array<float, N>, 2> tables {};
    std::atomic<int> active { 0 };
};

} // namespace zaag
