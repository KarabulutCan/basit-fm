#include "broadcast.hpp"
#include "footwork.hpp"
#include <binary.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <sstream>

namespace fm {
namespace {
constexpr std::uint32_t format=0x464d0001; // FM, wire version 1
constexpr std::uint32_t centreFormat=0x464d0002;
constexpr std::uint32_t fitnessFormat=0x464d0003;
constexpr std::uint32_t facingFormat=0x464d0004;
constexpr std::uint32_t crossFormat=0x464d0005;
const net::Packet centreCapability{'F','M','C',2};
const net::Packet fitnessCapability{'F','M','C',3};
const net::Packet facingCapability{'F','M','C',4};
const net::Packet crossCapability{'F','M','C',5};
const net::Packet identityCapability{'F','M','I',1};
const net::Packet identifiedRosterRequest{'F','M','R',3};
const net::Packet rosterRequest{'F','M','R',1};
const net::Packet physicalRosterRequest{'F','M','R',2};
void putPoint(binary::Writer& w,Point p) { w.f32(p.x); w.f32(p.y); }
Point getPoint(binary::Reader& r,float apron=0) {
    Point p{r.f32(),r.f32()};
    if(!(p.x>=-apron && p.x<=pitchLength+apron && p.y>=-apron && p.y<=pitchWidth+apron))
        throw std::invalid_argument("Invalid field position");
    return p;
}
int getPlayer(binary::Reader& r) {
    const auto id=r.u32();
    if(id>=2*teamSize) throw std::invalid_argument("Invalid player slot");
    return static_cast<int>(id);
}
}
net::Packet encodeFrame(const MatchState& s,bool includeCentre) {
    return encodeFrame(s,includeCentre?FrameVersion::crosses:FrameVersion::field);
}
net::Packet encodeFrame(const MatchState& s,FrameVersion version) {
    binary::Writer w;
    const bool extended=version!=FrameVersion::field && s.centre.available;
    const bool hasFitness=extended && version>=FrameVersion::fitness && s.energy.has_value();
    const bool hasFacing=hasFitness && version>=FrameVersion::facing && s.facing.has_value();
    const bool hasCrosses=hasFacing && version>=FrameVersion::crosses;
    w.u32(hasCrosses?crossFormat:hasFacing?facingFormat:hasFitness?fitnessFormat:extended?centreFormat:format); w.u32(s.ticks); w.u32(static_cast<unsigned>(s.phase));
    for(auto g:s.score.goals) w.u32(g);
    for(auto x:s.score.shots) w.u32(x);
    for(auto p:s.players) {
        if(!hasFacing) p={std::clamp(p.x,0.f,pitchLength),std::clamp(p.y,0.f,pitchWidth)};
        putPoint(w,p);
    }
    putPoint(w,s.ball);
    if(const auto* held=std::get_if<Possession>(&s.control)) {
        w.u32(0); w.u32(held->owner);
    } else if(const auto* pass=std::get_if<Pass>(&s.control)) {
        w.u32(1); w.u32(pass->from); w.u32(pass->to);
    } else {
        const auto& shot=std::get<Shot>(s.control);
        w.u32(2); w.u32(shot.from); putPoint(w,shot.target);
    }
    if(extended) {
        const auto& c=s.centre;
        for(const auto& t:c.team) {
            for(auto n:{t.possessionTicks,t.passes,t.completed,t.onTarget,t.tackles,t.interceptions,t.offsides,t.corners}) w.u32(n);
            for(auto mask:t.scoringMinutes) w.u32(mask);
        }
        w.u32(static_cast<unsigned>(c.homeMentality)); w.u32(static_cast<unsigned>(c.restart)); w.u32(c.paused); w.u32(c.recentCount);
        for(unsigned i=0;i<c.recentCount;++i) {
            const auto& e=c.recent.at(i);
            const auto kind=!hasCrosses && e.kind==EventKind::cross?EventKind::passStarted:e.kind;
            w.u32(e.tick); w.u32(static_cast<unsigned>(kind)); w.u32(e.player+1); w.u32(e.other+1);
        }
    }
    if(hasFitness) for(float value:*s.energy) w.f32(value);
    if(hasFacing) for(auto direction:*s.facing) putPoint(w,direction);
    return std::move(w).finish();
}
MatchState decodeFrame(std::span<const std::uint8_t> bytes) {
    binary::Reader r(bytes);
    const auto version=r.u32();
    if(version<format || version>crossFormat) throw std::invalid_argument("Unknown frame version");
    MatchState s{};
    s.ticks=r.u32(); const auto phase=r.u32();
    if(phase>3 || s.ticks>2*halfTicks) throw std::invalid_argument("Invalid match clock");
    s.phase=static_cast<Phase>(phase);
    for(auto& g:s.score.goals) g=r.u32();
    for(auto& x:s.score.shots) x=r.u32();
    for(auto& p:s.players) p=getPoint(r,version>=facingFormat?footwork::apron:0.f);
    s.ball=getPoint(r);
    switch(r.u32()) {
    case 0: s.control=Possession{getPlayer(r)}; break;
    case 1: s.control=Pass{getPlayer(r),getPlayer(r)}; break;
    case 2: s.control=Shot{getPlayer(r),getPoint(r)}; break;
    default: throw std::invalid_argument("Unknown ball state");
    }
    if(version>=centreFormat) {
        auto& c=s.centre; c.available=true;
        for(unsigned i=0;i<c.team.size();++i) {
            auto& t=c.team[i];
            t={r.u32(),r.u32(),r.u32(),r.u32(),r.u32(),r.u32(),r.u32(),r.u32()};
            for(auto& mask:t.scoringMinutes) mask=r.u32();
            if(t.possessionTicks>s.ticks || t.completed>t.passes || t.onTarget>s.score.shots[i]) throw std::invalid_argument("Invalid match statistics");
        }
        const auto mentality=r.u32(),restart=r.u32(),paused=r.u32();
        c.recentCount=r.u32();
        if(mentality>2 || restart>3 || paused>1 || c.recentCount>c.recent.size()) throw std::invalid_argument("Invalid match centre");
        c.paused=paused!=0;
        c.homeMentality=static_cast<Mentality>(mentality); c.restart=static_cast<Restart>(restart);
        for(unsigned i=0;i<c.recentCount;++i) {
            const auto tick=r.u32(),kind=r.u32(),player=r.u32(),other=r.u32();
            if(tick>s.ticks || kind>static_cast<unsigned>(version>=crossFormat?EventKind::cross:EventKind::corner) || player>2*teamSize || other>2*teamSize)
                throw std::invalid_argument("Invalid match incident");
            c.recent[i]={tick,static_cast<EventKind>(kind),static_cast<int>(player)-1,static_cast<int>(other)-1};
        }
    }
    if(version>=fitnessFormat) {
        for(auto& value:s.energy.emplace()) {
            value=r.f32();
            if(!(value>=0.f && value<=100.f)) throw std::invalid_argument("Invalid player energy");
        }
    }
    if(version>=facingFormat) for(auto& dir:s.facing.emplace()) {
        dir={r.f32(),r.f32()};
        if(!(std::abs(dir.x*dir.x+dir.y*dir.y-1.f)<.002f)) throw std::invalid_argument("Invalid player facing");
    }
    if(!r.done()) throw std::invalid_argument("Trailing frame data");
    return s;
}
std::uint16_t Broadcast::host(const std::string& ip,std::uint16_t port) {
    listener_.emplace(ip,port);
    return listener_->port();
}
void Broadcast::join(const std::string& ip,std::uint16_t port) {
    viewer_=net::Connection::connect(ip,port);
    remote_.reset();
    remoteRoster_.reset();
    expectedRoster_=RosterFormat::classic;
    // Older hosts close sockets that send application messages. Keep their frame stream usable.
    try {
        rosterChannel_=net::Connection::connect(ip,port);
        rosterChannel_->queue(rosterRequest);
        rosterDeadline_=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    } catch (const std::runtime_error&) { rosterChannel_.reset(); }
}
void Broadcast::update(const MatchState& local, const PlayerRoster* roster) {
    if(viewer_) {
        for(const auto& packet:viewer_->poll()) {
            try {
                auto decoded=decodeFrame(packet);
                if(!remote_ || decoded.ticks>=remote_->ticks) remote_=decoded;
            } catch(const std::invalid_argument&) {
                viewer_->close();
                break;
            }
        }
    }
    if(rosterChannel_) {
        for(const auto& packet:rosterChannel_->poll()) {
            if(packet==centreCapability || packet==facingCapability || packet==crossCapability) {
                viewer_->queue(packet);
                continue;
            }
            if(packet==fitnessCapability) {
                viewer_->queue(fitnessCapability); rosterChannel_->queue(physicalRosterRequest);
                expectedRoster_=RosterFormat::physical;
                continue;
            }
            if(packet==identityCapability) {
                rosterChannel_->queue(identifiedRosterRequest);
                expectedRoster_=RosterFormat::identified;
                continue;
            }
            const auto& expected=expectedRoster_==RosterFormat::identified?identifiedRosterRequest:
                                 expectedRoster_==RosterFormat::physical?physicalRosterRequest:rosterRequest;
            if(packet.size()<=expected.size() || !std::equal(expected.begin(),expected.end(),packet.begin())) continue;
            std::istringstream csv(std::string(packet.begin()+expected.size(),packet.end()));
            try { remoteRoster_=readRoster(csv); } catch (const std::invalid_argument&) {}
            rosterChannel_->close();
            break;
        }
        if(!rosterChannel_->open() || std::chrono::steady_clock::now() >= rosterDeadline_) rosterChannel_.reset();
    }
    if(!listener_) return;
    if(auto newcomer=listener_->accept(); newcomer && peers_.size()<16) {
        newcomer->queue(encodeFrame(local,false));
        peers_.push_back({std::move(*newcomer),FrameVersion::field});
    }
    const auto now=std::chrono::steady_clock::now();
    if(now>=nextSend_ && !peers_.empty()) {
        const std::array packets{encodeFrame(local,FrameVersion::field),encodeFrame(local,FrameVersion::centre),
                                 encodeFrame(local,FrameVersion::fitness),encodeFrame(local,FrameVersion::facing),encodeFrame(local,FrameVersion::crosses)};
        for(auto& peer:peers_) if(!peer.link.queue(packets[static_cast<unsigned>(peer.version)])) peer.link.close();
        nextSend_=now+std::chrono::milliseconds(80);
    }
    for(auto& peer:peers_) {
        for(const auto& packet:peer.link.poll()) {
            if(packet==centreCapability || packet==fitnessCapability || packet==facingCapability || packet==crossCapability) {
                peer.version=packet==crossCapability?FrameVersion::crosses:packet==facingCapability?FrameVersion::facing:packet==fitnessCapability?FrameVersion::fitness:FrameVersion::centre;
                peer.link.queue(encodeFrame(local,peer.version)); continue;
            }
            if((packet!=rosterRequest && packet!=physicalRosterRequest && packet!=identifiedRosterRequest) || !roster) { peer.link.close(); break; }
            std::ostringstream csv;
            writeRoster(csv,*roster,packet==identifiedRosterRequest?RosterFormat::identified:
                                   packet==physicalRosterRequest?RosterFormat::physical:RosterFormat::classic);
            const auto body=csv.str();
            auto reply=packet;
            reply.insert(reply.end(),body.begin(),body.end());
            if(packet==rosterRequest && (!peer.link.queue(centreCapability) || !peer.link.queue(fitnessCapability) || !peer.link.queue(facingCapability) || !peer.link.queue(crossCapability) || !peer.link.queue(identityCapability))) {peer.link.close();break;}
            if(!peer.link.queue(reply)) { peer.link.close(); break; }
        }
    }
    std::erase_if(peers_,[](auto& peer){return !peer.link.open();});
}
}
