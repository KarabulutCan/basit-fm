#include "device.hpp"
#include <windows.h>
#include <xaudio2.h>
#include <vector>
#include <stdexcept>

namespace fm::audio {
struct Device::Impl {
    struct Sample { std::vector<std::int16_t> pcm; IXAudio2SourceVoice* voice=nullptr; };
    bool com=false;
    IXAudio2* engine=nullptr;
    IXAudio2MasteringVoice* master=nullptr;
    std::vector<Sample> clips;
    ~Impl() {
        for(auto& sample:clips) if(sample.voice) sample.voice->DestroyVoice();
        if(master) master->DestroyVoice();
        if(engine) engine->Release();
        if(com) CoUninitialize();
    }
};
Device::Device() : impl_(std::make_unique<Impl>()) {
    const auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    impl_->com=SUCCEEDED(hr);
    if(FAILED(hr) && hr!=RPC_E_CHANGED_MODE) return;
    if(SUCCEEDED(XAudio2Create(&impl_->engine)))
        impl_->engine->CreateMasteringVoice(&impl_->master);
}
Device::~Device()=default;
bool Device::available() const { return impl_->master!=nullptr; }
Device::Clip Device::load(std::span<const std::int16_t> mono,unsigned rate) {
    if(mono.empty() || mono.size_bytes()>XAUDIO2_MAX_BUFFER_BYTES ||
       rate<XAUDIO2_MIN_SAMPLE_RATE || rate>XAUDIO2_MAX_SAMPLE_RATE)
        throw std::invalid_argument("Invalid PCM sample");
    Impl::Sample sample{{mono.begin(),mono.end()},nullptr};
    impl_->clips.push_back(std::move(sample));
    if(available()) {
        WAVEFORMATEX format{};
        format.wFormatTag=WAVE_FORMAT_PCM; format.nChannels=1;
        format.nSamplesPerSec=rate; format.wBitsPerSample=16;
        format.nBlockAlign=2; format.nAvgBytesPerSec=rate*2;
        auto& voice=impl_->clips.back().voice;
        if(FAILED(impl_->engine->CreateSourceVoice(&voice,&format))) voice=nullptr;
    }
    return impl_->clips.size()-1;
}
bool Device::play(Clip id) {
    if(id>=impl_->clips.size()) return false;
    auto& clip=impl_->clips[id];
    if(!clip.voice) return false;
    XAUDIO2_VOICE_STATE state{};
    clip.voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if(state.BuffersQueued) return false;
    XAUDIO2_BUFFER buffer{};
    buffer.pAudioData=reinterpret_cast<const BYTE*>(clip.pcm.data());
    buffer.AudioBytes=static_cast<UINT32>(clip.pcm.size()*sizeof(std::int16_t));
    buffer.Flags=XAUDIO2_END_OF_STREAM;
    return SUCCEEDED(clip.voice->SubmitSourceBuffer(&buffer)) && SUCCEEDED(clip.voice->Start());
}
void Device::mute(bool value) { if(available()) impl_->master->SetVolume(value?0.f:1.f); }
std::uint64_t Device::samplesPlayed(Clip id) const {
    if(id>=impl_->clips.size() || !impl_->clips[id].voice) return 0;
    XAUDIO2_VOICE_STATE state{};
    impl_->clips[id].voice->GetState(&state);
    return state.SamplesPlayed;
}
}
