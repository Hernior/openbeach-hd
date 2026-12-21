#pragma once

#include <algorithm>
#include <cstdint>

namespace obl::zoom_levels {

// Preserve the original level IDs for scripts, mods and existing hotkeys.
constexpr bool Intermediate(int level) { return level >= 10 && level <= 12; }
constexpr int Percent(int level)
{
    return level == 0 ? 200 : level == 2 ? 50 : Intermediate(level) ? 125 + (level - 10) * 25 : 100;
}
constexpr int Native(int level) { return Intermediate(level) ? 1 : level; }
constexpr int Offset(int pixels, int level)
{
    return static_cast<int>(static_cast<int64_t>(pixels) * 100 / Percent(level));
}
constexpr int Span(int pixels, int level)
{
    return Intermediate(level) ? static_cast<int>((static_cast<int64_t>(pixels) * 100 + Percent(level) - 1) / Percent(level))
                               : Offset(pixels, level);
}
constexpr int Step(int level, int steps, bool extended)
{
    if (!extended && !Intermediate(level)) return std::clamp(level - steps, 0, 2);
    constexpr int order[] = {2, 1, 10, 11, 12, 0};
    for (int i = 0; i < 6; ++i)
        if (order[i] == level) return order[std::clamp(i + steps, 0, 5)];
    return level;
}

} // namespace obl::zoom_levels
