#pragma once
#include <chrono>
#include <cstddef>

struct SimulationStats
{
    using Clock = std::chrono::steady_clock;
    static double ms(Clock::time_point start)
    {
        return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    double physicsMs{}, fractureMs{}, renderMs{}, fps{}, dropped{};
    std::size_t bodies{}, triangles{}, edges{}, pairs{}, contacts{}, substeps{}, sleeping{};
};
