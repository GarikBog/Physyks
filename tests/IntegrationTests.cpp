#include "Game.h"
#include "Catapulta.h"
#include "DestructionSystem.h"
#include <iostream>

int main()
{
    if (!Game::ReloadConfig()) return 1;
    for (int fps : {30,60,120})
    {
        Catapulta launcher;
        launcher.SetPosition({365,520});
        DestructionSystem scene;
        auto& wall = Game::AddWall(scene);
        if (!wall.destructible || wall.destructible->Hit({}, {}, 1)) return 2;
        launcher.StartCharging();
        for (int i=0; i<fps; ++i) Game::Tick(1.f/fps);
        launcher.StartReturn();
        for (int i=0; i<3*fps; ++i) Game::Tick(1.f/fps);
        std::cout << "Pieces " << scene.pieces().size() << ", faces " << wall.size()
                  << ", impact loss " << Game::physics.impactLoss << std::endl;
        if (wall.size()==2 && scene.pieces().size()==1) return 3;
        double mass = 0;
        bool free = false;
        for (const auto& mesh : scene.pieces())
        {
            if (!mesh->body || !mesh->destructible || !mesh->body->id) return 4;
            mass += mesh->body->mass;
            free |= !mesh->body->fixed;
        }
        if (!free || std::abs(mass-800)>1e-5) return 5;
        launcher.StartCharging();
        for (int i=0; i<fps; ++i) Game::Tick(1.f/fps);
        launcher.StartReturn();
        for (int i=0; i<3*fps; ++i) Game::Tick(1.f/fps);
        Game::End();
    }
    Game::Tick(0);
    return Game::drawable_objects.empty() ? 0 : 6;
}
