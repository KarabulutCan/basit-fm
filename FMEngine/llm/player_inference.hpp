#pragma once
#include <player_brain.hpp>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace fm::llm {
class PlayerInference {
public:
    using Predict=std::function<PlanProposal(const PlayerObservation&,std::stop_token)>;
    explicit PlayerInference(Predict predict={});
    ~PlayerInference();
    void submit(PlayerObservation observation);
    void submit(const std::array<PlayerObservation,2*teamSize>& observations);
    std::vector<PlanProposal> take();
private:
    struct PlayerInbox {
        std::optional<PlayerObservation> pending;
        std::optional<PlanProposal> completed;
        std::uint64_t queuedAt=0;
        bool active=false;
    };
    void run(std::stop_token stop);
    int nextPlayer() const;
    Predict predict_;
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::array<PlayerInbox,2*teamSize> players_;
    std::uint64_t sequence_=0, dispatched_=0;
    std::uint32_t newestTick_=0, restart_=0;
    std::vector<std::jthread> workers_;
};
}
