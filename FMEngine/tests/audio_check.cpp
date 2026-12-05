#include <audio/device.hpp>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>
int main() {
    fm::audio::Device audio;
    if(!audio.available()) { std::cout<<"No audio output endpoint\n";return 77; }
    audio.mute(true); // Exercise the real device without disturbing the desktop.
    std::vector<std::int16_t> pcm(2400);
    for(std::size_t i=0;i<pcm.size();++i) pcm[i]=static_cast<std::int16_t>(500*std::sin(i*.1));
    const auto clip=audio.load(pcm,24000);
    if(!audio.play(clip)) return 1;
    for(int i=0;i<200;++i) {
        if(audio.samplesPlayed(clip)>0) { std::cout<<"XAudio2 consumed native PCM samples\n";return 0; }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return 1;
}
