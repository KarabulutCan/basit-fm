#pragma once
#include <player_brain.hpp>
#include <windows.h>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <cmath>

namespace fm::app {
class PlayerCard {
public:
    ~PlayerCard() {
        if (IsWindow(window_)) DestroyWindow(window_);
        if (font_) DeleteObject(font_);
    }
    void show(HWND owner, int slot, const RosterPlayer& entry,const std::optional<PlayerObservation>& observation,const MatchState& state) {
        const auto& profile=entry.ratings;
        if (!IsWindow(window_)) create(owner);
        slot_=slot; initial_=static_cast<int>(std::lround(profile.initialEnergy()*10)); shownEnergy_=-2;
        const std::wstring title = std::wstring(slot < teamSize ? L"Ev" : L"Konuk") + L" · " +
            std::to_wstring(slot % teamSize + 1) + L" · " + std::wstring(roleLabel(entry.role));
        SetWindowTextW(window_, title.c_str());
        columns_={};
        auto& [leftNames,leftScores,rightNames,rightScores]=columns_;
        auto attributes=[&](std::wstring& names,std::wstring& scores,unsigned begin,unsigned end,const wchar_t* heading) {
            if(!names.empty()) {names+=L"\r\n\r\n"; scores+=L"\r\n\r\n";}
            names+=heading;
            for(unsigned i=begin;i<end;++i) {
                names+=L"\r\n"; names+=attributeNames[i].label;
                scores+=L"\r\n"; scores+=std::to_wstring(profile[static_cast<Attribute>(i)]);
            }
        };
        attributes(leftNames,leftScores,0,technicalCount,L"TEKNİK");
        attributes(rightNames,rightScores,technicalCount,physicalStart,L"KARAKTERİSTİK");
        if(state.energy) attributes(rightNames,rightScores,physicalStart,attributeCount,L"FİZİKSEL");
        if(observation) {
            constexpr std::array ball{L"Pas",L"Top sür",L"Şut"};
            constexpr std::array support{L"Yerini koru",L"Destek ver",L"Koşu yap",L"Geniş oyna"};
            constexpr std::array defence{L"Kademeye gir",L"Markaj yap",L"Pres yap"};
            const auto plan=observation->current;
            leftNames+=observation->modelActive ? L"\r\n\r\nYapay Zeka (QWEN) Kararı" : L"\r\n\r\nPROFİL KARARI";
            leftNames+=L"\r\nTop kendisinde\r\nTakım hücumda\r\nTakım savunmada";
            leftScores+=L"\r\n\r\n\r\n";
            leftScores+=ball.at(static_cast<unsigned>(plan.onBall)); leftScores+=L"\r\n";
            leftScores+=support.at(static_cast<unsigned>(plan.support)); leftScores+=L"\r\n";
            leftScores+=defence.at(static_cast<unsigned>(plan.defending));
        }
        for(size_t i=0;i<columns_.size();++i) SetWindowTextW(controls_[i],columns_[i].c_str());
        refreshEnergy(state);
        RECT anchor{};
        GetWindowRect(window_,&anchor);
        layout(GetDpiForWindow(window_),anchor);
        ShowWindow(window_,SW_SHOWNOACTIVATE);
    }
    void refreshEnergy(const MatchState& state) {
        if(slot_<0 || !IsWindow(window_)) return;
        const int value=state.energy?static_cast<int>(std::lround((*state.energy)[slot_]*10)):-1;
        if(value==shownEnergy_) return;
        shownEnergy_=value;
        const auto decimal=[](int n){return std::to_wstring(n/10)+L","+std::to_wstring(n%10);};
        const auto label=value<0?std::wstring(L"Enerji bilgisi yayınlanmıyor"):
            L"Enerji   "+decimal(value)+L" / 100       Başlangıç   "+decimal(initial_);
        SetWindowTextW(energy_,label.c_str());
    }
private:
    static constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_POPUP;
    static LRESULT CALLBACK onMessage(HWND window,UINT message,WPARAM w,LPARAM l) {
        if(message==WM_NCCREATE) {
            auto* create=reinterpret_cast<CREATESTRUCTW*>(l);
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        if(message==WM_DPICHANGED) {
            auto* card=reinterpret_cast<PlayerCard*>(GetWindowLongPtrW(window,GWLP_USERDATA));
            if(card && card->energy_) {
                card->layout(HIWORD(w),*reinterpret_cast<RECT*>(l));
                return 0;
            }
        }
        if(message==WM_NCDESTROY) {
            auto* card=reinterpret_cast<PlayerCard*>(GetWindowLongPtrW(window,GWLP_USERDATA));
            if(card) {card->window_=nullptr; card->energy_=nullptr;}
        }
        return DefWindowProcW(window,message,w,l);
    }

    void layout(UINT dpi,RECT anchor) {
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromRect(&anchor,MONITOR_DEFAULTTONEAREST),&monitor);
        const auto work=monitor.rcWork;
        const int availableW=work.right-work.left,availableH=work.bottom-work.top;
        HDC dc=GetDC(window_);
        // Use the same font for measurement and every native label. Fit the
        // preferred size to the monitor if the desktop has a short work area.
        int fontPixels=MulDiv(15,dpi,96);
        while(true) {
            HFONT font=CreateFontW(-fontPixels,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            auto old=SelectObject(dc,font);
            auto extent=[&](const wchar_t* text) {
                RECT bounds{};
                DrawTextW(dc,text,-1,&bounds,DT_CALCRECT|DT_NOPREFIX);
                return bounds;
            };
            const auto energy=extent(L"Enerji   100,0 / 100       Başlangıç   100,0");
            std::array<int,4> widths{};
            int height=0;
            for(size_t i=0;i<columns_.size();++i) {
                const auto bounds=extent(columns_[i].c_str());
                widths[i]=bounds.right+2;
                height=std::max(height,static_cast<int>(bounds.bottom));
            }
            SelectObject(dc,old);
            const int pad=fontPixels,gap=std::max(4,fontPixels/2);
            const int contentW=std::max(static_cast<int>(energy.right)+2,widths[0]+widths[1]+widths[2]+widths[3]+2*gap+2*pad);
            const int top=pad+energy.bottom+gap;
            RECT frame{0,0,2*pad+contentW,top+height+pad};
            AdjustWindowRectExForDpi(&frame,style,FALSE,WS_EX_TOOLWINDOW,GetDpiForWindow(window_));
            const int w=frame.right-frame.left,h=frame.bottom-frame.top;
            if((w>availableW || h>availableH) && fontPixels>1) {
                fontPixels=std::max(1,std::min({fontPixels-1,fontPixels*availableW/w,fontPixels*availableH/h}));
                DeleteObject(font);
                continue;
            }
            const int x=std::clamp<int>(anchor.left,work.left,std::max<LONG>(work.left,work.right-w));
            const int y=std::clamp<int>(anchor.top,work.top,std::max<LONG>(work.top,work.bottom-h));
            SetWindowPos(window_,nullptr,x,y,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
            SendMessageW(energy_,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
            MoveWindow(energy_,pad,pad,contentW,energy.bottom,TRUE);
            int left=pad;
            for(size_t i=0;i<controls_.size();++i) {
                SendMessageW(controls_[i],WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
                MoveWindow(controls_[i],left,top,widths[i],height,TRUE);
                left+=widths[i]+(i==1?2*pad:gap);
            }
            if(font_) DeleteObject(font_);
            font_=font;
            break;
        }
        ReleaseDC(window_,dc);
    }
    void create(HWND owner) {
        const auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW cls{};
        cls.lpfnWndProc=onMessage; cls.hInstance=instance;
        cls.lpszClassName=L"FMEnginePlayerCard";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        cls.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
        if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Cannot register player card window");
        const UINT dpi=GetDpiForWindow(owner);
        auto scale=[dpi](int px){return MulDiv(px,dpi,96);};
        RECT parent{}; GetWindowRect(owner,&parent);
        window_=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"",style,parent.left+scale(18),
            parent.top+scale(50),1,1,owner,nullptr,instance,this);
        if (!window_) throw std::runtime_error("Cannot create player card");
        auto column=[&](DWORD alignment) {
            return CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_NOPREFIX|alignment,
                0,0,0,0,window_,nullptr,instance,nullptr);
        };
        energy_=column(SS_LEFT);
        controls_={column(SS_LEFT),column(SS_RIGHT),column(SS_LEFT),column(SS_RIGHT)};
    }
    HWND window_{},energy_{};
    std::array<HWND,4> controls_{};
    std::array<std::wstring,4> columns_;
    HFONT font_{};
    int slot_=-1,initial_=0,shownEnergy_=-2;
};
}
