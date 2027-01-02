// SPDX-License-Identifier: MIT

#include "audio.hpp"

#include <algorithm>

namespace om {

namespace {

const SDL_AudioSpec output{SDL_AUDIO_S16, 2, 44100};

}

Audio::Audio(bool openDevice) {
    if (!openDevice) {
        // Keep the stream lock used by play(), without attaching a playback device.
        stream_ = SDL_CreateAudioStream(&output, &output);
        if (!stream_) throw std::runtime_error(SDL_GetError());
        return;
    }
    // About 12 ms at a time, the latency SDL2 had with 512 samples.
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &output, &Audio::request, this);
    if (stream_) SDL_ResumeAudioStreamDevice(stream_);
}

Audio::~Audio() {
    if (stream_) SDL_DestroyAudioStream(stream_);  // closes the device too
}

void SDLCALL Audio::request(void* user, SDL_AudioStream* stream, int additional, int) {
    auto* self = static_cast<Audio*>(user);
    size_t count = static_cast<size_t>(std::max(additional, 0)) / 4 * 2;  // whole stereo frames
    if (count == 0) return;
    self->mixed_.resize(count);
    self->mix(self->mixed_.data(), count);
    SDL_PutAudioStreamData(stream, self->mixed_.data(), static_cast<int>(count * sizeof(int16_t)));
}

void Audio::mix(int16_t* out, size_t count) {
    std::fill(out, out + count, int16_t{0});
    int volume = this->volume.load();
    if (const Music* m = music_.get()) {
        double gain = musicGain_ * volume / 100 * musicVolume.load() / 100;
        size_t end = std::min(m->loopEnd, m->frames());
        for (size_t i = 0; i + 1 < count && musicAt_ < end;) {
            for (int c = 0; c < 2; ++c, ++i)
                out[i] = static_cast<int16_t>(
                    std::clamp(static_cast<int>(m->samples[musicAt_ * 2 + c] * gain), -32768, 32767));
            if (++musicAt_ >= end && musicLoop_) musicAt_ = m->loopStart;
        }
    }
    for (Voice& v : voices_) {
        size_t n = std::min(count, v.samples->size() - v.at);
        double left = v.volume * std::min(1.0, 1 - v.pan) * volume / 100;  // samples are interleaved L, R
        double right = v.volume * std::min(1.0, 1 + v.pan) * volume / 100;
        for (size_t i = 0; i < n; ++i) {
            double gain = (v.at + i) % 2 == 0 ? left : right;
            int sum = out[i] + static_cast<int>((*v.samples)[v.at + i] * gain);
            out[i] = static_cast<int16_t>(std::max(-32768, std::min(32767, sum)));
        }
        v.at += n;
    }
    std::erase_if(voices_, [](const Voice& v) { return v.at >= v.samples->size(); });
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
    SDL_IOStream* io = SDL_IOFromConstMem(wave->second.data(), wave->second.size());
    if (!SDL_LoadWAV_IO(io, true, &source, &buffer, &length)) return nullptr;
    std::vector<int16_t> samples;
    if (SDL_AudioStream* convert = SDL_CreateAudioStream(&source, &output)) {
        SDL_PutAudioStreamData(convert, buffer, static_cast<int>(length));
        SDL_FlushAudioStream(convert);
        samples.resize(std::max(SDL_GetAudioStreamAvailable(convert), 0) / 2);
        SDL_GetAudioStreamData(convert, samples.data(), static_cast<int>(samples.size() * 2));
        SDL_DestroyAudioStream(convert);
    }
    SDL_free(buffer);
    return &(cache_[key] = std::move(samples));
}

void Audio::playMusic(std::shared_ptr<const Music> music, bool loop, double gain) {
    if (!stream_) return;
    SDL_LockAudioStream(stream_);
    std::swap(music_, music);  // the old music is freed after unlocking, outside the mixer's way
    musicAt_ = 0;
    musicLoop_ = loop;
    musicGain_ = gain;
    SDL_UnlockAudioStream(stream_);
}

void Audio::play(const Sound& sound) {
    if (!stream_) return;
    auto onChannel = [&](const Voice& v, bool any) {
        return sound.player && v.player == sound.player && v.channel >= 0 &&
               (v.channel == sound.channel || (any && sound.channel < 0));
    };
    if (sound.action != Sound::Action::Play) {
        SDL_LockAudioStream(stream_);
        if (sound.action == Sound::Action::Stop) {
            std::erase_if(voices_, [&](const Voice& v) { return onChannel(v, true); });
        } else {
            for (Voice& v : voices_)
                if (onChannel(v, true)) v.pan = sound.pan;
        }
        SDL_UnlockAudioStream(stream_);
        return;
    }
    if (!sound.owner) return;
    const std::vector<int16_t>* samples = decode(sound);
    if (!samples || samples->empty()) return;
    SDL_LockAudioStream(stream_);
    bool busy = sound.channel >= 0 &&
                std::any_of(voices_.begin(), voices_.end(), [&](const Voice& v) { return onChannel(v, false); });
    if (busy && !sound.lowPriority) std::erase_if(voices_, [&](const Voice& v) { return onChannel(v, false); });
    if ((!busy || !sound.lowPriority) && voices_.size() < 16)
        voices_.push_back({samples, 0, sound.player, sound.channel, sound.pan, sound.volume});
    SDL_UnlockAudioStream(stream_);
}

// Starts the music the game wants when it changes. Music that can't be read is reported once and not played.
void Audio::updateMusic(const MusicCue& wanted) {
    if (wanted == cue_) return;
    cue_ = wanted;
    if (wanted.file.empty()) return playMusic(nullptr, false, 0);
    try {
        auto music = std::make_shared<Music>(loadMusic(wanted.file, wanted.loopStart, wanted.loopEnd));
        playMusic(std::move(music), wanted.loop, wanted.volume);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "music: %s: %s\n", wanted.file.string().c_str(), e.what());
        playMusic(nullptr, false, 0);
    }
}

}
