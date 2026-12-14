#pragma once

#include <filesystem>

struct FractureMaterial
{
    float hardness = 0.45f;
    float strength = 0.55f;
    float retention = 0.72f;
    float alpha = 48.f; // degrees
    float branchLoss = 3.f;
};

namespace Game
{
    struct Config
    {
        FractureMaterial material;
        unsigned seed = 42;
        double minTriangleArea = 0.01;
    };

    extern Config config;

    // Failure leaves the previous config intact.
    bool LoadConfig(const std::filesystem::path& path);
    bool ReloadConfig();
}
