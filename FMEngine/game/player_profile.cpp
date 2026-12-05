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
std::string header(unsigned count,bool identified=false) {
    std::string result = identified?"slot,role,playerId":"slot,role";
    for (unsigned i=0;i<count;++i) { result += ','; result += attributeNames[i].key; }
    return result;
}
std::array<std::string_view, 3 + attributeCount> fields(const std::string& line,unsigned columns) {
    std::array<std::string_view, 3 + attributeCount> result{};
    std::string_view rest(line);
    for (unsigned i = 0; i < columns; ++i) {
        const auto comma = rest.find(',');
        if ((comma == rest.npos) != (i + 1 == columns))
            throw std::invalid_argument("Roster row does not match its header");
        result[i] = rest.substr(0, comma);
        if (comma != rest.npos) rest.remove_prefix(comma + 1);
    }
    return result;
}
template<class T=int>
T parseInt(std::string_view text) {
    T value{};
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
        const PlayerId id=1u+static_cast<PlayerId>((std::uint64_t(seed)*2654435761u+i) % 0xffffffffu);
        roster[i]={id,startingRole(i%teamSize),PlayerProfile(values)};
    }
    return roster;
}
float PlayerProfile::initialEnergy() const {
    unsigned sum=0;
    for(unsigned i=physicalStart;i<attributeCount;++i) sum+=scores_[i];
    return static_cast<float>(sum)/physicalCount;
}
void validateRoster(const PlayerRoster& roster) {
    std::array<int,2> keepers{};
    for(std::size_t i=0;i<roster.size();++i) {
        const auto& player=roster[i];
        if(!player.id || static_cast<unsigned>(player.role)>=roles.size())
            throw std::invalid_argument("Invalid player identity or role");
        for(std::size_t j=0;j<i;++j) if(roster[j].id==player.id)
            throw std::invalid_argument("Duplicate player identity");
        if(player.role==Role::goalkeeper) ++keepers[i/teamSize];
    }
    if(keepers[0]!=1 || keepers[1]!=1) throw std::invalid_argument("Each eleven needs one goalkeeper");
}
void writeRoster(std::ostream& out,const PlayerRoster& roster,RosterFormat format) {
    validateRoster(roster);
    const bool identified=format==RosterFormat::identified;
    const unsigned count=format==RosterFormat::classic?physicalStart:attributeCount;
    out<<header(count,identified)<<'\n';
    for(int i=0;i<2*teamSize;++i) {
        const auto& player=roster[i];
        // Old spectators require the original formation roles for each shirt.
        out<<i<<','<<roleKey(identified?player.role:startingRole(i%teamSize));
        if(identified) out<<','<<player.id;
        for(unsigned j=0;j<count;++j) out<<','<<player.ratings[static_cast<Attribute>(j)];
        out<<'\n';
    }
    if(!out) throw std::runtime_error("Roster write failed");
}
PlayerRoster readRoster(std::istream& in) {
    PlayerRoster roster;
    std::array<bool, 2 * teamSize> seen{};
    std::string line;
    if (!readLine(in,line)) throw std::invalid_argument("Missing roster header");
    const unsigned count=line==header(physicalStart)?physicalStart:attributeCount;
    const bool identified=line==header(attributeCount,true);
    if(!identified && line!=header(count)) throw std::invalid_argument("Unknown roster header");
    while (readLine(in, line)) {
        const auto row = fields(line,count+(identified?3:2));
        const auto slot = parseInt(row[0]);
        if (slot < 0 || slot >= 2 * teamSize || seen[slot]) throw std::invalid_argument("Invalid or duplicate roster slot");
        const auto roleIt=std::ranges::find(roles,row[1],&RoleTemplate::key);
        if(roleIt==roles.end()) throw std::invalid_argument("Unknown player role");
        const auto role=static_cast<Role>(roleIt-roles.begin());
        auto values=roleIt->centre;
        for(unsigned j=0;j<count;++j) values[j]=parseInt(row[j+(identified?3:2)]);
        // Historic files have no identity. Derive it once from the original profile.
        PlayerId legacy=2166136261u^static_cast<unsigned>(slot);
        for(unsigned j=0;j<physicalStart;++j) legacy=(legacy^static_cast<unsigned>(values[j]))*16777619u;
        const PlayerId id=identified?parseInt<PlayerId>(row[2]):std::max(1u,legacy);
        if(count==physicalStart) {
            std::mt19937 personal(legacy);
            for(unsigned j=count;j<attributeCount;++j)
                values[j]=std::clamp(values[j]+static_cast<int>(personal()%21)-10,0,100);
        }
        roster[slot]={id,role,PlayerProfile(values)};
        seen[slot] = true;
    }
    if (in.bad() || !std::ranges::all_of(seen, [](bool present) { return present; }))
        throw std::invalid_argument("Roster must contain both complete elevens");
    if(!identified) {
        // Resolve historic hash collisions in lineup order, even if the CSV rows were shuffled.
        for(auto it=roster.begin();it!=roster.end();++it) {
            while(std::find_if(roster.begin(),it,[&](const auto& other){return other.id==it->id;})!=it)
                if(++it->id==0) ++it->id;
        }
    }
    validateRoster(roster);
    return roster;
}
}
