#include <match.hpp>
#include <systems.hpp>
#include <cmath>
#include <algorithm>
#include <bitset>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace fm;
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void rejected(const std::string& csv) {
    std::istringstream input(csv);
    try { readRoster(input); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid roster accepted");
}
void formationAndPersistence() {
    const auto roster=generateRoster(17);
    check(roster==generateRoster(17) && roster!=generateRoster(18),"Seeded generation failed");
    for (int i=0;i<2*teamSize;++i) {
        const auto& skill=roster[i].ratings;
        switch(startingRole(i%teamSize)) {
        case Role::goalkeeper: check(skill[Attribute::goalkeeping]>skill[Attribute::finishing],"Goalkeeper profile"); break;
        case Role::fullback: check(skill[Attribute::crossing]>skill[Attribute::finishing],"Fullback profile"); break;
        case Role::centreBack: check(skill[Attribute::marking]>skill[Attribute::dribbling],"Centre-back profile"); break;
        case Role::centralMidfielder: check(skill[Attribute::passing]>skill[Attribute::finishing],"Midfield profile"); break;
        case Role::wideMidfielder: check(skill[Attribute::crossing]>skill[Attribute::marking],"Wide profile"); break;
        case Role::striker: check(skill[Attribute::finishing]>skill[Attribute::marking],"Striker profile"); break;
        }
    }
    Match match(MatchMode::manual,99,roster);
    match.advance(halfTicks);
    check(match.startSecondHalf(),"No second half");
    std::bitset<2*teamSize> seen;
    match.world().view<const ecs::Player,const PlayerProfile>().each(
        [&](const ecs::Player& player,const PlayerProfile& profile) {
            check(profile==roster[player.rosterIndex()].ratings,"Player profile changed");
            seen.set(player.rosterIndex());
        });
    check(seen.all(),"Missing ECS profile");
}
void importAndSimulation() {
    auto roster=generateRoster(44);
    std::array<int,attributeCount> extremes{};
    extremes.fill(100);
    roster[0].ratings=PlayerProfile(extremes);
    extremes.fill(0);
    roster[9].ratings=PlayerProfile(extremes);
    std::ostringstream out;
    writeRoster(out,roster);
    const auto csv=out.str();
    std::istringstream input(csv);
    check(readRoster(input)==roster,"Roster round trip changed ratings");
    std::ostringstream oldFile;
    writeRoster(oldFile,roster,RosterFormat::classic);
    std::istringstream legacy(oldFile.str()),again(oldFile.str());
    const auto upgraded=readRoster(legacy);
    check(upgraded==readRoster(again),"Old roster upgrade is not repeatable");
    std::ostringstream preserved;
    writeRoster(preserved,upgraded,RosterFormat::classic);
    check(preserved.str()==oldFile.str(),"Old ratings changed in migration");
    check(upgraded[4].ratings.initialEnergy()>0 && upgraded[1]!=upgraded[4],"Missing physical defaults");
    const auto first=csv.find('\n')+1;
    const auto second=csv.find('\n',first)+1;
    const auto rating=csv.find(",100",first)+1;
    for (auto invalid:{"101","-1","256","0.1","true","","80,1"}) {
        auto bad=csv; bad.replace(rating,3,invalid); rejected(bad);
    }
    rejected(csv.substr(0,second));
    rejected(csv+csv.substr(first,second-first));
    auto wrongRole=csv; wrongRole.replace(first+2,10,"striker"); rejected(wrongRole);
    for(int value:{-1,101,256}) {
        extremes[0]=value;
        bool failed=false;
        try { PlayerProfile invalid(extremes); } catch(const std::invalid_argument&) { failed=true; }
        check(failed,"Unchecked profile construction");
    }
    Match low(MatchMode::manual,1,roster);
    extremes.fill(0);
    extremes[static_cast<unsigned>(Attribute::passing)]=100;
    roster[9].ratings=PlayerProfile(extremes);
    Match high(MatchMode::manual,1,roster);
    check(low.passTo(6) && high.passTo(6),"Pass setup failed");
    for(int tick=0;tick<360 && std::holds_alternative<Possession>(low.state().control);++tick) {low.advance();high.advance();}
    check(std::holds_alternative<Pass>(low.state().control) && std::holds_alternative<Pass>(high.state().control),"Pass not kicked");
    check(high.state().ball.x<low.state().ball.x,"Passing skill had no effect on flight");
}
void identityAcrossLineups() {
    auto roster=generateRoster(47);
    std::ostringstream historic;
    writeRoster(historic,roster,RosterFormat::physical);
    std::istringstream legacy(historic.str());
    const auto imported=readRoster(legacy);
    for(int i=0;i<2*teamSize;++i)
        check(imported[i].ratings==roster[i].ratings && imported[i].id!=0,"20-rating roster lost identity or ratings");

    Match first(MatchMode::autonomous,37,roster);
    auto old=first.observe(9);
    std::swap(roster[0],roster[9]);
    roster[4].role=Role::wideMidfielder;
    std::ostringstream file;
    writeRoster(file,roster);
    std::istringstream saved(file.str());
    auto restored=readRoster(saved);
    Match next(MatchMode::autonomous,37,restored);
    check(next.profiles()==roster && next.observe(0).id==old.id && next.observe(9).role==Role::goalkeeper &&
          next.observe(4).role==Role::wideMidfielder,"Identity or role changed with the lineup");
    check(next.state().players[9]==first.state().players[0] &&
          std::get<Possession>(next.state().control).owner==0,"Formation placement depended on shirt order");
    check(!next.applyPlan({9,old.tick,old.restart,{OnBall::pass,Support::hold,Defending::cover},old.id}),
          "Previous occupant's plan applied to the new player");
    const auto current=next.observe(0);
    check(next.applyPlan({0,current.tick,current.restart,current.current,current.id}),"Current player's plan rejected");
    next.advance(1200);
    auto bad=roster;
    bad[4].id=bad[0].id;
    try { Match invalid(MatchMode::manual,1,bad); } catch(const std::invalid_argument&) { return; }
    throw std::runtime_error("Duplicate player IDs accepted");
}
void physicalMovement() {
    std::array<int,attributeCount> values;
    values.fill(60);
    values[physicalStart]=76;
    check(std::abs(PlayerProfile(values).initialEnergy()-63.2f)<.001f,"Physical mean lost precision");
    std::fill(values.begin()+physicalStart,values.end(),0);
    check(PlayerProfile(values).initialEnergy()==0,"Minimum energy");
    std::fill(values.begin()+physicalStart,values.end(),100);
    check(PlayerProfile(values).initialEnergy()==100,"Maximum energy");
    auto run=[](Attribute varied,int rating,float reserve,unsigned ticks,bool reverse=false) {
        std::array<int,attributeCount> scores;
        scores.fill(60); scores[static_cast<unsigned>(varied)]=rating;
        entt::registry world;
        const auto e=world.create();
        const auto& profile=world.emplace<PlayerProfile>(e,scores);
        auto& fitness=world.emplace<ecs::Fitness>(e,profile);
        fitness.energy*=reserve;
        const double before=fitness.energy;
        auto& pos=world.emplace<ecs::Position>(e,Point{0,0});
        auto& target=world.emplace<ecs::FormationTarget>(e,Point{24,0});
        for(unsigned i=0;i<ticks;++i) systems::returnToFormation(world);
        if(reverse) {
            const auto beforeTurn=pos.metres;
            target.metres={0,0};systems::returnToFormation(world);
            check(pos.metres.x>beforeTurn.x && pos.metres.y!=beforeTurn.y,"A running player reversed velocity in one tick");
        }
        return std::array<double,3>{pos.metres.x,fitness.speed,before-fitness.energy};
    };
    check(run(Attribute::pace,95,1,100)[0]>run(Attribute::pace,15,1,100)[0],"Pace did not affect distance");
    check(run(Attribute::acceleration,95,1,5)[0]>run(Attribute::acceleration,15,1,5)[0],"Acceleration did not affect first steps");
    check(run(Attribute::agility,95,1,90,true)[1]>run(Attribute::agility,15,1,90,true)[1],"Agility did not preserve turning speed");
    const auto fit=run(Attribute::pace,80,1,120),tired=run(Attribute::pace,80,.2f,120);
    check(tired[0]<fit[0] && tired[1]<fit[1] && fit[2]>0,"Fatigue did not slow the same runner");
    const auto durable=run(Attribute::stamina,90,1,800),fragile=run(Attribute::stamina,10,1,800);
    check(durable[0]==24 && fragile[0]==24 && durable[2]<fragile[2],"Stamina did not reduce cost per metre");
    check(durable==run(Attribute::stamina,90,1,1000),"Standing still cost energy");
    check(run(Attribute::stamina,60,0,120)[2]==0,"Energy below zero");
}
void playSavedRoster(const char* path) {
    std::ifstream input(path);
    const auto roster=readRoster(input);
    Match first(MatchMode::autonomous,37,roster), replay(MatchMode::autonomous,37,roster);
    for(int i=0;i<2*teamSize;++i)
        check(first.state().energy->at(i)==roster[i].ratings.initialEnergy(),"Initial lineup energy mismatch");
    for (int half=0; half<2; ++half) {
        first.advance(halfTicks);
        replay.advance(halfTicks/2);
        replay.advance(halfTicks-halfTicks/2);
        check(first.state().energy==replay.state().energy,"Frame rate changed energy");
        if (half==0) {
            const auto interval=first.state().energy;
            first.advance(7200);
            check(first.state().energy==interval && first.startSecondHalf() && replay.startSecondHalf(),"Saved roster interval");
            check(first.state().energy==interval,"Half-time reset player energy");
        }
    }
    check(first.state().phase==Phase::fullTime && first.profiles()==roster,"Saved roster match incomplete");
    check(first.state().score.shots[0]>0 && first.state().score.shots[1]>0,"No attacking play");
    check(first.state().score==replay.state().score && std::ranges::equal(first.events(),replay.events()),"Saved roster replay differs");
    for(int i=0;i<2*teamSize;++i) {
        const auto remaining=first.state().energy->at(i);
        check(remaining>=0.f && remaining<roster[i].ratings.initialEnergy() && remaining==first.observe(i).energy,"Unpublished or invalid match fatigue");
    }
    std::cout<<"After 90 min: GK "<<roster[0].ratings.initialEnergy()<<" -> "<<first.state().energy->at(0)
             <<", home #10 "<<roster[9].ratings.initialEnergy()<<" -> "<<first.state().energy->at(9)<<'\n';
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2) playSavedRoster(argv[1]);
        else { formationAndPersistence(); importAndSimulation(); identityAcrossLineups(); physicalMovement(); }
    }
    catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
