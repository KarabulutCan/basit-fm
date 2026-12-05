#include "runtime.hpp"
#include <limits>
#include <stdexcept>
#include <utility>

namespace fm::engine {
void Runtime::addSystem(System system) {
    if (!system) throw std::invalid_argument("Empty update system");
    if (tick_ || state_ == RunState::stopped)
        throw std::logic_error("Configure systems before the first tick");
    systems_.push_back(std::move(system));
}

Runtime::Tick Runtime::advance(Tick steps) {
    if (dispatching_) throw std::logic_error("Recursive update");
    if (!steps || state_ != RunState::running) return 0;
    if (steps > std::numeric_limits<Tick>::max()-tick_) throw std::overflow_error("Tick overflow");
    const Tick before=tick_;
    const auto started=std::chrono::steady_clock::now();
    dispatching_=true;
    try {
        while (steps && state_ == RunState::running) {
            ++tick_;
            // All systems finish this tick, even if one requests a pause or stop.
            for (auto& system : systems_) system(world_,tick_);
            --steps;
        }
    } catch (...) {
        dispatching_=false;
        stop();
        throw;
    }
    dispatching_=false;
    ++diagnostics_.batches;
    diagnostics_.lastSteps=tick_-before;
    diagnostics_.lastUpdate=std::chrono::steady_clock::now()-started;
    return tick_-before;
}

Runtime::Tick Runtime::update(std::chrono::nanoseconds elapsed) {
    if (dispatching_) throw std::logic_error("Recursive update");
    if (elapsed.count()<0) throw std::invalid_argument("Negative elapsed time");
    if (state_ != RunState::running) return 0;
    constexpr std::uint64_t second=1'000'000'000;
    const auto ns=static_cast<std::uint64_t>(elapsed.count());
    const auto subsecond=(ns%second)*tickRate+fraction_;
    fraction_=subsecond%second;
    return advance((ns/second)*tickRate + subsecond/second);
}
void Runtime::pause() {
    if (state_ == RunState::running) { state_=RunState::paused; fraction_=0; }
}
void Runtime::resume() {
    if (state_ == RunState::paused) state_=RunState::running;
}
void Runtime::stop() { state_=RunState::stopped; fraction_=0; }
}
