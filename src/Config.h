#ifndef CONFIG
#define CONFIG

#include <filesystem>
#include <memory>

namespace sf { class Texture; }

struct FractureMaterial
{
    float hardness = 0.45f;
    float strength = 0.55f;
    float retention = 0.72f;
    float alpha = 48.f; // degrees
    float branchLoss = 3.f;
    std::shared_ptr<const sf::Texture> texture;
};

using Material = FractureMaterial;

namespace Game
{
    struct Config
    {
        FractureMaterial material;
        unsigned seed = 42;
        double minTriangleArea = 0.01;
        float CatapultaChargeSpeed = 1.f;
    };

    extern Config config;

    // Failure leaves the previous config intact.
    bool LoadConfig(const std::filesystem::path& path);
    bool ReloadConfig();
}

#endif // !CONFIG
