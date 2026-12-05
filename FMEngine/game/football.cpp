#include "football.hpp"
#include "footwork.hpp"
#include <physics.hpp>
#include <entt/entity/registry.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace fm::football {
const std::array<Point, teamSize> shape{{
    {4, 34}, {20, 9}, {18, 25}, {18, 43}, {20, 59},
    {37, 10}, {35, 26}, {35, 42}, {37, 58}, {48, 25}, {47, 43}
}};
float direction(ecs::Side side, Phase phase) {
    return (side == ecs::Side::home) != (phase == Phase::secondHalf) ? 1.f : -1.f;
}
float passSpeed(const PlayerProfile& kicker,bool cross) {
    return cross?17.f+6.f*kicker.unit(Attribute::crossing):15.f+5.f*kicker.unit(Attribute::passing);
}
float sample(std::mt19937& random) {
    return static_cast<float>(random() >> 8) * (1.f / 16777216.f);
}
bool offsideAtPass(float dir,Point ball,Point receiver,const std::array<Point,teamSize>& opponents) {
    const float forward=dir*receiver.x;
    if(forward<=dir*pitchLength/2 || forward<=dir*ball.x) return false;
    int levelOrAhead=0;
    for(Point p:opponents) if(dir*p.x>=forward && ++levelOrAhead==2) return false;
    return true;
}
namespace {
float mentalityBias(const entt::registry& world,ecs::Side side) {
    if(side!=ecs::Side::home) return 0.f;
    const auto mentality=world.ctx().get<ecs::TeamInstructions>().home;
    return static_cast<int>(mentality)-1.f;
}
float distance2(Point a, Point b) {
    const float x=a.x-b.x, y=a.y-b.y;
    return x*x+y*y;
}
bool widePlayer(Role role) { return role==Role::fullback || role==Role::wideMidfielder; }
bool attackingRole(Role role) { return role==Role::centralMidfielder || role==Role::wideMidfielder || role==Role::striker; }
bool wingAttack(Point ball,float goalX) {
    return std::abs(ball.x-goalX)<42.f && std::abs(ball.y-pitchWidth/2)>16.f;
}
}

void positionTeams(entt::registry& world, entt::entity ball, const Lineup& roster) {
    const Point at = world.get<ecs::Position>(ball).metres;
    const auto* held = world.try_get<ecs::HeldBy>(ball);
    const auto* pass = world.try_get<ecs::PassInFlight>(ball);
    const auto attacker = held ? held->player : pass ? pass->from : world.get<ecs::ShotInFlight>(ball).from;
    const auto attackingSide = world.get<ecs::Player>(attacker).side;
    const bool unprotected=held && footwork::bootDistance(world.get<ecs::Position>(attacker).metres,
        world.get<ecs::Facing>(attacker).forward,at)>footwork::footReach;
    const auto& clock = world.ctx().get<ecs::MatchClock>();
    const auto phase = clock.phase;
    const float attackDir=direction(attackingSide,phase);
    const Point threat=pass?pass->target:at;
    const Point defendedGoal{attackDir>0?pitchLength:0.f,pitchWidth/2};
    const float threatRange=std::sqrt(distance2(threat,defendedGoal));
    const float fraction=std::min(.45f,2.5f/std::max(threatRange,.01f));
    const Point screen{threat.x+(defendedGoal.x-threat.x)*fraction,threat.y+(defendedGoal.y-threat.y)*fraction};
    const int defence=attackingSide==ecs::Side::home?teamSize:0;
    const auto firstCentreBack=roster[defence+2],secondCentreBack=roster[defence+3];
    const auto screeningBack=distance2(world.get<ecs::Position>(firstCentreBack).metres,screen)<
                             distance2(world.get<ecs::Position>(secondCentreBack).metres,screen)?firstCentreBack:secondCentreBack;
    float last=0.f,secondLast=0.f;
    for(auto e:roster) if(world.get<ecs::Player>(e).side!=attackingSide) {
        const float x=world.get<ecs::Position>(e).metres.x;
        const float depth=attackDir>0?x:pitchLength-x;
        if(depth>=last) {secondLast=last;last=depth;}
        else secondLast=std::max(secondLast,depth);
    }
    auto chaser = entt::entity{entt::null};
    float nearest = std::numeric_limits<float>::max();
    for (auto e : roster) {
        const auto& player = world.get<ecs::Player>(e);
        if (player.side == attackingSide || player.role == Role::goalkeeper || world.get<ecs::ChallengeRecovery>(e).readyAt>clock.ticks) continue;
        const auto plan=world.get<PlayerBrain>(e).plan(clock.ticks,clock.restart);
        const float d = distance2(at,world.get<ecs::Position>(e).metres) * (plan.defending==Defending::press ? .68f : 1.f);
        if (d < nearest) { nearest=d; chaser=e; }
    }
    for (auto e : roster) {
        const auto& player = world.get<ecs::Player>(e);
        auto& brain=world.get<PlayerBrain>(e);
        if(clock.ticks<brain.nextPositionRead) continue;
        const auto& profile=world.get<PlayerProfile>(e);
        const unsigned initialOffset=brain.nextPositionRead==0?(player.rosterIndex()*7)%15:0;
        brain.nextPositionRead=clock.ticks+initialOffset+10+static_cast<unsigned>(9.f*(1.f-profile.unit(Attribute::determination)));
        const auto plan=brain.plan(clock.ticks,clock.restart);
        const bool attacking = player.side == attackingSide;
        const float dir = direction(player.side,phase);
        const float depth = dir > 0 ? at.x : pitchLength-at.x;
        Point target = shape[player.anchor];
        if (dir < 0) target.y = pitchWidth-target.y;
        if (player.role == Role::goalkeeper) {
            const float step=attacking ? (plan.support==Support::offer ? 1.8f : 0.f) :
                (plan.defending==Defending::press ? 2.4f : 0.f);
            target.x = std::clamp(2.f+step+depth*.04f,2.f,8.f);
            target.y = std::clamp(34.f+(at.y-34.f)*.18f,30.5f,37.5f);
            if(!attacking && threatRange<23.f) {
                const float advance=std::min(.30f,4.0f/std::max(threatRange,.01f));
                target.x=std::lerp(target.x,std::abs(threat.x-defendedGoal.x)*advance,.72f);
                target.y=std::lerp(target.y,defendedGoal.y+(threat.y-defendedGoal.y)*advance,.72f);
            }
        } else {
            float support=-4.f;
            if(attacking) {
                switch(plan.support) {
                case Support::hold: support=6.f; break;
                case Support::offer: support=14.f; break;
                case Support::run: support=24.f; break;
                case Support::wide: support=17.f; break;
                }
            }
            target.x = std::clamp(target.x + support + (depth-45.f)*.48f + 5.f*mentalityBias(world,player.side), 4.f, 98.f);
            if(attacking && e!=attacker && attackingRole(player.role) && plan.support==Support::run && depth>50.f)
                target.x=std::clamp(std::max(target.x,secondLast+1.4f),4.f,98.f);
            target.y = std::clamp(target.y+(at.y-34.f)*(attacking?.12f:.24f),3.f,65.f);
            if(attacking && plan.support==Support::wide) target.y=target.y<34.f ? 7.f : 61.f;
            if(attacking && plan.support==Support::offer) target.y+=(at.y-target.y)*.15f;
        }
        if (dir < 0) target.x = pitchLength-target.x;
        if(!attacking && plan.defending==Defending::mark && player.role!=Role::goalkeeper && e!=chaser) {
            const int rivals=player.side==ecs::Side::home ? teamSize : 0;
            Point marked=world.get<ecs::Position>(roster[rivals+1]).metres;
            for(int i=rivals+2;i<rivals+teamSize;++i) {
                const Point candidate=world.get<ecs::Position>(roster[i]).metres;
                if(distance2(candidate,target)<distance2(marked,target)) marked=candidate;
            }
            target.x+=.45f*(marked.x-dir*1.f-target.x);
            target.y+=.45f*(marked.y-target.y);
        }
        const float pressRange=plan.defending==Defending::press?16.f:9.f;
        auto& approach=world.get<ecs::ChallengeApproach>(e);
        const auto location=world.get<ecs::Position>(e).metres;
        if(!attacking && held && distance2(at,location)<64.f && clock.ticks>=approach.nextRead) {
            const auto& skill=world.get<PlayerProfile>(e);
            const auto& carrier=world.get<PlayerProfile>(attacker);
            const float commit=.12f+.10f*(skill.unit(Attribute::tackling)-carrier.unit(Attribute::firstTouch))
                +(plan.defending==Defending::press?.08f:0.f);
            auto& random=world.get<PlayerBrain>(e).random;
            approach.nextRead=clock.ticks+static_cast<unsigned>((2.8f+1.4f*sample(random))*ticksPerSecond);
            if(sample(random)<commit) approach.committedUntil=clock.ticks+2*ticksPerSecond;
        }
        if (e == chaser && distance2(at,world.get<ecs::Position>(e).metres)<pressRange*pressRange) {
            target = at;
            if(held) {
                const Point p=world.get<ecs::Position>(e).metres;
                const float d=std::hypot(p.x-at.x,p.y-at.y);
                const Point offset=d>.001f ? Point{(p.x-at.x)/d,(p.y-at.y)/d} : Point{-dir,0};
                const float spacing=clock.ticks<approach.committedUntil?contactSpacing:2.1f;
                target={at.x+offset.x*spacing,at.y+offset.y*spacing};
            }
        }
        if(!attacking && std::abs(defendedGoal.x-threat.x)<32.f && (e==firstCentreBack || e==secondCentreBack)) {
            if(wingAttack(threat,defendedGoal.x)) {
                // The fullback closes the wing. Each centre-back protects a different run.
                const int forwards=attackingSide==ecs::Side::home?0:teamSize;
                const bool near=e==screeningBack;
                const int nearSlot=threat.y<34.f?9:10;
                const Point runner=world.get<ecs::Position>(roster[forwards+(near?nearSlot:19-nearSlot)]).metres;
                const float cover=std::clamp(std::abs(defendedGoal.x-runner.x)-contactSpacing,3.5f,15.f);
                target={defendedGoal.x-attackDir*cover,std::clamp(runner.y+(threat.y-runner.y)*.06f,23.f,45.f)};
            } else if(e==screeningBack) target=screen;
            else {
                const float coverDepth=std::clamp(std::abs(defendedGoal.x-threat.x)*.50f,3.f,15.f);
                const float farSide=threat.y<defendedGoal.y?1.f:-1.f;
                target={defendedGoal.x-attackDir*coverDepth,defendedGoal.y+farSide*3.f};
            }
        }
        if(attacking && e!=attacker && player.role==Role::striker && wingAttack(threat,defendedGoal.x)) {
            const float wing=threat.y<34.f?-1.f:1.f;
            const bool nearPost=(player.anchor==9)==(wing<0);
            const float desiredDepth=pitchLength-(nearPost?7.5f:11.5f);
            const float onside=std::max(secondLast,attackDir>0?at.x:pitchLength-at.x)-1.f;
            const float runDepth=std::min(desiredDepth,onside);
            target={attackDir>0?runDepth:pitchLength-runDepth,34.f+wing*(nearPost?4.f:-4.5f)};
        }
        if(!attacking && held && clock.ticks>=world.get<ecs::ChallengeRecovery>(e).readyAt) {
            const float distance=footwork::distance(location,at);
            const bool waiting=held->stationaryTicks>=ticksPerSecond/2;
            if(distance<4.8f && (unprotected || waiting || clock.ticks<approach.committedUntil)) {
                // Close on the next touch while the carrier is running.
                const float horizon=std::min(.55f,distance/5.f);
                const Point next{at.x+held->velocity.x*horizon,at.y+held->velocity.y*horizon};
                const Point toward=footwork::towards(location,next,{-dir,0});
                target=footwork::local(next,toward,-footwork::controlDistance,0);
            }
        }
        if(!attacking && pass && !pass->settled && !pass->attempted[player.rosterIndex()] && player.role!=Role::goalkeeper &&
           clock.ticks>=world.get<ecs::ChallengeRecovery>(e).readyAt) {
            // Step into the passing lane before the ball arrives. The actual
            // interception still requires the moving ball to reach a boot.
            const Point end=pass->target;
            const Point along=footwork::towards(at,end,{attackDir,0});
            const float length=footwork::distance(at,end);
            const float lead=(location.x-at.x)*along.x+(location.y-at.y)*along.y;
            if(lead>0 && lead<length && lead<24.f) {
                const Point meet=footwork::local(at,along,lead,0);
                const float arrival=lead/pass->speed;
                const float speed=(1.7f+1.25f*profile.unit(Attribute::pace))*world.get<ecs::Fitness>(e).movementFactor();
                if(footwork::distance(location,meet)<footwork::controlDistance+speed*arrival)
                    target=footwork::local(meet,along,footwork::controlDistance,0);
            }
        }
        if (held && e == attacker && player.role != Role::goalkeeper) {
            target.x = std::clamp(location.x+dir*6.f,3.f,pitchLength-3.f);
            const bool downWing=widePlayer(player.role) && std::abs(location.y-34.f)>14.f &&
                                (plan.support==Support::wide || wingAttack(at,defendedGoal.x));
            target.y = downWing?std::clamp(location.y,5.f,63.f):std::clamp(location.y+(34.f-location.y)*.25f,3.f,65.f);
            if(chaser!=entt::null) {
                const Point rival=world.get<ecs::Position>(chaser).metres;
                if(distance2(at,rival)<36.f) {
                    const float escape=(at.y>=rival.y?1.f:-1.f)*3.5f;
                    target.y=std::clamp(at.y+escape,downWing && at.y>34.f?49.f:3.f,downWing && at.y<34.f?19.f:65.f);
                }
            }
        }
        world.get<ecs::FormationTarget>(e).metres = {std::clamp(target.x,0.f,pitchLength),std::clamp(target.y,0.f,pitchWidth)};
    }
}

namespace {
std::optional<float> clearFinishAim(const entt::registry& world,entt::entity owner,Point at,
                                    const Lineup& roster,std::mt19937& random) {
    const auto& player=world.get<ecs::Player>(owner);
    if(player.role==Role::goalkeeper) return std::nullopt;
    const auto& clock=world.ctx().get<ecs::MatchClock>();
    const float goalX=direction(player.side,clock.phase)>0?pitchLength:0.f;
    constexpr float middle=pitchWidth/2;
    const float range2=distance2(at,{goalX,middle});
    if(range2>17.f*17.f) return std::nullopt;
    const auto& skill=world.get<PlayerProfile>(owner);
    const auto plan=world.get<PlayerBrain>(owner).plan(clock.ticks,clock.restart);
    const float finishing=skill.unit(Attribute::finishing);
    const float radius=12.5f+2.5f*finishing+(plan.onBall==OnBall::shoot?1.f:0.f);
    const float angle=std::atan2(7.32f*std::abs(goalX-at.x),range2-3.66f*3.66f);
    if(range2>radius*radius || angle<.44f) return std::nullopt;

    const int first=player.side==ecs::Side::home?teamSize:0;
    const Point low{goalX,middle-2.4f},high{goalX,middle+2.4f};
    const Point shootingLine=footwork::towards(at,{goalX,middle},{1,0});
    const auto* facing=world.try_get<ecs::Facing>(owner);
    const bool mustTurn=facing && facing->forward.x*shootingLine.x+facing->forward.y*shootingLine.y<.35f;
    bool lowOpen=true,highOpen=true;
    for(int i=1;i<teamSize;++i) {
        const Point defender=world.get<ecs::Position>(roster[first+i]).metres;
        if(mustTurn && distance2(at,defender)<football::tackleReach*football::tackleReach) return std::nullopt;
        // A marker chasing from behind cannot block the forward shooting lane.
        if((defender.x-at.x)*(goalX-at.x)+(defender.y-at.y)*(middle-at.y)<=0.f) continue;
        if(distance2(at,defender)<2.75f*2.75f) return std::nullopt;
        lowOpen=lowOpen && physics::segmentDistanceSquared(at,low,defender)>2.f*2.f;
        highOpen=highOpen && physics::segmentDistanceSquared(at,high,defender)>2.f*2.f;
        if(!lowOpen && !highOpen) return std::nullopt;
    }
    const Point keeper=world.get<ecs::Position>(roster[first]).metres;
    const float lowSpace=physics::segmentDistanceSquared(at,low,keeper);
    const float highSpace=physics::segmentDistanceSquared(at,high,keeper);
    const bool targetHigh=highOpen && (!lowOpen || (lowSpace==highSpace?sample(random)<.5f:highSpace>lowSpace));
    const float spread=10.f+.20f*std::sqrt(range2)-3.f*finishing-1.6f*skill.unit(Attribute::composure);
    return (targetHigh?high.y:low.y)+(sample(random)-.5f)*spread;
}
}

std::optional<float> quickFinishAim(entt::registry& world,entt::entity ball,const Lineup& roster,std::uint32_t tick,bool receiving) {
    if((!receiving && tick%(ticksPerSecond/4)!=0) || world.all_of<ecs::SetPiece>(ball)) return std::nullopt;
    const auto* held=world.try_get<ecs::HeldBy>(ball);
    if(!held || (!receiving && tick<held->contestFrom)) return std::nullopt;
    if(receiving) {
        const float dir=direction(world.get<ecs::Player>(held->player).side,world.ctx().get<ecs::MatchClock>().phase);
        const Point goal{dir>0?pitchLength:0.f,pitchWidth/2};
        const auto forward=world.get<ecs::Facing>(held->player).forward;
        const auto line=footwork::towards(world.get<ecs::Position>(ball).metres,goal,forward);
        if(forward.x*line.x+forward.y*line.y<.35f) return std::nullopt;
    }
    return clearFinishAim(world,held->player,world.get<ecs::Position>(ball).metres,roster,world.get<PlayerBrain>(held->player).random);
}

Decision choose(const entt::registry& world, entt::entity owner,Point at,
                const Lineup& roster, std::mt19937& random,bool mustPass) {
    if(!mustPass) {
        if(auto aim=clearFinishAim(world,owner,at,roster,random)) return {Action::shoot,entt::null,*aim};
    }
    const auto& player = world.get<ecs::Player>(owner);
    const auto& skills = world.get<PlayerProfile>(owner);
    const auto& clock=world.ctx().get<ecs::MatchClock>();
    const auto plan=world.get<PlayerBrain>(owner).plan(clock.ticks,clock.restart);
    const float dir = direction(player.side,world.ctx().get<ecs::MatchClock>().phase);
    const float goalX = dir > 0 ? pitchLength : 0;
    const float range = std::hypot(goalX-at.x,34.f-at.y);
    std::array<Point,teamSize> defenders;
    const int opposition = player.side == ecs::Side::home ? teamSize : 0;
    int nearest=0;
    for (int i=0; i<teamSize; ++i) {
        defenders[i]=world.get<ecs::Position>(roster[opposition+i]).metres;
        if (distance2(at,defenders[i]) < distance2(at,defenders[nearest])) nearest=i;
    }
    const float shooting = skills.unit(range > 18.f ? Attribute::longShots : Attribute::finishing);
    const float mentality=mentalityBias(world,player.side);
    const float goalDepth=std::abs(goalX-at.x);
    const float opening=std::atan2(7.32f*goalDepth,range*range-3.66f*3.66f);
    const float pressure=std::clamp(1.f-std::sqrt(distance2(at,defenders[nearest]))/6.f,0.f,1.f);
    if(!mustPass && player.role!=Role::goalkeeper && wingAttack(at,goalX)) {
        entt::entity runner=entt::null;
        Point landing{};
        float best=-std::numeric_limits<float>::max();
        if(goalDepth<17.f) for(auto e:roster) {
            const auto& mate=world.get<ecs::Player>(e);
            const auto p=world.get<ecs::Position>(e).metres;
            if(e==owner || mate.side!=player.side || !attackingRole(mate.role) || std::abs(p.x-goalX)>19.f ||
               std::abs(p.y-34.f)>12.f || offsideAtPass(dir,at,p,defenders)) continue;
            const float depth=std::clamp(std::abs(goalX-p.x)-2.f,5.5f,15.f);
            const Point meet{goalX-dir*depth,std::clamp(p.y,26.f,42.f)};
            float space=9.f, lane=9.f;
            for(auto d:defenders) {
                space=std::min(space,distance2(d,meet));
                lane=std::min(lane,physics::segmentDistanceSquared(at,meet,d));
            }
            if(space<4.f || lane<1.6f) continue;
            const float score=std::sqrt(space)+std::sqrt(lane)+2.f*world.get<PlayerProfile>(e).unit(Attribute::finishing)-.10f*depth;
            if(score>best) {best=score;runner=e;landing=meet;}
        }
        if(runner!=entt::null) {
            const float error=.4f+2.2f*(1.f-skills.unit(Attribute::crossing));
            landing.x+=(sample(random)-.5f)*error;
            landing.y+=(sample(random)-.5f)*error;
            return {Action::cross,runner,0,landing};
        }
        if(widePlayer(player.role) && goalDepth>9.f && pressure<.38f &&
           (plan.onBall==OnBall::carry || sample(random)<.6f)) return {Action::carry};
    }
    const float preference=(plan.onBall==OnBall::shoot?1.35f:.85f)*(1.f+.18f*mentality);
    const float shootChance=std::clamp(opening,.04f,1.3f)*(.038f+.073f*shooting+.020f*skills.unit(Attribute::bravery))
        *(1.f-.50f*pressure)*preference;
    if (!mustPass && player.role != Role::goalkeeper && range < 30.f && sample(random)<shootChance) {
        const Point low{goalX,34.f-2.45f},high{goalX,34.f+2.45f};
        const float lowSpace=physics::segmentDistanceSquared(at,low,defenders[0]);
        const float highSpace=physics::segmentDistanceSquared(at,high,defenders[0]);
        const float corner=lowSpace>highSpace?low.y:high.y;
        const float spread=9.f+.20f*range+4.f*pressure-4.f*shooting-1.5f*skills.unit(Attribute::composure);
        const float aim=corner+(sample(random)-.5f)*spread;
        return {Action::shoot,entt::null,aim};
    }
    const float carryChance = .18f + .23f*skills.unit(Attribute::dribbling) - .10f*skills.unit(Attribute::teamwork)
        + (plan.onBall==OnBall::carry ? .26f : -.12f);
    if (!mustPass && player.role != Role::goalkeeper && distance2(at,defenders[nearest]) > 25.f && sample(random)<carryChance)
        return {Action::carry};
    float best = -std::numeric_limits<float>::max();
    auto receiver = owner;
    const auto* facing=world.try_get<ecs::Facing>(owner);
    for (auto e : roster) {
        const auto& mate=world.get<ecs::Player>(e);
        if (e==owner || mate.side!=player.side) continue;
        const Point to=world.get<ecs::Position>(e).metres;
        const float distance=std::sqrt(distance2(at,to));
        float lane=10000.f, space=10000.f;
        for (auto defender : defenders) {
            lane=std::min(lane,physics::segmentDistanceSquared(at,to,defender));
            space=std::min(space,distance2(to,defender));
        }
        const bool cross = range < 40.f && std::abs(at.y-34.f) > 15.f && std::abs(to.y-34.f) < 12.f;
        const auto passSkill = cross ? Attribute::crossing : distance > 23.f ? Attribute::longPassing : Attribute::passing;
        const float reception = world.get<PlayerProfile>(e).unit(Attribute::firstTouch);
        const float lineError=.25f+.85f*(1.f-skills.unit(Attribute::composure));
        const Point perceivedRunner{to.x-dir*lineError,to.y};
        const float offsideRisk=!mustPass && offsideAtPass(dir,at,perceivedRunner,defenders)
            ? 5.f+4.f*skills.unit(Attribute::passing) : 0.f;
        const Point line=footwork::towards(at,to,{dir,0});
        const float facingCost=facing?pressure*3.f*(1.f-line.x*facing->forward.x-line.y*facing->forward.y):0.f;
        const float utility = (.18f+.09f*mentality)*dir*(to.x-at.x) - .32f*std::abs(distance-16.f)
            + 4.f*skills.unit(passSkill) + 2.5f*reception
            + std::min(7.f,std::sqrt(space)) + .75f*std::min(5.f,std::sqrt(lane))
            - (mate.role==Role::goalkeeper ? 8.f : 0.f) - offsideRisk - facingCost + 10.f*sample(random);
        if (utility>best) { best=utility; receiver=e; }
    }
    return {Action::pass,receiver};
}
}
