#include "Catapulta.h"

#include "PhysObjectsFactory.h"
#include "Game.h"
#include <algorithm>
#include <filesystem>

BPoint::BPoint(sf::Vector2f position) : centerX(position.x)
{
	const float radius = sprite.getRadius();
	sprite.setOrigin(radius, radius);
	sprite.setPosition(position);
	sprite.setFillColor(sf::Color(255, 164, 40));
	sprite.setOutlineColor(sf::Color::Black);
	sprite.setOutlineThickness(2.f);
}

void BPoint::Move(sf::Vector2f delta)
{
	centerX += delta.x;
	sprite.move(delta);
}

bool BPoint::IsInClickBorder(sf::Vector2f mouse_pos) const
{
	const auto d = mouse_pos - GetPosition();
	return d.x * d.x + d.y * d.y <= sprite.getRadius() * sprite.getRadius();
}

void BPoint::OnClick()
{
	grabOffset = mousePosition.x - GetPosition().x;
	CaptureMouse();
}

void BPoint::OnPress()
{
	const float x = std::clamp(mousePosition.x - grabOffset, centerX - deltaX, centerX + deltaX);
	sprite.setPosition(x, GetPosition().y);
}

void BPoint::Draw(sf::RenderWindow& window)
{
	window.draw(sprite);
}

void ChargeButton::SetPos(sf::Vector2f position)
{
	sprite.setPosition(position);
}

void ChargeButton::SetScale(sf::Vector2f scale)
{
	sprite.setScale(scale);
}

void ChargeButton::SetTexture(const sf::Texture& texture)
{
	const auto size = texture.getSize();
	if (!size.x || !size.y) return;

	// Keep the displayed dimensions when replacing an existing texture.
	const auto old = sprite.getLocalBounds();
	if (old.width > 0 && old.height > 0)
		sprite.scale(old.width / size.x, old.height / size.y);

	sprite.setTexture(texture, true);
}

ChargeButton::ChargeButton(Catapulta* catapulta): catapulta(catapulta)	{}

bool ChargeButton::IsInClickBorder(sf::Vector2f mouse_pos) const
{
	return sprite.getGlobalBounds().contains(mouse_pos);
}

void ChargeButton::Draw(sf::RenderWindow& window)
{
	window.draw(sprite);
	if (!catapulta) return;

	const auto bounds = sprite.getGlobalBounds();
	const float width = bounds.width;
	const float height = 2.f * bounds.height;
	if (width <= 0.f || height <= 0.f) return;
	const float left = bounds.left;
	const float top = bounds.top - 8.f - height;
	const float inset = std::min({4.f, width * 0.1f, height * 0.1f});
	const float innerWidth = width - 2.f * inset;
	const float innerHeight = height - 2.f * inset;

	const auto rect = [&](float x, float y, float w, float h, sf::Color color)
	{
		const sf::Vertex vertices[] = {
			{{x, y}, color}, {{x + w, y}, color},
			{{x + w, y + h}, color}, {{x, y + h}, color}
		};
		window.draw(vertices, 4, sf::Quads);
	};

	rect(left, top, width, height, {94, 62, 33});
	rect(left + inset / 2, top + inset / 2, width - inset, height - inset, {224, 172, 92});
	const float x = left + inset;
	const float y = top + inset;
	rect(x, y, innerWidth, innerHeight, {35, 40, 48});

	const float fill = innerHeight * catapulta->GetChargeFraction();
	if (fill > 0.f)
	{
		const float edge = y + innerHeight - fill;
		rect(x, edge, innerWidth, fill, {235, 119, 26});
		rect(x, edge, innerWidth, std::min(3.f, fill), {255, 224, 116});
	}
	for (int i = 1; i < 10; ++i)
	{
		const float tickY = y + innerHeight * i / 10.f;
		const float tickWidth = innerWidth * (i == 5 ? 0.24f : 0.12f);
		rect(x, tickY, tickWidth, 1.f, {255, 235, 191});
		rect(x + innerWidth - tickWidth, tickY, tickWidth, 1.f, {255, 235, 191});
	}
}

void ChargeButton::OnClick()
{
	if (catapulta) 
		catapulta->StartCharging();
}

void ChargeButton::OnRelease()
{
	if (catapulta)
		catapulta->StartReturn();
}

void ChargeButton::OnUnhover()
{
	OnRelease();
}

void Catapulta::Tick(float TimeDelta)
{
	switch (state)
	{
	case State::Idle:
		break;
	case State::Charging: 
	{
		double newAngle = std::clamp(attackPart.rotation() - Game::config.CatapultaChargeSpeed * TimeDelta, (double)minAngle, (double)maxAngle);
		attackPart.setRotation(newAngle);
		break;
	}
	case State::Returning:
	{
		// Integrate the spring in small steps even on slow frames.
        while (TimeDelta > 0 && attackPart.rotation() < maxAngle)
        {
            const float h = std::min(TimeDelta, 1.f/240);
            attackPartReturningSpeed += spring.CalcCurrentForce() * h;
            attackPart.setRotation(std::clamp(attackPart.rotation() - attackPartReturningSpeed*h,
                                              double(minAngle),double(maxAngle)));
            UpdateSpring();
            TimeDelta -= h;
        }
        if (attackPart.rotation() == maxAngle) {
			float omega = attackPartReturningSpeed * (3.14159265f / 180.0f);
			sf::Vector2f velocity = GetBallDirection() * omega;
			const auto pos = GetReleasePoint();
            constexpr float scale = float(Physics::scale);
            Game::SpawnProjectile({pos.x/scale,(Game::window_height-pos.y)/scale},
                                  {velocity.x/scale,-velocity.y/scale});
			state = State::Idle;
			chargeProcess = 0.f;
			attackPartReturningSpeed = 0.f;
		}
		break;
	}
	default:
		break;
	}
	UpdateSpring();
}

sf::Vector2f Catapulta::GetBallDirection() const
{
	auto pointO = attackPart.pivot();
	sf::Vector2f releasePoint = GetReleasePoint();
	
	return sf::Vector2f(-(pointO.y - releasePoint.y), (pointO.x - releasePoint.x));
}

sf::Vector2f Catapulta::GetReleasePoint() const
{
	auto pointO = attackPart.pivot();
	return 	sf::Vector2f(
		pointO.x - radius/3.75,
		pointO.y - radius/3.75
	);
}

void Catapulta::UpdateSpring()
{
	// The last mesh face contains the diagonal of the rectangular handle.
	const auto& handle = attackPart.triangle(attackPart.size() - 1).vertices();
	pointA = (handle[0].position + handle[1].position) * 0.5f;
	const auto b = pointB.GetPosition();
	if (spring.GetA() != pointA) spring.SetA(pointA);
	if (spring.GetB() != b) spring.SetB(b);
}

namespace
{
    Material texturedMaterial(const char* filename)
    {
        const auto path = std::filesystem::path(GAME_CONFIG_PATH).parent_path() / "assets" / filename;
        auto texture = std::make_shared<sf::Texture>();
        Material material;
        if (texture->loadFromFile(path.string()))
        {
            texture->setSmooth(true);
            texture->generateMipmap();
            material.texture = texture;
        }
        return material;
    }
}

Catapulta::Catapulta()
    : base(PhysObjectsFactory::GetRect(300.f, 75.f, texturedMaterial("base.png"))),
      attackPart(PhysObjectsFactory::GetCatapultaAttackPart(texturedMaterial("bucket.png"), radius/2)),
	pointB(base.pivot() + sf::Vector2f{80.f, -37.5f})
{
	chargeButton = std::make_unique<ChargeButton>(this);
	chargeButton->SetPos(base.pivot() + sf::Vector2f{-350.f, -75.f});
	if (chargeButtonTexture.loadFromFile((std::filesystem::path(GAME_CONFIG_PATH).parent_path() / "assets/stone.jpg").string())) {
		chargeButton->SetTexture(chargeButtonTexture);
		chargeButton->SetScale({0.025f, 0.025f});
	}

	attackPart.move({ -radius/4.f,0 });
	attackPart.setPivot({ 0, 0 });
	attackPart.rotate(45);
	UpdateSpring();
}

void Catapulta::SetPosition(sf::Vector2f position)
{
	const auto delta = position - base.pivot();
	base.setPosition(position);
	attackPart.move(delta);
	chargeButton->Move(delta);
	pointB.Move(delta);
	UpdateSpring();
}

float Catapulta::GetChargeFraction() const
{
	if (maxAngle <= minAngle) return 0.f;
	const auto fraction = (maxAngle - attackPart.rotation()) / (maxAngle - minAngle);
	return static_cast<float>(std::clamp(fraction, 0.0, 1.0));
}

void Catapulta::StartCharging()
{
	if (state == State::Idle) state = State::Charging;
}

void Catapulta::StartReturn()
{
	if (state == State::Charging) state = State::Returning;
}
