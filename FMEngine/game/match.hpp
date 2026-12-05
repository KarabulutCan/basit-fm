#pragma once

#include "components.hpp"
#include <runtime.hpp>
#include <messages.hpp>
#include <entt/entity/registry.hpp>
#include <array>
#include <random>
#include <span>
#include <vector>

namespace fm {

class Match {
public:
    explicit Match(MatchMode mode = MatchMode::manual, std::uint32_t seed = 1);
    Match(MatchMode mode, std::uint32_t seed, const PlayerRoster& profiles);
    const MatchState& state() const { return published_; }
    PlayerRoster profiles() const;
    PlayerObservation observe(int player) const;
    bool applyPlan(const PlanProposal& proposal);
    std::span<const AppliedPlan> planHistory() const { return plans_.records(); }
    const engine::Diagnostics& diagnostics() const { return runtime_.diagnostics(); }
    const entt::registry& world() const { return world_; }
    bool passTo(int player);
    bool shootAt(float goalY);
    bool setHomeMentality(Mentality mentality);
    std::span<const MatchEvent> events() const { return events_.records(); }
    bool startSecondHalf();
    void advance(std::uint32_t ticks = 1);
    void update(std::chrono::nanoseconds elapsed);
    void setPaused(bool paused);

private:
    void kickOff(ecs::Side side, std::uint32_t tick);
    void decide(std::uint32_t tick);
    void releaseKick(std::uint32_t tick);
    void startPass(entt::entity owner, entt::entity receiver, std::uint32_t tick,std::optional<Point> crossTarget);
    void startShot(entt::entity owner, float goalY, std::uint32_t tick);
    void restartPlay(Restart restart,ecs::Side side,Point spot,std::uint32_t tick);
    void log(EventKind kind, std::uint32_t tick, entt::entity player = entt::null,
             entt::entity other = entt::null);
    void resolveBall(std::uint32_t tick);
    void endTick(std::uint32_t tick);
    void publish();
    engine::Runtime runtime_;
    entt::registry& world_;
    std::array<entt::entity, 2 * teamSize> roster_{};
    std::array<entt::entity, 2 * teamSize> formation_{};
    entt::entity ball_;
    MatchState published_;
    MatchMode mode_;
    engine::Journal<MatchEvent> events_;
    engine::Journal<AppliedPlan> plans_;
};

} // namespace fm
