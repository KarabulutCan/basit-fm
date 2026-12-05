#include <broadcast.hpp>
#include <match.hpp>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <sstream>
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void roundTrip(const fm::MatchState& state) {
    const auto packet=fm::encodeFrame(state);
    auto other=fm::decodeFrame(packet);
    check(fm::encodeFrame(other)==packet && other.players==state.players &&
          other.score==state.score && other.centre==state.centre && other.energy==state.energy && other.facing==state.facing && other.control.index()==state.control.index(),"Snapshot changed on wire");
    const auto v3=fm::decodeFrame(fm::encodeFrame(state,fm::FrameVersion::fitness));
    check(!v3.facing && v3.energy==state.energy,"Old fitness snapshot changed");
    const auto centreOnly=fm::encodeFrame(state,fm::FrameVersion::centre);
    const auto v2=fm::decodeFrame(centreOnly);
    check(!v2.energy && v2.centre==state.centre && fm::encodeFrame(v2)==centreOnly,"Version two snapshot changed");
    const auto legacy=fm::encodeFrame(state,false);
    const auto old=fm::decodeFrame(legacy);
    check(!old.energy && !old.centre.available && old.players==state.players && old.score==state.score && fm::encodeFrame(old,false)==legacy,"Legacy snapshot changed");
}
void rejected(const fm::net::Packet& packet) {
    try { fm::decodeFrame(packet); }
    catch(const std::invalid_argument&) { return; }
    throw std::runtime_error("Malformed snapshot accepted");
}
void watch(const fm::Match& match,bool offerProfiles) {
    using namespace std::chrono_literals;
    fm::Broadcast host, viewer;
    const auto roster=match.profiles();
    viewer.join("127.0.0.1",host.host("127.0.0.1",0));
    const auto timeout=std::chrono::steady_clock::now()+3s;
    unsigned polls=0;
    do {
        host.update(match.state(),offerProfiles ? &roster : nullptr);
        viewer.update(match.state());
        if(++polls>=6 && viewer.remote() && host.viewers()==1 && (offerProfiles==viewer.remoteRoster().has_value())
           && viewer.remote()->centre.available==offerProfiles && viewer.remote()->facing.has_value()==offerProfiles) break;
        std::this_thread::sleep_for(1ms);
    } while(std::chrono::steady_clock::now()<timeout);
    check(viewer.connected() && viewer.remote() && host.viewers()==1,"Spectator stream lost");
    check(offerProfiles==viewer.remoteRoster().has_value(),"Roster extension mismatch");
    check(viewer.remote()->centre.available==offerProfiles,"Match centre negotiation failed");
    if(offerProfiles) check(viewer.remote()->centre==match.state().centre,"Live match centre differs from host");
    if(offerProfiles) check(viewer.remote()->energy==match.state().energy,"Live energy differs from host");
    if(offerProfiles) check(viewer.remote()->facing==match.state().facing,"Live facing differs from host");
    if(offerProfiles) check(*viewer.remoteRoster()==match.profiles(),"Spectator roster differs from host");
}
void legacyViewer(const fm::Match& match) {
    fm::Broadcast host;
    const auto port=host.host("127.0.0.1",0);
    auto primary=fm::net::Connection::connect("127.0.0.1",port);
    auto aux=fm::net::Connection::connect("127.0.0.1",port);
    const fm::net::Packet request{'F','M','R',1},centre{'F','M','C',2};
    aux.queue(request);
    const auto roster=match.profiles();
    std::ostringstream csv; fm::writeRoster(csv,roster,fm::RosterFormat::classic);
    bool receivedRoster=false,receivedFrame=false;
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(std::chrono::steady_clock::now()<until && !(receivedRoster && receivedFrame)) {
        host.update(match.state(),&roster);
        for(const auto& packet:aux.poll()) {
            if(packet==centre) primary.queue(centre);
            if(packet.size()>request.size() && std::equal(request.begin(),request.end(),packet.begin()))
                receivedRoster=std::string(packet.begin()+request.size(),packet.end())==csv.str();
        }
        for(const auto& packet:primary.poll()) {
            const auto view=fm::decodeFrame(packet);
            check(!view.energy,"Old spectator received a new snapshot");
            receivedFrame|=view.centre.available;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(receivedRoster && receivedFrame,"Old spectator lost its 15-rating roster or v2 frame");
}
}
int main() {
    try {
        fm::Match m;
        roundTrip(m.state());
        auto cross=m.state();
        cross.centre.recent[0]={cross.ticks,fm::EventKind::cross,5,9};
        check(fm::decodeFrame(fm::encodeFrame(cross)).centre==cross.centre,"Cross lost on spectator stream");
        for(auto version:{fm::FrameVersion::centre,fm::FrameVersion::fitness,fm::FrameVersion::facing}) {
            const auto older=fm::decodeFrame(fm::encodeFrame(cross,version));
            check(older.centre.recent[0].kind==fm::EventKind::passStarted,"Cross broke legacy spectator");
        }
        m.setPaused(true);
        auto lineup=m.profiles();
        std::swap(lineup[0],lineup[9]);
        lineup[4].role=fm::Role::wideMidfielder;
        const fm::Match alternate(fm::MatchMode::autonomous,37,lineup);
        watch(alternate,true); watch(m,false); legacyViewer(alternate);
        m.setPaused(false);
        roundTrip(m.state()); m.passTo(6); roundTrip(m.state()); m.advance(180);
        m.shootAt(37); m.advance(5); roundTrip(m.state());
        auto packet=fm::encodeFrame(m.state());
        auto truncated=packet; truncated.pop_back(); rejected(truncated);
        auto invalidEnergy=fm::encodeFrame(m.state(),fm::FrameVersion::fitness);
        invalidEnergy[invalidEnergy.size()-4]=0x7f; rejected(invalidEnergy);
        auto invalidFacing=packet; invalidFacing[invalidFacing.size()-4]=0x7f; rejected(invalidFacing);
        auto extra=packet; extra.push_back(0); rejected(extra);
        packet[0]^=1; rejected(packet);
        std::cout<<"Versioned spectator packets round-trip, malformed records rejected\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
