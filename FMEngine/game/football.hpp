#pragma once
#include "components.hpp"
#include "footwork.hpp"
#include <entt/entity/entity.hpp>
#include <optional>
#include <random>

namespace fm::football {
using Lineup = std::array<entt::entity, 2 * teamSize>;
enum class Action { carry, pass, shoot, cross };
inline constexpr float contactSpacing = footwork::scaled(2.5f);
inline constexpr float tackleReach = 2.85f;
struct Decision {
    Action action;
    entt::entity player = entt::null;
    float goalY = 0;
    std::optional<Point> crossTarget;
};
float direction(ecs::Side side, Phase phase);
float passSpeed(const PlayerProfile& kicker,bool cross);
float sample(std::mt19937& random);
void positionTeams(entt::registry& world, entt::entity ball, const Lineup& roster);
std::optional<float> quickFinishAim(entt::registry& world,entt::entity ball,const Lineup& roster,std::uint32_t tick,bool receiving=false);
Decision choose(const entt::registry& world, entt::entity owner,Point ballAt,
                const Lineup& roster, std::mt19937& random,bool mustPass=false);
bool offsideAtPass(float direction,Point ball,Point receiver,const std::array<Point,teamSize>& opponents);
extern const std::array<Point, teamSize> shape;
}
