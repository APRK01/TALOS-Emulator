#include <iostream>
#include "../include/libretro.h"

/**
 * @brief Dummy Libretro initialization endpoint.
 * 
 * Wrapped in extern "C" to instruct the C++ compiler to disable name-mangling,
 * ensuring the symbol remains precisely mapped in the exported POSIX symbol table.
 */
extern "C" {

void retro_init(void) {
    std::cout << "[CORE] SYSTEM BREACH SUCCESSFUL: Dummy Core Initialized!" << std::endl;
}

void retro_deinit(void) {}

unsigned retro_api_version(void) {
    return RETRO_API_VERSION;
}

void retro_get_system_info(struct retro_system_info *info) {
    info->library_name     = "TALOS Dummy Core";
    info->library_version  = "v1.0.0-alpha";
    info->valid_extensions = "dummy|bin";
    info->need_fullpath    = false;
    info->block_extract    = false;
}

bool retro_load_game(const struct retro_game_info *game) {
    return true;
}

void retro_unload_game(void) {}

void retro_run(void) {}

void retro_set_environment(retro_environment_t cb) {}
void retro_set_video_refresh(retro_video_refresh_t cb) {}
void retro_set_audio_sample(retro_audio_sample_t cb) {}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) {}
void retro_set_input_poll(retro_input_poll_t cb) {}
void retro_set_input_state(retro_input_state_t cb) {}

}
