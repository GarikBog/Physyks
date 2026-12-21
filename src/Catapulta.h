#ifndef CATAPULTA
#define CATAPULTA
#include "PhysObject.h"
#include "ClickableObject.h"
#include "Spring.h"
#include <array>
#include <memory>
#include <vector>

class Catapulta;


class ChargeButton : public IClickableObject, public IDrawableObject{
public:
	ChargeButton(Catapulta* catapulta);

	bool IsInClickBorder(sf::Vector2f mouse_pos) const override;

	void SetPos(sf::Vector2f position);
	void Move(sf::Vector2f delta) { sprite.move(delta); }
	void SetScale(sf::Vector2f scale);
	void SetTexture(const sf::Texture& texture);

	void Draw(sf::RenderWindow& window) override;

	void OnClick() override;
	void OnPress() override {}
	void OnHover() override {}
	void OnRelease() override;
	void OnUnhover() override;

private:
	sf::Sprite sprite;
	Catapulta* catapulta;

	enum class State {
		Idle,
		Charging
	};
};


class BPoint : public IClickableObject, public IDrawableObject
{
public:
	explicit BPoint(sf::Vector2f position);
	sf::Vector2f GetPosition() const { return sprite.getPosition(); }
	void Move(sf::Vector2f delta);

	bool IsInClickBorder(sf::Vector2f mouse_pos) const override;
	void Draw(sf::RenderWindow& window) override;
	void OnClick() override;
	void OnPress() override;
	void OnRelease() override {}
	void OnHover() override {}
	void OnUnhover() override {}

private:
	static constexpr float deltaX = 50.f;
	sf::CircleShape sprite{5.f};
	float centerX;
	float grabOffset = 0.f;
};


class Catapulta : public ITickableObject
{
public:
	Catapulta();
	~Catapulta() override;

	// World position of the base pivot.
	void SetPosition(sf::Vector2f position);
	void AnchorBottomLeft(sf::Vector2f corner);

	float GetChargeFraction() const;
	void StartCharging();
	void StartReturn();

	void Tick(float TimeDelta) override;

	// Center of the open cavity in screen pixels. Changing material replaces
	// only the current round and sets the material for subsequent reloads.
	sf::Vector2f GetBucketCenter() const;
	void SpawnProjectile();
	void SpawnProjectile(const Material& material);
	const PhysObject* LoadedProjectile() const { return loaded.get(); }

	// Tangent in screen pixels per radian of clockwise rotation.
	sf::Vector2f GetBallDirection() const;
	sf::Vector2f GetReleasePoint() const;
private:

	enum class State {
		Idle,
		Charging,
		Returning,
		Releasing
	};

	PhysObject base;
	std::array<PhysObject, 3> bucket;
	Material projectileMaterial = Game::config.material;
	std::unique_ptr<PhysObject> loaded;
	std::vector<std::unique_ptr<PhysObject>> fired;
	PhysObject attackPart;
	void UpdateSpring();
	sf::Vector2f pointA;
	Spring spring;
	BPoint pointB;
	State state = State::Idle;
	sf::Texture chargeButtonTexture;
	std::unique_ptr<ChargeButton> chargeButton;

	static constexpr float baseHeight = 75.f;
	static constexpr float buttonOffsetX = -350.f;
	static constexpr float radius = 500.f;
	// GetCatapultaAttackPart scales the 420-unit arm to radius / 2.
	static constexpr float bucketScale = radius / (2.f * 420.f);
	static constexpr float wallThickness = 30.f * bucketScale;
	static constexpr float bucketWidth = 140.f * bucketScale;
	static constexpr float bucketDepth = 60.f * bucketScale;
	static constexpr double minAngle = 0, maxAngle = 45; // degrees
	static constexpr double armMassKg = 2400.0; // Arm and bucket only, calibrated for the demo.
	double momentOfInertia = 0; // kg m^2 about the pivot
	double angularSpeed = 0; // rad/s, clockwise
	Physics::Vec latchOffset{};
	double reloadTime = 0;
	double lastWorldTime = 0;
	struct Stepper;
	void Step(double dt);
	void UpdateBucket(double omega);
	void PlaceProjectile();
	void CheckRelease();

	double AngularAcceleration() const;
	void AdvanceReturn(double step);
};

#endif // !CATAPULTA
