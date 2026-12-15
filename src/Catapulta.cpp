#include "Catapulta.h"

#include "PhysObjectsFactory.h"

#include <algorithm>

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
		chargeProcess += Game::config.CatapultaChargeSpeed * TimeDelta;
		chargeProcess = std::clamp(chargeProcess, 0.f, 1.f);
		attackPart.setRotation(std::lerp(45, 0, chargeProcess));
		break;
	case State::Returning:
		chargeProcess -= attackPartReturningSpeed * TimeDelta;
		chargeProcess = std::clamp(chargeProcess, 0.f, 1.f);
		attackPart.setRotation(std::lerp(45, 0, chargeProcess));
		break;
	default:
		break;
	}
	UpdateSpring();
}

void Catapulta::UpdateSpring()
{
	pointA = attackPart.centroid();
	const auto b = pointB.GetPosition();
	if (spring.GetA() != pointA) spring.SetA(pointA);
	if (spring.GetB() != b) spring.SetB(b);
}

Catapulta::Catapulta() : base(PhysObjectsFactory::GetRect(300.f, 75.f, Material{})), attackPart(PhysObjectsFactory::GetRect(250., 50., Material{})),
	pointB(base.pivot() + sf::Vector2f{80.f, -37.5f})
{
	chargeButton = std::make_unique<ChargeButton>(this);
	chargeButton->SetPos(base.pivot() + sf::Vector2f{-350.f, -75.f});
	if (chargeButtonTexture.loadFromFile("../assets/stone.jpg")) {
		chargeButton->SetTexture(chargeButtonTexture);
		chargeButton->SetScale({0.025f, 0.025f});
	}

	attackPart.rotate(45);
	attackPart.move({ -75,-125 });
	attackPart.setPivot({ 0, 0 });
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

void Catapulta::StartCharging()
{
	state = State::Charging;
}

void Catapulta::StartReturn()
{
	state = State::Returning;
}
