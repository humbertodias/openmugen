// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "music.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "../../third_party/dr_mp3.h"
#include "text.hpp"

extern "C" int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sample_rate,
                                        short** output);

namespace om {

namespace {

struct Pcm {
    std::vector<int16_t> samples;  // interleaved
    int channels = 0;
    int rate = 0;
};

uint32_t little(const std::string& b, size_t at, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= static_cast<uint32_t>(static_cast<uint8_t>(b[at + i])) << (8 * i);
    return v;
}

// RIFF WAVE with integer PCM of 8 to 32 bits or 32-bit float, plain or WAVE_FORMAT_EXTENSIBLE.
Pcm readWav(const std::string& b) {
    Pcm pcm;
    int format = 0, bits = 0;
    size_t at = 12;
    while (at + 8 <= b.size()) {
        std::string id = b.substr(at, 4);
        size_t size = little(b, at + 4, 4);
        size_t body = at + 8;
        if (id == "fmt " && size >= 16 && body + size <= b.size()) {
            format = static_cast<int>(little(b, body, 2));
            pcm.channels = static_cast<int>(little(b, body + 2, 2));
            pcm.rate = static_cast<int>(little(b, body + 4, 4));
            bits = static_cast<int>(little(b, body + 14, 2));
            if (format == 0xFFFE && size >= 26) format = static_cast<int>(little(b, body + 24, 2));
        } else if (id == "data") {
            if (pcm.channels <= 0 || pcm.rate <= 0) break;
            bool integer = format == 1 && bits >= 8 && bits <= 32 && bits % 8 == 0;
            bool real = format == 3 && bits == 32;
            if (!integer && !real) throw std::runtime_error("unsupported WAV format");
            size_t width = bits / 8;
            size_t count = std::min(size, b.size() - body) / width;
            pcm.samples.resize(count);
            for (size_t i = 0; i < count; ++i) {
                uint32_t raw = little(b, body + i * width, static_cast<int>(width));
                int16_t s;
                if (real) {
                    float f;
                    std::memcpy(&f, &raw, 4);
                    s = static_cast<int16_t>(std::clamp(f, -1.0f, 1.0f) * 32767);
                } else if (bits == 8) {
                    s = static_cast<int16_t>((static_cast<int>(raw) - 128) << 8);
                } else {
                    s = static_cast<int16_t>(raw >> (bits - 16));  // keeps the top 16 bits, sign included
                }
                pcm.samples[i] = s;
            }
            return pcm;
        }
        at = body + size + (size & 1);
    }
    throw std::runtime_error("WAV file without sound");
}

Pcm readMp3(const std::string& b) {
    drmp3_config config{};
    drmp3_uint64 frames = 0;
    drmp3_int16* data = drmp3_open_memory_and_read_pcm_frames_s16(b.data(), b.size(), &config, &frames, nullptr);
    if (!data || frames == 0 || config.channels == 0) {
        drmp3_free(data, nullptr);
        throw std::runtime_error("unreadable MP3 file");
    }
    Pcm pcm;
    pcm.channels = static_cast<int>(config.channels);
    pcm.rate = static_cast<int>(config.sampleRate);
    pcm.samples.assign(data, data + frames * config.channels);
    drmp3_free(data, nullptr);
    return pcm;
}

Pcm readVorbis(const std::string& b) {
    Pcm pcm;
    short* data = nullptr;
    int frames = stb_vorbis_decode_memory(reinterpret_cast<const unsigned char*>(b.data()), static_cast<int>(b.size()),
                                          &pcm.channels, &pcm.rate, &data);
    if (frames <= 0 || !data || pcm.channels <= 0) {
        std::free(data);
        throw std::runtime_error("unreadable Ogg Vorbis file");
    }
    pcm.samples.assign(data, data + static_cast<size_t>(frames) * pcm.channels);
    std::free(data);
    return pcm;
}

// MP3s may start with an ID3v2 tag, or with a frame sync: 11 bits set.
bool looksLikeMp3(const std::string& b) {
    if (b.compare(0, 3, "ID3") == 0) return true;
    return b.size() > 2 && static_cast<uint8_t>(b[0]) == 0xFF && (static_cast<uint8_t>(b[1]) & 0xE0) == 0xE0;
}

}

Music decodeMusic(const std::string& bytes, long loopStart, long loopEnd) {
    Pcm pcm;
    if (bytes.compare(0, 4, "RIFF") == 0 && bytes.compare(8, 4, "WAVE") == 0) pcm = readWav(bytes);
    else if (bytes.compare(0, 4, "OggS") == 0) pcm = readVorbis(bytes);
    else if (looksLikeMp3(bytes)) pcm = readMp3(bytes);
    else throw std::runtime_error("not a WAV, MP3 or Ogg Vorbis file");
    if (pcm.rate <= 0 || pcm.channels <= 0) throw std::runtime_error("music without a sample rate");
    // Real music is 8 to 96 kHz. A rate far below would make the resampling below ask for a huge buffer.
    if (pcm.rate < 4000 || pcm.rate > 192000) throw std::runtime_error("unsupported music sample rate");
    // To stereo at musicRate, by linear interpolation; mono is doubled, channels past the second dropped.
    size_t inFrames = pcm.samples.size() / pcm.channels;
    double step = static_cast<double>(pcm.rate) / musicRate;
    size_t outFrames = static_cast<size_t>(std::floor(inFrames / step));
    Music music;
    music.samples.resize(outFrames * 2);
    auto at = [&](size_t frame, int channel) {
        frame = std::min(frame, inFrames - 1);
        return static_cast<double>(pcm.samples[frame * pcm.channels + std::min(channel, pcm.channels - 1)]);
    };
    for (size_t i = 0; i < outFrames; ++i) {
        double where = i * step;
        size_t frame = static_cast<size_t>(where);
        double part = where - frame;
        for (int c = 0; c < 2; ++c)
            music.samples[i * 2 + c] =
                static_cast<int16_t>(std::lround(at(frame, c) * (1 - part) + at(frame + 1, c) * part));
    }
    auto scale = [&](long frame) { return std::min(outFrames, static_cast<size_t>(std::llround(frame / step))); };
    music.loopEnd = loopEnd > 0 ? scale(loopEnd) : outFrames;
    music.loopStart = loopStart > 0 ? scale(loopStart) : 0;
    if (music.loopStart >= music.loopEnd) music.loopStart = 0;
    return music;
}

Music loadMusic(const std::filesystem::path& file, long loopStart, long loopEnd) {
    if (!std::filesystem::is_regular_file(file)) throw std::runtime_error("music not found: " + file.string());
    return decodeMusic(readFile(file), loopStart, loopEnd);
}

std::filesystem::path findMusic(const std::string& name, const std::vector<std::filesystem::path>& bases) {
    std::string clean = unquote(name);
    if (clean.empty()) return {};
    for (const std::filesystem::path& base : bases) {
        if (base.empty() && std::filesystem::path(clean).is_relative()) continue;
        std::filesystem::path found = resolveFile(base, clean);
        if (std::filesystem::is_regular_file(found)) return found;
    }
    return {};
}

}
