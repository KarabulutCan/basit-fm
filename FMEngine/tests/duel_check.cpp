#include <match.hpp>
#include <football.hpp>
#include <footwork.hpp>
#include <systems.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace fm;
void check(bool condition,const char* why) { if(!condition) throw std::runtime_error(why); }
constexpr int carrierSlot=9,defenderSlot=teamSize+2;
constexpr Point facingDefender{45.f+2.275f,34.f};
struct Scene {
    entt::registry world;
    football::Lineup roster;
    entt::entity ball;
    Scene(int tackling,int dribbling,int strength=50) {
        std::array<int,attributeCount> scores;
        for(int i=0;i<2*teamSize;++i) {
            const auto e=roster[i]=world.create();
            scores.fill(50);
            if(i==carrierSlot) scores[static_cast<unsigned>(Attribute::dribbling)]=dribbling;
            if(i==defenderSlot) {
                scores[static_cast<unsigned>(Attribute::tackling)]=tackling;
                scores[static_cast<unsigned>(Attribute::strength)]=strength;
            }
            world.emplace<ecs::Player>(e,i<teamSize ? ecs::Side::home : ecs::Side::away,i%teamSize);
            const auto& p=world.emplace<PlayerProfile>(e,scores);
            world.emplace<PlayerBrain>(e,42,i,profilePlan(startingRole(i%teamSize),p));
            world.emplace<ecs::Position>(e,Point{10.f+static_cast<float>(i),5.f});
            world.emplace<ecs::Facing>(e,Point{i<teamSize?1.f:-1.f,0});
            world.emplace<ecs::ChallengeRecovery>(e);
        }
        ball=world.create();
        world.emplace<ecs::Position>(ball,Point{});
    }
    Point& at(int slot) { return world.get<ecs::Position>(roster[slot]).metres; }
    std::mt19937& random(int slot) {return world.get<PlayerBrain>(roster[slot]).random;}
    void start(std::uint32_t tick,Point rival) {
        at(carrierSlot)={45,34};
        at(defenderSlot)=rival;
        world.get<ecs::Position>(ball).metres=footwork::local(at(carrierSlot),{1,0},footwork::controlDistance,footwork::footSide);
        for(int slot:{carrierSlot,defenderSlot}) world.get<ecs::ChallengeRecovery>(roster[slot]).readyAt=tick;
        systems::givePossession(world,ball,roster[carrierSlot],tick);
    }
    auto step(std::uint32_t tick) {return systems::moveBall(world,ball,roster,true,tick);}
};
int wins(int tackling,int dribbling,int strength=50) {
    Scene scene(tackling,dribbling,strength);
    int won=0;
    for(unsigned i=0;i<2048;++i) {
        const auto start=i*3*ticksPerSecond;
        scene.start(start,facingDefender);
        const auto carrierRandom=scene.random(carrierSlot);
        const auto defenderRandom=scene.random(defenderSlot);
        check(!scene.step(start+1) && scene.random(defenderSlot)==defenderRandom,"Rolled before first touch was controlled");
        check(std::hypot(scene.at(carrierSlot).x-scene.at(defenderSlot).x,scene.at(carrierSlot).y-scene.at(defenderSlot).y)
            >=football::contactSpacing-.001f,"Overlapping opponents not separated");
        const auto tick=start+ticksPerSecond/2;
        const auto result=scene.step(tick);
        check(scene.random(defenderSlot)!=defenderRandom && scene.random(carrierSlot)==carrierRandom,"Wrong duel random stream");
        if(result) {
            ++won;
            check(result->kind==EventKind::tackle && result->player==scene.roster[defenderSlot],"Wrong tackle winner");
        }
        const auto after=scene.random(defenderSlot);
        for(unsigned delay=1;delay<=ticksPerSecond/2;++delay)
            check(!scene.step(tick+delay),"Immediate repeat challenge or counter-tackle");
        check(scene.random(defenderSlot)==after && scene.random(carrierSlot)==carrierRandom,"Cooldown consumed a random draw");
    }
    return won;
}
void closeRangeDecisions() {
    Scene scene(50,65);
    auto& clock=scene.world.ctx().emplace<ecs::MatchClock>();
    scene.world.ctx().emplace<ecs::TeamInstructions>();
    const auto striker=scene.roster[carrierSlot];
    scene.world.get<PlayerBrain>(striker).baseline.onBall=OnBall::pass;
    auto shots=[&](bool mustPass=false) {
        int total=0;
        std::mt19937 random(17);
        for(int i=0;i<200;++i)
            total+=football::choose(scene.world,striker,scene.at(carrierSlot),scene.roster,random,mustPass).action==football::Action::shoot;
        return total;
    };
    scene.at(carrierSlot)={pitchLength-10,pitchWidth/2};
    scene.at(teamSize)={pitchLength-4,pitchWidth/2};
    const int open=shots();
    scene.at(defenderSlot)={pitchLength-12,pitchWidth/2};
    check(shots()==200,"A trailing marker cancelled an open finish");
    check(shots(true)==0,"Took a direct shot at a mandatory pass restart");
    const auto before=scene.random(carrierSlot);
    scene.world.get<ecs::Position>(scene.ball).metres=footwork::local(scene.at(carrierSlot),{1,0},footwork::controlDistance,0);
    systems::givePossession(scene.world,scene.ball,striker,16);
    for(unsigned tick=17;tick<60;++tick)
        check(!football::quickFinishAim(scene.world,scene.ball,scene.roster,tick),"Shot before first control and recognition");
    check(scene.random(carrierSlot)==before,"Early checks consumed chance rolls");
    scene.world.emplace<ecs::SetPiece>(scene.ball,Restart::indirectKick);
    check(!football::quickFinishAim(scene.world,scene.ball,scene.roster,60),"Early finishing bypassed restart law");
    scene.world.remove<ecs::SetPiece>(scene.ball);
    check(football::quickFinishAim(scene.world,scene.ball,scene.roster,60).has_value(),"Clear chance waited for regular decision");
    scene.at(defenderSlot)={pitchLength-5,pitchWidth/2};
    scene.at(defenderSlot+1)={pitchLength-5,pitchWidth/2+1.4f};
    scene.at(defenderSlot+2)={pitchLength-5,pitchWidth/2-1.4f};
    const int screened=shots();
    scene.at(carrierSlot)={pitchLength-2,pitchWidth/2+13};
    const int narrow=shots();
    clock.phase=Phase::secondHalf;
    scene.at(carrierSlot)={10,pitchWidth/2};
    scene.at(teamSize)={4,pitchWidth/2};
    const int reversed=shots();
    std::cout<<"Shots in 200 identical looks: clear "<<open<<", screened "<<screened<<", narrow "<<narrow<<", reversed "<<reversed<<'\n';
    check(open>=180 && reversed>=180 && screened<50 && narrow<50,"Clear finishing chances passed up or low-quality looks forced");
}
void wingDelivery() {
    Scene scene(50,65);
    auto& clock=scene.world.ctx().emplace<ecs::MatchClock>();
    scene.world.ctx().emplace<ecs::TeamInstructions>();
    for(auto phase:{Phase::firstHalf,Phase::secondHalf}) for(float wing:{7.f,61.f}) {
        clock.phase=phase;
        const float dir=football::direction(ecs::Side::home,phase);
        const float goal=dir>0?pitchLength:0;
        for(int i=0;i<2*teamSize;++i) scene.at(i)={pitchLength/2,wing};
        scene.at(teamSize)={goal-dir,34};
        scene.at(teamSize+1)={goal-2*dir,wing};
        const Point start{goal-12*dir,wing};
        scene.at(5)=start;
        scene.at(carrierSlot)={goal-11*dir,34};
        const auto cross=football::choose(scene.world,scene.roster[5],start,scene.roster,scene.random(5));
        check(cross.action==football::Action::cross && cross.player==scene.roster[carrierSlot] &&
              cross.crossTarget && std::abs(cross.crossTarget->x-goal)<16.5f && std::abs(cross.crossTarget->y-34)<10,
              "Wide player missed an onside runner in the area");
        scene.at(teamSize+1)={goal-20*dir,wing};
        scene.at(carrierSlot)={goal-4*dir,34};
        check(football::choose(scene.world,scene.roster[5],start,scene.roster,scene.random(5)).action!=football::Action::cross,
              "Forced a cross to an offside runner");
    }
}
void footTouches() {
    Scene scene(50,65);
    scene.start(0,{65,34});
    const auto carrier=scene.roster[carrierSlot];
    auto& motion=scene.world.emplace<ecs::Fitness>(carrier,scene.world.get<PlayerProfile>(carrier));
    motion.heading={1,0}; motion.speed=3.f;
    auto& ballAt=scene.world.get<ecs::Position>(scene.ball).metres;
    float shortest=10,longest=0,minSide=1,maxSide=-1,maxToe=0;
    int touches=0,rollingSteps=0;
    for(unsigned tick=1;tick<=150;++tick) {
        scene.at(carrierSlot).x+=motion.speed/ticksPerSecond;
        const auto previous=ballAt;
        const auto due=scene.world.get<ecs::HeldBy>(scene.ball).nextTouch;
        systems::moveBall(scene.world,scene.ball,scene.roster,false,tick);
        const auto carrierAt=scene.at(carrierSlot);
        const float gap=footwork::distance(carrierAt,ballAt);
        shortest=std::min(shortest,gap);longest=std::max(longest,gap);
        minSide=std::min(minSide,ballAt.y-carrierAt.y);maxSide=std::max(maxSide,ballAt.y-carrierAt.y);
        maxToe=std::max(maxToe,footwork::bootDistance(carrierAt,{1,0},ballAt));
        if(due!=scene.world.get<ecs::HeldBy>(scene.ball).nextTouch) ++touches;
        else if(footwork::distance(previous,ballAt)>.001f) ++rollingSteps;
    }
    std::cout<<"Dribble: "<<touches<<" separate touches, gap "<<shortest<<" to "<<longest<<" m, max toe gap "<<maxToe<<" m\n";
    check(shortest>=footwork::bodyRadius+footwork::ballRadius-.002f && maxToe<=footwork::toeRadius+footwork::ballRadius &&
          minSide<-0.06f && maxSide>0.06f && touches>=3 && rollingSteps>100,
          "Ball left the boots or stopped rolling between touches");
    const auto before=ballAt;
    scene.at(carrierSlot)={20,12};
    systems::moveBall(scene.world,scene.ball,scene.roster,false,151);
    check(footwork::distance(before,ballAt)<.15f,"Ball teleported to a distant carrier");
}
void probabilities() {
    const int low=wins(20,50), high=wins(80,50);
    const int protectedBall=wins(80,90);
    check(wins(60,60,95)>wins(60,60,5),"Strength had no effect on a matched duel");
    check(low>0 && high<2048 && high-low>400,"Tackling rating did not change success probability");
    check(high-protectedBall>220,"Dribbling rating did not protect the ball");
    std::cout<<"2048 paired contact attempts: tackling 20 vs 80 = "<<low<<" vs "<<high
             <<" wins; facing dribbling 90 = "<<protectedBall<<" wins\n";

    Scene scene(50,50);
    scene.start(0,{65,34});
    const auto before=scene.random(defenderSlot);
    check(!scene.step(ticksPerSecond) && scene.random(defenderSlot)==before,"Out-of-range defender attempted a tackle");
    int interceptions=0;
    for(unsigned i=1;i<=128;++i) {
        const auto tick=i*3*ticksPerSecond;
        scene.start(tick,{45.f+2.125f,34});
        scene.at(6)={75,34};
        scene.world.remove<ecs::HeldBy>(scene.ball);
        scene.world.emplace<ecs::PassInFlight>(scene.ball,scene.roster[carrierSlot],scene.roster[6],scene.at(6),18.f);
        if(scene.step(tick+1)) {++interceptions; continue;}
        check(scene.world.get<ecs::PassInFlight>(scene.ball).attempted[defenderSlot],"Missed interception not remembered");
        const auto once=scene.random(defenderSlot);
        check(!scene.step(tick+ticksPerSecond) && scene.random(defenderSlot)==once,"Rolled twice for one defender on one pass");
    }
    check(interceptions>0 && interceptions<128,"Pass contact has a guaranteed outcome");
}
void passKeepsLaunchDirection() {
    Scene scene(50,50);
    scene.start(0,{65,10});
    scene.at(6)={75,34};
    const auto ballStart=scene.world.get<ecs::Position>(scene.ball).metres;
    const auto target=systems::passTarget(scene.world,scene.roster[6],ballStart,18.f);
    scene.world.remove<ecs::HeldBy>(scene.ball);
    scene.world.emplace<ecs::PassInFlight>(scene.ball,scene.roster[carrierSlot],scene.roster[6],target,18.f);
    systems::moveBall(scene.world,scene.ball,scene.roster,false,1);
    const auto first=scene.world.get<ecs::Position>(scene.ball).metres;
    scene.at(6).y+=5.f;
    systems::moveBall(scene.world,scene.ball,scene.roster,false,2);
    const auto second=scene.world.get<ecs::Position>(scene.ball).metres;
    check(std::abs((second.x-first.x)-(first.x-ballStart.x))<.00001f &&
          std::abs((second.y-first.y)-(first.y-ballStart.y))<.00001f,"Moving receiver steered a released pass");
}
void closeContact(const PlayerRoster& profiles) {
    constexpr unsigned sampleStep=3;
    unsigned longest=0;
    unsigned longestDuel=0;
    unsigned tackles=0;
    unsigned heldSamples=0,bootContact=0,outOfReach=0;
    for(unsigned seed:{1u,9u,19u,37u,57u,89u,113u,203u}) {
        Match match(MatchMode::autonomous,seed,profiles);
        std::array<unsigned,teamSize*teamSize> streak{};
        std::array<unsigned,teamSize*teamSize> nearby{};
        for(unsigned tick=0;tick<5*60*ticksPerSecond;tick+=sampleStep) {
            match.advance(sampleStep);
            const auto& state=match.state();
            const auto* held=std::get_if<Possession>(&state.control);
            if(held) {
                const float toe=footwork::bootDistance(state.players[held->owner],(*state.facing)[held->owner],state.ball);
                ++heldSamples;
                bootContact+=toe<=footwork::toeRadius+footwork::ballRadius;
                outOfReach+=toe>footwork::footReach;
            }
            for(int i=0;i<teamSize;++i) for(int j=0;j<teamSize;++j) {
                const auto a=state.players[i],b=state.players[j+teamSize];
                auto& duration=streak[i*teamSize+j];
                const bool pairHasBall=held && (held->owner==i || held->owner==j+teamSize);
                const auto distance=std::hypot(a.x-b.x,a.y-b.y);
                auto& duel=nearby[i*teamSize+j];
                duration=pairHasBall && distance<0.5f ? duration+sampleStep : 0;
                duel=pairHasBall && distance<football::tackleReach ? duel+sampleStep : 0;
                longest=std::max(longest,duration);
                longestDuel=std::max(longestDuel,duel);
            }
        }
        tackles+=static_cast<unsigned>(std::ranges::count(match.events(),EventKind::tackle,&MatchEvent::kind));
    }
    std::cout<<"8 seeds, 5 match minutes each: longest held-ball pair in deep overlap = "
             <<longest<<" ticks ("<<static_cast<double>(longest)/ticksPerSecond<<" s), longest continuous duel = "
             <<static_cast<double>(longestDuel)/ticksPerSecond<<" s, tackles = "<<tackles<<'\n';
    check(tackles>0,"No defensive challenges won");
    std::cout<<"Visible boot contact "<<bootContact<<"/"<<heldSamples<<", out of reach "<<outOfReach<<"\n";
    check(heldSamples>0 && 100*bootContact>=98*heldSamples && 100*outOfReach<heldSamples,
          "Ball regularly separated from the controlling player's boots in open play");
    check(longest<=sampleStep,"Carrier and defender stayed stacked");
    check(longestDuel<12*ticksPerSecond,"Same opponents remained locked in a prolonged duel");
}
void stationaryBall() {
    Scene scene(78,60);
    scene.start(0,facingDefender);
    const auto defender=scene.roster[defenderSlot];
    scene.world.emplace<ecs::ChallengeApproach>(defender,900u,0u);
    const auto before=scene.random(defenderSlot);
    unsigned tick=0;
    while(tick<2*ticksPerSecond && scene.random(defenderSlot)==before) scene.step(++tick);
    check(scene.random(defenderSlot)!=before,"Defender with the ball at his boot waited for the carrier or a team press");
    std::cout<<"Standing carrier: defender attempted a tackle at tick "<<tick<<" without a press assignment\n";
    scene.start(0,facingDefender);
    scene.at(carrierSlot)={39,34};
    const auto won=scene.step(1);
    check(won && won->player==defender,"Abandoned ball remained reserved for a distant carrier");
    scene.world.remove<ecs::HeldBy>(scene.ball);
    auto& pass=scene.world.emplace<ecs::PassInFlight>(scene.ball,scene.roster[carrierSlot],scene.roster[6],scene.at(6),18.f);
    pass.target=scene.world.get<ecs::Position>(scene.ball).metres;
    pass.attempted.set(defenderSlot);
    pass.settled=true;
    const auto collected=scene.step(2*ticksPerSecond);
    check(collected && collected->kind==EventKind::interception && collected->player==defender,
          "Stopped delivery ignored a second touch by an available defender");
    scene.world.remove<ecs::ChallengeApproach>(defender);
    bool secondAttempt=false;
    for(unsigned i=0;i<64 && !secondAttempt;++i) {
        const unsigned start=(i+1)*3*ticksPerSecond;
        scene.start(start,facingDefender);
        scene.at(defenderSlot+1)={45.f+2.3f,34.f+2*footwork::footSide};
        scene.world.get<ecs::ChallengeRecovery>(scene.roster[defenderSlot+1]).readyAt=start;
        const auto first=scene.random(defenderSlot);
        const auto second=scene.random(defenderSlot+1);
        const unsigned attempt=start+ticksPerSecond/2;
        if(scene.step(attempt)) continue;
        check(scene.random(defenderSlot)!=first && scene.random(defenderSlot+1)==second,"Unexpected first challenger");
        scene.step(attempt+1);
        secondAttempt=scene.random(defenderSlot+1)!=second;
    }
    check(secondAttempt,"One missed tackle prevented a different player from challenging");
}
}
int main(int argc,char** argv) {
    try {
        check(argc==2,"A roster file is required");
        passKeepsLaunchDirection(); footTouches(); closeRangeDecisions(); wingDelivery();
        stationaryBall(); probabilities();
        std::ifstream in(argv[1]);
        closeContact(readRoster(in));
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
