#pragma once

namespace obl::frame_meter {

struct Sample {
    double fps = 0.0;
    double frameMs = 0.0;
    double renderMs = 0.0;
};

// Count actual presentation intervals, averaging CPU render time over the same window.
// A long interruption restarts the sample rather than producing a misleading stale rate.
class Meter {
public:
    Sample Update(double seconds, double renderMs)
    {
        if (!started || seconds < last || seconds - last > 2.0) {
            started = true;
            start = last = seconds;
            count = 0;
            renderTotal = 0.0;
            sample = {};
            return sample;
        }
        last = seconds;
        ++count;
        renderTotal += renderMs;
        const double elapsed = seconds - start;
        if (elapsed >= 0.5) {
            sample = {count / elapsed, elapsed * 1000.0 / count, renderTotal / count};
            start = seconds;
            count = 0;
            renderTotal = 0.0;
        }
        return sample;
    }

private:
    bool started = false;
    double start = 0.0, last = 0.0, renderTotal = 0.0;
    int count = 0;
    Sample sample{};
};

// Written at the end of the game's CPU render, read by the platform presenter on the same thread.
inline double& CpuRenderMs()
{
    static double value = 0.0;
    return value;
}

} // namespace obl::frame_meter
