#include "../app/match_screen.hpp"
#include "../app/player_card.hpp"
#include <match.hpp>
#include <pitch_renderer.hpp>
#include <imgui.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
void check(bool passed,const char* why) { if(!passed) throw std::runtime_error(why); }
void checkCardLayout(HWND window,const fm::PlayerProfile& profile,unsigned count) {
    RECT client{};
    GetClientRect(window,&client);
    std::array<HWND,4> columns{};
    size_t index=0;
    for(HWND label=GetWindow(window,GW_CHILD);label;label=GetWindow(label,GW_HWNDNEXT)) {
        std::wstring text(GetWindowTextLengthW(label)+1,L'\0');
        GetWindowTextW(label,text.data(),static_cast<int>(text.size()));
        RECT area{};
        GetWindowRect(label,&area);
        MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&area),2);
        if(area.left<0 || area.top<0 || area.right>client.right || area.bottom>client.bottom) {
            std::cerr<<"Card client "<<client.right<<" x "<<client.bottom<<", child ("<<area.left<<","<<area.top
                     <<") to ("<<area.right<<","<<area.bottom<<")\n";
            throw std::runtime_error("Player card control clipped by the window");
        }
        HDC dc=GetDC(label);
        auto old=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(label,WM_GETFONT,0,0)));
        RECT required{};
        DrawTextW(dc,text.c_str(),-1,&required,DT_CALCRECT|DT_NOPREFIX);
        SelectObject(dc,old);
        ReleaseDC(label,dc);
        check(required.right<=area.right-area.left && required.bottom<=area.bottom-area.top,
              "Player card text wraps or clips within its label");
        if(!text.starts_with(L"Enerji")) columns.at(index++)=label;
    }
    check(index==4,"Missing player card columns");
    auto bounds=[](HWND child) {RECT rect{}; GetWindowRect(child,&rect); return rect;};
    std::ranges::sort(columns,[&](HWND a,HWND b){return bounds(a).left<bounds(b).left;});
    for(size_t i=1;i<columns.size();++i)
        check(bounds(columns[i-1]).right<=bounds(columns[i]).left &&
              bounds(columns[i-1]).top==bounds(columns[i]).top,"Player card columns overlap or do not align");
    auto lines=[](HWND label) {
        wchar_t value[1024]{};
        GetWindowTextW(label,value,1024);
        std::wistringstream input(value);
        std::vector<std::wstring> rows;
        for(std::wstring row;std::getline(input,row);) {
            if(row.ends_with(L'\r')) row.pop_back();
            rows.push_back(row);
        }
        return rows;
    };
    unsigned matched=0;
    for(size_t i=0;i<columns.size();i+=2) {
        const auto names=lines(columns[i]),scores=lines(columns[i+1]);
        for(unsigned a=0;a<count;++a) {
            const auto row=std::ranges::find(names,fm::attributeNames[a].label);
            if(row==names.end()) continue;
            check(scores.at(row-names.begin())==std::to_wstring(profile[static_cast<fm::Attribute>(a)]),
                  "Attribute name and score are on different rows");
            ++matched;
        }
    }
    check(matched==count,"Missing attributes in visible player card rows");
}
void checkPlayerCard(HWND owner,const fm::Match& match) {
    fm::app::PlayerCard card;
    auto snapshot=match.state();
    card.show(owner,9,match.profiles()[9],match.observe(9),snapshot);
    HWND window=nullptr;
    while((window=FindWindowExW(nullptr,window,L"FMEnginePlayerCard",nullptr)) && GetWindow(window,GW_OWNER)!=owner) {}
    check(window!=nullptr,"Missing player card");
    snapshot.energy->at(9)=30.5f;
    card.refreshEnergy(snapshot);
    std::wstring labels;
    for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        wchar_t value[512]{};
        GetWindowTextW(child,value,512); labels+=value;
    }
    check(labels.find(L"30,5 / 100")!=labels.npos && labels.find(L"Başlangıç")!=labels.npos &&
          labels.find(L"Hız\r\nHızlanma\r\nDayanıklılık\r\nÇeviklik\r\nGüç")!=labels.npos,"Card omitted live energy or physical ratings");
    const auto profile=match.profiles()[9];
    checkCardLayout(window,profile.ratings,fm::attributeCount);
    auto model=match.observe(9);
    model.modelActive=true;
    card.show(owner,9,profile,model,snapshot);
    bool modelHeading=false;
    for(HWND label=GetWindow(window,GW_CHILD);label;label=GetWindow(label,GW_HWNDNEXT)) {
        wchar_t value[512]{};
        GetWindowTextW(label,value,512);
        modelHeading|=std::wstring_view(value).find(L"Yapay Zeka (QWEN) Kararı")!=std::wstring_view::npos;
    }
    check(modelHeading,"Missing Turkish QWEN decision heading");
    MONITORINFO monitor{sizeof(MONITORINFO)};
    GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor);
    for(unsigned dpi:{96u,144u,192u}) {
        RECT anchor=monitor.rcWork;
        anchor.left=anchor.right-100; anchor.top=anchor.bottom-100;
        SendMessageW(window,WM_DPICHANGED,MAKELONG(dpi,dpi),reinterpret_cast<LPARAM>(&anchor));
        RECT frame{};
        GetWindowRect(window,&frame);
        check(frame.left>=monitor.rcWork.left && frame.top>=monitor.rcWork.top &&
              frame.right<=monitor.rcWork.right && frame.bottom<=monitor.rcWork.bottom,"Player card spills off the monitor");
        checkCardLayout(window,profile.ratings,fm::attributeCount);
    }
    snapshot.energy.reset();
    card.show(owner,0,match.profiles()[0],std::nullopt,snapshot);
    checkCardLayout(window,match.profiles()[0].ratings,fm::physicalStart);
}
}
int main(int argc,char** argv) {
    try {
        check(argc>=3,"Expected font directory and roster");
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        constexpr int width=1200,height=780;
        fm::Surface surface(DefWindowProcW,width,height);
        fm::assets::Cache<std::vector<fm::Vertex>> meshes;
        fm::PitchRenderer pitch(meshes);
        fm::app::MatchScreen screen(surface.window(),argv[1]);
        std::ifstream input(argv[2]);
        fm::Match match(fm::MatchMode::autonomous,3,fm::readRoster(input));
        match.advance(fm::halfTicks);
        match.startSecondHalf();
        match.advance((22*60+42)*fm::ticksPerSecond);
        bool goalOnTimeline=false;
        for(const auto& team:match.state().centre.team)
            for(auto mask:team.scoringMinutes) goalOnTimeline|=mask!=0;
        check(goalOnTimeline,"Fixture must exercise the goal timeline");
        checkPlayerCard(surface.window(),match);
        bool watching=false;
        auto render=[&] {
            auto ui=screen.compose(match.state(),false,1,false,watching,true);
            pitch.draw(match.state(),ui.pitch,height);
            screen.present();
            return ui;
        };
        auto ui=render();
        check(ui.pitch.x>0 && ui.pitch.y>100 && ui.pitch.width>600 && ui.pitch.height>300,"Pitch viewport");
        std::vector<unsigned char> rgb(width*height*3);
        glReadBuffer(GL_BACK);
        glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
        std::size_t green=0,blue=0,coral=0,lime=0;
        for(std::size_t i=0;i<rgb.size();i+=3) {
            const auto r=rgb[i],g=rgb[i+1],b=rgb[i+2];
            green+=g>80 && g>r*2 && g>b;
            blue+=b>210 && g>140 && r<138;
            coral+=r>240 && g<170 && b<160;
            lime+=r>185 && g>215 && b<150;
        }
        check(green>115000 && blue>480 && coral>480 && lime>3200 && glGetError()==GL_NO_ERROR,"Incomplete native match centre framebuffer");
        if(argc>3) {
            std::ofstream out(argv[3],std::ios::binary);
            out<<"P6\n"<<width<<' '<<height<<"\n255\n";
            for(int y=height-1;y>=0;--y) out.write(reinterpret_cast<const char*>(rgb.data()+y*width*3),width*3);
            check(static_cast<bool>(out),"Cannot export native framebuffer");
        }
        auto click=[&](float x,float y) {
            auto& io=ImGui::GetIO();
            io.AddMousePosEvent(x,y); render();
            io.AddMouseButtonEvent(0,true); const auto down=render();
            io.AddMouseButtonEvent(0,false); auto up=render();
            if(up.player<0) up.player=down.player;
            return up;
        };
        using fm::app::ScreenCommand;
        check(click(width-66,28).command==ScreenCommand::pause,"Pause control");
        check(click(width-75,height-54).command==ScreenCommand::attacking,"Attacking control");
        const auto at=fm::PitchRenderer::playerPixel(match.state().players[0],ui.pitch);
        check(click(at.x,at.y).player==0,"Pitch player selection");
        click(1012,210);
        click(1086,263);
        check(click(938,306).player==fm::teamSize,"Away roster selection");
        click(1110,210);
        check(click(938,306).player<0,"Events panel still handled roster clicks");
        watching=true;
        check(click(width-75,height-54).command==ScreenCommand::none && click(width-167,28).command==ScreenCommand::none,"Spectator changed match");
        std::cout<<"Native OpenGL scoreboard, pitch, analysis, controls and spectator access verified\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
