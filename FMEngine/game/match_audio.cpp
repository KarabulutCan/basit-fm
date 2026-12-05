#include "match_audio.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace fm {
namespace {
constexpr unsigned sampleRate=24000;
std::vector<std::int16_t> sound(bool whistle) {
    const float duration=whistle?.32f:.10f;
    std::vector<std::int16_t> pcm(static_cast<std::size_t>(duration*sampleRate));
    for(std::size_t i=0;i<pcm.size();++i) {
        const float t=static_cast<float>(i)/sampleRate;
        const float angle=2*std::numbers::pi_v<float>*t;
        const float envelope=std::min(1.f,t/.006f)*std::min(1.f,(duration-t)/.025f);
        const float wave=whistle ? .21f*std::sin(2670.f*angle+.9f*std::sin(22.f*angle)) :
            .62f*std::exp(-42.f*t)*std::sin((115.f-420.f*t)*angle);
        pcm[i]=static_cast<std::int16_t>(wave*envelope*32767.f);
    }
    return pcm;
}
}
MatchAudio::MatchAudio() {
    kick_=device_.load(sound(false),sampleRate);
    whistle_=device_.load(sound(true),sampleRate);
}
void MatchAudio::onEvent(EventKind kind) {
    if(muted_) return;
    switch(kind) {
    case EventKind::cross: case EventKind::passStarted: case EventKind::shotTaken: device_.play(kick_); break;
    case EventKind::kickOff: case EventKind::halfTime: case EventKind::fullTime: case EventKind::offside: device_.play(whistle_); break;
    default: break;
    }
}
}
