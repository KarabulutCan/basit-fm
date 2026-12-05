#pragma once

#include "match_state.hpp"
#include <array>
#include <cstdint>
#include <iosfwd>
#include <string_view>

namespace fm {
enum class Attribute : unsigned {
    passing, longPassing, firstTouch, dribbling, finishing, longShots, crossing,
    tackling, marking, goalkeeping, composure, determination, discipline, teamwork, bravery,
    pace, acceleration, stamina, agility, strength, count
};
inline constexpr unsigned technicalCount = 10;
inline constexpr unsigned physicalStart = static_cast<unsigned>(Attribute::pace);
inline constexpr unsigned physicalCount = 5;
inline constexpr unsigned attributeCount = static_cast<unsigned>(Attribute::count);
static_assert(physicalStart == technicalCount + 5 && attributeCount == physicalStart + physicalCount);
static_assert(static_cast<unsigned>(Attribute::composure) == technicalCount);

struct AttributeName { std::string_view key; std::wstring_view label; };
extern const std::array<AttributeName, attributeCount> attributeNames;
enum class Role { goalkeeper, fullback, centreBack, wideMidfielder, centralMidfielder, striker };
Role startingRole(int teamSlot);
std::string_view roleKey(Role role);
std::wstring_view roleLabel(Role role);

class PlayerProfile {
public:
    PlayerProfile() = default;
    explicit PlayerProfile(const std::array<int, attributeCount>& values);
    int operator[](Attribute attribute) const { return scores_.at(static_cast<unsigned>(attribute)); }
    float unit(Attribute attribute) const { return (*this)[attribute] * .01f; }
    float initialEnergy() const;
    bool operator==(const PlayerProfile&) const = default;
private:
    std::array<std::uint8_t, attributeCount> scores_{};
};

using PlayerRoster = std::array<PlayerProfile, 2 * teamSize>;
PlayerRoster generateRoster(std::uint32_t seed);
void writeRoster(std::ostream& out, const PlayerRoster& roster, bool includePhysical=true);
PlayerRoster readRoster(std::istream& in);
}
