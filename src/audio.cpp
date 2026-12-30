// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "audio.hpp"

#include <algorithm>
#include <cstring>

namespace om {

Audio::Audio() {
    SDL_AudioSpec wanted{};
    wanted.freq = 44100;
    wanted.format = AUDIO_S16SYS;
    wanted.channels = 2;
    wanted.samples = 512;
    wanted.callback = &Audio::mix;
    wanted.userdata = this;
    device_ = SDL_OpenAudioDevice(nullptr, 0, &wanted, &spec_, 0);
    if (device_) SDL_PauseAudioDevice(device_, 0);
}

Audio::~Audio() {
    if (device_) SDL_CloseAudioDevice(device_);
}

void Audio::mix(void* user, Uint8* stream, int length) {
    auto* self = static_cast<Audio*>(user);
    std::memset(stream, 0, length);
    auto* out = reinterpret_cast<int16_t*>(stream);
    size_t count = length / 2;
    for (Voice& v : self->voices_) {
        size_t n = std::min(count, v.samples->size() - v.at);
        for (size_t i = 0; i < n; ++i) {
            int sum = out[i] + (*v.samples)[v.at + i];
            out[i] = static_cast<int16_t>(std::max(-32768, std::min(32767, sum)));
        }
        v.at += n;
    }
    std::erase_if(self->voices_, [](const Voice& v) { return v.at >= v.samples->size(); });
}

const std::vector<int16_t>* Audio::decode(const Sound& sound) {
    auto key = std::make_tuple(sound.owner, sound.group, sound.number);
    auto cached = cache_.find(key);
    if (cached != cache_.end()) return &cached->second;
    auto wave = sound.owner->waves.find({sound.group, sound.number});
    if (wave == sound.owner->waves.end()) return nullptr;
    SDL_AudioSpec source{};
    Uint8* buffer = nullptr;
    Uint32 length = 0;
    SDL_RWops* io = SDL_RWFromConstMem(wave->second.data(), static_cast<int>(wave->second.size()));
    if (!SDL_LoadWAV_RW(io, 1, &source, &buffer, &length)) return nullptr;
    std::vector<int16_t> samples;
    SDL_AudioStream* stream = SDL_NewAudioStream(source.format, source.channels, source.freq, AUDIO_S16SYS, 2, 44100);
    if (stream) {
        SDL_AudioStreamPut(stream, buffer, static_cast<int>(length));
        SDL_AudioStreamFlush(stream);
        samples.resize(SDL_AudioStreamAvailable(stream) / 2);
        SDL_AudioStreamGet(stream, samples.data(), static_cast<int>(samples.size() * 2));
        SDL_FreeAudioStream(stream);
    }
    SDL_FreeWAV(buffer);
    for (int16_t& s : samples) s = static_cast<int16_t>(s * volume / 100);
    return &(cache_[key] = std::move(samples));
}

void Audio::play(const Sound& sound) {
    if (!device_ || !sound.owner) return;
    const std::vector<int16_t>* samples = decode(sound);
    if (!samples || samples->empty()) return;
    SDL_LockAudioDevice(device_);
    if (voices_.size() < 16) voices_.push_back({samples, 0});
    SDL_UnlockAudioDevice(device_);
}

}
