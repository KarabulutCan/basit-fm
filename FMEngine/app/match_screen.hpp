#pragma once
#include <player_profile.hpp>
#include <camera.hpp>
#include <windows.h>
#include <filesystem>

struct ImFont;
namespace fm::app {
enum class ScreenCommand { none, pause, speed, mute, skip, cautious, balanced, attacking };
struct ScreenFrame {
    Viewport pitch{};
    ScreenCommand command=ScreenCommand::none;
    int player=-1;
};
class MatchScreen {
public:
    MatchScreen(HWND window,const std::filesystem::path& assets);
    ~MatchScreen();
    MatchScreen(const MatchScreen&)=delete;
    MatchScreen& operator=(const MatchScreen&)=delete;
    ScreenFrame compose(const MatchState& state,bool paused,int speed,bool silent,bool viewer,bool connected,bool hasFrame=true,const PlayerRoster* roster=nullptr);
    void present();
    static void message(HWND window,UINT message,WPARAM key,LPARAM info);
private:
    ImFont *body_{}, *strong_{}, *display_{};
    int panel_=0, squadSide_=0;
};
}
