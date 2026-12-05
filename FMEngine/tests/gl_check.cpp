#include <match.hpp>
#include <pitch_renderer.hpp>
#include <footwork.hpp>
#include <array>
#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <fstream>

namespace {
using Pixel = std::array<GLubyte,4>;
Pixel pixel(int x, int y) {
    Pixel value{};
    glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,value.data());
    return value;
}
}

int main(int argc,char** argv) {
    try {
        constexpr int width = 690, height = 468; // 6 pixels per metre including the apron
        fm::Surface surface(DefWindowProcW,width,height);
        fm::assets::Cache<std::vector<fm::Vertex>> assets;
        fm::PitchRenderer renderer(assets);
        fm::Match match;
        std::cout << glGetString(GL_VENDOR) << " | " << glGetString(GL_RENDERER)
                  << " | " << glGetString(GL_VERSION) << " | GLSL "
                  << glGetString(GL_SHADING_LANGUAGE_VERSION) << '\n';
        renderer.draw(match.state(),width,height);
        glReadBuffer(GL_BACK);
        const auto centre = pixel(width/2,height/2);
        const auto grass = pixel(90,90);
        const auto home = pixel(30+18*6, height-30-25*6);
        const auto away = pixel(30+(105-18)*6, height-30-(68-25)*6);
        if (centre[0]<230 || centre[1]<230 || centre[2]<230 ||
            grass[1]<=grass[0] || grass[1]<=grass[2] ||
            home[2]<=home[0] || away[0]<=away[2])
            throw std::runtime_error("Pitch, kits or centre ball missing from GPU framebuffer");
        constexpr fm::Viewport zoom{-1380,-936,3450,2340};
        renderer.draw(match.state(),zoom,height);
        auto worldPixel=[&](fm::Point p) {
            const auto screen=fm::PitchRenderer::playerPixel(p,zoom);
            return pixel(static_cast<int>(screen.x),height-1-static_cast<int>(screen.y));
        };
        const auto body=match.state().players[9];
        const auto face=match.state().facing->at(9);
        const auto shirt=worldPixel(body);
        if(shirt[2]<=shirt[0]) throw std::runtime_error("Ball obscures the carrier's shirt");
        const float bootSide=fm::PitchRenderer::markerSize(.65f);
        for(float side : {-bootSide,bootSide}) {
            const auto lace=worldPixel(fm::footwork::local(body,face,fm::PitchRenderer::markerSize(1.58f),side));
            if(lace[0]<195 || lace[1]<195 || lace[2]<195)
                throw std::runtime_error("Carrier's forward boot missing from GPU framebuffer");
        }
        // At this zoom there are 30 pixels per pitch metre. Measure both silhouettes
        // away from markings, other players and the possession indicator.
        auto sizes=match.state();
        sizes.players[3]={49,30};
        sizes.ball={53,30};
        renderer.draw(sizes,zoom,height);
        const auto horizontalSpan=[&](fm::Point p,auto isColour) {
            const auto screen=fm::PitchRenderer::playerPixel(p,zoom);
            const int x=static_cast<int>(screen.x),y=height-1-static_cast<int>(screen.y);
            int count=0;
            for(int offset=-24;offset<=24;++offset) count+=isColour(pixel(x+offset,y));
            return count;
        };
        const int shirtWidth=horizontalSpan(sizes.players[3],[](Pixel p){return p[0]<70 && p[1]>90 && p[2]>230;});
        const int ballWidth=horizontalSpan(sizes.ball,[](Pixel p){return p[0]>245 && p[1]>245 && p[2]>245;});
        if(shirtWidth<39 || shirtWidth>41 || ballWidth<12 || ballWidth>14)
            throw std::runtime_error("Player or ball size changed relative to the pitch");
        if(argc>=2 && argc<=4) {
            std::ofstream capture(std::filesystem::path(argv[1]),std::ios::binary);
            constexpr int w=360,h=238;
            std::vector<char> pixels(w*h*3);
            auto frame=[&](const fm::MatchState& state,fm::Viewport view) {
                renderer.draw(state,view,height);
                glReadPixels((width-w)/2,(height-h)/2,w,h,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
                for(int y=h-1;y>=0;--y) capture.write(pixels.data()+y*w*3,w*3);
            };
            if(argc==2) {
                fm::Match replay;
                for(int i=0;i<110;++i) {
                    if(i==9) replay.passTo(6);
                    frame(replay.state(),zoom);
                    const auto event=replay.events().back();
                    if(event.kind==fm::EventKind::passStarted && replay.state().ticks>=event.tick+24) break;
                    if(i>=9) replay.advance(3);
                }
            } else if(argc==4) {
                std::ifstream input(argv[2]);
                const auto roster=fm::readRoster(input);
                const auto seed=static_cast<unsigned>(std::stoul(argv[3]));
                fm::Match analysis(fm::MatchMode::autonomous,seed,roster);
                analysis.advance(fm::halfTicks);
                const auto journal=analysis.events();
                std::uint32_t start=0,end=0;
                for(std::size_t i=0;i+2<journal.size();++i) {
                    if(journal[i].kind!=fm::EventKind::cross || journal[i+1].kind!=fm::EventKind::passReceived ||
                       journal[i+2].kind!=fm::EventKind::shotTaken || journal[i].other!=journal[i+2].player ||
                       journal[i+2].tick-journal[i+1].tick>2*fm::ticksPerSecond) continue;
                    start=journal[i].tick-std::min(journal[i].tick,3*fm::ticksPerSecond);
                    end=std::min(fm::halfTicks,journal[i+2].tick+fm::ticksPerSecond);
                    break;
                }
                if(end==0) throw std::runtime_error("No cross and finish in the first half");
                fm::Match replay(fm::MatchMode::autonomous,seed,roster);
                replay.advance(start);
                std::vector<fm::MatchState> attack;
                for(auto tick=start;tick<=end;tick+=3) {
                    attack.push_back(replay.state());
                    const auto kind=replay.events().back().kind;
                    if(kind==fm::EventKind::goal || kind==fm::EventKind::kickOff) {
                        if(attack.size()>1) attack.pop_back();
                        break;
                    }
                    replay.advance(3);
                }
                if(attack.empty()) throw std::runtime_error("No frames for the attack");
                const float goal=attack.front().ball.x>fm::pitchLength/2?fm::pitchLength:0.f;
                float left=goal,right=goal,top=30,bottom=38;
                for(const auto& state:attack) {
                    left=std::min(left,state.ball.x); right=std::max(right,state.ball.x);
                    top=std::min(top,state.ball.y); bottom=std::max(bottom,state.ball.y);
                }
                const float scale=std::min(w/(right-left+12),h/(bottom-top+10));
                fm::Viewport view{0,0,static_cast<int>(115*scale),static_cast<int>(78*scale)};
                const auto cameraCentre=fm::PitchRenderer::playerPixel({(left+right)/2,(top+bottom)/2},view);
                view.x=width/2-static_cast<int>(cameraCentre.x); view.y=height/2-static_cast<int>(cameraCentre.y);
                for(const auto& state:attack) frame(state,view);
                std::cout<<"Cross and shot captured from tick "<<start<<" to "<<end<<'\n';
            } else {
                std::ifstream roster(argv[2]);
                fm::Match replay(fm::MatchMode::autonomous,3,fm::readRoster(roster));
                std::vector<fm::MatchState> run;
                int runner=-1;
                for(int i=0;i<3600;++i) {
                    replay.advance(3);
                    const auto& state=replay.state();
                    const auto* held=std::get_if<fm::Possession>(&state.control);
                    const int owner=held?held->owner:-1;
                    if(owner!=runner) run.clear();
                    runner=owner;
                    if(owner<0) continue;
                    run.push_back(state);
                    if(run.size()>=60 && fm::footwork::distance(run.front().players[owner],state.players[owner])>=5.f) break;
                }
                if(run.size()<60 || runner<0 || fm::footwork::distance(run.front().players[runner],run.back().players[runner])<5.f)
                    throw std::runtime_error("Cannot find a sustained dribble");
                const auto start=run.front().ball,end=run.back().ball;
                fm::Viewport view{0,0,width*3,height*3};
                const auto middle=fm::PitchRenderer::playerPixel({(start.x+end.x)/2,(start.y+end.y)/2},view);
                view.x=width/2-static_cast<int>(middle.x);
                view.y=height/2-static_cast<int>(middle.y);
                for(const auto& state:run) frame(state,view);
            }
            if(!capture) throw std::runtime_error("Cannot export native frames");
        }
        match.passTo(6);
        for(int i=0;i<300 && std::holds_alternative<fm::Possession>(match.state().control);++i) match.advance();
        match.advance(15);
        const auto ball = match.state().ball;
        renderer.draw(match.state(),width,height);
        const auto screen=fm::PitchRenderer::playerPixel(ball,{0,0,width,height});
        const auto moved=pixel(static_cast<int>(screen.x),height-1-static_cast<int>(screen.y));
        if (ball == fm::Point{52.5f,34} || moved[0]<230 || moved[1]<230 || moved[2]<230)
            throw std::runtime_error("Rendered ball did not follow simulation");
        surface.present();
        if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL pipeline error");
        std::cout << "GPU framebuffer verified: pitch, both teams, two forward boots and moving ball\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
