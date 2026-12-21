#include "Game.h"
#include "SceneView.h"
#include "Catapulta.h"
#include <iostream>

int main(int argc,char** argv)
{
    if (!Game::ReloadConfig()) return 1;
    int seconds=48;
    bool buildings=false,full=false,legacy=false,render=false,debug=false;
    for (int arg=1;arg<argc;++arg)
    {
        if (std::string(argv[arg])=="--long") seconds=180;
        buildings |= std::string(argv[arg])=="--buildings";
        full |= std::string(argv[arg])=="--full";
        debug |= std::string(argv[arg])=="--debug";
        legacy |= std::string(argv[arg])=="--legacy";
        render |= std::string(argv[arg])=="--render";
    }
    std::optional<SceneView> view;
    if (render || debug)
    {
        Game::Initialize();
        Game::window->setVisible(false);
        Game::window->setFramerateLimit(0);
        view.emplace();
        if (debug) for (auto key:{sf::Keyboard::F1,sf::Keyboard::F4,sf::Keyboard::F6,
                                sf::Keyboard::F7,sf::Keyboard::F8}) view->key(key);
    }
    if (legacy)
    {
        Game::config.material.normalResistance=0;
        Game::config.material.fractureAngle=0;
        Game::config.minTriangleArea=.001;
        Game::config.minFragmentArea=0;
        Game::config.minColliderExtent=0;
    }
    Catapulta launcher;
    launcher.AnchorBottomLeft({0,float(Game::window_height)});
    if (buildings) Game::AddBuildings(); else Game::AddWall();
    std::cout << "second,bodies,triangles,edges,steps,pairs,contacts,physics_ms,fracture_ms,render_ms,total_ms,max_frame_ms\n";
    for (int sec=0; sec<seconds; ++sec)
    {
        if (sec%4==0) launcher.StartCharging();
        SimulationStats sum;
        double worst=0;
        const auto start=SimulationStats::Clock::now();
        for (int i=0;i<60;++i)
        {
            const auto frame=SimulationStats::Clock::now();
            if (sec%4==0 && i==(full?59:buildings?54-(sec/4%6)*9:54-(sec/4%6)*6)) launcher.StartReturn();
            Game::Tick(1.f/60);
            if (view)
            {
                const auto draw=SimulationStats::Clock::now();
                Game::window->clear({61,83,105});
                view->draw(*Game::window,1.f/60,1.f/60,debug);
                if (debug)
                {
                    std::vector<Physics::Body*> bodies;
                    for (auto* obj:Game::GetPhysObjects()) if (obj->body) bodies.push_back(&*obj->body);
                    Game::physics.draw(*Game::window,bodies);
                }
                Game::window->display();
                sum.renderMs+=SimulationStats::ms(draw);
            }
            worst=std::max(worst,SimulationStats::ms(frame));
            const auto& s=Game::physics.stats;
            sum.substeps+=s.substeps;
            sum.contacts+=s.contacts;
            sum.pairs+=s.pairs;
            sum.physicsMs+=s.physicsMs;
            sum.fractureMs+=s.fractureMs;
        }
        const auto& s=Game::physics.stats;
        const auto ms=SimulationStats::ms(start);
        std::cout << sec+1 << ',' << s.bodies << ',' << s.triangles << ',' << s.edges << ','
                  << sum.substeps << ',' << sum.pairs << ',' << sum.contacts << ','
                  << sum.physicsMs << ',' << sum.fractureMs << ',' << sum.renderMs << ',' << ms << ',' << worst << std::endl;
        if (ms>2500) { Game::End(); return 2; }
    }
    Game::End();
}
