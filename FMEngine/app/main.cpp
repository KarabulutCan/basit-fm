#include <match.hpp>
#include "player_card.hpp"
#include "match_screen.hpp"
#include <player_inference.hpp>
#include <pitch_renderer.hpp>
#include <match_audio.hpp>
#include <broadcast.hpp>
#include <input.hpp>
#include <input/windows_input.hpp>
#include <Xinput.h>
#include <messages.hpp>
#include <shellapi.h>
#include <windowsx.h>
#include <chrono>
#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <optional>
#include <thread>

namespace {
enum class Command { pause, speed, skip, mute, diagnostics, quit };

LRESULT CALLBACK events(HWND window, UINT msg, WPARAM key, LPARAM info) {
    fm::app::MatchScreen::message(window,msg,key,info);
    if(msg==WM_GETMINMAXINFO) {
        auto* limits=reinterpret_cast<MINMAXINFO*>(info);
        limits->ptMinTrackSize={760,520};
        return 0;
    }
    auto* input=reinterpret_cast<fm::engine::Input*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(msg==WM_CLOSE) { PostQuitMessage(0); return 0; }
    if(input && fm::engine::windowInput(*input,msg,key,info)) return 0;
    return DefWindowProcW(window,msg,key,info);
}

std::optional<std::filesystem::path> configure(fm::Broadcast& network) {
    int count=0;
    auto argv=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!argv) throw std::runtime_error("Cannot read command line");
    std::vector<std::wstring> args(argv,argv+count);
    LocalFree(argv);
    std::optional<std::filesystem::path> roster;
    auto flag=std::find(args.begin()+1,args.end(),L"--roster");
    if(flag!=args.end()) {
        if(flag+1==args.end()) throw std::invalid_argument("Missing --roster file");
        roster=*(flag+1);
        args.erase(flag,flag+2);
    }
    if(args.size()==1) return roster;
    if(args.size()!=4 || (args[1]!=L"--host" && args[1]!=L"--join"))
        throw std::invalid_argument("Usage: \"Basit FM.exe\" [--host|--join IPv4 port] [--roster file]");
    if(args[2].find_first_not_of(L"0123456789.")!=std::wstring::npos)
        throw std::invalid_argument("Invalid IPv4 address");
    std::string ip;
    for(auto c:args[2]) ip.push_back(static_cast<char>(c));
    if(args[3].empty() || args[3].find_first_not_of(L"0123456789")!=std::wstring::npos)
        throw std::invalid_argument("Invalid port");
    const auto port=std::stoul(args[3]);
    if(port==0 || port>65535) throw std::invalid_argument("Port must be 1..65535");
    if(args[1]==L"--host") network.host(ip,static_cast<std::uint16_t>(port));
    else {
        if(roster) throw std::invalid_argument("Spectators use the host roster");
        network.join(ip,static_cast<std::uint16_t>(port));
    }
    return roster;
}

std::filesystem::path gameAssets() {
    std::wstring executable(32768,L'\0');
    const DWORD length=GetModuleFileNameW(nullptr,executable.data(),static_cast<DWORD>(executable.size()));
    if(!length || length>=executable.size()) throw std::runtime_error("Cannot locate executable");
    executable.resize(length);
    return std::filesystem::path(executable).parent_path()/"assets";
}

fm::PlayerRoster loadRoster(std::optional<std::filesystem::path> path,std::uint32_t seed) {
    if(!path) {
        path=gameAssets()/"starting_roster.csv";
        if(!std::filesystem::exists(*path)) return fm::generateRoster(seed);
    }
    std::ifstream in(*path);
    if(!in) throw std::runtime_error("Cannot open roster file");
    return fm::readRoster(in);
}

std::wstring caption(const fm::MatchState& state,bool paused,int speed,bool silent,bool viewer) {
    const unsigned seconds=state.ticks/fm::ticksPerSecond;
    constexpr const wchar_t* labels[]={L"İlk yarı",L"Devre arası",L"İkinci yarı",L"Maç bitti"};
    wchar_t result[256]{};
    std::swprintf(result,256,L"Basit FM  |  Başkent FK %u - %u Kartal SK  |  %02u:%02u  %ls",
        state.score.goals[0],state.score.goals[1],seconds/60,seconds%60,
        paused?L"Duraklatıldı":labels[static_cast<unsigned>(state.phase)]);
    if(viewer) return result;
    return std::wstring(result)+L"  |  "+std::to_wstring(speed)+L"x  |  Ses "+(silent?L"kapalı":L"açık");
}
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int show) {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        fm::Broadcast network;
        const auto rosterPath=configure(network);
        const auto seed=std::random_device{}();
        fm::Match match(fm::MatchMode::autonomous,seed,
            network.watching() ? fm::generateRoster(seed) : loadRoster(rosterPath,seed));
        const auto profiles=match.profiles();
        std::optional<fm::llm::PlayerInference> inference;
        if(!network.watching()) inference.emplace();
        std::array<std::uint32_t,2*fm::teamSize> nextObservation{};
        std::array<bool,2*fm::teamSize> previouslyNear{};
        int previousOwner=-1;
        std::uint32_t observedRestart=0;
        fm::MatchAudio audio;
        fm::engine::Input input;
        fm::engine::Controller controller;
        fm::engine::CommandQueue<Command> commands;
        fm::Surface surface(events,1200,780,L"Basit FM");
        fm::assets::Cache<std::vector<fm::Vertex>> meshes;
        fm::PitchRenderer renderer(meshes);
        fm::app::PlayerCard playerCard;
        const HWND window=surface.window();
        fm::app::MatchScreen screen(window,gameAssets());
        const fm::MatchState waiting{};
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&input));
        ShowWindow(window,show);
        using Clock=std::chrono::steady_clock;
        auto last=Clock::now();
        std::size_t heard=0;
        std::optional<fm::MatchEvent> lastBroadcastEvent;
        std::wstring lastTitle;
        bool paused=false, diagnostics=false;
        int speed=1;
        for(;;) {
            input.beginFrame();
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if(msg.message==WM_QUIT) return 0;
                TranslateMessage(&msg); DispatchMessageW(&msg);
            }
            if(input.pressed(VK_ESCAPE)) commands.push(Command::quit);
            if(input.pressed('M')) commands.push(Command::mute);
            if(input.pressed(VK_F3)) commands.push(Command::diagnostics);
            const auto& pad=controller.poll();
            if(!network.watching()) {
                if(input.pressed(VK_SPACE) || (GetForegroundWindow()==window && pad.pressed(XINPUT_GAMEPAD_A)))
                    commands.push(Command::pause);
                if(input.pressed('H') || (GetForegroundWindow()==window && pad.pressed(XINPUT_GAMEPAD_Y)))
                    commands.push(Command::speed);
                if(input.pressed('F')) commands.push(Command::skip);
            }
            const auto frame=Clock::now();
            auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(frame-last);
            const auto frameMillis=std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
            last=frame;
            for(auto command:commands.take()) {
                switch(command) {
                case Command::quit: return 0;
                case Command::mute: audio.setMuted(!audio.muted()); break;
                case Command::diagnostics: diagnostics=!diagnostics; break;
                case Command::speed: speed=speed==1?8:1; break;
                case Command::pause:
                    if(match.state().phase==fm::Phase::halfTime) { match.startSecondHalf(); paused=false; }
                    else if(match.state().phase!=fm::Phase::fullTime) { paused=!paused; match.setPaused(paused); }
                    elapsed={}; break;
                case Command::skip:
                    if(!paused && (match.state().phase==fm::Phase::firstHalf || match.state().phase==fm::Phase::secondHalf)) {
                        match.advance(fm::halfTicks);
                        heard=match.events().size()-1; // Play only the boundary whistle after fast-forward.
                        elapsed={};
                    }
                    break;
                }
            }
            const bool hidden=IsIconic(window)!=FALSE;
            if(hidden && !network.hosting() && !network.watching()) {
                WaitMessage(); last=Clock::now(); continue;
            }
            if(!network.watching()) {
                match.update(elapsed*speed);
                const auto& clock=match.world().ctx().get<fm::ecs::MatchClock>();
                if(clock.running() && !paused) {
                    for(const auto& proposal:inference->take()) match.applyPlan(proposal);
                    if(clock.restart!=observedRestart) {
                        for(unsigned i=0;i<nextObservation.size();++i)
                            nextObservation[i]=clock.ticks+((i*7)%(2*fm::teamSize))*8;
                        previouslyNear.fill(false);
                        previousOwner=-1;
                        observedRestart=clock.restart;
                    }
                    const auto& state=match.state();
                    const auto* held=std::get_if<fm::Possession>(&state.control);
                    const int owner=held?held->owner:-1;
                    for(int i=0;i<2*fm::teamSize;++i) {
                        const float dx=state.ball.x-state.players[i].x,dy=state.ball.y-state.players[i].y;
                        const bool nearBall=dx*dx+dy*dy<49.f;
                        if(clock.ticks>=nextObservation[i] || (nearBall && !previouslyNear[i]) || (owner==i && owner!=previousOwner)) {
                            inference->submit(match.observe(i));
                            nextObservation[i]=clock.ticks+(nearBall?5:12)*fm::ticksPerSecond+(i*17)%fm::ticksPerSecond;
                        }
                        previouslyNear[i]=nearBall;
                    }
                    previousOwner=owner;
                }
                const auto journal=match.events();
                while(heard<journal.size()) audio.onEvent(journal[heard++].kind);
            }
            network.update(match.state(),&profiles);
            const auto& state=network.watching()?(network.remote()?*network.remote():waiting):match.state();
            const bool displayPaused=network.watching()?state.centre.paused:paused;
            if(network.watching() && state.centre.recentCount>0) {
                const auto& recent=state.centre.recent;
                if(lastBroadcastEvent && recent.front()!=*lastBroadcastEvent) {
                    unsigned fresh=0;
                    while(fresh<state.centre.recentCount && recent[fresh]!=*lastBroadcastEvent && recent[fresh].tick>=lastBroadcastEvent->tick) ++fresh;
                    while(fresh) audio.onEvent(recent[--fresh].kind);
                }
                lastBroadcastEvent=recent.front();
            }
            auto title=caption(state,displayPaused,speed,audio.muted()||!audio.available(),network.watching());
            if(network.watching()) title+=network.connected()?L"  |  İzleyici":L"  |  Bağlantı kesildi";
            if(network.hosting()) title+=L"  |  İzleyici sayısı "+std::to_wstring(network.viewers());
            if(diagnostics) {
                const auto us=std::chrono::duration_cast<std::chrono::microseconds>(match.diagnostics().lastUpdate).count();
                title+=L"  |  tick "+std::to_wstring(state.ticks)+L" · sim "+std::to_wstring(us)+
                       L" µs · kare "+std::to_wstring(frameMillis)+L" ms";
                if(inference) title+=L" · Qwen kararları "+std::to_wstring(match.planHistory().size());
                if(const auto* stats=network.traffic(); stats && stats->roundTrip) {
                    title+=L" · RTT "+std::to_wstring(std::chrono::duration_cast<std::chrono::milliseconds>(*stats->roundTrip).count())+
                        L" ms · RX "+std::to_wstring(stats->bytesReceived)+L" B";
                }
            }
            if(title!=lastTitle) { SetWindowTextW(window,title.c_str()); lastTitle=title; }
            if(!hidden) {
                RECT area{}; GetClientRect(window,&area);
                const auto ui=screen.compose(state,displayPaused,speed,audio.muted()||!audio.available(),network.watching(),network.connected(),
                                             !network.watching() || network.remote().has_value());
                using fm::app::ScreenCommand;
                switch(ui.command) {
                case ScreenCommand::pause: commands.push(Command::pause); break;
                case ScreenCommand::speed: commands.push(Command::speed); break;
                case ScreenCommand::mute: commands.push(Command::mute); break;
                case ScreenCommand::skip: commands.push(Command::skip); break;
                case ScreenCommand::cautious: match.setHomeMentality(fm::Mentality::cautious); break;
                case ScreenCommand::balanced: match.setHomeMentality(fm::Mentality::balanced); break;
                case ScreenCommand::attacking: match.setHomeMentality(fm::Mentality::attacking); break;
                case ScreenCommand::none: break;
                }
                if(ui.player>=0) {
                    const auto* roster=network.watching() ? (network.remoteRoster() ? &*network.remoteRoster() : nullptr) : &profiles;
                    const int slot=ui.player;
                    if(roster) {
                        std::optional<fm::PlayerObservation> observation;
                        if(inference) observation=match.observe(slot);
                        playerCard.show(window,slot,(*roster)[slot],observation,state);
                    }
                }
                renderer.draw(state,ui.pitch,area.bottom);
                playerCard.refreshEnergy(state);
                screen.present();
                surface.present();
            }
            std::this_thread::sleep_until(frame+std::chrono::microseconds(16667));
        }
    } catch(const std::exception& e) {
        MessageBoxA(nullptr,e.what(),"Basit FM",MB_OK|MB_ICONERROR);
        return 1;
    }
}
