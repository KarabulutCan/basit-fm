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
        std::mutex mutex;
        std::condition_variable_any wake;
        std::optional<PlayerObservation> pending;
        std::optional<PlanProposal> completed;
    };
    void run(PlayerInbox& inbox,std::stop_token stop);
    Predict predict_;
    std::array<PlayerInbox,2*teamSize> players_;
    std::vector<std::jthread> workers_;
};
}
