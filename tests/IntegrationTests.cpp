#include "Game.h"
#include "SceneView.h"
#include "Catapulta.h"
#include "PhysObjectsFactory.h"
#include <algorithm>
#include <iostream>

int main(int argc,char** argv)
{
    if (!Game::ReloadConfig()) return 1;
    if (argc==2 && std::string(argv[1])=="--render")
    {
        Game::Initialize();
        Game::window->setVisible(false);
        SceneView view;
        Catapulta group;
        group.AnchorBottomLeft({0,float(Game::window_height)});
        Game::AddBuildings();
        group.StartCharging();
        for (int i=0;i<60;++i) Game::Tick(1.f/60);
        group.StartReturn();
        const auto renderStart=SimulationStats::Clock::now();
        for (int i=0;i<125;++i)
        {
            Game::Tick(1.f/60);
            Game::window->clear({61,83,105});
            view.draw(*Game::window,1.f/60,1.f/60);
            Game::window->display();
        }
        Game::physics.stats.fps=125000./SimulationStats::ms(renderStart);
        for (auto code:{sf::Keyboard::F1,sf::Keyboard::F4,sf::Keyboard::F6,sf::Keyboard::F7,sf::Keyboard::F8})
            view.key(code);
        Game::window->clear({61,83,105});
        view.draw(*Game::window,1.f/60,1.f/60);
        sf::Texture frame;
        if (!frame.create(Game::window_width,Game::window_height)) return 14;
        frame.update(*Game::window);
        if (!frame.copyToImage().saveToFile("scene.png")) return 15;
        Game::End();
        return 0;
    }
    {
        Material material;
        material.alpha = 0;
        auto external = PhysObjectsFactory::GetRect(100,100,material);
        auto& spawned = Game::SpawnPhysObject(PhysObjectsFactory::GetRect(100,100,material));
        auto& inert = Game::SpawnPhysObject(PhysObjectsFactory::GetRect(100,100,material));
        if (Game::GetPhysObjects().size()!=3 || Game::DestroyPhysObject(external)) return 7;
        external.destructible.emplace().Hit({-50,0},{1,0},300);
        spawned.destructible.emplace().Hit({-50,0},{1,0},300);
        Game::Tick(0);
        if (Game::GetPhysObjects().size()!=5 || Game::SpawnedObjects().size()!=4 ||
            inert.destructible || inert.size()!=2) return 8;
        if (!Game::DestroyPhysObject(spawned) || Game::GetPhysObjects().size()!=4) return 9;
        Game::ClearPhysObjects();
        if (Game::GetPhysObjects().size()!=1 || Game::GetPhysObjects().front()!=&external) return 10;
    }
    if (!Game::GetPhysObjects().empty()) return 11;
    // Check both aim ranges, with an idle interval to detect spontaneous collapse.
    for (int charge:{12,60})
    {
        Catapulta launcher;
        launcher.AnchorBottomLeft({0,float(Game::window_height)});
        Game::AddBuildings();
        const auto& blocks=Game::SpawnedObjects();
        double mass=0;
        std::vector<Physics::Vec> initial;
        for (auto& block:blocks)
        {
            mass+=block->body->mass;
            initial.push_back(block->body->position);
        }
        for (int i=0;i<180;++i) Game::Tick(1.f/60);
        if (blocks.size()!=initial.size()) return 18;
        for (std::size_t i=0;i<blocks.size();++i)
        {
            const auto d=blocks[i]->body->position-initial[i];
            if (std::hypot(d.x,d.y)>.01 || std::hypot(blocks[i]->body->velocity.x,blocks[i]->body->velocity.y)>.015 ||
                blocks[i]->size()!=2)
            {
                std::cerr<<"Unstable block "<<i<<" displacement "<<d.x<<", "<<d.y<<" m\n";
                return 19;
            }
        }
        launcher.StartCharging();
        for (int i=0;i<charge;++i) Game::Tick(1.f/60);
        launcher.StartReturn();
        for (int i=0;i<180;++i) Game::Tick(1.f/60);
        bool damaged=false;
        for (std::size_t i=0;i<blocks.size();++i)
        {
            mass-=blocks[i]->body->mass;
            if (i<initial.size() && (initial[i].x*Physics::scale<720)==(charge==12))
                damaged |= blocks[i]->size()>2;
        }
        if (!damaged || std::abs(mass)>1e-4)
        {
            std::cerr<<"Charge "<<charge<<" damage "<<damaged<<" mass residual "<<mass<<"\n";
            return 20;
        }
        Game::End();
    }
    // Fire at the corners, near the diagonal and along the wall.
    // Isolate normal impact energy from drag, gravity and launch timing.
    const auto saved=Game::config;
    auto& material=Game::config.material;
    material.hardness=0;
    material.alpha=90;
    material.strength=.95f;
    material.normalResistance=2.5f;
    material.fractureAngle=65;
    material.centralEnergyShare=.3f;
    material.toughness=0;
    for (double offset:{0.,.1,1.,5.,6.,8.,10.,12.,16.,25.,50.,100.,250.,500.,995.,999.})
    {
        Game::physics.gravity=Game::physics.airDensity=0;
        auto& wall=Game::AddWall();
        const auto& box=*wall.body;
        const Physics::Vec corner=box.position+Physics::Vec{-box.half.x,box.half.y};
        const auto n=offset==0 ? Physics::Vec{1,-1}/std::sqrt(2.) : Physics::Vec{1,0};
        const auto point=corner-Physics::Vec{0,offset/Physics::scale};
        Game::SpawnProjectile(sf::Vector2f(point-n*(Game::projectileRadius+.02)),
                              sf::Vector2f(n*10.));
        Game::Tick(1.f/60);
        if (Game::physics.impacts.empty() || wall.size()<=2) { std::cerr<<"miss "<<offset<<"\n"; return 17; }
        Game::End();
    }
    // At low speed the first cut can end almost exactly on the rectangle diagonal.
    for (bool buildings:{false,true})
    {
        Game::physics.gravity=Game::physics.airDensity=0;
        if (buildings) Game::AddBuildings(); else Game::AddWall();
        auto& wall=*Game::SpawnedObjects().front();
        const auto& box=*wall.body;
        const double offset=buildings ? 53.3 : 57.;
        const auto start=box.position+Physics::Vec{-box.half.x-Game::projectileRadius-.02,
                                                    box.half.y-offset/Physics::scale};
        Game::SpawnProjectile(sf::Vector2f(start),{2,0});
        Game::Tick(1.f/60);
        std::size_t triangles=0;
        for (const auto* mesh:Game::GetPhysObjects()) triangles+=mesh->size();
        if (wall.size()<=2 || Game::physics.stats.triangles!=triangles) return 21;
        Game::End();
    }
    Game::config=saved;
    for (int fps : {30,60,120,144})
    {
        Catapulta launcher;
        launcher.AnchorBottomLeft({0,float(Game::window_height)});
        auto& wall = Game::AddWall();
        if (!wall.destructible || wall.destructible->Hit({}, {}, 1)) return 2;
        launcher.StartCharging();
        for (int i=0; i<fps; ++i) Game::Tick(1.f/fps);
        auto* shot = launcher.LoadedProjectile();
        launcher.StartReturn();
        for (int i=0; i<3*fps; ++i) Game::Tick(1.f/fps);
        const auto& objects = Game::SpawnedObjects();
        const auto pieces = std::count_if(objects.begin(),objects.end(),
            [](const auto& obj){ return obj->destructible.has_value(); });
        std::cout << "Pieces " << pieces << ", faces " << wall.size()
                  << ", impact loss " << Game::physics.impactLoss << std::endl;
        const auto& meshes=Game::GetPhysObjects();
        if (pieces<2 || std::find(meshes.begin(),meshes.end(),shot)==meshes.end() ||
            !launcher.LoadedProjectile() || launcher.LoadedProjectile()==shot) return 3;
        double mass = 0;
        bool free = false;
        for (const auto& mesh : Game::SpawnedObjects())
        {
            if (!mesh->destructible) continue;
            if (!mesh->body || !mesh->body->id) return 4;
            mass += mesh->body->mass;
            free |= !mesh->body->fixed;
        }
        if (!free || std::abs(mass-800)>1e-5) return 5;
        auto* secondShot=launcher.LoadedProjectile();
        const double previousLoss=Game::physics.impactLoss;
        launcher.StartCharging();
        for (int i=0; i<fps; ++i) Game::Tick(1.f/fps);
        launcher.StartReturn();
        for (int i=0; i<3*fps; ++i) Game::Tick(1.f/fps);
        if (!(Game::physics.impactLoss>previousLoss)) return 16;
        if (objects.size()<std::size_t(pieces) || Game::physics.time<7.9 ||
            std::find(meshes.begin(),meshes.end(),secondShot)==meshes.end() ||
            !launcher.LoadedProjectile() || launcher.LoadedProjectile()==secondShot) return 13;
        Game::End();
        if (!Game::SpawnedObjects().empty() || Game::physics.time!=0 || Game::physics.impactLoss!=0) return 12;
    }
    Game::Tick(0);
    return Game::drawable_objects.empty() ? 0 : 6;
}
