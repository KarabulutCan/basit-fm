#include <match.hpp>
#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc,char** argv) {
    try {
        if(argc!=2) throw std::invalid_argument("Expected the starting roster");
        std::ifstream input(argv[1]);
        const auto roster=fm::readRoster(input);
        unsigned shots=0, goals=0, corners=0, offsides=0, passes=0, tackles=0, firstTouchShots=0;
        unsigned crosses=0,metCrosses=0,crossShots=0;
        constexpr std::array seeds{3u,12u,20u,37u,51u,84u,107u,191u};
        for(auto seed:seeds) {
            fm::Match match(fm::MatchMode::autonomous,seed,roster);
            match.advance(fm::halfTicks);
            match.startSecondHalf();
            match.advance(fm::halfTicks);
            const auto& state=match.state();
            const auto journal=match.events();
            for(std::size_t i=0;i<journal.size();++i) if(journal[i].kind==fm::EventKind::cross) {
                ++crosses;
                if(i+1<journal.size() && journal[i+1].kind==fm::EventKind::passReceived &&
                   journal[i+1].player==journal[i].other) {
                    ++metCrosses;
                    if(i+2<journal.size() && journal[i+2].kind==fm::EventKind::shotTaken &&
                       journal[i+2].player==journal[i].other && journal[i+2].tick-journal[i+1].tick<=2*fm::ticksPerSecond) ++crossShots;
                }
            }
            for(std::size_t i=1;i<journal.size();++i) {
                const auto& touch=journal[i-1];
                const auto& shot=journal[i];
                if(touch.kind==fm::EventKind::passReceived && shot.kind==fm::EventKind::shotTaken &&
                   shot.player==touch.player && shot.tick-touch.tick<=3*fm::ticksPerSecond/4) ++firstTouchShots;
            }
            for(int side=0;side<2;++side) {
                shots+=state.score.shots[side]; goals+=state.score.goals[side];
                const auto& t=state.centre.team[side];
                corners+=t.corners; offsides+=t.offsides; passes+=t.passes; tackles+=t.tackles;
            }
            std::cout<<seed<<"  "<<state.score.goals[0]<<'-'<<state.score.goals[1]<<"  shots "
                     <<state.score.shots[0]<<'-'<<state.score.shots[1]<<'\n';
        }
        std::cout<<"means: goals "<<double(goals)/seeds.size()<<" shots "<<double(shots)/seeds.size()
                 <<" corners "<<double(corners)/seeds.size()<<" offsides "<<double(offsides)/seeds.size()
                 <<" passes "<<double(passes)/seeds.size()<<" tackles "<<double(tackles)/seeds.size()
                 <<"; shots within 0.75 s of receiving a pass: "<<firstTouchShots<<'\n';
        std::cout<<"Crosses: "<<crosses<<", received: "<<metCrosses<<", followed by a shot within 2 s: "<<crossShots<<'\n';
        if(crosses<seeds.size() || metCrosses==0 || crossShots==0 ||
           goals<seeds.size() || goals>5*seeds.size() || shots<12*seeds.size() || shots>40*seeds.size() ||
           corners==0 || offsides==0)
            throw std::runtime_error("Regression in chance creation, conversion or restart coverage");
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
