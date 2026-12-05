#include "systems.hpp"
#include "football.hpp"
#include "footwork.hpp"
#include <physics.hpp>
#include <entt/entity/registry.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace fm::systems {
namespace {
int opposition(const entt::registry& world,entt::entity player) {
    return world.get<ecs::Player>(player).side==ecs::Side::home ? teamSize : 0;
}
Point playerFacing(const entt::registry& world,entt::entity player) {
    if(auto* face=world.try_get<ecs::Facing>(player)) return face->forward;
    return {world.get<ecs::Player>(player).side==ecs::Side::home?1.f:-1.f,0};
}
void separateBall(Point& body,Point& ball,Point fallback) {
    constexpr float separation=footwork::bodyRadius+footwork::ballRadius;
    const Point normal=footwork::towards(body,ball,fallback);
    if(footwork::distance(body,ball)>=separation) return;
    ball=footwork::local(body,normal,separation,0);
    ball.x=std::clamp(ball.x,0.f,pitchLength);ball.y=std::clamp(ball.y,0.f,pitchWidth);
    if(footwork::distance(body,ball)<separation-.001f)
        body=footwork::local(ball,normal,-separation,0);
}

void separateContact(Point& owner,Point& opponent) {
    constexpr float radius=football::contactSpacing/2;
    physics::Body2D carrier{{owner,radius},{},0.f};
    physics::Body2D defender{{opponent,radius},{},1.f};
    if(!physics::resolve(carrier,defender)) return;
    opponent=defender.shape.centre;
    // At a touchline, translate the pair together so correction preserves their separation.
    const Point inside{std::clamp(opponent.x,0.f,pitchLength),std::clamp(opponent.y,0.f,pitchWidth)};
    owner.x+=inside.x-opponent.x;
    owner.y+=inside.y-opponent.y;
    opponent=inside;
}

std::optional<BallResult> challengeCarrier(entt::registry& world,entt::entity ball,
                                           const football::Lineup& roster,std::uint32_t tick) {
    auto& held=world.get<ecs::HeldBy>(ball);
    const auto owner=held.player;
    auto& position=world.get<ecs::Position>(owner).metres;
    const int first=opposition(world,owner);
    const Point ballAt=world.get<ecs::Position>(ball).metres;
    const bool exposed=footwork::bootDistance(position,playerFacing(world,owner),ballAt)>footwork::footReach;
    float nearest=footwork::footReach;
    entt::entity defender=entt::null;
    for(int i=first;i<first+teamSize;++i) {
        const auto rival=roster[i];
        auto& at=world.get<ecs::Position>(rival).metres;
        separateContact(position,at);
        if((!exposed && tick<held.contestFrom) || tick<world.get<ecs::ChallengeRecovery>(rival).readyAt) continue;
        const float toe=footwork::bootDistance(at,playerFacing(world,rival),ballAt);
        const auto* approach=world.try_get<ecs::ChallengeApproach>(rival);
        if(!exposed && approach && tick>=approach->committedUntil && toe>footwork::ballRadius+footwork::toeRadius) continue;
        if(toe<nearest) {
            nearest=toe; defender=rival;
        }
    }
    if(defender==entt::null) return std::nullopt;
    const auto& d=world.get<PlayerProfile>(defender);
    const auto& a=world.get<PlayerProfile>(owner);
    const float challenge=.76f*d.unit(Attribute::tackling)+.16f*d.unit(Attribute::marking)+.08f*d.unit(Attribute::bravery);
    const float shielding=.68f*a.unit(Attribute::dribbling)+.22f*a.unit(Attribute::firstTouch)+.10f*a.unit(Attribute::composure);
    const float strength=d.unit(Attribute::strength)-a.unit(Attribute::strength);
    const float chance=std::clamp(.51f+.65f*(challenge-shielding)+.08f*strength-.08f*nearest/footwork::footReach,.08f,.90f);
    world.get<ecs::ChallengeRecovery>(defender).readyAt=tick+static_cast<unsigned>((1.20f-.35f*d.unit(Attribute::tackling))*ticksPerSecond);
    if(!exposed && football::sample(world.get<PlayerBrain>(defender).random)>=chance) return std::nullopt;
    auto& recovery=world.get<ecs::ChallengeRecovery>(owner);
    recovery.readyAt=std::max(recovery.readyAt,tick+ticksPerSecond);
    givePossession(world,ball,defender,tick);
    return BallResult{EventKind::tackle,defender,owner};
}

std::optional<BallResult> interceptPass(entt::registry& world,entt::entity ball,const football::Lineup& roster,
                                        ecs::PassInFlight& pass,Point previous,Point current,std::uint32_t tick) {
    const auto sender=pass.from;
    const int first=opposition(world,sender);
    int closest=-1;
    float nearest=std::numeric_limits<float>::max();
    for(int i=first;i<first+teamSize;++i) {
        if(pass.attempted[world.get<ecs::Player>(roster[i]).rosterIndex()] || tick<world.get<ecs::ChallengeRecovery>(roster[i]).readyAt) continue;
        const auto& skill=world.get<PlayerProfile>(roster[i]);
        const float reach=.375f+.30f*skill.unit(Attribute::marking);
        const auto body=world.get<ecs::Position>(roster[i]).metres;
        const auto facing=playerFacing(world,roster[i]);
        const float d=std::min(physics::segmentDistanceSquared(previous,current,footwork::local(body,facing,footwork::toeForward,-footwork::footSide)),
                               physics::segmentDistanceSquared(previous,current,footwork::local(body,facing,footwork::toeForward, footwork::footSide)));
        if(d<reach*reach && d<nearest) {nearest=d; closest=i;}
    }
    if(closest<0) return std::nullopt;
    pass.attempted.set(world.get<ecs::Player>(roster[closest]).rosterIndex());
    const auto defender=roster[closest];
    const auto& d=world.get<PlayerProfile>(defender);
    const auto& a=world.get<PlayerProfile>(sender);
    const float reading=.65f*d.unit(Attribute::marking)+.35f*d.unit(Attribute::tackling);
    const float delivery=.70f*a.unit(Attribute::passing)+.30f*a.unit(Attribute::firstTouch);
    const float chance=.58f+.40f*(reading-delivery);
    world.get<ecs::ChallengeRecovery>(defender).readyAt=tick+ticksPerSecond/2;
    if(football::sample(world.get<PlayerBrain>(defender).random)>=chance) return std::nullopt;
    givePossession(world,ball,defender,tick);
    return BallResult{EventKind::interception,defender,sender};
}
}
Point passTarget(const entt::registry& world,entt::entity receiver,Point origin,float speed) {
    Point meet=world.get<ecs::Position>(receiver).metres;
    if(const auto* runner=world.try_get<ecs::Fitness>(receiver)) {
        const float flight=std::min(1.5f,footwork::distance(origin,meet)/speed);
        meet=footwork::local(meet,runner->heading,runner->speed*flight,0);
    }
    const auto incoming=footwork::towards(meet,origin,{1,0});
    const auto target=footwork::local(meet,incoming,footwork::controlDistance,0);
    return {std::clamp(target.x,0.f,pitchLength),std::clamp(target.y,0.f,pitchWidth)};
}
Point kickDirection(const entt::registry& world,entt::entity ball,entt::entity player,const ecs::KickIntent& kick) {
    const float dir=football::direction(world.get<ecs::Player>(player).side,world.ctx().get<ecs::MatchClock>().phase);
    const auto origin=world.get<ecs::Position>(ball).metres;
    Point target{dir>0?pitchLength:0.f,kick.goalY};
    if(kick.crossTarget) target=*kick.crossTarget;
    else if(kick.receiver!=entt::null)
        target=passTarget(world,kick.receiver,origin,football::passSpeed(world.get<PlayerProfile>(player),false));
    return footwork::towards(origin,target,{dir,0});
}
void returnToFormation(entt::registry& world,entt::entity ball) {
    auto* held=ball!=entt::null?world.try_get<ecs::HeldBy>(ball):nullptr;
    const auto* pass=ball!=entt::null?world.try_get<ecs::PassInFlight>(ball):nullptr;
    const auto* shot=ball!=entt::null?world.try_get<ecs::ShotInFlight>(ball):nullptr;
    const auto* kick=ball!=entt::null?world.try_get<ecs::KickIntent>(ball):nullptr;
    const Point ballAt=ball!=entt::null?world.get<ecs::Position>(ball).metres:Point{};
    world.view<ecs::Position, const ecs::FormationTarget>().each(
        [&](entt::entity entity, ecs::Position& position, const ecs::FormationTarget& formation) {
            Point target=formation.metres;
            const bool collect=pass && pass->settled && entity!=pass->from &&
                               (pass->to==entity || footwork::distance(position.metres,ballAt)<5.f);
            if(collect) {
                const Point toward=footwork::towards(position.metres,ballAt,playerFacing(world,entity));
                target=footwork::local(ballAt,toward,-footwork::controlDistance,0);
            } else if(pass && pass->to==entity) {
                const Point meet=pass->target;
                const Point across=footwork::towards(ballAt,meet,playerFacing(world,entity));
                target=footwork::local(meet,across,footwork::controlDistance,0);
            }
            auto* fitness=world.try_get<ecs::Fitness>(entity);
            if(!fitness) {
                const auto* skill=world.try_get<PlayerProfile>(entity);
                const float speed=skill?2.1f+.7f*skill->unit(Attribute::determination)+.4f*skill->unit(Attribute::discipline):2.8f;
                physics::moveTowards(position.metres,target,speed/ticksPerSecond);
                return;
            }
            const auto& skill=world.get<PlayerProfile>(entity);
            if(shot && shot->deflectedBy==entt::null) {
                const auto& player=world.get<ecs::Player>(entity);
                if(player.role==Role::goalkeeper && player.side!=world.get<ecs::Player>(shot->from).side) {
                    // The save system owns this movement until the shot has passed or been played.
                    fitness->speed=0;
                    return;
                }
            }
            if(auto* face=world.try_get<ecs::Facing>(entity)) {
                Point desired=footwork::towards(position.metres,target,face->forward);
                const float rate=(3.8f+3.4f*skill.unit(Attribute::agility))*fitness->movementFactor();
                if(held && held->player==entity) {
                    if(kick) desired=kickDirection(world,ball,entity,*kick);
                    const Point radial=footwork::towards(position.metres,ballAt,face->forward);
                    const float gap=footwork::distance(position.metres,ballAt);
                    if(gap>footwork::controlDistance+0.2f) {
                        target=footwork::local(ballAt,radial,-footwork::controlDistance,0);
                        desired=radial;
                    } else if(kick || radial.x*desired.x+radial.y*desired.y<.90f ||
                              footwork::bootDistance(position.metres,face->forward,ballAt)>footwork::footReach) {
                        // Pivot around the actual ball with the toes facing it throughout the turn.
                        if(footwork::bootDistance(position.metres,face->forward,ballAt)<=footwork::footReach)
                            held->velocity={};
                        const Point next=footwork::turn(radial,desired,rate/ticksPerSecond);
                        const float radius=gap+std::clamp(footwork::controlDistance-gap,-.05f,.05f);
                        const Point stance=footwork::local(ballAt,next,-radius,0);
                        fitness->spend(footwork::distance(position.metres,stance),skill.unit(Attribute::stamina));
                        position.metres=stance;
                        face->forward=footwork::turn(face->forward,next,rate/ticksPerSecond);
                        fitness->speed=0;
                        return;
                    }
                } else if(collect || (pass && (pass->to==entity ||
                          world.get<ecs::Player>(entity).side!=world.get<ecs::Player>(pass->from).side) &&
                          footwork::distance(position.metres,ballAt)<9.f)) {
                    desired=footwork::towards(position.metres,ballAt,face->forward);
                } else if(held && world.get<ecs::Player>(entity).side!=world.get<ecs::Player>(held->player).side &&
                          footwork::distance(position.metres,ballAt)<4.8f) {
                    // Track the ball even while planting the foot or moving sideways to challenge.
                    desired=footwork::towards(position.metres,ballAt,face->forward);
                }
                face->forward=footwork::turn(face->forward,desired,rate/ticksPerSecond);
            }
            const float dx=target.x-position.metres.x,dy=target.y-position.metres.y;
            const float distance=std::hypot(dx,dy);
            if(distance==0.f) {fitness->speed=0;return;}
            const Point heading{dx/distance,dy/distance};
            const float turn=1.f-std::clamp(fitness->heading.x*heading.x+fitness->heading.y*heading.y,-1.f,1.f);
            const float fatigue=fitness->movementFactor();
            const float sprint=std::clamp((distance-4.f)/7.f,0.f,1.f);
            const float topSpeed=(1.70f+1.25f*skill.unit(Attribute::pace)+.27f*skill.unit(Attribute::determination)
                                  +.13f*skill.unit(Attribute::discipline))*fatigue*(1.f+.50f*sprint);
            const float acceleration=(3.5f+5.f*skill.unit(Attribute::acceleration))*fatigue;
            const float deceleration=acceleration*1.35f;
            const float desiredSpeed=std::min(topSpeed,std::sqrt(2.f*deceleration*distance))*
                                     (1.f-turn*(.43f-.18f*skill.unit(Attribute::agility)));
            const float oldSpeed=fitness->speed;
            const float braking=deceleration*(1.f+turn*.35f*(1.f-skill.unit(Attribute::agility)));
            fitness->speed+=std::clamp(desiredSpeed-oldSpeed,-braking/ticksPerSecond,acceleration/ticksPerSecond);
            const float turnRate=(3.8f+3.4f*skill.unit(Attribute::agility))*fatigue;
            fitness->heading=oldSpeed<.25f?heading:footwork::turn(fitness->heading,heading,turnRate/ticksPerSecond);
            const float travelled=std::min(distance,fitness->speed/ticksPerSecond);
            position.metres=travelled==distance?target:footwork::local(position.metres,fitness->heading,travelled,0);
            fitness->spend(travelled,skill.unit(Attribute::stamina),sprint);
            if(travelled==distance) fitness->speed=0.f;
        });
}

void givePossession(entt::registry& world, entt::entity ball, entt::entity player,std::uint32_t tick) {
    world.emplace_or_replace<ecs::HeldBy>(ball,player,tick+ticksPerSecond/2,tick);
    world.remove<ecs::KickIntent>(ball);
    world.remove<ecs::PassInFlight>(ball);
    world.remove<ecs::ShotInFlight>(ball);
    separateBall(world.get<ecs::Position>(player).metres,world.get<ecs::Position>(ball).metres,playerFacing(world,player));
}
void placeRestart(entt::registry& world,entt::entity ball,entt::entity player,Point spot,Point facing,std::uint32_t tick) {
    const Point stance=footwork::local(spot,facing,-footwork::controlDistance,0);
    world.get<ecs::Facing>(player).forward=facing;
    world.get<ecs::Position>(player).metres=world.get<ecs::FormationTarget>(player).metres=stance;
    world.get<ecs::Position>(ball).metres=spot;
    givePossession(world,ball,player,tick);
}

namespace {
void dribble(entt::registry& world,entt::entity ball,ecs::HeldBy& held,Point& at,std::uint32_t tick) {
    const auto owner=held.player;
    auto& body=world.get<ecs::Position>(owner).metres;
    const Point forward=playerFacing(world,owner);
    const auto* motion=world.try_get<ecs::Fitness>(owner);
    const float speed=motion?motion->speed:0;
    auto& velocity=held.velocity;
    if(tick>=held.nextTouch && footwork::bootDistance(body,forward,at)<=footwork::footReach) {
        if(speed<.15f || world.all_of<ecs::KickIntent>(ball)) velocity={};
        else {
            const float skill=world.get<PlayerProfile>(owner).unit(Attribute::dribbling);
            const float lateral=(at.y-body.y)*forward.x-(at.x-body.x)*forward.y;
            const float interval=.14f+.08f*(1.f-skill);
            const float nextSide=lateral>0?-0.19f:0.19f;
            // The body has already advanced on this tick, while the ball has not.
            const Point previousBody=footwork::local(body,motion->heading,-speed/ticksPerSecond,0);
            const Point touch=footwork::local(previousBody,forward,footwork::controlDistance,nextSide);
            // Lead the running foot by one touch interval and compensate for rolling friction.
            velocity={motion->heading.x*speed+std::clamp((touch.x-at.x)/interval,-4.f,4.f),
                      motion->heading.y*speed+std::clamp((touch.y-at.y)/interval,-4.f,4.f)};
            const Point rolling=footwork::towards({},velocity,forward);
            velocity=footwork::local(velocity,rolling,.5f*footwork::rollingDrag*interval,0);
            held.nextTouch=tick+static_cast<unsigned>(interval*ticksPerSecond);
        }
    }
    at.x+=velocity.x/ticksPerSecond; at.y+=velocity.y/ticksPerSecond;
    const float v=std::hypot(velocity.x,velocity.y);
    if(v>0) {
        const float drag=std::max(0.f,1.f-footwork::rollingDrag/(ticksPerSecond*v));
        velocity.x*=drag;velocity.y*=drag;
    }
    if(at.x<0 || at.x>pitchLength) {at.x=std::clamp(at.x,0.f,pitchLength);velocity.x=0;}
    if(at.y<0 || at.y>pitchWidth) {at.y=std::clamp(at.y,0.f,pitchWidth);velocity.y=0;}
    if(footwork::distance(body,at)<footwork::bodyRadius+footwork::ballRadius) {
        const Point normal=footwork::towards(body,at,forward);
        if(world.all_of<ecs::KickIntent>(ball))
            body=footwork::local(at,normal,-footwork::bodyRadius-footwork::ballRadius,0);
        else separateBall(body,at,forward);
        const float inward=std::min(0.f,velocity.x*normal.x+velocity.y*normal.y);
        velocity.x-=inward*normal.x;velocity.y-=inward*normal.y;
    }
}
}

std::optional<BallResult> moveBall(entt::registry& world, entt::entity ball,
                                    const std::array<entt::entity,2*teamSize>& roster, bool contested,std::uint32_t tick) {
    auto& position = world.get<ecs::Position>(ball);
    if (auto* pass = world.try_get<ecs::PassInFlight>(ball)) {
        const auto sender = pass->from;
        const auto receiver = pass->to;
        if(pass->settled && contested) {
            float closest=footwork::footReach;
            entt::entity collector=entt::null;
            for(auto e:roster) {
                if(e==sender || tick<world.get<ecs::ChallengeRecovery>(e).readyAt) continue;
                const float toe=footwork::bootDistance(world.get<ecs::Position>(e).metres,playerFacing(world,e),position.metres);
                if(toe<closest) {closest=toe;collector=e;}
            }
            if(collector==entt::null) return std::nullopt;
            const auto& player=world.get<ecs::Player>(collector);
            if(pass->offsideAtKick[player.rosterIndex()]) return BallResult{EventKind::offside,collector,sender};
            const auto kind=player.side==world.get<ecs::Player>(sender).side?EventKind::passReceived:EventKind::interception;
            givePossession(world,ball,collector,tick);
            return BallResult{kind,collector,sender};
        }
        const Point body=world.get<ecs::Position>(receiver).metres;
        const Point previous=position.metres;
        const bool reached=physics::moveTowards(position.metres,pass->target,pass->speed/ticksPerSecond);
        if (contested) {
            if(auto interception=interceptPass(world,ball,roster,*pass,previous,position.metres,tick)) return interception;
        }
        const auto* face=world.try_get<ecs::Facing>(receiver);
        const bool atBoot=face?footwork::bootDistance(body,face->forward,position.metres)<=footwork::footReach:
                               reached && footwork::distance(body,position.metres)<=footwork::controlDistance+.001f;
        if(atBoot) {
            if(pass->offsideAtKick[world.get<ecs::Player>(receiver).rosterIndex()]) return BallResult{EventKind::offside,receiver,sender};
            givePossession(world, ball, receiver,tick);
            return BallResult{EventKind::passReceived,receiver,sender};
        }
        pass->settled=reached;
    } else if (auto* shot = world.try_get<ecs::ShotInFlight>(ball)) {
        const auto shooter = shot->from;
        const auto keeper = roster[world.get<ecs::Player>(shooter).side == ecs::Side::home ? teamSize : 0];
        const Point previous=position.metres;
        const auto& striker=world.get<PlayerProfile>(shooter);
        const float shotSpeed=24.f+7.f*striker.unit(Attribute::strength)+3.f*striker.unit(Attribute::finishing);
        const bool reached = physics::moveTowards(position.metres,shot->target,shotSpeed/ticksPerSecond);
        auto& gloves = world.get<ecs::Position>(keeper).metres;
        const float ability=world.get<PlayerProfile>(keeper).unit(Attribute::goalkeeping);
        const float reach = 1.0f + .85f*ability;
        ++shot->flightTicks;
        if(contested && shot->deflectedBy==entt::null && shot->flightTicks>(.32f-.12f*ability)*ticksPerSecond) {
            const float dx=shot->target.x-previous.x;
            const float fraction=std::abs(dx)>.01f?std::clamp((gloves.x-previous.x)/dx,0.f,1.f):1.f;
            const float crossing=previous.y+fraction*(shot->target.y-previous.y);
            auto* fitness=world.try_get<ecs::Fitness>(keeper);
            const float diveStep=(2.3f+1.7f*ability)*(fitness?fitness->movementFactor():1.f)/ticksPerSecond;
            const float movement=std::clamp(crossing-gloves.y,-diveStep,diveStep);
            gloves.y+=movement;
            if(fitness) fitness->spend(std::abs(movement),world.get<PlayerProfile>(keeper).unit(Attribute::stamina));
        }
        const float gloveDistance=physics::segmentDistanceSquared(previous,position.metres,gloves);
        if (shot->deflectedBy==entt::null && gloveDistance < reach*reach) {
            if(contested && gloveDistance>.45f*reach*reach && std::abs(shot->target.y-pitchWidth/2)<3.66f &&
               football::sample(world.get<PlayerBrain>(keeper).random)<.55f) {
                shot->deflectedBy=keeper;
                shot->target.y=pitchWidth/2+(shot->target.y>=pitchWidth/2?5.5f:-5.5f);
                return BallResult{EventKind::save,keeper,shooter};
            }
            givePossession(world,ball,keeper,tick);
            return BallResult{EventKind::save,keeper,shooter};
        }
        if (reached) {
            if(shot->deflectedBy!=entt::null) return BallResult{EventKind::corner,shooter,shot->deflectedBy};
            const bool scored = std::abs(shot->target.y - pitchWidth/2) < 3.66f;
            givePossession(world,ball,keeper,tick);
            if (scored) return BallResult{EventKind::goal,shooter,keeper};
            return BallResult{EventKind::goalKick,keeper,shooter};
        }
    } else {
        if(contested) {
            if(auto tackle=challengeCarrier(world,ball,roster,tick)) return tackle;
        }
        auto& held=world.get<ecs::HeldBy>(ball);
        const Point previous=position.metres;
        dribble(world,ball,held,position.metres,tick);
        held.stationaryTicks=footwork::distance(previous,position.metres)<.35f/ticksPerSecond?held.stationaryTicks+1:0;
    }
    return std::nullopt;
}

} // namespace fm::systems
