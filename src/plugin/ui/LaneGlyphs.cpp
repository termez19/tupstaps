#include "plugin/ui/LaneGlyphs.h"

#include <array>

#include "core/tables.h"

namespace tt::plugin::ui
{

namespace
{
    // proto/index.html:263-269, as is.
    constexpr std::array<const char*, 5> kData {
        "M1 8 C3 -3 6 19 9 8 S13 3 15 8 S19 10 27 8",
        "M1 8 L3 3 L4 13 L6 2 L7 14 L9 4 L10 12 L12 6 L13 10 L16 8 L27 8",
        "M1 8 L11 8 L12 2 L13 14 L14 6 L15 9 L16 8 L27 8",
        "M1 8 Q4 1 7 8 T13 8 T19 8 T25 8",
        "M1 8 L4 7 L6 9 L8 6 L10 10 L12 5 L14 11 L16 6 L18 10 L20 7 L23 9 L27 8",
    };

    bool isNumberChar (juce::juce_wchar c) noexcept
    {
        return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+';
    }
}

const char* laneGlyphData (int lane) noexcept
{
    return lane >= 0 && lane < 5 ? kData[static_cast<std::size_t> (lane)] : "";
}

juce::Path parseSvgPath (const juce::String& data)
{
    juce::Path path;
    const auto text = data.getCharPointer();
    auto p = text;

    const auto skipSep = [&]
    {
        while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r')
            ++p;
    };
    const auto number = [&] (float& out)
    {
        skipSep();
        if (! isNumberChar (*p))
            return false;
        juce::String s;
        if (*p == '-' || *p == '+')
            s += *p++;
        while ((*p >= '0' && *p <= '9') || *p == '.')
            s += *p++;
        out = s.getFloatValue();
        return true;
    };

    juce::Point<float> cur, lastC2, lastQ;
    juce::juce_wchar cmd = 0, prev = 0;

    for (;;)
    {
        skipSep();
        if (*p == 0)
            break;
        if (! isNumberChar (*p))
        {
            cmd = *p++;
        }
        else if (cmd == 0)
        {
            break;
        }
        else if (cmd == 'M')
        {
            cmd = 'L';   // the numbers after a moveto are linetos
        }

        const auto reflect = [&] (juce::Point<float> ctl, bool ok) { return ok ? cur + (cur - ctl) : cur; };
        float v[6] {};
        bool ok = true;
        const auto read = [&] (int n)
        {
            for (int i = 0; i < n && ok; ++i)
                ok = number (v[i]);
            return ok;
        };

        switch (cmd)
        {
            case 'M':
                if (! read (2)) return path;
                cur = { v[0], v[1] };
                path.startNewSubPath (cur);
                cmd = 'M';
                break;
            case 'L':
                if (! read (2)) return path;
                cur = { v[0], v[1] };
                path.lineTo (cur);
                break;
            case 'C':
                if (! read (6)) return path;
                path.cubicTo ({ v[0], v[1] }, { v[2], v[3] }, { v[4], v[5] });
                lastC2 = { v[2], v[3] };
                cur = { v[4], v[5] };
                break;
            case 'S':
            {
                if (! read (4)) return path;
                const auto c1 = reflect (lastC2, prev == 'C' || prev == 'S');
                path.cubicTo (c1, { v[0], v[1] }, { v[2], v[3] });
                lastC2 = { v[0], v[1] };
                cur = { v[2], v[3] };
                break;
            }
            case 'Q':
                if (! read (4)) return path;
                path.quadraticTo ({ v[0], v[1] }, { v[2], v[3] });
                lastQ = { v[0], v[1] };
                cur = { v[2], v[3] };
                break;
            case 'T':
            {
                if (! read (2)) return path;
                const auto c = reflect (lastQ, prev == 'Q' || prev == 'T');
                path.quadraticTo (c, { v[0], v[1] });
                lastQ = c;
                cur = { v[0], v[1] };
                break;
            }
            default:
                return path;
        }
        prev = cmd;
    }
    return path;
}

const juce::Path& laneGlyph (int lane)
{
    static const std::array<juce::Path, 5> glyphs = []
    {
        std::array<juce::Path, 5> g;
        for (int i = 0; i < 5; ++i)
            g[static_cast<std::size_t> (i)] = parseSvgPath (kData[static_cast<std::size_t> (i)]);
        return g;
    }();
    static const juce::Path none;
    return lane >= 0 && lane < 5 ? glyphs[static_cast<std::size_t> (lane)] : none;
}

juce::Colour laneColour (int lane)
{
    if (lane < 0 || lane >= 5)
        return juce::Colours::white;
    const auto hex = tt::kHue[static_cast<std::size_t> (lane)];
    return juce::Colour::fromString ("ff" + juce::String (hex.data() + 1, hex.size() - 1));
}

} // namespace tt::plugin::ui
