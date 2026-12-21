#include "Game.h"
#include "DestructionSystem.h"
#include "PhysObjectsFactory.h"
#include <fstream>
#include <iostream>

using namespace Physics;

static bool grids()
{
    std::ofstream file("grid.csv");
    file<<"bodies,cell_m,checks,contacts,ms\n";
    for (int count:{10,50,100,500})
    {
        std::vector<Body> reference;
        for (double width:{0.,.5,1.,2.,4.})
        {
            World world;
            world.cellSize=width;
            world.gridThreshold=0;
            world.gravity=world.airDensity=0;
            std::vector<Body> objects;
            for (int i=0;i<count;++i)
            {
                const double x=(i/2%25)*3.+(i%2?.55:0.);
                auto ball=Body::sphere({x,2.+i/50*2},.22,1500);
                ball.velocity.x=i%2?-2.:2.;
                ball.id=i+1;
                objects.push_back(ball);
            }
            std::vector<Body*> bodies;
            for (auto& b:objects) bodies.push_back(&b);
            const auto start=SimulationStats::Clock::now();
            world.advance(bodies,.1);
            const auto ms=SimulationStats::ms(start);
            file<<count<<','<<width<<','<<world.stats.pairs<<','<<world.stats.contacts<<','<<ms<<'\n';
            if (reference.empty()) reference=objects;
            for (int i=0;i<count;++i)
                if (objects[i].position!=reference[i].position || objects[i].velocity!=reference[i].velocity)
                    return false;
        }
    }
    return file.good();
}

static bool fracture()
{
    std::ofstream file("fracture.csv");
    file<<"parameter,value,seed,depth_px,span_px,length_px,parts,faces,area_error,ms\n";
    const auto initial=Game::config;
    for (int param=0;param<6;++param)
        for (int variant=0;variant<3;++variant)
            for (unsigned seed=1;seed<=8;++seed)
            {
                Game::config=initial;
                auto m=initial.material;
                float energy=300, value=0;
                const char* name="";
                switch (param)
                {
                    case 0: name="strength"; value=m.strength=.25f+.35f*variant; break;
                    case 1: name="normalResistance"; value=m.normalResistance=2.5f*variant; break;
                    case 2: name="fractureAngle"; value=m.fractureAngle=45.f+15*variant; break;
                    case 3: name="energy"; value=energy=150.f*(variant+1); break;
                    case 4: name="retention"; value=m.retention=.6f+.18f*variant; break;
                    default: name="minTriangleArea"; value=variant==0?.001f:variant==1?.1f:1.f;
                        Game::config.minTriangleArea=value;
                }
                DestructionSystem manual;
                auto& wall=Game::SpawnPhysObject(PhysObjectsFactory::GetRect(100,340,m));
                wall.destructible.emplace();
                const FractureSolver::Sample hit{{-50,0},{1,0},1};
                const auto start=SimulationStats::Clock::now();
                if (!manual.begin(wall,{&hit,1},energy,seed)) return false;
                while (manual.active()) manual.step();
                const auto ms=SimulationStats::ms(start);
                double area=0,length=0;
                float depth=0,lo=0,hi=0;
                std::size_t faces=0;
                for (const auto& mesh:Game::SpawnedObjects())
                    for (std::size_t i=0;i<mesh->size();++i)
                    {
                        const auto& t=mesh->triangle(i);
                        area+=t.area();
                        ++faces;
                        for (int e=0;e<3;++e)
                        {
                            if (mesh->neighbors(i)[e]) continue;
                            const auto a=t.vertices()[e].position,b=t.vertices()[(e+1)%3].position;
                            if ((a.x==b.x && std::abs(a.x)==50) || (a.y==b.y && std::abs(a.y)==170)) continue;
                            length+=.5*std::hypot(a.x-b.x,a.y-b.y);
                            depth=std::max({depth,a.x+50,b.x+50});
                            lo=std::min({lo,a.y,b.y});
                            hi=std::max({hi,a.y,b.y});
                        }
                    }
                file<<name<<','<<value<<','<<seed<<','<<depth<<','<<hi-lo<<','<<length<<','
                    <<Game::SpawnedObjects().size()<<','<<faces<<','<<area-34000<<','<<ms<<'\n';
                Game::ClearPhysObjects();
                Game::Tick(0);
                if (std::abs(area-34000)>.1) return false;
            }
    Game::config=initial;
    return file.good();
}

int main()
{
    if (!Game::ReloadConfig()) return 1;
    if (!grids()) return 2;
    if (!fracture()) return 3;
    Game::End();
}
