// SPDX-License-Identifier: MIT
// A minimal frontend exercising the shared core with the bundled screenpack.
#include "libretro.h"
#include <cstdio>
#include <cstdlib>

namespace {
unsigned polls, pictures, batches;
bool visible, audible, shutdown;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}
bool environment(unsigned command, void* data) {
    if (command == RETRO_ENVIRONMENT_SHUTDOWN) shutdown = true;
    return command == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT &&
           *static_cast<retro_pixel_format*>(data) == RETRO_PIXEL_FORMAT_XRGB8888;
}
void video(const void* pixels, unsigned width, unsigned height, size_t pitch) {
    check(pixels && width && height && pitch == width * 4, "invalid frame");
    auto p = static_cast<const uint32_t*>(pixels);
    for (unsigned i = 1; !visible && i < width * height; ++i) visible = p[i] != p[0];
    ++pictures;
}
size_t audio(const int16_t* pcm, size_t frames) {
    check(frames == 735, "invalid audio duration");
    for (size_t i = 0; !audible && i < frames * 2; ++i) audible = pcm[i] != 0;
    ++batches;
    return frames;
}
int16_t input(unsigned port, unsigned device, unsigned, unsigned id) {
    return port == 0 && device == RETRO_DEVICE_JOYPAD && id == RETRO_DEVICE_ID_JOYPAD_DOWN && polls == 60;
}
}

int main(int argc, char** argv) {
    check(argc == 2 && retro_api_version() == RETRO_API_VERSION, "invalid arguments or API");
    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample_batch(audio);
    retro_set_input_poll([] { ++polls; });
    retro_set_input_state(input);
    retro_init();
    retro_game_info content{argv[1], nullptr, 0, nullptr};
    check(!retro_load_game(nullptr), "accepted missing content");
    check(retro_load_game(&content), "load failed");
    retro_system_av_info av{};
    retro_get_system_av_info(&av);
    check(av.timing.fps == 60 && av.timing.sample_rate == 44100, "unexpected timing");
    for (int i = 0; i < 90; ++i) retro_run();
    retro_reset();
    retro_run();
    retro_unload_game();
    check(retro_load_game(&content), "reload failed");
    retro_run();
    retro_deinit();
    check(!shutdown && polls == 92 && pictures == polls && batches == polls, "unexpected callback count");
    check(visible, "blank output");
    check(audible, "no sound from moving the cursor");
}
