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
    float normalResistance=0, fractureAngle=65, centralEnergyShare=.30f;
    float toughness=0, thickness=.1f; // J/m^2 and m, zero selects legacy cost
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
        bool allowCrackCrossing=true;
        float crossingEnergyCost=3, minCrossingAngle=12;
        float crossingMinTransmission=.2f, crossingMaxTransmission=.85f;
        float crossingDeflection=5, crossingBranchChance=.15f;
        unsigned maxCrossingsPerBranch=16;
        double minTriangleAltitude=0;
        double minFragmentArea = 16;
        double minColliderExtent = 1;
        float CatapultaChargeSpeed = 1.f;
    };

    extern Config config;

    // Failure leaves the previous config intact.
    bool LoadConfig(const std::filesystem::path& path);
    bool ReloadConfig();
}

#endif // !CONFIG
