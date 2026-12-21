#include "Physics.h"
#include "SpatialGrid.h"
#include "Game.h"
#include "DestructionSystem.h"
#include "PhysObjectsFactory.h"
#include <numbers>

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

    {
        World driven;
        driven.gravity=driven.airDensity=0;
        auto bucket=Body::box({0,1},{2,1},1);
        bucket.fixed=true;
        bucket.velocity.y=2;
        bucket.restitution=0;
        auto round=Body::sphere({0,1.74},.25,1000);
        driven.advance({&round,&bucket},driven.step);
        if (std::abs(round.velocity.y-2)>1e-6 ||
            std::abs(driven.impactLoss-2*round.mass)>1e-6) return 27;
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

    // A cut through the diagonal yields two uniform right triangles.
    {
        DestructionSystem cuts;
        auto& panel=Game::SpawnPhysObject(PhysObjectsFactory::GetRect(100,100,Material{}));
        panel.setPosition({100,100});
        panel.destructible.emplace();
        panel.body=Body::box({2.5,12.5},{2.5,2.5},18);
        cuts.cut({49,49},{151,151});
        if (Game::SpawnedObjects().size()!=2) return 11;
        for (const auto& part : Game::SpawnedObjects())
        {
            const auto& f=*part->body;
            if (f.contour.size()!=3 || std::abs(f.mass-9)>1e-5 ||
                std::abs(f.inertia-6.25)>1e-4) return 12;
        }
        Game::ClearPhysObjects();
    }

    // L-shaped obstacle, including its empty upper-right quadrant.
    World test;
    test.airDensity=test.gravity=0;
    auto corner=Body::box({3,3},{2,2},10);
    corner.fixed=true;
    corner.contour={{{-1,-1},{1,-1}},{{1,-1},{1,0}},{{1,0},{0,0}},
                    {{0,0},{0,1}},{{0,1},{-1,1}},{{-1,1},{-1,-1}}};
    auto shot=Body::sphere({4.5,3.5},.1,1000);
    shot.velocity={-100,0};
    test.advance({&shot,&corner},.01);
    if (shot.velocity.x>=0 || !test.impacts.empty()) return 13;
    test.advance({&shot,&corner},.01);
    if (shot.velocity.x<=0 || shot.position.x<3.1) return 14;
    auto block=Body::box({3.5,3.5},{.3,.3},1);
    test.advance({&block,&corner},test.step);
    if (!test.contacts.empty()) return 15;
    block.velocity.x=-2;
    test.advance({&block,&corner},.25);
    if (block.position.x<3.1) return 16;
    corner.angle=std::numbers::pi/2;
    shot.position={2.5,3.5};
    shot.velocity={0,0};
    test.advance({&shot,&corner},test.step);
    if (!test.contacts.empty()) return 17;

    // Two identical triangles fill a square without a collision at the seam.
    auto triangle=Body::box({0,3},{2,2},1);
    triangle.contour={{{-1,-1},{1,-1}},{{1,-1},{-1,1}},{{-1,1},{-1,-1}}};
    auto other=triangle;
    other.angle=std::numbers::pi;
    test.advance({&triangle,&other},test.step);
    if (!test.contacts.empty()) return 18;
    other.position-=Vec{.05,.05};
    test.advance({&triangle,&other},test.step);
    if (test.contacts.empty()) return 19;
    triangle.position={0,1};
    test.gravity=9.81;
    test.advance({&triangle},1);
    if (std::abs(triangle.position.y-1)>.002 || std::abs(triangle.omega)>.01) return 20;

    Body dust=Body::box({100,100},{.0001,.0001},.1);
    shot.position={0,10};
    shot.velocity={100,0};
    test.advance({&shot,&dust},test.step);
    if (test.stats.substeps!=1) return 21;

    SpatialGrid grid;
    auto big=Body::box({-1,-1},{4,4},1);
    auto small=Body::box({-1,-1},{2,2},1);
    if (grid.build({&big,&small,&dust},0,1).size()!=1) return 22;
    small.position.x=-10;
    small.velocity.x=100;
    if (grid.build({&big,&small},.1,1).size()!=1) return 23;
    Body rest=Body::box({0,.5},{1,1},1);
    test.advance({&rest},1);
    if (!rest.sleeping) return 24;
    rest.impulse({0,1},rest.position);
    if (rest.sleeping) return 25;
    test.advance({&rest},1);
    test.ground=-3;
    test.advance({&rest},.1);
    if (rest.sleeping || rest.velocity.y>=0) return 26;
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