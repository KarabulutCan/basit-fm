#include <match.hpp>
#include <football.hpp>
#include <algorithm>
#include <iostream>
#include <stdexcept>
namespace {
void check(bool value,const char* description){if(!value)throw std::runtime_error(description);}
void shots(float y,fm::EventKind expected) {
    fm::Match match;
    check(match.shootAt(y) && !match.shootAt(y),"Duplicate shot");
    match.advance(240);
    const auto events=match.events();
    check(std::count_if(events.begin(),events.end(),[&](auto e){return e.kind==expected;})==1,"Missing shot outcome");
    check(match.state().score.shots[0]==1 && match.state().score.goals[0]==(expected==fm::EventKind::goal?1u:0u),
          "Score mismatch");
    check(match.state().centre.team[0].onTarget==(expected==fm::EventKind::goalKick?0u:1u),"Incorrect shot on target");
    if(expected==fm::EventKind::goalKick) {
        check(match.state().centre.restart==fm::Restart::goalKick && match.state().ball.x>=fm::pitchLength-5.5f,"Goal kick spot");
        check(match.passTo(fm::teamSize+4),"Restart rejected pass");
        for(int i=0;i<240 && match.state().centre.restart!=fm::Restart::openPlay;++i) match.advance();
        check(match.state().centre.restart==fm::Restart::openPlay,"Restart did not release ball");
    }
}
void offsideLine() {
    std::array<fm::Point,fm::teamSize> defenders{};
    defenders[0].x=102; defenders[1].x=77;
    check(!fm::football::offsideAtPass(1,{73,0},{77,68},defenders),"Level with second last opponent");
    check(fm::football::offsideAtPass(1,{73,0},{77.1f,68},defenders),"Beyond second last opponent");
    check(!fm::football::offsideAtPass(1,{80,0},{78,68},defenders),"Behind ball");
    defenders.fill({12,0});
    check(!fm::football::offsideAtPass(1,{40,0},{52.5f,20},defenders),"Halfway line");
    defenders.fill({96,0}); defenders[0].x=3; defenders[1].x=28;
    check(fm::football::offsideAtPass(-1,{30,0},{27,12},defenders) &&
          !fm::football::offsideAtPass(-1,{30,0},{28,12},defenders),"Opposite direction");
}
void mentalityChangesShape() {
    fm::Match cautious(fm::MatchMode::autonomous,37),attacking(fm::MatchMode::autonomous,37);
    check(cautious.setHomeMentality(fm::Mentality::cautious) && attacking.setHomeMentality(fm::Mentality::attacking),"Rejected match instruction");
    cautious.advance(100); attacking.advance(100);
    check(cautious.state().centre.homeMentality==fm::Mentality::cautious && attacking.state().centre.homeMentality==fm::Mentality::attacking,"Missing match instruction");
    check(cautious.state().players!=attacking.state().players,"Mentality had no effect on team shape");
}
}
int main() {
    try {
        offsideLine();
        mentalityChangesShape();
        shots(34,fm::EventKind::save); shots(37.4f,fm::EventKind::goal); shots(42,fm::EventKind::goalKick);
        fm::Match batches(fm::MatchMode::autonomous,37),frames(fm::MatchMode::autonomous,37);
        for(int half=0;half<2;++half) {
            batches.advance(fm::halfTicks+200);
            while(frames.state().phase==(half?fm::Phase::secondHalf:fm::Phase::firstHalf))
                frames.update(std::chrono::milliseconds(79));
            check(std::ranges::equal(batches.events(),frames.events()),"Frame rate changed match events");
            check(batches.state().players==frames.state().players && batches.state().score==frames.state().score && batches.state().centre==frames.state().centre &&
                  batches.state().ball==frames.state().ball,"Frame rate changed state");
            if(!half) check(batches.startSecondHalf() && frames.startSecondHalf(),"Interval restart failed");
        }
        const auto count=batches.events().size();
        batches.advance(999); batches.setPaused(false);
        check(batches.events().size()==count && batches.events().back().kind==fm::EventKind::fullTime,"Event after full time");
        const auto& score=batches.state().score;
        check(score.shots[0]>0 && score.shots[1]>0,"A team never attacked");
        const auto& centre=batches.state().centre;
        check(centre.available && centre.recentCount==8 && centre.recent[0]==batches.events().back(),"Timeline mismatch");
        check(centre.team[0].possessionTicks+centre.team[1].possessionTicks<=2*fm::halfTicks,"Duplicated possession");
        for(int i=0;i<2;++i) {
            const auto countKind=[&](fm::EventKind kind) {
                return std::ranges::count_if(batches.events(),[&](const fm::MatchEvent& e){return e.kind==kind && e.player>=0 && e.player/fm::teamSize==i;});
            };
            const auto& team=centre.team[i];
            check(team.passes==countKind(fm::EventKind::passStarted)+countKind(fm::EventKind::cross) && team.completed==countKind(fm::EventKind::passReceived) &&
                  team.corners==countKind(fm::EventKind::corner) && team.offsides==countKind(fm::EventKind::offside) &&
                  team.tackles==countKind(fm::EventKind::tackle),"Team totals differ from journal");
            check(team.completed<=team.passes && score.goals[i]<=team.onTarget && team.onTarget<=score.shots[i],"Impossible stats");
        }
        std::cout<<"Identical 90-minute runs, events="<<count<<" goals="<<score.goals[0]<<"-"<<score.goals[1]
                 <<" shots="<<score.shots[0]<<"-"<<score.shots[1]<<'\n';
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
