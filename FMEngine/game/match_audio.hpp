#pragma once
#include "match_state.hpp"
#include <audio/device.hpp>

namespace fm {
class MatchAudio {
public:
    MatchAudio();
    void onEvent(EventKind kind);
    void setMuted(bool muted) { muted_=muted; device_.mute(muted); }
    bool muted() const { return muted_; }
    bool available() const { return device_.available(); }
private:
    audio::Device device_;
    audio::Device::Clip kick_,whistle_;
    bool muted_=false;
};
}
