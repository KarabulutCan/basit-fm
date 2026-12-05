#pragma once
#include <point.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <variant>

namespace fm {
inline constexpr float pitchLength = 105.0f;
inline constexpr float pitchWidth = 68.0f;
inline constexpr int teamSize = 11;
inline constexpr unsigned ticksPerSecond = 60;
inline constexpr unsigned halfTicks = 45 * 60 * ticksPerSecond;

enum class Phase { firstHalf, halfTime, secondHalf, fullTime };
struct Possession { int owner; };
struct Pass { int from; int to; };
struct Shot { int from; Point target; };
using BallControl = std::variant<Possession, Pass, Shot>;

enum class MatchMode { manual, autonomous };
enum class EventKind {
    kickOff, passStarted, passReceived, interception, tackle, shotTaken,
    save, goal, goalKick, halfTime, fullTime, offside, corner, cross
};
struct MatchEvent {
    std::uint32_t tick;
    EventKind kind;
    int player = -1;
    int other = -1;
    bool operator==(const MatchEvent&) const = default;
};
struct Scoreboard {
    std::array<unsigned, 2> goals{};
    std::array<unsigned, 2> shots{};
    bool operator==(const Scoreboard&) const = default;
};
enum class Mentality { cautious, balanced, attacking };
enum class Restart { openPlay, goalKick, corner, indirectKick };
struct TeamStats {
    std::uint32_t possessionTicks{}, passes{}, completed{}, onTarget{}, tackles{}, interceptions{}, offsides{}, corners{};
    std::array<std::uint32_t,3> scoringMinutes{};
    bool operator==(const TeamStats&) const = default;
};
struct MatchCentreData {
    bool available=false;
    bool paused=false;
    std::array<TeamStats,2> team{};
    Mentality homeMentality=Mentality::balanced;
    Restart restart=Restart::openPlay;
    std::array<MatchEvent,8> recent{};
    unsigned recentCount=0;
    bool operator==(const MatchCentreData&) const = default;
};

// Published at command and update boundaries, in stable lineup order.
struct MatchState {
    Phase phase = Phase::firstHalf;
    std::uint32_t ticks = 0;
    std::array<Point, 2 * teamSize> players{};
    Point ball{};
    BallControl control = Possession{9};
    Scoreboard score{};
    MatchCentreData centre{};
    std::optional<std::array<float,2*teamSize>> energy;
    std::optional<std::array<Point,2*teamSize>> facing;
};
} // namespace fm
