#pragma once

#include <filesystem>

namespace Game
{
    struct Config
    {
        double minTriangleArea = 0.01;
    };

    extern Config config;

    // Failure leaves the previous config intact.
    bool LoadConfig(const std::filesystem::path& path);
    bool ReloadConfig();
}
