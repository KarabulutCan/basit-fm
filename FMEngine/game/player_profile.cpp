#include "player_profile.hpp"
#include <algorithm>
#include <charconv>
#include <istream>
#include <ostream>
#include <random>
#include <stdexcept>
#include <string>

namespace fm {
const std::array<AttributeName, attributeCount> attributeNames{{
    {"passing", L"Pas"}, {"longPassing", L"Uzun pas"}, {"firstTouch", L"İlk kontrol"},
    {"dribbling", L"Top sürme"}, {"finishing", L"Bitiricilik"}, {"longShots", L"Uzaktan şut"},
    {"crossing", L"Orta"}, {"tackling", L"Top kapma"}, {"marking", L"Markaj"},
    {"goalkeeping", L"Kalecilik"}, {"composure", L"Soğukkanlılık"}, {"determination", L"Kararlılık"},
    {"discipline", L"Disiplin"}, {"teamwork", L"Takım oyunu"}, {"bravery", L"Cesaret"},
    {"pace", L"Hız"}, {"acceleration", L"Hızlanma"}, {"stamina", L"Dayanıklılık"},
    {"agility", L"Çeviklik"}, {"strength", L"Güç"}
}};
namespace {
struct RoleTemplate {
    std::string_view key;
    std::wstring_view label;
    std::array<int, attributeCount> centre;
};
constexpr std::array<RoleTemplate, 6> roles{{
    {"goalkeeper", L"Kaleci", {53,71,51,23,12,17,18,31,42,85, 79,63,76,65,81, 52,72,58,85,74}},
    {"fullback", L"Bek", {67,62,64,65,37,42,77,75,72,8, 63,72,73,79,64, 82,78,86,72,66}},
    {"centreBack", L"Stoper", {59,66,54,38,28,34,32,83,85,9, 73,76,80,68,82, 64,64,75,62,86}},
    {"wideMidfielder", L"Kanat", {72,61,75,83,63,57,84,43,41,7, 64,72,55,72,65, 87,86,76,85,59}},
    {"centralMidfielder", L"Merkez orta saha", {85,82,82,67,52,68,55,66,65,7, 78,72,73,84,62, 69,72,87,75,72}},
    {"striker", L"Santrfor", {61,46,80,72,86,74,46,31,27,6, 82,79,58,65,77, 80,84,70,78,77}}
}};
std::string header(unsigned count) {
    std::string result = "slot,role";
    for (unsigned i=0;i<count;++i) { result += ','; result += attributeNames[i].key; }
    return result;
}
std::array<std::string_view, 2 + attributeCount> fields(const std::string& line,unsigned count) {
    std::array<std::string_view, 2 + attributeCount> result{};
    std::string_view rest(line);
    for (unsigned i = 0; i < count+2; ++i) {
        const auto comma = rest.find(',');
        if ((comma == rest.npos) != (i + 1 == count+2))
            throw std::invalid_argument("Roster row does not match its header");
        result[i] = rest.substr(0, comma);
        if (comma != rest.npos) rest.remove_prefix(comma + 1);
    }
    return result;
}
int parseInt(std::string_view text) {
    int value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        throw std::invalid_argument("Roster value must be an integer");
    return value;
}
bool readLine(std::istream& in, std::string& line) {
    if (!std::getline(in, line)) return false;
    if (line.ends_with('\r')) line.pop_back();
    return true;
}
}
Role startingRole(int teamSlot) {
    constexpr std::array<Role,teamSize> formation{
        Role::goalkeeper, Role::fullback, Role::centreBack, Role::centreBack, Role::fullback,
        Role::wideMidfielder, Role::centralMidfielder, Role::centralMidfielder,
        Role::wideMidfielder, Role::striker, Role::striker
    };
    return formation.at(teamSlot);
}
std::string_view roleKey(Role role) { return roles.at(static_cast<unsigned>(role)).key; }
std::wstring_view roleLabel(Role role) { return roles.at(static_cast<unsigned>(role)).label; }

PlayerProfile::PlayerProfile(const std::array<int, attributeCount>& values) {
    for (unsigned i = 0; i < values.size(); ++i) {
        if (values[i] < 0 || values[i] > 100)
            throw std::invalid_argument("Player ratings must be between 0 and 100");
        scores_[i] = static_cast<std::uint8_t>(values[i]);
    }
}
PlayerRoster generateRoster(std::uint32_t seed) {
    std::mt19937 random(seed);
    std::mt19937 physical(seed^0xab935d17u);
    std::uniform_int_distribution<int> variation(-10, 10);
    PlayerRoster roster;
    for (int i = 0; i < 2 * teamSize; ++i) {
        auto values = roles.at(static_cast<unsigned>(startingRole(i % teamSize))).centre;
        for(unsigned j=0;j<attributeCount;++j)
            values[j]=std::clamp(values[j]+variation(j<physicalStart?random:physical),0,100);
        roster[i] = PlayerProfile(values);
    }
    return roster;
}
float PlayerProfile::initialEnergy() const {
    unsigned sum=0;
    for(unsigned i=physicalStart;i<attributeCount;++i) sum+=scores_[i];
    return static_cast<float>(sum)/physicalCount;
}
void writeRoster(std::ostream& out, const PlayerRoster& roster,bool includePhysical) {
    const unsigned count=includePhysical?attributeCount:physicalStart;
    out << header(count) << '\n';
    for (int i = 0; i < 2 * teamSize; ++i) {
        out << i << ',' << roleKey(startingRole(i % teamSize));
        for (unsigned j = 0; j < count; ++j) out << ',' << roster[i][static_cast<Attribute>(j)];
        out << '\n';
    }
    if (!out) throw std::runtime_error("Roster write failed");
}
PlayerRoster readRoster(std::istream& in) {
    PlayerRoster roster;
    std::array<bool, 2 * teamSize> seen{};
    std::string line;
    if (!readLine(in,line)) throw std::invalid_argument("Missing roster header");
    const unsigned count=line==header(physicalStart)?physicalStart:attributeCount;
    if(line!=header(count)) throw std::invalid_argument("Unknown roster header");
    while (readLine(in, line)) {
        const auto row = fields(line,count);
        const auto slot = parseInt(row[0]);
        if (slot < 0 || slot >= 2 * teamSize || seen[slot]) throw std::invalid_argument("Invalid or duplicate roster slot");
        if (row[1] != roleKey(startingRole(slot % teamSize))) throw std::invalid_argument("Roster role does not match formation slot");
        auto values=roles.at(static_cast<unsigned>(startingRole(slot%teamSize))).centre;
        for (unsigned j=0;j<count;++j) values[j]=parseInt(row[j+2]);
        if(count==physicalStart) {
            std::uint32_t seed=2166136261u^static_cast<unsigned>(slot);
            for(unsigned j=0;j<count;++j) seed=(seed^static_cast<unsigned>(values[j]))*16777619u;
            std::mt19937 personal(seed);
            for(unsigned j=count;j<attributeCount;++j)
                values[j]=std::clamp(values[j]+static_cast<int>(personal()%21)-10,0,100);
        }
        roster[slot] = PlayerProfile(values);
        seen[slot] = true;
    }
    if (in.bad() || !std::ranges::all_of(seen, [](bool present) { return present; }))
        throw std::invalid_argument("Roster must contain both complete elevens");
    return roster;
}
}
