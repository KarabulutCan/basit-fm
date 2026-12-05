#pragma once

#include "components.hpp"
#include <optional>

namespace fm::systems {
void returnToFormation(entt::registry& world,entt::entity ball=entt::null);
Point passTarget(const entt::registry& world,entt::entity receiver,Point origin,float speed);
Point kickDirection(const entt::registry& world,entt::entity ball,entt::entity player,const ecs::KickIntent& kick);
void placeRestart(entt::registry& world,entt::entity ball,entt::entity player,Point spot,Point facing,std::uint32_t tick);
struct BallResult {
    EventKind kind;
    entt::entity player;
    entt::entity other;
};
std::optional<BallResult> moveBall(entt::registry& world, entt::entity ball,
                                    const std::array<entt::entity, 2 * teamSize>& roster, bool contested,
                                    std::uint32_t tick);
void givePossession(entt::registry& world, entt::entity ball, entt::entity player,std::uint32_t tick);
}
