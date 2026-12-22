#pragma once

#include <algorithm>
#include <cstdint>

namespace obl::zoom_levels {

// Preserve the original level IDs for scripts, mods and existing hotkeys.
constexpr bool Transitional(int level) { return level > 100 && level < 200 && level % 5 == 0; }
constexpr bool Intermediate(int level) { return (level >= 10 && level <= 12) || Transitional(level); }
constexpr int Percent(int level)
{
    return level == 0 ? 200 : level == 2 ? 50 : Transitional(level) ? level : Intermediate(level) ? 125 + (level - 10) * 25 : 100;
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
constexpr int FromPercent(int percent)
{
    percent = ((percent + 2) / 5) * 5;
    if (percent <= 50) return 2;
    if (percent <= 100) return 1;
    if (percent >= 200) return 0;
    if (percent == 125 || percent == 150 || percent == 175) return 10 + (percent - 125) / 25;
    return percent;
}

// Smoothstep during the interval, then settle on the exact requested level.
constexpr int TransitionLevel(int from, int to, float progress)
{
    if (progress >= 1.0f || Percent(from) < 100 || Percent(to) < 100) return to;
    if (!(progress > 0.0f)) return from;
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    const int p = static_cast<int>(Percent(from) + (Percent(to) - Percent(from)) * eased + 0.5f);
    return FromPercent(((p + 2) / 5) * 5);
}
constexpr int Step(int level, int steps, bool extended)
{
    if (!extended && !Intermediate(level)) return std::clamp(level - steps, 0, 2);
    constexpr int order[] = {2, 1, 10, 11, 12, 0};
    for (int i = 0; i < 6; ++i)
        if (order[i] == level) return order[std::clamp(i + steps, 0, 5)];
    if (Transitional(level)) {
        const int percent = Percent(level);
        if (steps > 0) {
            for (int i = 0; i < 6; ++i)
                if (Percent(order[i]) > percent) return order[std::min(i + steps - 1, 5)];
        } else if (steps < 0) {
            for (int i = 5; i >= 0; --i)
                if (Percent(order[i]) < percent) return order[std::max(i + steps + 1, 0)];
        }
    }
    return level;
}

} // namespace obl::zoom_levels
