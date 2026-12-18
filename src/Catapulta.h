#ifndef CATAPULTA
#define CATAPULTA
#include "PhysObject.h"
#include "ClickableObject.h"
#include "Spring.h"
#include <memory>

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
	~Catapulta() override = default;

	// World position of the base pivot.
	void SetPosition(sf::Vector2f position);

	float GetChargeFraction() const;
	void StartCharging();
	void StartReturn();

	void Tick(float TimeDelta) override;


	// physics
	sf::Vector2f GetBallDirection() const;
	sf::Vector2f GetReleasePoint() const;
private:

	enum class State {
		Idle,
		Charging,
		Returning
	};

	float chargeProcess = 0;

	PhysObject base;
	PhysObject attackPart;
	void UpdateSpring();
	sf::Vector2f pointA;
	Spring spring;
	BPoint pointB;
	State state = State::Idle;
	sf::Texture chargeButtonTexture;
	std::unique_ptr<ChargeButton> chargeButton;



	//physics
	float minAngle = 0, maxAngle = 45, currentAngle = 45;


	float attackPartReturningSpeed = 10;

	inline static const float radius = 500.f;

};

#endif // !CATAPULTA
