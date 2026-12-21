#pragma once

#include <SFML/Graphics.hpp>
#include <cmath>
#include <random>

// Side elevation in the same coordinates as the cut mesh and mouse gestures.
class SideScene
{
    using P = sf::Vector2f;
    using C = sf::Color;
    sf::VertexArray landscape{sf::Triangles};
    sf::VertexArray surface{sf::Triangles};

    static void tri(sf::VertexArray& batch, P a, P b, P c, C color)
    {
        for (P p : {a,b,c}) batch.append({p,color});
    }

    static void rect(sf::VertexArray& batch, float x, float y, float w, float h, C color)
    {
        tri(batch,{x,y},{x+w,y},{x,y+h},color);
        tri(batch,{x+w,y},{x+w,y+h},{x,y+h},color);
    }

public:
    static constexpr float left=456, right=612, top=132, ground=452;

    SideScene()
    {
        auto& bg=landscape;
        std::mt19937 rng(71);
        auto random=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
        const C sky(107,164,183), horizon(255,219,165);
        for (P p : {P{0,96},P{800,96},P{0,365},P{800,96},P{800,365},P{0,365}})
            bg.append({p,p.y==96 ? sky : horizon});

        const P sun{177,211};
        for (int i=0; i<64; ++i)
        {
            auto rim=[&](int k){
                const float a=k*6.2831853f/64.f;
                return sun+P{std::cos(a),std::sin(a)}*37.f;
            };
            tri(bg,sun,rim(i),rim(i+1),{255,241,194});
        }
        for (P p : {P{15,181},P{245,148},P{93,225},P{652,208}})
            for (int i=0;i<6;++i)
                rect(bg,p.x+random(-24,52),p.y+random(-5,6),random(28,100),random(1,4),
                     {255,249,225,82});
        for (P p : {P{288,196},P{308,185},P{328,200},P{274,212}})
            for (float side : {-1.f,1.f})
                tri(bg,p,p+P{7*side,-4},p+P{2*side,-3},{55,82,93});

        // Overlapping ridges and conifers are batched once, outside the frame loop.
        auto ridge=[&](float base,float amplitude,float phase,C shade,float trees)
        {
            auto height=[&](float x){
                return base+amplitude*(std::sin(0.012f*x+phase)+
                    0.36f*std::sin(0.033f*x+phase)+0.14f*std::cos(0.071f*x));
            };
            float y=height(0);
            for (float x=0;x<800;x+=4)
            {
                const float next=height(x+4)+random(-2,2);
                tri(bg,{x,y},{x+4,next},{x,ground},shade);
                tri(bg,{x,ground},{x+4,next},{x+4,ground},shade);
                if (trees>0 && random(0,1)<0.74f)
                {
                    const float h=trees*random(0.2f,1.f);
                    for (int i=0;i<3;++i)
                    {
                        const float w=h*(0.084f+i*0.043f);
                        const float tip=y-h+i*0.24f*h;
                        tri(bg,{x,tip},{x-w,tip+0.56f*h},{x+w,tip+0.56f*h},shade);
                    }
                }
                y=next;
            }
        };
        ridge(288,38,1.9f,{151,166,159},0);
        ridge(327,33,-1.5f,{104,139,143},0);
        ridge(376,29,0.1f,{63,106,112},22);
        ridge(419,19,-0.9f,{37,74,81},50);

        rect(bg,0,ground,800,48,{70,56,51});
        rect(bg,0,ground,800,13,{124,91,67});
        for (int i=0;i<430;++i)
        {
            const float x=random(0,800),y=random(ground+10,497),r=random(1,6);
            tri(bg,{x-r,y},{x,y-r*0.65f},{x+r,y+1},i%2 ? C(43,37,37,110) : C(214,165,113,80));
        }
        rect(bg,0,ground,800,5,{188,172,103});
        for (int i=0;i<570;++i)
        {
            const float x=random(0,800);
            if (x>left-14 && x<right+14) continue;
            tri(bg,{x-2,ground+2},{x+random(-4,4),ground-random(1,10)},
                {x+2,ground+2},i%2 ? C(160,156,86) : C(208,184,109));
        }
        rect(bg,left-14,ground,right-left+28,16,{75,77,77});
        rect(bg,left-14,ground,right-left+28,4,{150,148,136});
        rect(bg,right,ground,125,6,{30,40,42,115});
    }

    void finishWall(bool glass)
    {
        surface.clear();
        constexpr float width=right-left, height=ground-top;
        if (glass)
        {
            for (float offset : {55.f,92.f,223.f})
            {
                const float y=top+offset, thickness=offset==55 ? 24.f : 7.f;
                const C light(255,255,255,65);
                tri(surface,{left,y+45},{right,y},{left,y+45+thickness},light);
                tri(surface,{right,y},{right,y+thickness},{left,y+45+thickness},light);
            }
        }
        else
        {
            std::mt19937 rng(19);
            std::uniform_real_distribution<float> unit(0,1);
            for (int i=0;i<950;++i)
            {
                const float x=left+3+unit(rng)*(width-6),y=top+3+unit(rng)*(height-6);
                const float r=0.35f+unit(rng)*1.6f;
                tri(surface,{x-r,y},{x,y-r},{x+r,y+r},i%2 ? C(31,36,41,39) : C(255,255,248,85));
            }
            for (float y=top+64;y<ground;y+=64)
            {
                rect(surface,left,y,width,1,{40,39,34,49});
                rect(surface,left,y+1,width,1,{255,255,250,75});
            }
        }
        rect(surface,left,top,5,height,{255,255,242,105});
        rect(surface,left,top,width,4,{255,255,242,124});
        rect(surface,right-7,top,7,height,{24,32,40,53});
        rect(surface,left,ground-5,width,5,{24,32,40,42});
    }

    void drawBackdrop(sf::RenderTarget& target) const { target.draw(landscape); }
    void drawSurface(sf::RenderTarget& target) const { target.draw(surface); }
};
