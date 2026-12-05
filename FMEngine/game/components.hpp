#pragma once

#include "match_state.hpp"
#include "player_profile.hpp"
#include "player_brain.hpp"
#include <entt/entity/entity.hpp>
#include <bitset>
#include <algorithm>

namespace fm::ecs {
enum class Side { home, away };

struct Player {
    Side side;
    int slot; // Position in this team's starting eleven.
    PlayerId id{};
    Role role=startingRole(slot);
    int anchor=slot; // Position in the starting formation, independent of the shirt.
    int rosterIndex() const { return (side == Side::home ? 0 : teamSize) + slot; }
};

struct Position { Point metres; };
struct Facing { Point forward{1.f,0.f}; };
struct FormationTarget { Point metres; };
struct Fitness {
    explicit Fitness(const PlayerProfile& profile):capacity(profile.initialEnergy()),energy(capacity) {}
    float capacity;
    double energy;
    float speed{};
    Point heading{};
    float movementFactor() const {
        return .62f+.38f*(capacity>0.f?static_cast<float>(energy)/capacity:0.f);
    }
    void spend(float metres,float stamina,float sprint=0.f) {
        energy=std::max(0.,energy-metres*(.0040-.0024*stamina)*(1.+.35*sprint));
    }
};
struct Ball {};
struct ChallengeRecovery { std::uint32_t readyAt = 0; };
struct ChallengeApproach { std::uint32_t nextRead{}, committedUntil{}; };
struct HeldBy {
    entt::entity player;
    std::uint32_t contestFrom=0,nextTouch=0;
    Point velocity{};
    unsigned stationaryTicks=0;
};
struct KickIntent { entt::entity receiver=entt::null; float goalY=0; std::optional<Point> crossTarget; };
struct PassInFlight {
    entt::entity from, to;
    Point target;  // Fixed at boot contact, in pitch metres.
    float speed;
    std::bitset<2*teamSize> attempted{};
    std::bitset<2*teamSize> offsideAtKick{};
    bool settled=false;
};
struct ShotInFlight { entt::entity from; Point target; entt::entity deflectedBy=entt::null; unsigned flightTicks{}; };
struct SetPiece { Restart kind; };
struct TeamInstructions { Mentality home=Mentality::balanced; };

struct MatchClock {
    Phase phase = Phase::firstHalf;
    std::uint32_t ticks = 0;
    std::uint32_t restart = 0;
    bool running() const { return phase == Phase::firstHalf || phase == Phase::secondHalf; }
};
} // namespace fm::ecs
