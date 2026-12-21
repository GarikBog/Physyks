#ifndef CONFIG
#define CONFIG

#include <filesystem>
#include <memory>

namespace sf { class Texture; }

struct FractureMaterial
{
    float hardness = 0.05f;                    // Твёрдость материала
    float strength = 0.05f;                    // Прочность материала
    float retention = 1.f;                   // Доля энергии, сохраняемая за 64 пикселя пути трещины
    float alpha = 48.f;                        // Угловой разброс трещин (градусы)
    float normalResistance = 0;                // Сопротивление росту трещины вдоль нормали
    float fractureAngle = 65;                  // Угол отклонения боковых трещин от нормали (градусы)
    float centralEnergyShare = .30f;           // Доля энергии центральной трещины
    float toughness = 0;                       // Удельная энергия разрушения (Дж/м²), при 0 расчёт по прочности
    float thickness = .1f;                     // Толщина материала (м)
    float branchLoss = 3.f;                    // Потеря энергии при ветвлении трещины
    std::shared_ptr<const sf::Texture> texture; // Текстура материала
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
