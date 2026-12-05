#pragma once
#include <span>
#include <vector>
#include <utility>

namespace fm::engine {
template<class Event> class Journal {
public:
    void publish(Event event) { records_.push_back(std::move(event)); }
    std::span<const Event> records() const { return records_; }
private:
    std::vector<Event> records_;
};
template<class Command> class CommandQueue {
public:
    void push(Command command) { pending_.push_back(std::move(command)); }
    std::vector<Command> take() { return std::exchange(pending_,{}); }
private:
    std::vector<Command> pending_;
};
}
