#pragma once
#include "match_state.hpp"
#include "player_profile.hpp"
#include <network/tcp.hpp>
#include <chrono>
#include <optional>

namespace fm {
net::Packet encodeFrame(const MatchState& state,bool includeCentre=true);
enum class FrameVersion { field, centre, fitness, facing, crosses };
net::Packet encodeFrame(const MatchState& state,FrameVersion version);
MatchState decodeFrame(std::span<const std::uint8_t> bytes);

class Broadcast {
public:
    std::uint16_t host(const std::string& ip,std::uint16_t port);
    void join(const std::string& ip,std::uint16_t port);
    void update(const MatchState& local, const PlayerRoster* roster = nullptr);
    bool watching() const { return viewer_.has_value(); }
    bool hosting() const { return listener_.has_value(); }
    bool connected() const { return viewer_ && viewer_->open(); }
    std::size_t viewers() const { return peers_.size(); }
    const net::Traffic* traffic() const {
        return viewer_ ? &viewer_->traffic() : peers_.empty() ? nullptr : &peers_.front().link.traffic();
    }
    const std::optional<MatchState>& remote() const { return remote_; }
    const std::optional<PlayerRoster>& remoteRoster() const { return remoteRoster_; }
private:
    std::optional<net::Listener> listener_;
    struct Peer { net::Connection link; FrameVersion version=FrameVersion::field; };
    std::vector<Peer> peers_;
    std::optional<net::Connection> viewer_;
    std::optional<net::Connection> rosterChannel_;
    RosterFormat expectedRoster_=RosterFormat::classic;
    std::chrono::steady_clock::time_point rosterDeadline_{};
    std::optional<PlayerRoster> remoteRoster_;
    std::optional<MatchState> remote_;
    std::chrono::steady_clock::time_point nextSend_{};
};
}
