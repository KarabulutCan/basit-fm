#include <match.hpp>
#ifdef _WIN32
#include "../app/player_decisions.hpp"
#endif
#include <algorithm>
#include <atomic>
#include <bitset>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>
#include <tuple>

namespace {
using namespace fm;
void check(bool value,const char* why) { if(!value) throw std::runtime_error(why); }
PlanProposal proposal(const Match& m,int slot,PlayerPlan plan) {
    const auto o=m.observe(slot);
    return {slot,o.tick,o.restart,plan,o.id};
}
void isolation() {
    Match a(MatchMode::autonomous,37), b(MatchMode::autonomous,37);
    auto active=proposal(a,2,{OnBall::pass,Support::wide,Defending::press});
    auto holding=proposal(b,2,{OnBall::pass,Support::hold,Defending::cover});
    check(a.applyPlan(active) && b.applyPlan(holding),"Valid plan rejected");
    check(!a.applyPlan(active),"Duplicate observation applied");
    check(!a.applyPlan(proposal(a,0,active.plan)),"Keeper assigned an outfield plan");
    check(!a.observe(3).modelActive && a.observe(2).modelActive,"Plan leaked to another player");
    a.advance(); b.advance();
    check(a.world().view<const PlayerBrain>().size()==2*teamSize,"Missing personal decision clocks");
    std::set<unsigned> reads;
    for(auto e:a.world().view<const PlayerBrain>()) reads.insert(a.world().get<PlayerBrain>(e).nextPositionRead);
    check(reads.size()>2,"Players read their off-ball surroundings in lockstep");
    check(a.state().players[2]!=b.state().players[2],"Own off-ball intention did not change movement");
    check(a.state().players[3]==b.state().players[3],"Uninvolved player moved differently");
    auto future=proposal(a,2,active.plan); ++future.observedTick;
    check(!a.applyPlan(future),"Future observation accepted");
    check(a.passTo(6),"Pass setup failed");
    for(int tick=0;tick<240 && !a.observe(6).recentCount;++tick) a.advance();
    check(a.observe(9).recentCount>0 && a.observe(6).recentCount>0 && a.observe(3).recentCount==0,"Shared episodic memory");
    a.advance(planLifetime+1);
    check(!a.observe(2).modelActive && !a.applyPlan(active),"Expired plan accepted");
    a.advance(halfTicks);
    check(a.startSecondHalf() && !a.applyPlan(active),"First-half observation used after restart");
}
void onBallAndReplay() {
    bool different=false;
    for(unsigned seed=1;seed<=64 && !different;++seed) {
        Match a(MatchMode::autonomous,seed), b(MatchMode::autonomous,seed);
        a.applyPlan(proposal(a,9,{OnBall::pass,Support::run,Defending::cover}));
        b.applyPlan(proposal(b,9,{OnBall::carry,Support::run,Defending::cover}));
        a.advance(30); b.advance(30);
        different=a.state().control.index()!=b.state().control.index() ||
            a.world().view<const ecs::KickIntent>().empty()!=b.world().view<const ecs::KickIntent>().empty();
    }
    check(different,"Individual on-ball preferences had no effect");
    Match original(MatchMode::autonomous,12), replay(MatchMode::autonomous,12);
    original.applyPlan(proposal(original,2,{OnBall::pass,Support::hold,Defending::mark}));
    original.advance(102);
    original.applyPlan(proposal(original,20,{OnBall::shoot,Support::run,Defending::press}));
    original.advance(1000);
    for(const auto& record:original.planHistory()) {
        replay.advance(record.appliedTick-replay.state().ticks);
        check(replay.applyPlan(record.proposal),"Replay rejected recorded player plan");
    }
    replay.advance(original.state().ticks-replay.state().ticks);
    check(replay.state().players==original.state().players && std::ranges::equal(replay.events(),original.events()),"Player plan replay diverged");
}
#ifdef _WIN32
void independentRequests() {
    using namespace std::chrono_literals;
    Match match(MatchMode::autonomous,37);
    std::atomic<bool> entered=false,release=false;
    llm::PlayerInference service([&](const PlayerObservation& o,std::stop_token stop) {
        if(o.player==2) {
            entered=true;
            while(!release && !stop.stop_requested()) std::this_thread::sleep_for(1ms);
        }
        return PlanProposal{o.player,o.tick,o.restart,o.current,o.id};
    });
    const auto waitFor=[&](auto condition) {
        const auto until=std::chrono::steady_clock::now()+4s;
        while(std::chrono::steady_clock::now()<until) {
            if(condition()) return true;
            std::this_thread::sleep_for(1ms);
        }
        return false;
    };
    service.submit(match.observe(2));
    check(waitFor([&]{return entered.load();}),"Delayed player never started");
    match.advance(120);
    service.submit(match.observe(3));
    check(waitFor([&]{
        for(const auto& plan:service.take()) if(plan.player==3 && match.applyPlan(plan)) return true;
        return false;
    }),"A delayed player's request blocked a teammate");
    check(match.state().ticks==120 && !match.observe(2).modelActive && match.observe(3).modelActive,
          "Pending inference stalled the match or leaked a plan");
    release=true;
    check(waitFor([&]{
        for(const auto& plan:service.take()) if(plan.player==2 && match.applyPlan(plan)) return true;
        return false;
    }),"Delayed player lost his own reply");
}
void prioritisedRequests() {
    using namespace std::chrono_literals;
    Match match(MatchMode::autonomous,37);
    std::mutex mutex;
    std::condition_variable gate;
    bool release=false;
    int entered=0;
    std::vector<std::pair<int,unsigned>> order;
    llm::PlayerInference service([&](const PlayerObservation& o,std::stop_token stop) {
        if(o.player<2) {
            std::unique_lock lock(mutex);
            ++entered;
            gate.notify_all();
            while(!stop.stop_requested() && (o.player==0 || !release)) gate.wait_for(lock,5ms);
        } else {
            std::lock_guard lock(mutex);
            order.emplace_back(o.player,o.tick);
            gate.notify_all();
        }
        return PlanProposal{o.player,o.tick,o.restart,o.current,o.id};
    });
    service.submit(match.observe(0));
    service.submit(match.observe(1));
    std::unique_lock lock(mutex);
    check(gate.wait_for(lock,3s,[&]{return entered==2;}),"Both independent workers failed to start");
    for(int slot:{2,3,4,20,21}) {
        auto o=match.observe(slot);
        o.bootDistance=slot==20?1.f:30.f;
        o.ballHeld=true;
        o.possessionPlayer=21;
        service.submit(o);
        if(slot==21) {o.tick=12;service.submit(o);}
    }
    release=true;
    gate.notify_all();
    check(gate.wait_for(lock,3s,[&]{return order.size()==5;}),"A blocked player stalled the lineup");
    check(order[0].first==2 && order[1]==std::pair{21,12u} && order[2].first==20,
          "Owner, near-ball or longest-waiting observation lost dispatch priority");
}
void livePlayback(const char* path) {
    using namespace std::chrono;
    std::ifstream input(path);
    Match match(MatchMode::autonomous,35,readRoster(input));
    for(int speed:{8,app::skipSpeed}) {
        llm::PlayerInference inference;
        app::PlayerDecisions decisions;
        const auto initial=match.planHistory().size();
        const auto start=steady_clock::now();
        auto previous=start;
        while(match.state().phase==Phase::firstHalf) {
            const auto now=steady_clock::now();
            decisions.advance(match,inference,duration_cast<nanoseconds>(now-previous)*speed);
            previous=now;
            if(speed==8 && now-start>=seconds(24)) break;
            std::this_thread::sleep_for(milliseconds(16));
        }
        std::set<PlayerId> players;
        unsigned maxAge=0;
        for(const auto& record:match.planHistory().subspan(initial)) {
            players.insert(record.proposal.id);
            maxAge=std::max(maxAge,record.appliedTick-record.proposal.observedTick);
        }
        std::cout<<speed<<"x: "<<match.planHistory().size()-initial<<" accepted plans from "<<players.size()
                 <<" players, maximum age "<<double(maxAge)/ticksPerSecond<<" match seconds"<<std::endl;
        check(players.size()>=2 && maxAge<=planLifetime,"Live playback did not use fresh personal plans");
    }
    check(match.state().phase==Phase::halfTime,"Fast-forward missed the interval");
}
void live(const char* path) {
    std::ifstream in(path);
    Match match(MatchMode::autonomous,35,readRoster(in));
    std::array<PlayerObservation,2*teamSize> batch;
    for(int i=0;i<2*teamSize;++i) batch[i]=match.observe(i);
    llm::PlayerInference inference;
    for(const auto& observation:batch) inference.submit(observation);
    std::bitset<2*teamSize> seen;
    std::set<std::tuple<OnBall,Support,Defending>> unique;
    const auto until=std::chrono::steady_clock::now()+std::chrono::minutes(4);
    while(!seen.all() && std::chrono::steady_clock::now()<until) {
        for(const auto& result:inference.take()) {
            check(!seen.test(result.player) && match.applyPlan(result),"Invalid live response");
            seen.set(result.player);
            unique.emplace(result.plan.onBall,result.plan.support,result.plan.defending);
            std::cout<<result.player<<" "<<roleKey(batch[result.player].role)<<" "
                <<onBallKeys.at(static_cast<unsigned>(result.plan.onBall))<<" "
                <<supportKeys.at(static_cast<unsigned>(result.plan.support))<<" "
                <<defendingKeys.at(static_cast<unsigned>(result.plan.defending))<<std::endl;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(seen.all() && unique.size()>2,"Live Qwen did not produce varied plans for the full lineup");
    std::cout<<"22 private observations, "<<unique.size()<<" distinct plans\n";
}
#endif
}
int main(int argc,char** argv) {
    try {
#ifdef _WIN32
        if(argc==3 && std::string_view(argv[1])=="--live") { live(argv[2]); return 0; }
        if(argc==3 && std::string_view(argv[1])=="--live-playback") { livePlayback(argv[2]); return 0; }
        independentRequests(); prioritisedRequests();
#endif
        isolation(); onBallAndReplay();
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
