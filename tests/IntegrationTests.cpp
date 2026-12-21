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
        group.SetPosition({365,520});
        Game::AddWall();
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
        if (!frame.create(800,600)) return 14;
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
    for (int fps : {30,60,120,144})
    {
        Catapulta launcher;
        launcher.SetPosition({365,520});
        auto& wall = Game::AddWall();
        if (!wall.destructible || wall.destructible->Hit({}, {}, 1)) return 2;
        launcher.StartCharging();
        for (int i=0; i<fps; ++i) Game::Tick(1.f/fps);
        launcher.StartReturn();
        for (int i=0; i<3*fps; ++i) Game::Tick(1.f/fps);
        const auto& objects = Game::SpawnedObjects();
        const auto pieces = std::count_if(objects.begin(),objects.end(),
            [](const auto& obj){ return obj->destructible.has_value(); });
        std::cout << "Pieces " << pieces << ", faces " << wall.size()
                  << ", impact loss " << Game::physics.impactLoss << std::endl;
        if (pieces<2 || objects.size()!=std::size_t(pieces)+1) return 3;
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
        const double previousLoss=Game::physics.impactLoss;
        launcher.StartCharging();
        for (int i=0; i<fps; ++i) Game::Tick(1.f/fps);
        launcher.StartReturn();
        for (int i=0; i<3*fps; ++i) Game::Tick(1.f/fps);
        if (!(Game::physics.impactLoss>previousLoss)) return 16;
        if (objects.size()<3 || Game::physics.time<7.9) return 13;
        Game::End();
        if (!Game::SpawnedObjects().empty() || Game::physics.time!=0 || Game::physics.impactLoss!=0) return 12;
    }
    Game::Tick(0);
    return Game::drawable_objects.empty() ? 0 : 6;
}
