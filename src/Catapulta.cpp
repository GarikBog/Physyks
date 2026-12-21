#include "Catapulta.h"

#include "PhysObjectsFactory.h"
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>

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

namespace
{
	Physics::Vec worldPoint(sf::Vector2f p)
	{
		return {p.x / Physics::scale, (double(Game::window_height) - p.y) / Physics::scale};
	}

	std::unique_ptr<PhysObject> makeProjectile(const Material& material)
	{
		auto shot = std::make_unique<PhysObject>(PhysObjectsFactory::GetBall(
			float(Game::projectileRadius * Physics::scale), material));
		shot->body = Physics::Body::sphere({}, Game::projectileRadius, Game::projectileDensity);
		return shot;
	}

	// PhysObject registers a collider with Game. The arm already draws its surface.
	PhysObject bucketPart(float width, float height)
	{
		const auto clear = sf::Color::Transparent;
		const sf::Vertex a({0,0}, clear), b({width,0}, clear);
		const sf::Vertex c({width,height}, clear), d({0,height}, clear);
		PhysObject part({{a,b,c}, {a,c,d}});
		auto box = Physics::Body::box({}, {width / Physics::scale, height / Physics::scale}, 1);
		box.fixed = true;
		box.restitution = 0;
		part.body = box;
		return part;
	}

	constexpr double radiansPerDegree = std::numbers::pi / 180.0;

	double dot(Physics::Vec a, Physics::Vec b)
	{
		return a.x * b.x + a.y * b.y;
	}

	// Uniform sheet, including the bucket. For triangle vertices a,b,c relative
	// to the pivot, mean squared radius is (sum |v|^2 + |a+b+c|^2) / 12.
	double armInertia(const PhysObject& arm, double mass)
	{
		double area = 0;
		double polarMoment = 0;
		for (std::size_t i = 0; i < arm.size(); ++i)
		{
			const auto& triangle = arm.triangle(i);
			Physics::Vec sum{};
			double sumSquares = 0;
			for (const auto& vertex : triangle.vertices())
			{
				const auto r = Physics::Vec(vertex.position - arm.pivot()) / Physics::scale;
				sum += r;
				sumSquares += dot(r, r);
			}
			const double weight = triangle.area();
			polarMoment += weight * (sumSquares + dot(sum, sum)) / 12.0;
			area += weight;
		}
		return mass * polarMoment / area;
	}
}

double Catapulta::AngularAcceleration() const
{
	// Screen axes in metres: positive torque turns the arm clockwise.
	const auto pivot = attackPart.pivot();
	const auto r = Physics::Vec(spring.GetA() - pivot) / Physics::scale;
	const auto towardB = Physics::Vec(spring.GetB() - spring.GetA());
	const double length = spring.CalcCurrentLength();
	const double centerX = (attackPart.centroid().x - pivot.x) / Physics::scale;
	double torque = centerX * armMassKg * Game::physics.gravity;
	if (length > 0)
	{
		// Treat Spring's signed force as kN (2.5 kN/px = 100 kN/m at 40 px/m).
		// A stretched spring reports a negative value and pulls A toward B.
		const auto force = towardB * (-1000.0 * spring.CalcCurrentForce() / length);
		torque += r.x * force.y - r.y * force.x;
	}
	// During the swing approximate the supported load as a point mass.
	const auto& ball = *loaded->body;
	const auto lever = ball.position - worldPoint(pivot);
	torque += lever.x * ball.mass * Game::physics.gravity;
	return torque / (momentOfInertia + ball.mass * dot(lever,lever));
}

// The world stores a single force callback. Chain it and remove only our own
// registration when a launcher leaves the scene.
struct Catapulta::Stepper
{
	std::function<void(double)> previous;
	std::vector<Catapulta*> launchers;

	void operator()(double dt) const
	{
		if (previous) previous(dt);
		for (auto* launcher : launchers) launcher->Step(dt);
	}
};

Catapulta::~Catapulta()
{
	auto& callback = Game::physics.forces;
	if (auto* stepper = callback.target<Stepper>())
	{
		std::erase(stepper->launchers, this);
		if (stepper->launchers.empty())
		{
			auto previous = std::move(stepper->previous);
			callback = std::move(previous);
		}
	}
}

sf::Vector2f Catapulta::GetBucketCenter() const
{
	// Opposite corners inside the opening, in GetCatapultaAttackPart's mesh.
	const auto lip = attackPart.triangle(0).vertices()[1].position;
	const auto floor = attackPart.triangle(4).vertices()[1].position;
	return (lip + floor) * 0.5f;
}

void Catapulta::PlaceProjectile()
{
	loaded->body->position = worldPoint(GetBucketCenter());
	if (state == State::Charging && attackPart.rotation() > minAngle)
	{
		latchOffset = {};
		loaded->body->fixed = true;
	}
	loaded->Tick(0);
}

void Catapulta::SpawnProjectile()
{
	CheckRelease();
	loaded = makeProjectile(projectileMaterial);
	if (state == State::Releasing) state = State::Idle;
	PlaceProjectile();
	reloadTime = 0;
}

void Catapulta::SpawnProjectile(const Material& material)
{
	projectileMaterial = material;
	SpawnProjectile();
}

void Catapulta::UpdateBucket(double omega)
{
	// Each pair spans the diagonal of one solid strip (left, floor, right).
	const auto vertex = [&](std::size_t face, std::size_t corner) {
		return attackPart.triangle(face).vertices()[corner].position;
	};
	const sf::Vector2f centers[] = {
		(vertex(0,0) + vertex(0,2)) * .5f,
		(vertex(2,0) + vertex(6,2)) * .5f,
		(vertex(10,0) + vertex(8,2)) * .5f
	};
	const auto pivot = worldPoint(attackPart.pivot());
	for (std::size_t i = 0; i < bucket.size(); ++i)
	{
		auto& box = *bucket[i].body;
		box.position = worldPoint(centers[i]);
		box.angle = -attackPart.rotation() * radiansPerDegree;
		box.omega = -omega;
		const auto r = box.position - pivot;
		box.velocity = Physics::Vec{-r.y, r.x} * box.omega;
	}
}

void Catapulta::AdvanceReturn(double step)
{
	const double angle = attackPart.rotation();
	const double remaining = (maxAngle - angle) * radiansPerDegree;
	const double acceleration = AngularAcceleration();
	const double delta = (angularSpeed + 0.5 * acceleration * step) * step;
	if (delta >= remaining)
	{
		attackPart.setRotation(maxAngle);
		state = State::Releasing;
		angularSpeed = 0;
	}
	else
	{
		// A heavy payload can stall the arm. Keep it within its stops.
		if (delta <= 0)
		{
			angularSpeed = 0;
			state = State::Idle;
			return;
		}
		attackPart.setRotation(angle + delta / radiansPerDegree);
		UpdateSpring();
		angularSpeed += 0.5 * (acceleration + AngularAcceleration()) * step;
	}
}

void Catapulta::CheckRelease()
{
	if (!loaded || (state != State::Releasing && state != State::Idle)) return;
	const auto& ball = *loaded->body;
	const auto& bottom = *bucket[1].body;
	const Physics::Vec up{-std::sin(bottom.angle), std::cos(bottom.angle)};
	const auto offset = ball.position - bottom.position;
	const double rim = bottom.half.y + 2 * bucket[0].body->half.y;
	const double lateral = std::abs(dot(offset, {up.y, -up.x}));
	if (dot(offset, up) >= rim + ball.radius || lateral >= bottom.half.x + ball.radius)
	{
		// Transfer ownership only. The solver already gave this sphere its
		// velocity. Its body, address and ID remain valid through reload.
		fired.push_back(std::move(loaded));
		reloadTime = 1.0;
		state = State::Idle;
	}
	else if (state == State::Releasing && dot(ball.velocity, up) <= 0)
		state = State::Idle; // Too weak to clear the rim.
}

void Catapulta::Step(double dt)
{
	CheckRelease();
	if (!loaded) reloadTime -= dt;
	if (state == State::Idle || state == State::Releasing) return;
	if (state == State::Charging)
	{
		const double speed = Game::config.CatapultaChargeSpeed;
		const double angle = std::max(minAngle, attackPart.rotation() - speed * dt);
		attackPart.setRotation(angle);
		UpdateBucket(angle > minAngle ? -speed * radiansPerDegree : 0);
		if (loaded->body->fixed)
		{
			const auto a = -angle * radiansPerDegree;
			const Physics::Vec x{std::cos(a), std::sin(a)};
			const Physics::Vec y{-x.y, x.x};
			loaded->body->position = worldPoint(GetBucketCenter()) + x*latchOffset.x + y*latchOffset.y;
			if (angle <= minAngle) loaded->body->fixed = false;
		}
	}
	else
	{
		UpdateSpring();
		AdvanceReturn(dt);
		UpdateBucket(angularSpeed);
	}
}

void Catapulta::Tick(float dt)
{
	// Direct ticks (e.g. the standalone control preview) have no world step.
	const double now = Game::physics.time + Game::physics.accumulator;
	if (now == lastWorldTime)
	{
		double remaining = dt;
		while (remaining > 0)
		{
			const double step = std::min(remaining, 1.0 / 240);
			Step(step);
			remaining -= step;
		}
	}
	lastWorldTime = now;
	// Never register a new body while the physics solver is traversing its list.
	CheckRelease();
	if (!loaded && reloadTime <= 1e-9) SpawnProjectile();
	UpdateSpring();
}

sf::Vector2f Catapulta::GetBallDirection() const
{
	const auto r = GetReleasePoint() - attackPart.pivot();
	return {-r.y, r.x};
}

sf::Vector2f Catapulta::GetReleasePoint() const
{
	return loaded ? Physics::screen(loaded->body->position) : GetBucketCenter();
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
    : base(PhysObjectsFactory::GetRect(300.f, baseHeight, texturedMaterial("base.png"))),
      bucket{bucketPart(wallThickness, bucketDepth), bucketPart(bucketWidth, wallThickness),
             bucketPart(wallThickness, bucketDepth)},
      loaded(makeProjectile(projectileMaterial)),
      attackPart(PhysObjectsFactory::GetCatapultaAttackPart(texturedMaterial("bucket.png"), radius/2)),
	pointB(base.pivot() + sf::Vector2f{80.f, -baseHeight / 2.f})
{
	chargeButton = std::make_unique<ChargeButton>(this);
	chargeButton->SetPos(base.pivot() + sf::Vector2f{buttonOffsetX, -baseHeight});
	if (chargeButtonTexture.loadFromFile((std::filesystem::path(GAME_CONFIG_PATH).parent_path() / "assets/stone.jpg").string())) {
		chargeButton->SetTexture(chargeButtonTexture);
		chargeButton->SetScale({0.025f, 0.025f});
	}

	attackPart.move({ -radius/4.f,0 });
	attackPart.setPivot({ 0, 0 });
	momentOfInertia = armInertia(attackPart, armMassKg);
	attackPart.setRotation(maxAngle);
	UpdateSpring();
	UpdateBucket(0);
	for (auto& part : bucket) part.Tick(0);
	PlaceProjectile();
	lastWorldTime = Game::physics.time + Game::physics.accumulator;
	auto& callback = Game::physics.forces;
	if (auto* stepper = callback.target<Stepper>())
		stepper->launchers.push_back(this);
	else
		callback = Stepper{callback, {this}};
}

void Catapulta::AnchorBottomLeft(sf::Vector2f corner)
{
	// The charge button is the leftmost control. The pivot is at the center of the base.
	constexpr float leftMargin = 15.f;
	SetPosition({corner.x + leftMargin - buttonOffsetX, corner.y - baseHeight / 2.f});
}

void Catapulta::SetPosition(sf::Vector2f position)
{
	const auto delta = position - base.pivot();
	base.setPosition(position);
	attackPart.move(delta);
	chargeButton->Move(delta);
	pointB.Move(delta);
	UpdateSpring();
	UpdateBucket(angularSpeed);
	for (auto& part : bucket) part.Tick(0);
	if (loaded)
	{
		loaded->body->position += Physics::Vec{delta.x, -delta.y} / Physics::scale;
		loaded->Tick(0);
	}
}

float Catapulta::GetChargeFraction() const
{
	static_assert(maxAngle > minAngle);
	const auto fraction = (maxAngle - attackPart.rotation()) / (maxAngle - minAngle);
	return static_cast<float>(std::clamp(fraction, 0.0, 1.0));
}

void Catapulta::StartCharging()
{
	if (state != State::Idle || !loaded) return;
	state = State::Charging;
	// A latch holds the round as the operator lowers the arm.
	auto& ball = *loaded->body;
	const auto offset = ball.position - worldPoint(GetBucketCenter());
	const auto a = -attackPart.rotation() * radiansPerDegree;
	const Physics::Vec x{std::cos(a), std::sin(a)};
	latchOffset = {dot(offset, x), dot(offset, {-x.y, x.x})};
	ball.fixed = true;
	ball.velocity = {};
	ball.omega = 0;
}

void Catapulta::StartReturn()
{
	if (state != State::Charging) return;
	loaded->body->fixed = false;
	UpdateBucket(0);
	state = attackPart.rotation() < maxAngle ? State::Returning : State::Idle;
}
