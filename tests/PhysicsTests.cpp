#include "Physics.h"
#include "Game.h"

#include <cmath>
#include <sstream>

using namespace Physics;

int main()
{
    World world;
    world.airDensity = 0;
    Body ball = Body::sphere({0,10},.1,1000);
    ball.velocity = {3,0};
    world.advance({&ball},1);
    if (std::abs(ball.position.y-(10-9.81/2)) > .021 || std::abs(ball.position.x-3) > 1e-6) return 1;

    world.gravity = 0;
    for (double e : {1.,.5})
    {
        Body a = Body::sphere({0,2},.1,1000), b = Body::sphere({1,2},.1,1000);
        a.velocity.x = 2;
        a.restitution = b.restitution = e;
        double energy = a.kinetic();
        world.advance({&a,&b},.5);
        if (std::abs(a.velocity.x+b.velocity.x-2) > 1e-6) return 2;
        double finalEnergy = a.kinetic()+b.kinetic();
        if (e == 1 ? std::abs(finalEnergy-energy) > 1e-6 : finalEnergy >= energy) return 3;
    }

    Body wall = Body::box({2,2},{.05,2},100);
    wall.fixed = true;
    wall.angle = .1;
    ball.position = {0,2};
    ball.velocity = {1000,0};
    world.advance({&ball,&wall},world.step);
    if (ball.velocity.x >= 0 || ball.position.x >= 2) return 4;

    wall.fixed = false;
    wall.angle = 0;
    ball.position = {1,2.5};
    ball.velocity = {10,0};
    world.advance({&ball,&wall},.15);
    if (std::abs(wall.omega) < .001) return 5;

    world.gravity = 9.81;
    Body a = Body::box({0,.5},{1,1},1), b = Body::box({0,1.5},{1,1},1);
    world.advance({&a,&b},5);
    if (std::abs(b.position.y-1.5) > .01 || std::abs(b.velocity.y) > .01) return 6;
    a.velocity.x = 2;
    world.advance({&a},2);
    if (std::abs(a.velocity.x) > .05) return 7;

    std::ostringstream csv;
    world.exportState(csv,{&a});
    if (csv.str().find("kinetic") == std::string::npos) return 8;
    Game::SpawnProjectile({1,3},{4,5});
    Game::Tick(.1f);
    if (Game::drawable_objects.empty()) return 9;
    Game::SpawnProjectile({2,5},{1,0});
    Game::End();
    return Game::drawable_objects.empty() ? 0 : 10;
}