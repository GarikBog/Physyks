#pragma once

#include "DestructionSystem.h"
#include <sstream>
#include <unordered_map>
#include <iomanip>
#include <filesystem>

class SceneView
{
    sf::Font font;
    bool hasFont=false;
    std::vector<sf::Vertex> faces,lines;
    struct Dust { sf::Vector2f p,v; float life; };
    std::vector<Dust> dust;
    bool stats=false,grid=false,wire=false,tips=false,energy=false;
    double refresh=0;
    std::string label;
    struct Sample { double energy,speed,spin; };
    std::deque<Sample> history;
    double sampleTime=0;

    void drawTriangleCount(sf::RenderWindow& target,std::size_t count) const
    {
        const auto size=target.getSize();
        if (!size.x || !size.y) return;

        // Draw in window pixels, independently of the scene scale and aspect ratio.
        const auto scene=target.getView();
        target.setView(sf::View(sf::FloatRect(0,0,float(size.x),float(size.y))));
        sf::Text text(L"Треугольники  "+std::to_wstring(count),font,16);
        const auto bounds=text.getLocalBounds();
        sf::RectangleShape panel({bounds.width+24.f,36.f});
        const float left=float(size.x)-panel.getSize().x-10.f;
        panel.setPosition(left,10.f);
        panel.setFillColor({10,22,34,225});
        text.setPosition(left+12.f-bounds.left,16.f);
        target.draw(panel);
        target.draw(text);
        target.setView(scene);
    }

    void line(sf::Vector2f a,sf::Vector2f b,sf::Color color)
    {
        lines.emplace_back(a,color);
        lines.emplace_back(b,color);
    }

public:
    bool paused=false, single=false;
    float speed=1;
    SceneView()
    {
        for (const auto path:{"C:/Windows/Fonts/segoeui.ttf","/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                              "/System/Library/Fonts/Supplemental/Arial.ttf"})
            if (std::filesystem::exists(path) && font.loadFromFile(path)) { hasFont=true; break; }
    }

    void key(sf::Keyboard::Key code)
    {
        switch(code)
        {
        case sf::Keyboard::F1: stats=!stats; break;
        case sf::Keyboard::F4: grid=!grid; break;
        case sf::Keyboard::F6: wire=!wire; break;
        case sf::Keyboard::F7: tips=!tips; break;
        case sf::Keyboard::F8: energy=!energy; break;
        case sf::Keyboard::P: paused=!paused; break;
        case sf::Keyboard::N: paused=single=true; break;
        case sf::Keyboard::Num1: speed=.125f; break;
        case sf::Keyboard::Num2: speed=.25f; break;
        case sf::Keyboard::Num3: speed=.5f; break;
        case sf::Keyboard::Num4: speed=1; break;
        case sf::Keyboard::R: dust.clear(); history.clear(); sampleTime=0; break;
        default: break;
        }
        refresh=0;
    }

    void draw(sf::RenderWindow& target,float dt,float real,bool diagnostics=false)
    {
        auto& world=Game::physics;
        lines.clear();
        if (grid && world.cellSize>=.01)
        {
            const float d=float(world.cellSize*Physics::scale);
            const sf::Color tint(175,220,240,60);
            for (float x=0;x<Game::window_width;x+=d) line({x,0},{x,Game::window_height},tint);
            for (float y=Game::window_height;y>=0;y-=d) line({0,y},{Game::window_width,y},tint);
        }
        // Interpolate the render copy only. Physics and cuts use the latest pose.
        std::unordered_map<const Triangle*,sf::Transform> poses;
        const float blend=float(std::clamp(world.accumulator/world.step,0.,1.));
        if (!paused && !tips && !diagnostics)
            for (auto* mesh:Game::GetPhysObjects())
            {
                if (!mesh->body || mesh->body->fixed || !mesh->body->hasPrevious) continue;
                const auto& b=*mesh->body;
                sf::Transform transform;
                transform.translate(Physics::screen(b.previousPosition+(b.position-b.previousPosition)*double(blend)));
                transform.rotate(float((1-blend)*(b.angle-b.previousAngle)*180/std::numbers::pi));
                transform.translate(-mesh->pivot());
                for (std::size_t i=0;i<mesh->size();++i) poses.emplace(&mesh->triangle(i),transform);
            }
        const sf::Texture* texture=nullptr;
        auto flush=[&]{
            if (!faces.empty()) target.draw(faces.data(),faces.size(),sf::Triangles,sf::RenderStates(texture));
            faces.clear();
        };
        for (auto* obj:Game::drawable_objects)
        {
            auto* tri=dynamic_cast<Triangle*>(obj);
            if (!tri) { flush(); obj->Draw(target); continue; }
            if (texture!=tri->texture().get()) { flush(); texture=tri->texture().get(); }
            auto v=tri->vertices();
            if (auto it=poses.find(tri);it!=poses.end())
                for (auto& vertex:v) vertex.position=it->second.transformPoint(vertex.position);
            faces.insert(faces.end(),v.begin(),v.end());
            for (unsigned i=0;i<3;++i)
            {
                if (tri->cracked(i)) line(v[i].position,v[(i+1)%3].position,{36,29,27});
                else if (wire) line(v[i].position,v[(i+1)%3].position,{30,90,140,120});
            }
        }
        flush();
        std::size_t triangleCount=0;
        double kinetic=0,potential=0,maxSpeed=0,maxSpin=0;
        for (auto* mesh:Game::GetPhysObjects())
        {
            if (diagnostics) triangleCount+=mesh->size();
            if (tips)
                if (auto stroke=DestructionSystem::nextCrack(*mesh))
                    line(stroke->from,stroke->to,{255,108,44});
            if (!mesh->body) continue;
            const auto& b=*mesh->body;
            kinetic+=b.kinetic();
            maxSpeed=std::max(maxSpeed,std::hypot(b.velocity.x,b.velocity.y));
            maxSpin=std::max(maxSpin,std::abs(b.omega));
            potential+=b.mass*world.gravity*(b.position.y-world.ground);
            if (!mesh->destructible) continue;
            for (std::size_t i=0;i<mesh->size();++i)
            {
                const auto& t=mesh->triangle(i);
                for (unsigned e=0;e<3;++e)
                    if (!mesh->neighbors(i)[e] && !t.cracked(e))
                    {
                        const auto it=poses.find(&t);
                        const auto point=[&](unsigned j){
                            const auto p=t.vertices()[j].position;
                            return it==poses.end()?p:it->second.transformPoint(p);
                        };
                        line(point(e),point((e+1)%3),{24,35,43,165});
                    }
            }
        }
        if (dt>0)
            for (const auto& hit:world.impacts)
                if (hit.loss>100 && dust.size()<200)
                    for (int i=0;i<10;++i)
                        dust.push_back({Physics::screen(hit.point),{float(i*22-99),float(-30-(i*47)%110)},.4f});
        for (auto& p:dust)
        {
            p.life-=dt;
            p.v.y+=390*dt;
            p.p+=p.v*dt;
            line(p.p,p.p+sf::Vector2f{2,1},{233,210,175,sf::Uint8(500*std::max(0.f,p.life))});
        }
        std::erase_if(dust,[](const auto& p){return p.life<=0;});
        if (!lines.empty()) target.draw(lines.data(),lines.size(),sf::Lines);
        sampleTime+=dt;
        if (sampleTime>=.05)
        {
            sampleTime-=.05;
            history.push_back({kinetic,maxSpeed,maxSpin});
            if (history.size()>120) history.pop_front();
        }
        if (energy && hasFont)
        {
            sf::RectangleShape bg({277,117});
            bg.setPosition(5,130);
            bg.setFillColor({10,22,34,222});
            target.draw(bg);
            auto plot=[&](float y,const char* name,auto member,sf::Color color)
            {
                double peak=.001;
                for (auto sample:history) peak=std::max(peak,sample.*member);
                sf::VertexArray path(sf::LineStrip);
                float x=275.f-float(history.size())*1.55f;
                for (auto sample:history)
                {
                    path.append({{x,y+27-25*float((sample.*member)/peak)},color});
                    x+=1.55f;
                }
                target.draw(path);
                std::ostringstream legend;
                legend<<name<<"\n"<<std::fixed<<std::setprecision(1)<<peak<<" max";
                sf::Text text(legend.str(),font,12);
                text.setFillColor(color);
                text.setPosition(13,y);
                target.draw(text);
            };
            plot(133,"K, J",&Sample::energy,{244,194,98});
            plot(171,"v, m/s",&Sample::speed,{94,223,205});
            plot(209,"spin, rad/s",&Sample::spin,{187,170,254});
        }
        if (diagnostics && hasFont) drawTriangleCount(target,triangleCount);
        if (!hasFont) return;
        refresh-=real;
        if (refresh<=0)
        {
            refresh=.2;
            std::ostringstream out;
            out<<std::fixed<<std::setprecision(2)<<(paused?"Paused  ":"")<<speed<<"x"
               <<"    K "<<kinetic<<" J    U "<<potential<<" J    Impact loss "<<world.impactLoss<<" J"
               <<"    Max speed "<<maxSpeed<<" m/s";
            const auto& s=world.stats;
            if (stats)
                out<<"\nFPS "<<s.fps<<"    Physics "<<s.physicsMs<<" ms    Cut "<<s.fractureMs
                   <<" ms    Draw "<<s.renderMs<<" ms\nBodies "<<s.bodies<<"    Sleep "<<s.sleeping
                   <<"    Triangles "<<s.triangles<<"    Edges "<<s.edges<<"    Steps "<<s.substeps
                   <<"    Pairs "<<s.pairs<<"    Contacts "<<s.contacts<<"    Dropped "<<s.dropped*1000<<" ms";
            if (grid) out<<"\n"<<(s.bodies<world.gridThreshold?"Grid preview / direct pairs":"Grid active");
            if (energy)
                out<<"\nFriction "<<world.frictionLoss<<" J    Air "<<world.airLoss<<" J";
            label=out.str();
        }
        sf::Text text(label,font,14);
        text.setPosition(15,12);
        sf::RectangleShape panel({text.getLocalBounds().width+24,text.getLocalBounds().height+24});
        panel.setPosition(5,5);
        panel.setFillColor({10,22,34,225});
        target.draw(panel);
        target.draw(text);
    }
};
