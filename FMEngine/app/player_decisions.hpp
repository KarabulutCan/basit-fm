#pragma once
#include <match.hpp>
#include <player_inference.hpp>
#include <algorithm>

namespace fm::app {
inline constexpr int skipSpeed=64;
class PlayerDecisions {
public:
    void advance(Match& match,llm::PlayerInference& inference,std::chrono::nanoseconds elapsed) {
        using namespace std::chrono;
        const auto& clock=match.world().ctx().get<ecs::MatchClock>();
        while(clock.running()) {
            for(const auto& plan:inference.take()) match.applyPlan(plan);
            observe(match,inference,clock);
            if(elapsed<=nanoseconds::zero()) break;
            const auto slice=std::min(elapsed,duration_cast<nanoseconds>(seconds(1)));
            match.update(slice);
            elapsed-=slice;
        }
    }
private:
    void observe(const Match& match,llm::PlayerInference& inference,const ecs::MatchClock& clock) {
        if(clock.restart!=restart_) {
            for(unsigned i=0;i<next_.size();++i) next_[i]=clock.ticks+((i*7)%(2*teamSize))*8;
            near_.fill(false);
            previousOwner_=-1;
            restart_=clock.restart;
        }
        const auto& state=match.state();
        const auto* held=std::get_if<Possession>(&state.control);
        const int owner=held?held->owner:-1;
        for(int i=0;i<2*teamSize;++i) {
            const float dx=state.ball.x-state.players[i].x,dy=state.ball.y-state.players[i].y;
            const bool nearBall=dx*dx+dy*dy<49.f;
            if(clock.ticks>=next_[i] || nearBall!=near_[i] || (owner==i && owner!=previousOwner_)) {
                inference.submit(match.observe(i));
                next_[i]=clock.ticks+(nearBall?5:12)*ticksPerSecond+(i*17)%ticksPerSecond;
            }
            near_[i]=nearBall;
        }
        previousOwner_=owner;
    }
    std::array<std::uint32_t,2*teamSize> next_{};
    std::array<bool,2*teamSize> near_{};
    int previousOwner_=-1;
    std::uint32_t restart_=0;
};
}
