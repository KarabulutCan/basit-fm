#pragma once
#include <entt/entity/registry.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

namespace fm::engine {
inline constexpr std::uint32_t tickRate = 60;
enum class RunState { running, paused, stopped };
struct Diagnostics {
    std::uint64_t batches = 0, lastSteps = 0;
    std::chrono::nanoseconds lastUpdate{};
};

class Runtime {
public:
    using Tick = std::uint64_t;
    using System = std::function<void(entt::registry&, Tick)>;
    Runtime() = default;
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    entt::registry& world() { return world_; }
    const entt::registry& world() const { return world_; }
    void addSystem(System system);
    Tick advance(Tick steps);
    Tick update(std::chrono::nanoseconds elapsed);
    void pause();
    void resume();
    void stop();
    Tick tick() const { return tick_; }
    RunState status() const { return state_; }
    const Diagnostics& diagnostics() const { return diagnostics_; }
private:
    entt::registry world_;
    std::vector<System> systems_;
    Tick tick_ = 0;
    std::uint64_t fraction_ = 0;
    RunState state_ = RunState::running;
    bool dispatching_ = false;
    Diagnostics diagnostics_{};
};
}
