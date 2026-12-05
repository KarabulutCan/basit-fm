#include "match.hpp"
#include "systems.hpp"
#include "football.hpp"
#include "footwork.hpp"
#include <cmath>
#include <limits>
#include <algorithm>

namespace fm {
namespace {
constexpr Point centre{pitchLength / 2, pitchWidth / 2};
static_assert(ticksPerSecond == engine::tickRate);
}

Match::Match(MatchMode mode, std::uint32_t seed)
    : Match(mode, seed, generateRoster(seed)) {}

Match::Match(MatchMode mode, std::uint32_t seed, const PlayerRoster& profiles)
    : world_(runtime_.world()), mode_(mode) {
    validateRoster(profiles);
    world_.ctx().emplace<ecs::MatchClock>();
    world_.ctx().emplace<Scoreboard>();
    world_.ctx().emplace<ecs::TeamInstructions>();
    published_.centre.available=true;
    ball_ = world_.create();
    world_.emplace<ecs::Ball>(ball_);
    world_.emplace<ecs::Position>(ball_, centre);
    for (auto side : {ecs::Side::home, ecs::Side::away}) {
        const int offset=side==ecs::Side::home?0:teamSize;
        std::array<int,teamSize> anchors;
        anchors.fill(-1);
        std::bitset<teamSize> assigned;
        // Keep matching anchors first, then assign changed roles to free formation positions.
        for(int slot=0;slot<teamSize;++slot) if(profiles[offset+slot].role==startingRole(slot)) {
            anchors[slot]=slot;
            assigned.set(slot);
        }
        for(bool matchRole:{true,false}) for(int slot=0;slot<teamSize;++slot) {
            if(anchors[slot]>=0) continue;
            for(int anchor=0;anchor<teamSize;++anchor) {
                if(assigned[anchor] || (matchRole && startingRole(anchor)!=profiles[offset+slot].role)) continue;
                anchors[slot]=anchor;
                assigned.set(anchor);
                break;
            }
        }
        for (int slot = 0; slot < teamSize; ++slot) {
            const auto entity = world_.create();
            const auto& entry=profiles[offset+slot];
            const auto& player=world_.emplace<ecs::Player>(entity,side,slot,entry.id,entry.role,anchors[slot]);
            world_.emplace<PlayerProfile>(entity,entry.ratings);
            world_.emplace<ecs::Fitness>(entity,entry.ratings);
            world_.emplace<PlayerBrain>(entity,seed,entry.id,profilePlan(entry.role,entry.ratings));
            formation_[offset+anchors[slot]]=entity;
            world_.emplace<ecs::Position>(entity, Point{});
            world_.emplace<ecs::Facing>(entity);
            world_.emplace<ecs::FormationTarget>(entity, Point{});
            world_.emplace<ecs::ChallengeRecovery>(entity);
            if(mode_==MatchMode::autonomous) world_.emplace<ecs::ChallengeApproach>(entity);
            roster_[player.rosterIndex()] = entity;
        }
    }
    if (mode_ == MatchMode::autonomous) {
        runtime_.addSystem([this](entt::registry& world, engine::Runtime::Tick tick) {
            if (tick%3==1 && !world.all_of<ecs::SetPiece>(ball_)) football::positionTeams(world,ball_,formation_);
            decide(static_cast<std::uint32_t>(tick));
        });
    }
    runtime_.addSystem([this](auto& world, auto) { systems::returnToFormation(world,ball_); });
    runtime_.addSystem([this](auto&, auto tick) { resolveBall(static_cast<std::uint32_t>(tick)); });
    runtime_.addSystem([this](auto&, auto tick) { endTick(static_cast<std::uint32_t>(tick)); });
    kickOff(ecs::Side::home,0);
    publish();
}

PlayerRoster Match::profiles() const {
    PlayerRoster snapshot;
    for(unsigned i=0;i<roster_.size();++i) {
        const auto& p=world_.get<ecs::Player>(roster_[i]);
        snapshot[i]={p.id,p.role,world_.get<PlayerProfile>(roster_[i])};
    }
    return snapshot;
}

void Match::kickOff(ecs::Side side, std::uint32_t tick) {
    auto& clock=world_.ctx().get<ecs::MatchClock>();
    ++clock.restart;
    world_.remove<ecs::SetPiece>(ball_);
    published_.centre.restart=Restart::openPlay;
    const bool secondHalf = clock.phase == Phase::secondHalf;
    world_.view<const ecs::Player, ecs::Position, ecs::FormationTarget,ecs::ChallengeRecovery>().each(
        [secondHalf,tick](const ecs::Player& player, ecs::Position& position, ecs::FormationTarget& target, ecs::ChallengeRecovery& recovery) {
            Point anchor = football::shape[player.anchor];
            if ((player.side == ecs::Side::away) != secondHalf)
                anchor = {pitchLength - anchor.x, pitchWidth - anchor.y};
            position.metres = target.metres = anchor;
            recovery.readyAt=tick;
        });
    for(auto entity:roster_) {
        world_.get<PlayerBrain>(entity).nextPositionRead=0;
        world_.get<ecs::Fitness>(entity).speed=0;
        const auto sideOfPlayer=world_.get<ecs::Player>(entity).side;
        world_.get<ecs::Facing>(entity).forward={football::direction(sideOfPlayer,clock.phase),0};
    }
    const auto kicker=formation_[(side==ecs::Side::home?0:teamSize)+9];
    systems::placeRestart(world_,ball_,kicker,centre,{football::direction(side,clock.phase),0},tick);
    world_.get<PlayerBrain>(kicker).nextDecision=tick+ticksPerSecond/2;
    log(EventKind::kickOff,tick,kicker);
}

void Match::log(EventKind kind, std::uint32_t tick, entt::entity player, entt::entity other) {
    const auto index = [this](entt::entity e) {
        return e == entt::null ? -1 : world_.get<ecs::Player>(e).rosterIndex();
    };
    const MatchEvent event{tick,kind,index(player),index(other)};
    events_.publish(event);
    auto& centreData=published_.centre;
    if(event.player>=0) {
        auto& team=centreData.team[event.player/teamSize];
        switch(kind) {
        case EventKind::passStarted: case EventKind::cross: ++team.passes; break;
        case EventKind::passReceived: ++team.completed; break;
        case EventKind::tackle: ++team.tackles; break;
        case EventKind::interception: ++team.interceptions; break;
        case EventKind::offside: ++team.offsides; break;
        case EventKind::corner: ++team.corners; break;
        case EventKind::goal: {
            const unsigned minute=(std::max(tick,1u)-1)/(60*ticksPerSecond);
            team.scoringMinutes.at(minute/32)|=1u<<(minute%32);
            break;
        }
        default: break;
        }
    }
    if(kind!=EventKind::passStarted && kind!=EventKind::passReceived && kind!=EventKind::tackle && kind!=EventKind::interception) {
        auto& recent=centreData.recent;
        centreData.recentCount=std::min<unsigned>(centreData.recentCount+1,static_cast<unsigned>(recent.size()));
        std::move_backward(recent.begin(),recent.begin()+centreData.recentCount-1,recent.begin()+centreData.recentCount);
        recent.front()=event;
    }
    if(player!=entt::null) world_.get<PlayerBrain>(player).remember(event);
    if(other!=entt::null && other!=player) world_.get<PlayerBrain>(other).remember(event);
}

void Match::startPass(entt::entity owner, entt::entity receiver, std::uint32_t tick,std::optional<Point> crossTarget) {
    const auto& player=world_.get<ecs::Player>(owner);
    const auto* setPiece=world_.try_get<ecs::SetPiece>(ball_);
    std::array<Point,teamSize> opponents;
    const int first=player.side==ecs::Side::home ? teamSize : 0;
    for(int i=0;i<teamSize;++i) opponents[i]=world_.get<ecs::Position>(roster_[first+i]).metres;
    const auto at=world_.get<ecs::Position>(ball_).metres;
    const float speed=football::passSpeed(world_.get<PlayerProfile>(owner),crossTarget.has_value());
    const auto target=crossTarget?*crossTarget:systems::passTarget(world_,receiver,at,speed);
    auto& pass=world_.emplace<ecs::PassInFlight>(ball_,owner,receiver,target,speed);
    if(!setPiece || setPiece->kind==Restart::indirectKick) {
        const auto dir=football::direction(player.side,world_.ctx().get<ecs::MatchClock>().phase);
        const int team=player.side==ecs::Side::home?0:teamSize;
        for(int i=team;i<team+teamSize;++i)
            pass.offsideAtKick[i]=football::offsideAtPass(dir,at,world_.get<ecs::Position>(roster_[i]).metres,opponents);
    }
    world_.remove<ecs::SetPiece>(ball_);
    published_.centre.restart=Restart::openPlay;
    world_.remove<ecs::HeldBy>(ball_);
    log(crossTarget?EventKind::cross:EventKind::passStarted,tick,owner,receiver);
}

bool Match::passTo(int target) {
    if (runtime_.status()!=engine::RunState::running ||
        target < 0 || target >= static_cast<int>(roster_.size())) return false;
    const auto* held = world_.try_get<ecs::HeldBy>(ball_);
    if (!held || world_.all_of<ecs::KickIntent>(ball_)) return false;
    const auto receiver = roster_[target];
    const auto owner = held->player;
    if (receiver == owner ||
        world_.get<ecs::Player>(receiver).side != world_.get<ecs::Player>(owner).side) return false;
    world_.emplace<ecs::KickIntent>(ball_,receiver);
    releaseKick(world_.ctx().get<ecs::MatchClock>().ticks);
    publish();
    return true;
}

void Match::startShot(entt::entity owner, float goalY, std::uint32_t tick) {
    const auto side = world_.get<ecs::Player>(owner).side;
    const auto phase = world_.ctx().get<ecs::MatchClock>().phase;
    const float x = football::direction(side,phase)>0 ? pitchLength : 0.f;
    world_.emplace<ecs::ShotInFlight>(ball_,owner,Point{x,goalY});
    world_.remove<ecs::HeldBy>(ball_);
    ++world_.ctx().get<Scoreboard>().shots[static_cast<int>(side)];
    if(std::abs(goalY-pitchWidth/2)<3.66f) ++published_.centre.team[static_cast<int>(side)].onTarget;
    log(EventKind::shotTaken,tick,owner);
}

bool Match::shootAt(float goalY) {
    const auto* held = world_.try_get<ecs::HeldBy>(ball_);
    if (runtime_.status()!=engine::RunState::running || !held || world_.all_of<ecs::KickIntent>(ball_) || published_.centre.restart==Restart::indirectKick ||
        !std::isfinite(goalY) || goalY < 0 || goalY > pitchWidth) return false;
    world_.emplace<ecs::KickIntent>(ball_,entt::null,goalY);
    releaseKick(world_.ctx().get<ecs::MatchClock>().ticks);
    publish();
    return true;
}

bool Match::startSecondHalf() {
    auto& clock = world_.ctx().get<ecs::MatchClock>();
    if (clock.phase != Phase::halfTime) return false;
    clock.phase = Phase::secondHalf;
    kickOff(ecs::Side::away,clock.ticks);
    runtime_.resume();
    publish();
    return true;
}

void Match::decide(std::uint32_t tick) {
    if(world_.all_of<ecs::KickIntent>(ball_)) return;
    const auto* held = world_.try_get<ecs::HeldBy>(ball_);
    if (!held) return;
    const auto owner = held->player;
    auto& brain=world_.get<PlayerBrain>(owner);
    if(tick<brain.nextDecision) {
        if(auto aim=football::quickFinishAim(world_,ball_,formation_,tick)) {
            world_.emplace<ecs::KickIntent>(ball_,entt::null,*aim);
            return;
        }
        if(tick<held->contestFrom || tick%(ticksPerSecond/4)!=0 || world_.all_of<ecs::SetPiece>(ball_)) return;
        const auto side=world_.get<ecs::Player>(owner).side;
        const auto at=world_.get<ecs::Position>(ball_).metres;
        const bool pressed=std::ranges::any_of(roster_,[&](entt::entity e) {
            return world_.get<ecs::Player>(e).side!=side &&
                   footwork::distance(world_.get<ecs::Position>(e).metres,at)<1.70f;
        });
        if(!pressed) return;
    }
    auto& random=brain.random;
    const auto choice = football::choose(world_,owner,world_.get<ecs::Position>(ball_).metres,formation_,random,world_.all_of<ecs::SetPiece>(ball_));
    brain.nextDecision=tick+ticksPerSecond*2+static_cast<unsigned>(football::sample(random)*150);
    switch (choice.action) {
    case football::Action::pass: case football::Action::cross:
        world_.emplace<ecs::KickIntent>(ball_,choice.player,0.f,choice.crossTarget); break;
    case football::Action::shoot: world_.emplace<ecs::KickIntent>(ball_,entt::null,choice.goalY); break;
    case football::Action::carry: break;
    }
}

void Match::releaseKick(std::uint32_t tick) {
    const auto* pending=world_.try_get<ecs::KickIntent>(ball_);
    if(!pending) return;
    const auto owner=world_.get<ecs::HeldBy>(ball_).player;
    const Point facing=world_.get<ecs::Facing>(owner).forward;
    const Point desired=systems::kickDirection(world_,ball_,owner,*pending);
    if(facing.x*desired.x+facing.y*desired.y<.978f ||
       footwork::bootDistance(world_.get<ecs::Position>(owner).metres,facing,world_.get<ecs::Position>(ball_).metres)>footwork::footReach) return;
    const auto kick=*pending;
    world_.remove<ecs::KickIntent>(ball_);
    if(kick.receiver!=entt::null) startPass(owner,kick.receiver,tick,kick.crossTarget);
    else {
        world_.remove<ecs::SetPiece>(ball_);
        published_.centre.restart=Restart::openPlay;
        startShot(owner,kick.goalY,tick);
    }
}

void Match::resolveBall(std::uint32_t tick) {
    releaseKick(tick);
    if(world_.all_of<ecs::SetPiece>(ball_)) return;
    const bool automatic = mode_ == MatchMode::autonomous;
    const auto result = systems::moveBall(world_, ball_, formation_, automatic,tick);
    if (!result) return;
    if(result->kind==EventKind::corner) {
        const auto side=world_.get<ecs::Player>(result->player).side;
        const auto at=world_.get<ecs::Position>(ball_).metres;
        restartPlay(Restart::corner,side,{at.x,at.y<pitchWidth/2 ? .5f : pitchWidth-.5f},tick);
        log(EventKind::corner,tick,world_.get<ecs::HeldBy>(ball_).player,result->other);
        return;
    }
    log(result->kind,tick,result->player,result->other);
    if(result->kind==EventKind::offside || result->kind==EventKind::goalKick) {
        const auto side=world_.get<ecs::Player>(result->player).side;
        if(result->kind==EventKind::offside)
            restartPlay(Restart::indirectKick,side==ecs::Side::home?ecs::Side::away:ecs::Side::home,
                world_.get<ecs::Position>(result->player).metres,tick);
        else restartPlay(Restart::goalKick,side,
            {football::direction(side,world_.ctx().get<ecs::MatchClock>().phase)>0 ? 5.f : pitchLength-5.f,pitchWidth/2},tick);
        return;
    }
    if (automatic) {
        if(result->kind==EventKind::passReceived) {
            if(auto aim=football::quickFinishAim(world_,ball_,formation_,tick,true))
                world_.emplace<ecs::KickIntent>(ball_,entt::null,*aim);
        }
        const auto jitter=football::sample(world_.get<PlayerBrain>(result->player).random);
        const bool regained=result->kind==EventKind::tackle || result->kind==EventKind::interception;
        world_.get<PlayerBrain>(result->player).nextDecision=regained ? tick+ticksPerSecond/3+static_cast<unsigned>(jitter*ticksPerSecond/2)
                               : tick+2*ticksPerSecond+static_cast<unsigned>((.5f+jitter*3.1f)*ticksPerSecond);
    }
    if (result->kind == EventKind::goal) {
        const auto side = world_.get<ecs::Player>(result->player).side;
        ++world_.ctx().get<Scoreboard>().goals[static_cast<int>(side)];
        if (tick != halfTicks && tick != 2 * halfTicks)
            kickOff(world_.get<ecs::Player>(result->other).side,tick);
    }
}

void Match::endTick(std::uint32_t tick) {
    if(!world_.all_of<ecs::SetPiece>(ball_)) {
        entt::entity last;
        if(const auto* held=world_.try_get<ecs::HeldBy>(ball_)) last=held->player;
        else if(const auto* pass=world_.try_get<ecs::PassInFlight>(ball_)) last=pass->from;
        else last=world_.get<ecs::ShotInFlight>(ball_).from;
        ++published_.centre.team[static_cast<unsigned>(world_.get<ecs::Player>(last).side)].possessionTicks;
    }
    auto& clock = world_.ctx().get<ecs::MatchClock>();
    clock.ticks = tick;
    if (tick == halfTicks) {
        clock.phase=Phase::halfTime;
        log(EventKind::halfTime,tick);
        runtime_.pause();
    } else if (tick == 2*halfTicks) {
        clock.phase=Phase::fullTime;
        log(EventKind::fullTime,tick);
        runtime_.stop();
    }
}

void Match::advance(std::uint32_t ticks) { if (runtime_.advance(ticks)) publish(); }
bool Match::setHomeMentality(Mentality m) {
    if(static_cast<unsigned>(m)>static_cast<unsigned>(Mentality::attacking) || state().phase==Phase::fullTime) return false;
    world_.ctx().get<ecs::TeamInstructions>().home=m;
    published_.centre.homeMentality=m;
    return true;
}
void Match::restartPlay(Restart restart,ecs::Side side,Point spot,std::uint32_t tick) {
    ++world_.ctx().get<ecs::MatchClock>().restart;
    const int first=side==ecs::Side::home?0:teamSize;
    entt::entity taker=formation_[first];
    float nearest=std::numeric_limits<float>::max();
    const float dir=football::direction(side,world_.ctx().get<ecs::MatchClock>().phase);
    const Point exclusionCentre=restart==Restart::corner?Point{spot.x,spot.y<pitchWidth/2?0.f:pitchWidth}:spot;
    const float minimumDistance=restart==Restart::corner?10.15f:9.15f;
    for(auto entity:roster_) {
        auto& pos=world_.get<ecs::Position>(entity).metres;
        const auto& player=world_.get<ecs::Player>(entity);
        const float dx=pos.x-spot.x,dy=pos.y-spot.y,dist=std::hypot(dx,dy);
        if(player.side==side && player.role!=Role::goalkeeper && restart!=Restart::goalKick && dist<nearest) {nearest=dist;taker=entity;}
        if(player.side!=side) {
            if(restart==Restart::goalKick && std::abs(pos.y-pitchWidth/2)<=20.16f && (dir>0?pos.x:pitchLength-pos.x)<=16.5f)
                pos.x=dir>0?16.6f:pitchLength-16.6f;
            const float ox=pos.x-exclusionCentre.x,oy=pos.y-exclusionCentre.y,radius=std::hypot(ox,oy);
            if(restart!=Restart::goalKick && radius<minimumDistance) {
                const float clearance=minimumDistance+.01f;
                const Point candidate{exclusionCentre.x+(radius>.001f?ox/radius:dir)*clearance,
                                      exclusionCentre.y+(radius>.001f?oy/radius:0.f)*clearance};
                pos={std::clamp(candidate.x,0.f,pitchLength),std::clamp(candidate.y,0.f,pitchWidth)};
                if(std::hypot(pos.x-exclusionCentre.x,pos.y-exclusionCentre.y)<minimumDistance)
                    pos.x=exclusionCentre.x+(exclusionCentre.x<pitchLength/2?clearance:-clearance);
            }
        }
        world_.get<ecs::FormationTarget>(entity).metres=pos;
        world_.get<ecs::Fitness>(entity).speed=0;
    }
    const Point forward=restart==Restart::corner?footwork::towards(spot,centre,{dir,0}):Point{dir,0};
    systems::placeRestart(world_,ball_,taker,spot,forward,tick);
    world_.emplace_or_replace<ecs::SetPiece>(ball_,restart);
    published_.centre.restart=restart;
    world_.get<PlayerBrain>(taker).nextDecision=tick+2*ticksPerSecond;
}
void Match::update(std::chrono::nanoseconds elapsed) { if (runtime_.update(elapsed)) publish(); }
void Match::setPaused(bool paused) {
    if (!world_.ctx().get<ecs::MatchClock>().running()) return;
    if (paused) runtime_.pause(); else runtime_.resume();
    published_.centre.paused=paused;
}

void Match::publish() {
    const auto& clock = world_.ctx().get<ecs::MatchClock>();
    published_.phase = clock.phase;
    published_.ticks = clock.ticks;
    published_.score = world_.ctx().get<Scoreboard>();
    auto& energy=published_.energy.emplace();
    auto& facing=published_.facing.emplace();
    world_.view<const ecs::Player, const ecs::Position,const ecs::Fitness,const ecs::Facing>().each(
        [this,&energy,&facing](const ecs::Player& player, const ecs::Position& position,const ecs::Fitness& fitness,const ecs::Facing& direction) {
            published_.players[player.rosterIndex()] = position.metres;
            energy[player.rosterIndex()]=static_cast<float>(fitness.energy);
            facing[player.rosterIndex()]=direction.forward;
        });
    published_.ball = world_.get<ecs::Position>(ball_).metres;
    if (const auto* pass = world_.try_get<ecs::PassInFlight>(ball_)) {
        published_.control = Pass{world_.get<ecs::Player>(pass->from).rosterIndex(),
                                  world_.get<ecs::Player>(pass->to).rosterIndex()};
    } else if (const auto* shot = world_.try_get<ecs::ShotInFlight>(ball_)) {
        published_.control = Shot{world_.get<ecs::Player>(shot->from).rosterIndex(),shot->target};
    } else {
        const auto owner = world_.get<ecs::HeldBy>(ball_).player;
        published_.control = Possession{world_.get<ecs::Player>(owner).rosterIndex()};
    }
}
PlayerObservation Match::observe(int player) const {
    const auto entity=roster_.at(player);
    const auto& clock=world_.ctx().get<ecs::MatchClock>();
    const auto& brain=world_.get<PlayerBrain>(entity);
    const auto& identity=world_.get<ecs::Player>(entity);
    const auto at=published_.players[player];
    const int opposition=identity.side==ecs::Side::home ? teamSize : 0;
    float pressure=std::numeric_limits<float>::max();
    Point nearest{};
    for(int i=opposition;i<opposition+teamSize;++i) {
        const auto rival=published_.players[i];
        const float gap=footwork::distance(rival,at);
        if(gap<pressure) {pressure=gap;nearest=rival;}
    }
    const int possessor=std::visit([](const auto& control) {
        if constexpr(requires { control.owner; }) return control.owner;
        else return control.from;
    },published_.control);
    const float goalX=football::direction(identity.side,clock.phase)>0 ? pitchLength : 0;
    const Point face=published_.facing->at(player);
    const auto* held=world_.try_get<ecs::HeldBy>(ball_);
    const auto* pass=world_.try_get<ecs::PassInFlight>(ball_);
    const bool exposed=held?footwork::bootDistance(published_.players[possessor],published_.facing->at(possessor),published_.ball)>footwork::footReach
                           :pass && pass->settled;
    return {player,clock.ticks,clock.restart,identity.role,world_.get<PlayerProfile>(entity),at,published_.ball,
        possessor,pressure,std::hypot(goalX-at.x,pitchWidth/2-at.y),published_.score,brain.plan(clock.ticks,clock.restart),
        brain.usingModel(clock.ticks,clock.restart),brain.recent,brain.recentCount,(*published_.energy)[player],
        face,nearest,footwork::bootDistance(at,face,published_.ball),held!=nullptr,exposed,held?held->stationaryTicks:0,identity.id};
}
bool Match::applyPlan(const PlanProposal& proposal) {
    const auto& clock=world_.ctx().get<ecs::MatchClock>();
    if(mode_!=MatchMode::autonomous || !clock.running() || proposal.player<0 || proposal.player>=2*teamSize
        || proposal.restart!=clock.restart || proposal.observedTick>clock.ticks || clock.ticks-proposal.observedTick>planLifetime) return false;
    const auto& player=world_.get<ecs::Player>(roster_[proposal.player]);
    if(player.id!=proposal.id || !validPlan(player.role,proposal.plan)) return false;
    auto& brain=world_.get<PlayerBrain>(roster_[proposal.player]);
    if(brain.latest && brain.latest->restart==proposal.restart && proposal.observedTick<=brain.latest->observedTick) return false;
    plans_.publish({clock.ticks,proposal});
    brain.latest=proposal;
    return true;
}
} // namespace fm
