#pragma once
#include "player_profile.hpp"
#include <optional>
#include <random>

namespace fm {
enum class OnBall { pass, carry, shoot };
enum class Support { hold, offer, run, wide };
enum class Defending { cover, mark, press };
struct PlayerPlan {
    OnBall onBall;
    Support support;
    Defending defending;
    bool operator==(const PlayerPlan&) const = default;
};
inline constexpr std::array<std::string_view,3> onBallKeys{"pass","carry","shoot"};
inline constexpr std::array<std::string_view,4> supportKeys{"hold","offer","run","wide"};
inline constexpr std::array<std::string_view,3> defendingKeys{"cover","mark","press"};
PlayerPlan profilePlan(Role role,const PlayerProfile& profile);
bool validPlan(Role role,PlayerPlan plan);

struct PlanProposal {
    int player;
    std::uint32_t observedTick, restart;
    PlayerPlan plan;
    PlayerId id;
    bool operator==(const PlanProposal&) const = default;
};
struct AppliedPlan {
    std::uint32_t appliedTick;
    PlanProposal proposal;
    bool operator==(const AppliedPlan&) const = default;
};
inline constexpr auto planLifetime = 90 * ticksPerSecond;
struct PlayerBrain {
    PlayerBrain(std::uint32_t seed,PlayerId id,PlayerPlan initial);
    PlayerPlan baseline;
    std::optional<PlanProposal> latest;
    std::mt19937 random;
    std::array<MatchEvent,3> recent{};
    unsigned recentCount=0;
    std::uint32_t nextDecision=0;
    std::uint32_t nextPositionRead=0;
    void remember(MatchEvent event);
    bool usingModel(std::uint32_t tick,std::uint32_t restart) const;
    PlayerPlan plan(std::uint32_t tick,std::uint32_t restart) const;
};
struct PlayerObservation {
    int player;
    std::uint32_t tick,restart;
    Role role;
    PlayerProfile profile;
    Point position,ball;
    int possessionPlayer;
    float opponentDistance,goalDistance;
    Scoreboard score;
    PlayerPlan current;
    bool modelActive;
    std::array<MatchEvent,3> recent;
    unsigned recentCount;
    float energy{};
    Point facing{},nearestOpponent{};
    float bootDistance{};
    bool ballHeld{},ballExposed{};
    unsigned stationaryTicks{};
    PlayerId id;
};
}
