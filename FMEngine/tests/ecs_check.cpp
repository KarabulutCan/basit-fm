#include <match.hpp>
#include <systems.hpp>
#include <bitset>
#include <iostream>
#include <stdexcept>

namespace {
using namespace fm;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void checkMatchWorld() {
    Match match;
    const auto& world = match.world();
    const auto& frame = match.state();
    std::bitset<2 * teamSize> slots;
    world.view<const ecs::Player, const ecs::Position, const ecs::FormationTarget>().each(
        [&](const ecs::Player& player, const ecs::Position& position, const ecs::FormationTarget&) {
            const auto index = player.rosterIndex();
            check(!slots.test(index), "Duplicate player slot");
            slots.set(index);
            check(frame.players.at(index) == position.metres, "Published player position differs");
        });
    check(slots.all(), "Incomplete teams");
    const auto balls = world.view<const ecs::Ball>();
    check(balls.size() == 1, "Expected one ball");
    const auto ball = balls.front();
    const auto kicker = world.get<ecs::HeldBy>(ball).player;
    check(world.get<ecs::Player>(kicker).rosterIndex() == 9, "Wrong opening owner");
    check(match.passTo(6), "Pass rejected");
    for(int tick=0;tick<240 && world.all_of<ecs::KickIntent>(ball);++tick) match.advance();
    const auto pass = world.get<ecs::PassInFlight>(ball);
    check(!world.all_of<ecs::HeldBy>(ball) && pass.from == kicker &&
          world.get<ecs::Player>(pass.to).rosterIndex() == 6, "Invalid pass relationship");
    match.advance(1);
    check(frame.ball == world.get<ecs::Position>(ball).metres &&
          frame.ticks == world.ctx().get<ecs::MatchClock>().ticks, "Frame is stale");
    match.advance(180);
    check(!world.all_of<ecs::PassInFlight>(ball) && world.get<ecs::HeldBy>(ball).player == pass.to,
          "Ball not delivered to receiving entity");
    match.advance(halfTicks - frame.ticks - 1);
    check(match.passTo(9), "Late pass rejected");
    match.advance(1);
    check((world.all_of<ecs::KickIntent>(ball) || world.all_of<ecs::PassInFlight>(ball)) && match.startSecondHalf(), "Interval not reached");
    const auto nextKicker = world.get<ecs::HeldBy>(ball).player;
    check(!world.all_of<ecs::PassInFlight>(ball) && world.valid(kicker) &&
          world.get<ecs::Player>(nextKicker).rosterIndex() == 20 &&
          !world.all_of<ecs::KickIntent>(ball) && world.get<ecs::Position>(nextKicker).metres != frame.ball &&
          frame.ball==Point{pitchLength/2,pitchWidth/2}, "Invalid restart");
}

void checkMovementMembership() {
    entt::registry world;
    const auto entity = world.create();
    auto& p = world.emplace<ecs::Position>(entity, Point{0, 0});
    systems::returnToFormation(world);
    check(p.metres == Point{0, 0}, "Moved without a target");
    world.emplace<ecs::FormationTarget>(entity, Point{1, 0});
    systems::returnToFormation(world);
    const auto firstStep = p.metres;
    check(firstStep.x > 0 && firstStep.x < 1 && firstStep.y == 0, "New target ignored");
    world.remove<ecs::FormationTarget>(entity);
    systems::returnToFormation(world);
    check(p.metres == firstStep, "Removed target still affected movement");
}
}

int main() {
    try {
        checkMatchWorld();
        checkMovementMembership();
        std::cout << "Entity composition, pass ownership, restart and render state OK\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
