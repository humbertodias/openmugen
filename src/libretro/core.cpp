// SPDX-License-Identifier: MIT

#include <cstdio>
#include <mugen/game/command.hpp>
#include "audio.hpp"
#include "game.hpp"
#include "input.hpp"
#include "libretro.h"
#include "openmugen_version.hpp"
#include "video.hpp"

namespace {
using namespace om;
namespace fs = std::filesystem;

retro_environment_t environment;
retro_video_refresh_t videoRefresh;
retro_audio_sample_batch_t batch;
retro_audio_sample_t sample;
retro_input_poll_t poll;
retro_input_state_t input;
bool connected[2] = {true, true};

struct Session {
    explicit Session(const Settings& settings) : game(settings) {}
    Game game;
    Video video;
    Audio audio{false};
    bool backHeld = false;
};
std::unique_ptr<Session> session;
retro_game_geometry geometry{320, 240, 2048, 2048, 0};

bool pressed(unsigned port, unsigned id) { return connected[port] && input(port, RETRO_DEVICE_JOYPAD, 0, id); }

uint16_t pad(unsigned port) {
    // RetroPad IDs in order from B through R.
    constexpr uint16_t keys[] = {KeyA, KeyX, 0, KeyStart, KeyUp, KeyDown, KeyLeft, KeyRight, KeyB, KeyY, KeyZ, KeyC};
    uint16_t result = 0;
    for (unsigned i = 0; i < std::size(keys); ++i)
        if (pressed(port, i)) result |= keys[i];
    if (connected[port]) {
        int x = input(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X);
        int y = input(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y);
        if (x < -16000) result |= KeyLeft;
        if (x > 16000) result |= KeyRight;
        if (y < -16000) result |= KeyUp;
        if (y > 16000) result |= KeyDown;
    }
    return result;
}

void frame(Session& s) {
    auto& game = s.game;
    poll();
    bool back = pressed(0, RETRO_DEVICE_ID_JOYPAD_SELECT) || pressed(1, RETRO_DEVICE_ID_JOYPAD_SELECT);
    if (back && !s.backHeld) {
        if (game.typing()) game.endTyping(false);
        else game.back();
    }
    s.backHeld = back;
    s.audio.volume = game.settings.volume;
    s.audio.musicVolume = game.settings.musicVolume;
    s.audio.updateMusic(game.music());
    game.step({pad(0), pad(1)});
    for (const Sound& sound : game.takeSounds()) s.audio.play(sound);

    s.video.begin();
    game.draw(s.video, false);
    unsigned w = s.video.pixelWidth(), h = s.video.pixelHeight();
    if (w > geometry.max_width || h > geometry.max_height)
        throw std::runtime_error("frame exceeds libretro video limits");
    if (w != geometry.base_width || h != geometry.base_height) {
        geometry.base_width = w;
        geometry.base_height = h;
        environment(RETRO_ENVIRONMENT_SET_GEOMETRY, &geometry);
    }
    videoRefresh(s.video.pixels(), w, h, w * sizeof(uint32_t));

    constexpr size_t frames = 44100 / 60;
    int16_t pcm[frames * 2];
    s.audio.mix(pcm, frames * 2);
    if (batch) batch(pcm, frames);
    else if (sample)
        for (size_t i = 0; i < frames; ++i) sample(pcm[i * 2], pcm[i * 2 + 1]);
    if (game.quitting()) environment(RETRO_ENVIRONMENT_SHUTDOWN, nullptr);
}
}

void retro_set_environment(retro_environment_t cb) { environment = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { videoRefresh = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { sample = cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { batch = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll = cb; }
void retro_set_input_state(retro_input_state_t cb) { input = cb; }
void retro_set_controller_port_device(unsigned port, unsigned device) {
    if (port < 2) connected[port] = device != RETRO_DEVICE_NONE;
}
unsigned retro_api_version() { return RETRO_API_VERSION; }
void retro_init() { connected[0] = connected[1] = true; }
void retro_deinit() { retro_unload_game(); }
void retro_get_system_info(retro_system_info* info) { *info = {"OpenMugen", OM_VERSION, "def", true, true}; }
void retro_get_system_av_info(retro_system_av_info* info) { *info = {geometry, {60, 44100}}; }
unsigned retro_get_region() { return RETRO_REGION_NTSC; }

bool retro_load_game(const retro_game_info* content) {
    retro_unload_game();
    if (!content || !content->path) return false;
    try {
        fs::path path = fs::absolute(fs::path(reinterpret_cast<const char8_t*>(content->path)));
        if (path.filename() != "system.def" || !fs::is_regular_file(path)) return false;
        retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
        if (!environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) return false;
        om::Settings settings;
        settings.engineData = settings.games = path.parent_path();
        if (fs::exists(settings.engineData / "select.def") && settings.engineData.filename() == "data")
            settings.mugen = settings.engineData.parent_path();
        const char* saves = nullptr;
        if (environment(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &saves) && saves && *saves) {
            settings.config = fs::path(reinterpret_cast<const char8_t*>(saves)) / "openmugen.cfg";
            om::loadOptions(settings, settings.config);
        }
        session = std::make_unique<Session>(settings);
        geometry.base_width = session->game.canvasWidth();
        geometry.base_height = session->game.canvasHeight();
        return true;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "OpenMugen: %s\n", error.what());
        return false;
    }
}
void retro_unload_game() { session.reset(); }
void retro_reset() {
    if (!session) return;
    try {
        session = std::make_unique<Session>(session->game.settings);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "OpenMugen reset: %s\n", error.what());
    }
}
void retro_run() {
    if (!session) return;
    try {
        frame(*session);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "OpenMugen: %s\n", error.what());
        environment(RETRO_ENVIRONMENT_SHUTDOWN, nullptr);
    }
}

size_t retro_serialize_size() { return 0; }
bool retro_serialize(void*, size_t) { return false; }
bool retro_unserialize(const void*, size_t) { return false; }
void retro_cheat_reset() {}
void retro_cheat_set(unsigned, bool, const char*) {}
bool retro_load_game_special(unsigned, const retro_game_info*, size_t) { return false; }
void* retro_get_memory_data(unsigned) { return nullptr; }
size_t retro_get_memory_size(unsigned) { return 0; }
