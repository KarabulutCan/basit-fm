#include "pitch_renderer.hpp"
#include "footwork.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>

namespace fm {
namespace {
using Mesh = std::vector<Vertex>;
constexpr auto markerSize=PitchRenderer::markerSize;
constexpr float worldWidth = pitchLength + 10, worldHeight = pitchWidth + 10;
constexpr Camera2D pitchCamera{{pitchLength/2,pitchWidth/2},worldWidth,worldHeight};
constexpr float pi = std::numbers::pi_v<float>;
constexpr Ink chalk{.83f,.92f,.86f}, outline{.07f,.13f,.16f};
constexpr Ink home{.14f,.52f,.99f}, away{.96f,.29f,.19f};
constexpr Ink homeKeeper{1,.77f,.16f}, awayKeeper{.72f,.42f,.96f};

void triangle(Mesh& m, Point a, Point b, Point c, Ink ink) {
    m.insert(m.end(), {{a, ink}, {b, ink}, {c, ink}});
}
void quad(Mesh& m, Point a, Point b, Point c, Point d, Ink ink) {
    triangle(m, a, b, c, ink);
    triangle(m, a, c, d, ink);
}
void line(Mesh& m, Point a, Point b, float thickness, Ink ink) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float scale = thickness * .5f / std::hypot(dx, dy);
    const float ex = -dy * scale, ey = dx * scale;
    quad(m, {a.x+ex,a.y+ey}, {b.x+ex,b.y+ey}, {b.x-ex,b.y-ey}, {a.x-ex,a.y-ey}, ink);
}
void box(Mesh& m, float x1, float y1, float x2, float y2) {
    const Point a{x1,y1}, b{x2,y1}, c{x2,y2}, d{x1,y2};
    line(m,a,b,.24f,chalk); line(m,b,c,.24f,chalk);
    line(m,c,d,.24f,chalk); line(m,d,a,.24f,chalk);
}
Point radial(Point p, float radius, float angle) {
    return {p.x + radius*std::cos(angle), p.y + radius*std::sin(angle)};
}
void disc(Mesh& m, Point p, float radius, Ink ink) {
    Point last = radial(p,radius,0);
    for (int i=1; i<=24; ++i) {
        const Point next = radial(p,radius,2*pi*i/24);
        triangle(m,p,last,next,ink);
        last = next;
    }
}
void boot(Mesh& mesh,Point body,Point facing,float side,Ink kit) {
    const Point heel=footwork::local(body,facing,markerSize(.97f),side);
    const Point toe=footwork::local(body,facing,markerSize(1.73f),side);
    constexpr Ink leather{.14f,.18f,.22f},lace{.88f,.92f,.91f};
    line(mesh,heel,toe,2*markerSize(.39f),outline); disc(mesh,toe,markerSize(.39f),outline);
    line(mesh,heel,toe,markerSize(.56f),leather); disc(mesh,toe,markerSize(.28f),leather);
    line(mesh,footwork::local(body,facing,markerSize(1.58f),side-markerSize(.22f)),footwork::local(body,facing,markerSize(1.58f),side+markerSize(.22f)),markerSize(.16f),lace);
    disc(mesh,footwork::local(body,facing,markerSize(1.85f),side),markerSize(.13f),kit);
}
void arc(Mesh& m, Point p, float r, float start, float end,float thickness=.24f) {
    Point prev = radial(p,r,start);
    for (int i=1; i<=64; ++i) {
        const Point next = radial(p,r,start+(end-start)*i/64);
        line(m,prev,next,thickness,chalk);
        prev = next;
    }
}
void pitch(Mesh& m) {
    constexpr float midY = pitchWidth / 2;
    quad(m,{-3.1f,-2.f},{108.1f,-2.f},{108.1f,70.f},{-3.1f,70.f},{.08f,.23f,.16f});
    for (int i=0; i<10; ++i) {
        const float left = pitchLength*i/10, right = pitchLength*(i+1)/10;
        const Ink grass = i % 2 ? Ink{.14f,.41f,.275f} : Ink{.16f,.445f,.295f};
        quad(m,{left,0},{right,0},{right,pitchWidth},{left,pitchWidth},grass);
    }
    box(m,0,0,pitchLength,pitchWidth);
    line(m,{pitchLength/2,0},{pitchLength/2,pitchWidth},.24f,chalk);
    arc(m,{pitchLength/2,midY},9.15f,0,2*pi);
    disc(m,{pitchLength/2,midY},.22f,chalk);
    const float arcAngle = std::acos(5.5f/9.15f);
    for (int side : {0,1}) {
        const float x = side ? pitchLength : 0, dir = side ? -1.0f : 1.0f;
        box(m,x,midY-20.16f,x+dir*16.5f,midY+20.16f);
        box(m,x,midY-9.16f,x+dir*5.5f,midY+9.16f);
        box(m,x,midY-3.66f,x-dir*2,midY+3.66f);
        for(float y=midY-3.66f;y<midY+3.66f;y+=.65f) line(m,{x,y},{x-dir*2,y},.09f,chalk);
        line(m,{x-dir,midY-3.66f},{x-dir,midY+3.66f},.09f,chalk);
        Point spot{x+dir*11,midY};
        disc(m,spot,.24f,chalk);
        const float centreAngle = side ? pi : 0;
        arc(m,spot,9.15f,centreAngle-arcAngle,centreAngle+arcAngle);
    }
}

}

PitchRenderer::PitchRenderer(assets::Cache<std::vector<Vertex>>& assets) {
    pitch_ = assets.load("field/105x68",[] { Mesh mesh; pitch(mesh); return mesh; });
    vertices_.reserve(12000);
}
void PitchRenderer::draw(const MatchState& state, int width, int height) {
    draw(state,{0,0,width,height},height);
}
Point PitchRenderer::playerPixel(Point world,Viewport region) {
    const auto local=pitchCamera.toScreen(world,region.width,region.height);
    return {region.x+local.x,region.y+local.y};
}
void PitchRenderer::draw(const MatchState& state,Viewport region,int framebufferHeight,const PlayerRoster* roster) {
    if (region.width <= 0 || region.height <= 0) return;
    vertices_.assign(pitch_->begin(),pitch_->end());
    const unsigned steps=lastTick_ && state.ticks>=*lastTick_?state.ticks-*lastTick_:0;
    const bool reset=!lastTick_ || state.ticks<*lastTick_ || steps>ticksPerSecond || state.phase!=lastPhase_ || state.score.goals!=lastScore_;
    for (int i=0; i<2*teamSize; ++i) {
        const Point p = state.players[i];
        const float moved=footwork::distance(lastPosition_[i],p);
        if(reset || moved>4.f) {stride_[i]=0;stepLength_[i]=0;}
        else if(steps>0) {
            stride_[i]=std::fmod(stride_[i]+moved*3.1f,2*pi);
            const float amplitude=markerSize(std::min(.39f,moved*ticksPerSecond/steps*.13f));
            stepLength_[i]=std::lerp(stepLength_[i],amplitude,std::min(1.f,.22f*steps));
        }
        lastPosition_[i]=p;
        const bool keeper=roster?(*roster)[i].role==Role::goalkeeper:i%teamSize==0;
        const Ink kit=i<teamSize?(keeper?homeKeeper:home):(keeper?awayKeeper:away);
        disc(vertices_,{p.x+markerSize(.18f),p.y+markerSize(.32f)},markerSize(1.64f),{.08f,.235f,.16f});
        const float attack=(i<teamSize)!=(state.phase==Phase::secondHalf || state.phase==Phase::fullTime)?1.f:-1.f;
        const Point facing=state.facing?(*state.facing)[i]:Point{attack,0};
        const auto* held=std::get_if<Possession>(&state.control);
        const bool carrying=held && held->owner==i;
        if(carrying) {
            const float yaw=std::atan2(facing.y,facing.x);
            arc(vertices_,p,markerSize(2.05f),yaw+pi/3,yaw+5*pi/3,markerSize(.24f));
        }
        const float stride=stepLength_[i]*std::sin(stride_[i]);
        const float ballSide=(state.ball.y-p.y)*facing.x-(state.ball.x-p.x)*facing.y;
        for(float side:{-markerSize(.65f),markerSize(.65f)}) {
            const float swing=carrying && side*ballSide>=0?0:side<0?-stride:stride;
            boot(vertices_,footwork::local(p,facing,swing,0),facing,side,kit);
        }
        disc(vertices_,p,markerSize(1.54f),outline);
        disc(vertices_,p,markerSize(1.32f),kit);
    }
    lastTick_=state.ticks;lastPhase_=state.phase;lastScore_=state.score.goals;
    disc(vertices_,state.ball,markerSize(.59f),outline);
    disc(vertices_,state.ball,markerSize(.42f),{1,1,1});

    renderer_.draw(vertices_,pitchCamera,
                   {.066f,.094f,.108f},region,framebufferHeight);
}
int PitchRenderer::pickPlayer(const MatchState& state, Point pixels, int width, int height) {
    if(width<=0 || height<=0) return -1;
    const Point position=pitchCamera.toWorld(pixels,width,height);
    float nearest=2.f;
    int selected=-1;
    for(int i=0;i<2*teamSize;++i) {
        const auto player=state.players[i];
        const float distance=std::hypot(position.x-player.x,position.y-player.y);
        if(distance<nearest) { nearest=distance; selected=i; }
    }
    return selected;
}
}
