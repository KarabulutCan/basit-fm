#include "match_screen.hpp"
#include <pitch_renderer.hpp>
#include <footwork.hpp>
#include <player_profile.hpp>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_win32.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace fm::app {
namespace {
constexpr ImU32 bg=IM_COL32(17,24,28,255), panel=IM_COL32(26,35,41,255), panel2=IM_COL32(32,43,50,255);
constexpr ImU32 line=IM_COL32(55,69,76,255), light=IM_COL32(241,246,243,255), muted=IM_COL32(169,184,190,255);
constexpr ImU32 lime=IM_COL32(206,240,119,255), blue=IM_COL32(109,186,255,255), coral=IM_COL32(255,144,122,255);
constexpr std::array names{"Başkent FK","Kartal SK"};
constexpr std::array abbreviations{"BFK","KSK"};
constexpr std::array colours{blue,coral};
const std::array<std::string,static_cast<unsigned>(Role::striker)+1> roles=[] {
    std::array<std::string,static_cast<unsigned>(Role::striker)+1> labels;
    for(int slot=0;slot<labels.size();++slot) {
        const auto label=roleLabel(static_cast<Role>(slot));
        const int length=static_cast<int>(label.size());
        const int bytes=WideCharToMultiByte(CP_UTF8,0,label.data(),length,nullptr,0,nullptr,nullptr);
        labels[slot].resize(bytes);
        WideCharToMultiByte(CP_UTF8,0,label.data(),length,labels[slot].data(),bytes,nullptr,nullptr);
    }
    return labels;
}();
std::string clockText(unsigned ticks) {
    const unsigned seconds=ticks/ticksPerSecond;
    char value[24]; std::snprintf(value,sizeof(value),"%02u:%02u",seconds/60,seconds%60);
    return value;
}
const char* phaseName(Phase p) {
    constexpr std::array labels{"İLK YARI","DEVRE ARASI","İKİNCİ YARI","MAÇ SONU"};
    return labels.at(static_cast<unsigned>(p));
}
std::string incident(const MatchEvent& e) {
    const std::string shirt=e.player<0 ? "" : std::string(names[e.player/teamSize])+"  #"+std::to_string(e.player%teamSize+1);
    switch(e.kind) {
    case EventKind::kickOff: return shirt+" santrayı yaptı";
    case EventKind::shotTaken: return shirt+" kaleyi denedi";
    case EventKind::cross: return shirt+" ceza sahasına ortaladı";
    case EventKind::save: return shirt+" şutu kurtardı";
    case EventKind::goal: return "GOL   "+shirt+" ağları buldu";
    case EventKind::goalKick: return shirt+" kale vuruşu kullanacak";
    case EventKind::corner: return shirt+" korner kullanacak";
    case EventKind::offside: return shirt+" ofsaytta";
    case EventKind::halfTime: return "İlk yarı sona erdi";
    case EventKind::fullTime: return "Son düdük çaldı";
    default: return "Oyun devam ediyor";
    }
}
struct Canvas {
    ImDrawList* draw;
    float s;
    ImFont* body;
    ImFont* strong;
    ImFont* display;
    ImVec2 pt(float x,float y) const {return {x*s,y*s};}
    void rect(float x,float y,float w,float h,ImU32 c,float rounding=0) const {
        draw->AddRectFilled(pt(x,y),pt(x+w,y+h),c,rounding*s);
    }
    void stroke(float x,float y,float w,float h,ImU32 c,float rounding=0) const {
        draw->AddRect(pt(x,y),pt(x+w,y+h),c,rounding*s);
    }
    void text(float x,float y,std::string_view t,float size,ImU32 colour,ImFont* font,float align=0) const {
        const char* first=t.data(),*last=first+t.size();
        const float width=font->CalcTextSizeA(size*s,1e6f,0,first,last).x;
        auto p=pt(x,y); p.x-=align*width;
        draw->AddText(font,size*s,p,colour,first,last);
    }
    bool button(float x,float y,float w,float h,const char* id,const char* label,bool active=false,bool enabled=true) const {
        ImGui::SetCursorScreenPos(pt(x,y));
        ImGui::BeginDisabled(!enabled);
        const bool pressed=ImGui::InvisibleButton(id,pt(w,h));
        const bool hover=ImGui::IsItemHovered();
        ImGui::EndDisabled();
        rect(x,y,w,h,active&&enabled?lime:hover?IM_COL32(56,73,81,255):panel2,5);
        if(!active) stroke(x,y,w,h,line,5);
        text(x+w/2,y+(h-16)/2-1,label,16,active&&enabled?bg:enabled?light:muted,strong,.5f);
        return pressed && enabled;
    }
    void crest(float x,float y,bool away) const {
        const ImU32 accent=away?coral:blue;
        const ImVec2 p[]{pt(x,y),pt(x+40,y),pt(x+38,y+28),pt(x+20,y+42),pt(x+2,y+28)};
        draw->AddConvexPolyFilled(p,5,accent);
        const ImVec2 inner[]{pt(x+4,y+4),pt(x+36,y+4),pt(x+34,y+25),pt(x+20,y+36),pt(x+6,y+25)};
        draw->AddConvexPolyFilled(inner,5,away?IM_COL32(89,48,49,255):IM_COL32(34,66,89,255));
        text(x+20,y+5,away?"K":"B",23,light,display,.5f);
        rect(x+15,y+29,10,2,accent);
    }
};
}
MatchScreen::MatchScreen(HWND window,const std::filesystem::path& assets) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.LogFilename=nullptr;
    static constexpr ImWchar glyphs[]{0x20,0xff,0x100,0x17f,0x2000,0x206f,0};
    const float dpi=std::max(1.f,GetDpiForWindow(window)/96.f);
    const auto load=[&](const char* name,float px) {
        const auto path=(assets/"fonts"/name).u8string();
        if(!std::filesystem::exists(assets/"fonts"/name)) throw std::runtime_error("Missing match centre font asset");
        auto* font=io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(path.c_str()),px*dpi,nullptr,glyphs);
        if(!font) throw std::runtime_error("Cannot load match centre font");
        return font;
    };
    body_=load("Barlow-Regular.ttf",18); strong_=load("Barlow-SemiBold.ttf",20); display_=load("Barlow-Bold.ttf",44);
    if(!ImGui_ImplWin32_InitForOpenGL(window) || !ImGui_ImplOpenGL3_Init("#version 460 core"))
        throw std::runtime_error("Cannot initialize match centre renderer");
}
MatchScreen::~MatchScreen() {
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
}
void MatchScreen::message(HWND window,UINT msg,WPARAM w,LPARAM l) {
    if(ImGui::GetCurrentContext()) ImGui_ImplWin32_WndProcHandler(window,msg,w,l);
}
ScreenFrame MatchScreen::compose(const MatchState& m,bool paused,int speed,bool silent,bool viewer,bool connected,bool hasFrame,const PlayerRoster* roster) {
    const auto roleText=[roster](int slot) -> const std::string& {
        return roles.at(static_cast<unsigned>(roster?(*roster)[slot].role:startingRole(slot%teamSize)));
    };
    ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
    const auto pixels=ImGui::GetIO().DisplaySize;
    const float scale=std::clamp(std::min(pixels.x/1040.f,pixels.y/690.f),.60f,1.65f);
    const float W=pixels.x/scale,H=pixels.y/scale;
    ImGui::SetNextWindowPos({0,0}); ImGui::SetNextWindowSize(pixels);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0}); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    ImGui::Begin("Maç merkezi",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoBackground|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoNav);
    Canvas c{ImGui::GetWindowDrawList(),scale,body_,strong_,display_};
    ScreenFrame result;
    const bool finished=m.phase==Phase::fullTime, interval=m.phase==Phase::halfTime;
    const float margin=20, top=166, sideW=std::clamp(W*.275f,264.f,340.f);
    const float sideX=W-margin-sideW, leftW=sideX-margin-14;
    const float feedH=104, pitchTop=top+35, pitchBottom=H-margin-feedH-8;
    const auto pix=c.pt(margin,pitchTop);
    result.pitch={static_cast<int>(pix.x),static_cast<int>(pix.y),std::max(1,static_cast<int>(leftW*scale)),
                  std::max(1,static_cast<int>((pitchBottom-pitchTop)*scale))};
    c.rect(0,0,W,56,bg); c.rect(0,55,W,1,line);
    c.rect(margin,16,24,24,lime,4);
    for(float i=0;i<3;++i) c.rect(margin+5+5*i,21+i*2,3,14-i*4,bg);
    c.text(margin+33,14,"BASİT FM",23,light,display_);
    c.rect(margin+128,19,1,19,line); c.text(margin+143,19,"Maç merkezi",17,muted,body_);
    const float controlsX=W-margin-319;
    if(c.button(viewer?W-margin-65:controlsX,12,65,33,"##mute",silent?"Sessiz":"Ses açık")) result.command=ScreenCommand::mute;
    if(viewer) c.text(W-margin-80,19,"İzleyici",17,muted,body_,1);
    else {
        const auto speedLabel=std::to_string(speed)+"×";
        if(c.button(controlsX+71,12,48,33,"##speed",speedLabel.c_str(),false,!finished)) result.command=ScreenCommand::speed;
        if(c.button(controlsX+125,12,85,33,"##skip","Devre sonu",false,!finished && !interval && !paused)) result.command=ScreenCommand::skip;
        if(c.button(controlsX+216,12,103,33,"##pause",interval?"İkinci yarı":paused?"Devam et":"Duraklat",true,!finished)) result.command=ScreenCommand::pause;
    }

    const float heroY=67, heroH=85,mid=W/2;
    c.draw->AddRectFilledMultiColor(c.pt(margin,heroY),c.pt(mid,heroY+heroH),
        IM_COL32(29,61,79,255),panel,panel,IM_COL32(25,46,57,255));
    c.draw->AddRectFilledMultiColor(c.pt(mid,heroY),c.pt(W-margin,heroY+heroH),
        panel,IM_COL32(70,49,51,255),IM_COL32(55,40,44,255),panel);
    c.rect(margin,heroY,3,heroH,blue); c.rect(W-margin-3,heroY,3,heroH,coral);
    c.crest(margin+19,heroY+22,false); c.crest(W-margin-59,heroY+22,true);
    c.text(margin+73,heroY+12,"EV SAHİBİ  /  4-4-2",13,blue,strong_);
    c.text(margin+73,heroY+30,names[0],32,light,display_);
    c.text(W-margin-73,heroY+12,"DEPLASMAN  /  4-4-2",13,coral,strong_,1);
    c.text(W-margin-73,heroY+30,names[1],32,light,display_,1);
    c.text(mid,heroY+4,std::to_string(m.score.goals[0])+"  –  "+std::to_string(m.score.goals[1]),42,light,display_,.5f);
    const std::string status=viewer&&!connected?"BAĞLANTI YOK":!hasFrame?"YAYIN BEKLENİYOR":paused?"DURAKLATILDI":phaseName(m.phase);
    c.text(mid,heroY+55,clockText(m.ticks)+"   /   "+status,16,lime,strong_,.5f);

    c.rect(margin,top,leftW,35,panel);
    c.draw->AddCircleFilled(c.pt(margin+16,top+18),3*scale,lime);
    c.text(margin+27,top+8,viewer?"Saha yayını":"Canlı saha",18,light,strong_);
    constexpr std::array restartNames{"Açık oyun","Kale vuruşu","Korner","Endirekt serbest vuruş"};
    std::string action;
    if(interval||finished) action=status;
    else if(m.centre.available && m.centre.restart!=Restart::openPlay) action=restartNames.at(static_cast<unsigned>(m.centre.restart));
    else if(!viewer || connected) {
        const auto who=std::visit([](const auto& control) {
            if constexpr(requires { control.owner; }) return control.owner;
            else return control.from;
        },m.control);
        action=std::string(names[who/teamSize])+"  #"+std::to_string(who%teamSize+1)+"   /   "+
               (std::holds_alternative<Shot>(m.control)?"Şut":std::holds_alternative<Pass>(m.control)?"Pas":"Topla");
    }
    if(!action.empty()) c.text(margin+leftW-13,top+10,action,14,muted,body_,1);
    c.stroke(margin,top,leftW,pitchBottom-top,line);
    const float numSize=std::clamp(leftW/88.f,8.f,11.f);
    for(int i=0;i<2*teamSize;++i) {
        const auto topOfShirt=PitchRenderer::playerPixel({m.players[i].x,m.players[i].y-PitchRenderer::shirtRadius()},result.pitch);
        c.text(topOfShirt.x/scale,topOfShirt.y/scale-numSize-1.f,std::to_string(i%teamSize+1),numSize,light,strong_,.5f);
    }
    const auto mouse=ImGui::GetMousePos();
    if(mouse.x>=result.pitch.x && mouse.y>=result.pitch.y &&
        mouse.x<result.pitch.x+result.pitch.width && mouse.y<result.pitch.y+result.pitch.height) {
        const int slot=PitchRenderer::pickPlayer(m,{mouse.x-result.pitch.x,mouse.y-result.pitch.y},result.pitch.width,result.pitch.height);
        if(slot>=0) {
            ImGui::SetTooltip("%s  #%d  ·  %s",names[slot/teamSize],slot%teamSize+1,roleText(slot).c_str());
            if(ImGui::IsMouseClicked(ImGuiMouseButton_Left)) result.player=slot;
        }
    }
    if(!hasFrame) {
        c.rect(margin,pitchTop,leftW,pitchBottom-pitchTop,bg);
        c.text(margin+leftW/2,(pitchTop+pitchBottom)/2,connected?"Maç yayını bekleniyor":"Yayıncı bağlantısı kesildi",20,muted,strong_,.5f);
        result.player=-1;
    }
    const float feedY=pitchBottom+8;
    c.rect(margin,feedY,leftW,feedH,panel,5);
    const float progress=std::clamp(static_cast<float>(m.ticks)/(2*halfTicks),0.f,1.f);
    c.rect(margin+13,feedY+10,leftW-26,3,line); c.rect(margin+13,feedY+10,(leftW-26)*progress,3,lime);
    c.rect(margin+leftW/2,feedY+8,1,7,muted);
    for(int team=0;team<2;++team) for(unsigned minute=0;minute<90;++minute) {
        const auto& mask=m.centre.team[team].scoringMinutes;
        if(!(mask[minute/32]&(1u<<(minute%32)))) continue;
        const float markX=margin+13+(leftW-26)*(minute+.5f)/90.f;
        const float markY=feedY+(team==0?7.f:15.f);
        c.draw->AddCircleFilled(c.pt(markX,markY),3.3f*scale,colours[team]);
        if(ImGui::IsMouseHoveringRect(c.pt(markX-4,markY-4),c.pt(markX+4,markY+4)))
            ImGui::SetTooltip("%s  ·  Gol  %u′",names[team],minute+1);
    }
    c.text(margin+13,feedY+20,"Maç anlatımı",18,light,strong_);
    if(m.centre.available) for(unsigned i=0;i<std::min(2u,m.centre.recentCount);++i) {
        const auto& e=m.centre.recent[i]; const float y=feedY+49+22*i;
        c.text(margin+14,y,clockText(e.tick),14,muted,strong_);
        c.rect(margin+60,y+3,2,12,e.player<0?lime:colours[e.player/teamSize]);
        c.text(margin+71,y-1,incident(e),16,i==0?light:muted,body_);
    } else c.text(margin+13,feedY+49,"Olay verisi yayınlanmıyor",15,muted,body_);

    c.rect(sideX,top,sideW,H-margin-top,panel,5);
    const float x=sideX+14, usable=sideW-28;
    const float tabW=usable/3;
    constexpr std::array tabs{"Analiz","Kadro","Olaylar"};
    for(int i=0;i<3;++i) {
        const float xx=x+i*tabW;
        ImGui::SetCursorScreenPos(c.pt(xx,top+4));
        if(ImGui::InvisibleButton(tabs[i],c.pt(tabW,33))) panel_=i;
        c.text(xx+tabW/2,top+10,tabs[i],17,panel_==i?light:muted,strong_,.5f);
        if(panel_==i) c.rect(xx,top+36,tabW,2,lime);
    }
    c.rect(x,top+38,usable,1,line);
    float y=top+52;
    if(panel_==0) {
        c.text(x,y,"Maç analizi",25,light,display_); y+=38;
        const auto& a=m.centre.team[0]; const auto& b=m.centre.team[1];
        const auto metric=[&](const char* label,unsigned home,unsigned away,bool percent=false,bool available=true) {
            std::string left=available?std::to_string(home)+(percent?"%":""):"–";
            std::string right=available?std::to_string(away)+(percent?"%":""):"–";
            c.text(x,y,left,17,blue,strong_); c.text(x+usable/2,y,label,15,light,body_,.5f); c.text(x+usable,y,right,17,coral,strong_,1);
            const float length=usable-3; c.rect(x,y+23,usable,3,line);
            if(available && (home||away)) {
                const float split=length*home/(home+away);
                c.rect(x,y+23,split,3,blue);
                c.rect(x+split+3,y+23,length-split,3,coral);
            }
            y+=std::min(42.f,(H-top-241.f)/7.f);
        };
        const auto sum=a.possessionTicks+b.possessionTicks;
        const auto share=sum?static_cast<unsigned>(std::lround(100.*a.possessionTicks/sum)):0u;
        metric("Topla oynama",share,sum?100-share:0,true,sum>0 && m.centre.available);
        metric("Şut",m.score.shots[0],m.score.shots[1]);
        metric("İsabetli şut",a.onTarget,b.onTarget,false,m.centre.available);
        metric("Başarılı pas",a.completed,b.completed,false,m.centre.available);
        metric("Top kapma",a.tackles,b.tackles,false,m.centre.available);
        metric("Ofsayt",a.offsides,b.offsides,false,m.centre.available);
        metric("Korner",a.corners,b.corners,false,m.centre.available);
    } else if(panel_==1) {
        const float half=(usable-5)/2;
        if(c.button(x,y,half,29,"##home",names[0],squadSide_==0)) squadSide_=0;
        if(c.button(x+half+5,y,half,29,"##away",names[1],squadSide_==1)) squadSide_=1;
        c.text(x+usable-18,y+31,"Enerji",12,muted,body_,1);
        y+=46;
        const float row=std::min(30.f,(H-margin-91-y)/11);
        for(int i=0;i<teamSize;++i) {
            ImGui::PushID(i); ImGui::SetCursorScreenPos(c.pt(x,y));
            if(ImGui::InvisibleButton("player",c.pt(usable,row))) result.player=i+squadSide_*teamSize;
            if(ImGui::IsItemHovered()) c.rect(x,y,usable,row,panel2,3);
            ImGui::PopID(); c.text(x+7,y+2,std::to_string(i+1),15,colours[squadSide_],strong_);
            c.text(x+36,y+2,roleText(i+squadSide_*teamSize),15,light,body_);
            if(m.energy) {
                const float energy=(*m.energy)[i+squadSide_*teamSize];
                c.rect(x+usable-70,y+8,26,3,line);
                c.rect(x+usable-70,y+8,26*energy/100.f,3,energy<35.f?coral:lime);
                c.text(x+usable-18,y+1,std::to_string(std::lround(energy)),15,light,strong_,1);
            } else c.text(x+usable-18,y+1,"–",15,muted,body_,1);
            c.text(x+usable-8,y+1,"›",16,muted,strong_,1); y+=row;
        }
    } else {
        c.text(x,y,"Önemli anlar",24,light,display_); y+=38;
        if(!m.centre.available) c.text(x,y,"Olay verisi yayınlanmıyor",15,muted,body_);
        for(unsigned i=0;i<m.centre.recentCount && y+33<H-margin-91;++i) {
            const auto& e=m.centre.recent[i];
            c.text(x,y,clockText(e.tick),12,e.player<0?lime:colours[e.player/teamSize],strong_);
            c.text(x,y+14,incident(e),15,light,body_); y+=38;
        }
    }
    y=H-margin-79; c.rect(x,y,usable,1,line);
    c.text(x,y+8,"Oyun anlayışı",17,light,strong_); c.text(x+usable,y+11,abbreviations[0],12,blue,strong_,1);
    const float btn=(usable-8)/3;
    constexpr std::array mentalities{"Temkinli","Dengeli","Hücum"};
    constexpr std::array commands{ScreenCommand::cautious,ScreenCommand::balanced,ScreenCommand::attacking};
    for(int i=0;i<3;++i) if(c.button(x+i*(btn+4),y+35,btn,31,mentalities[i],mentalities[i],
        m.centre.available && static_cast<int>(m.centre.homeMentality)==i,!viewer&&!finished)) result.command=commands[i];
    ImGui::End(); ImGui::PopStyleVar(2);
    return result;
}
void MatchScreen::present() { ImGui::Render(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); }
}
