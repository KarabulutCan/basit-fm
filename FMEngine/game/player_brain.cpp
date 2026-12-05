#include "player_brain.hpp"
#include <algorithm>
namespace fm {
PlayerPlan profilePlan(Role role,const PlayerProfile& p) {
    if(role==Role::goalkeeper)
        return {OnBall::pass,p[Attribute::longPassing]>65 ? Support::offer : Support::hold,
                p[Attribute::bravery]>80 ? Defending::press : Defending::cover};
    OnBall ball=OnBall::pass;
    if(p[Attribute::finishing]>p[Attribute::passing] && p[Attribute::finishing]>=p[Attribute::dribbling]) ball=OnBall::shoot;
    else if(p[Attribute::dribbling]>p[Attribute::passing]) ball=OnBall::carry;
    Support support=Support::offer;
    if(role==Role::centreBack) support=Support::hold;
    else if(role==Role::striker) support=Support::run;
    else if(p[Attribute::crossing]>p[Attribute::passing]) support=Support::wide;
    const auto defend=p[Attribute::marking]>p[Attribute::tackling] ? Defending::mark :
        p[Attribute::determination]+p[Attribute::tackling]>139 ? Defending::press : Defending::cover;
    return {ball,support,defend};
}
bool validPlan(Role role,PlayerPlan p) {
    if(static_cast<unsigned>(p.onBall)>=onBallKeys.size() || static_cast<unsigned>(p.support)>=supportKeys.size()
       || static_cast<unsigned>(p.defending)>=defendingKeys.size()) return false;
    return role!=Role::goalkeeper || (p.onBall==OnBall::pass && (p.support==Support::hold || p.support==Support::offer)
                                     && p.defending!=Defending::mark);
}
PlayerBrain::PlayerBrain(std::uint32_t seed,int player,PlayerPlan initial) : baseline(initial) {
    std::seed_seq sequence{seed,static_cast<std::uint32_t>(player)};
    random.seed(sequence);
}
void PlayerBrain::remember(MatchEvent event) {
    if(recentCount==recent.size()) std::rotate(recent.begin(),recent.begin()+1,recent.end());
    else ++recentCount;
    recent[recentCount-1]=event;
}
bool PlayerBrain::usingModel(std::uint32_t tick,std::uint32_t restart) const {
    return latest && latest->restart==restart && latest->observedTick<=tick && tick-latest->observedTick<=planLifetime;
}
PlayerPlan PlayerBrain::plan(std::uint32_t tick,std::uint32_t restart) const {
    return usingModel(tick,restart) ? latest->plan : baseline;
}
}
