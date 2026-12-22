#pragma once
#include <chrono>
namespace obl::hd_timing {
struct Times { double scene=0, water=0, tone=0, zoom=0; };
inline thread_local Times current;
struct Timer {
    using Clock = std::chrono::steady_clock;
    double* counter;
    Clock::time_point start;
    Timer(double& target, bool enabled) : counter(enabled ? &target : nullptr), start(enabled ? Clock::now() : Clock::time_point{}) {}
    ~Timer() {
        if (counter) *counter += std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
};
}
