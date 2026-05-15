#include "CoreManager.hpp"
#include "Display.hpp"
#include <SDL2/SDL.h>
#include <fstream>
#include <vector>

extern talos::Interface* g_display;
extern bool g_joypad_state[16];
extern uint32_t g_audioDevice; // SDL_AudioDeviceID

namespace talos {

bool CoreManager::loadCore(const std::string& corePath) {
    // Prevent memory leaks by explicitly unmapping any existing core
    // before attempting a new binary injection.
    if (m_coreHandle) {
        unloadCore();
    }

    // Flush the POSIX dynamic linker error state to guarantee clean diagnostics
    dlerror();

    // -------------------------------------------------------------
    // POSIX Dynamic Binary Injection (dlopen)
    // -------------------------------------------------------------
    m_coreHandle = dlopen(corePath.c_str(), RTLD_LAZY);

    if (!m_coreHandle) {
        const char* errorMsg = dlerror();
        std::cerr << "[!] TALOS KERNEL PANIC: Dynamic Library Injection Failed.\n"
                  << "    Target Binary : " << corePath << "\n"
                  << "    POSIX dlerror : " << (errorMsg ? errorMsg : "Unknown Exception") 
                  << std::endl;
        return false;
    }

    // -------------------------------------------------------------
    // Libretro API Symbol Resolution
    // -------------------------------------------------------------
    retro_init = getFunction<void (*)(void)>("retro_init");
    retro_deinit = getFunction<void (*)(void)>("retro_deinit");
    retro_api_version = getFunction<unsigned (*)(void)>("retro_api_version");
    retro_get_system_info = getFunction<void (*)(struct retro_system_info*)>("retro_get_system_info");
    retro_get_system_av_info = getFunction<void (*)(struct retro_system_av_info*)>("retro_get_system_av_info");
    retro_get_memory_data = getFunction<void* (*)(unsigned)>("retro_get_memory_data");
    retro_get_memory_size = getFunction<size_t (*)(unsigned)>("retro_get_memory_size");
    retro_load_game = getFunction<bool (*)(const struct retro_game_info*)>("retro_load_game");
    retro_unload_game = getFunction<void (*)(void)>("retro_unload_game");
    retro_run = getFunction<void (*)(void)>("retro_run");

    retro_set_environment = getFunction<void (*)(retro_environment_t)>("retro_set_environment");
    retro_set_video_refresh = getFunction<void (*)(retro_video_refresh_t)>("retro_set_video_refresh");
    retro_set_audio_sample = getFunction<void (*)(retro_audio_sample_t)>("retro_set_audio_sample");
    retro_set_audio_sample_batch = getFunction<void (*)(retro_audio_sample_batch_t)>("retro_set_audio_sample_batch");
    retro_set_input_poll = getFunction<void (*)(retro_input_poll_t)>("retro_set_input_poll");
    retro_set_input_state = getFunction<void (*)(retro_input_state_t)>("retro_set_input_state");

    // Enforce strict architecture conformity. Every core must supply these functions.
    if (!retro_init || !retro_deinit || !retro_api_version || !retro_get_system_info ||
        !retro_get_system_av_info || !retro_get_memory_data || !retro_get_memory_size || 
        !retro_load_game || !retro_unload_game || !retro_run || 
        !retro_set_environment || !retro_set_video_refresh || !retro_set_audio_sample || 
        !retro_set_audio_sample_batch || !retro_set_input_poll || !retro_set_input_state) {
        std::cerr << "[!] TALOS KERNEL PANIC: Binary does not conform to the strict Libretro frontend API spec." << std::endl;
        unloadCore();
        return false;
    }

    // Enforce ABI Version Match
    unsigned apiVersion = retro_api_version();
    if (apiVersion != RETRO_API_VERSION) {
        std::cerr << "[!] TALOS KERNEL PANIC: Libretro API version mismatch. Expected " 
                  << RETRO_API_VERSION << " but core exposed " << apiVersion << "." << std::endl;
        unloadCore();
        return false;
    }

    // -------------------------------------------------------------
    // Libretro Callback Wire-up
    // -------------------------------------------------------------
    // Establish the primary communication channels back to the TALOS OS frontend.
    retro_set_environment(retro_environment_cb);
    retro_set_video_refresh(retro_video_refresh_cb);
    retro_set_audio_sample(retro_audio_sample_cb);
    retro_set_audio_sample_batch(retro_audio_sample_batch_cb);
    retro_set_input_poll(retro_input_poll_cb);
    retro_set_input_state(retro_input_state_cb);

    std::cout << "[+] TALOS CORE: Successfully mapped '" << corePath << "' and resolved ABI API." << std::endl;
    return true;
}

void CoreManager::printCoreInfo() {
    if (!m_coreHandle || !retro_get_system_info) {
        std::cerr << "[!] TALOS WARNING: Cannot print core info, no valid core is loaded." << std::endl;
        return;
    }

    retro_system_info info = {};
    retro_get_system_info(&info);

    std::cout << "\n--------------------------------------------------\n"
              << "[*] LIBRETRO CORE DIAGNOSTICS\n"
              << "--------------------------------------------------\n"
              << "    Core Name    : " << (info.library_name ? info.library_name : "UNKNOWN") << "\n"
              << "    Core Version : " << (info.library_version ? info.library_version : "UNKNOWN") << "\n"
              << "    Extensions   : " << (info.valid_extensions ? info.valid_extensions : "NONE") << "\n"
              << "    Need Fullpath: " << (info.need_fullpath ? "YES" : "NO") << "\n"
              << "    Block Extract: " << (info.block_extract ? "YES" : "NO") << "\n"
              << "--------------------------------------------------\n" << std::endl;
}

// Static persistent buffer to keep ROM memory alive for the core
static std::vector<char> g_romBuffer;

bool CoreManager::loadGame(const std::string& romPath) {
    if (!retro_load_game) return false;

    // Load the ROM binary into our host memory buffer
    std::ifstream file(romPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "[!] TALOS WARNING: Could not open ROM file " << romPath << std::endl;
        return false;
    }
    
    size_t size = file.tellg();
    file.seekg(0, std::ios::beg);
    
    g_romBuffer.resize(size);
    file.read(g_romBuffer.data(), size);
    file.close();

    // Construct the Libretro game info payload
    retro_game_info info = {};
    info.path = romPath.c_str();
    info.data = g_romBuffer.data();
    info.size = size;
    info.meta = "";

    // Inject the payload into the core
    if (!retro_load_game(&info)) {
        std::cerr << "[!] TALOS KERNEL PANIC: Core rejected the ROM payload." << std::endl;
        return false;
    }

    std::cout << "[+] TALOS CORE: ROM Payload accepted. Game is loaded and ready." << std::endl;
    return true;
}

void CoreManager::loadSaveRAM(const std::string& romPath) {
    if (!retro_get_memory_size || !retro_get_memory_data) return;

    size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    void* data = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);

    if (size > 0 && data != nullptr) {
        std::filesystem::path path(romPath);
        path.replace_extension(".sav");

        if (std::filesystem::exists(path)) {
            std::ifstream file(path, std::ios::binary);
            if (file.is_open()) {
                file.read(static_cast<char*>(data), size);
                std::cout << "[+] TALOS VFS: Successfully mapped persistent SRAM from " << path.string() << " (" << size << " bytes)." << std::endl;
            }
        } else {
            std::cout << "[-] TALOS VFS: No existing SRAM file found. Volatile memory allocated." << std::endl;
        }
    }
}

void CoreManager::saveSaveRAM(const std::string& romPath) {
    if (!retro_get_memory_size || !retro_get_memory_data) return;

    size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    void* data = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);

    if (size > 0 && data != nullptr) {
        std::filesystem::path path(romPath);
        path.replace_extension(".sav");

        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (file.is_open()) {
            file.write(static_cast<const char*>(data), size);
            std::cout << "[+] TALOS VFS: Successfully flushed persistent SRAM to " << path.string() << " (" << size << " bytes)." << std::endl;
        } else {
            std::cerr << "[!] TALOS KERNEL PANIC: VFS failed to flush SRAM to disk!" << std::endl;
        }
    }
}

void CoreManager::runFrame() {
    if (retro_run) {
        retro_run();
    }
}

void CoreManager::unloadCore() {
    if (m_coreHandle) {
        if (dlclose(m_coreHandle) != 0) {
            const char* errorMsg = dlerror();
            std::cerr << "[!] TALOS KERNEL WARNING: Failed to cleanly sever core memory link.\n"
                      << "    POSIX dlerror : " << (errorMsg ? errorMsg : "Unknown Exception") 
                      << std::endl;
        } else {
            std::cout << "[-] TALOS CORE: Core memory link successfully severed and reclaimed." << std::endl;
        }

        // Nullify all execution pointers to safely disarm the system
        m_coreHandle = nullptr;
        retro_init = nullptr;
        retro_deinit = nullptr;
        retro_api_version = nullptr;
        retro_get_system_info = nullptr;
        retro_get_system_av_info = nullptr;
        retro_load_game = nullptr;
        retro_unload_game = nullptr;
        retro_run = nullptr;
        retro_set_environment = nullptr;
        retro_set_video_refresh = nullptr;
        retro_set_audio_sample = nullptr;
        retro_set_audio_sample_batch = nullptr;
        retro_set_input_poll = nullptr;
        retro_set_input_state = nullptr;
    }
}

// -------------------------------------------------------------
// Libretro Static Callback Implementations
// -------------------------------------------------------------

bool CoreManager::retro_environment_cb(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_CAN_DUPE: {
            // The core is asking if the frontend supports frame duplication (skipping rendering)
            bool *can_dupe = static_cast<bool*>(data);
            *can_dupe = true;
            std::cout << "[ENV] Negotiated GET_CAN_DUPE: True" << std::endl;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            // The core is requesting a specific pixel layout for the video buffer
            const enum retro_pixel_format *fmt = static_cast<const enum retro_pixel_format*>(data);
            std::cout << "[ENV] Negotiated SET_PIXEL_FORMAT: " << *fmt << std::endl;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
            // Provide a dummy directory for saves/bios
            const char **dir = static_cast<const char**>(data);
            *dir = ".";
            return true;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
            // We'll ignore the logging interface for now to keep it simple
            return false;
        }
        case RETRO_ENVIRONMENT_GET_OVERSCAN: {
            // Core asks if we want overscan cropped. We don't care, return false.
            bool *overscan = static_cast<bool*>(data);
            if (overscan) *overscan = false;
            return true;
        }
        default:
            // Suppress the terminal spam for unhandled environment commands
            return false;
    }
}

void CoreManager::retro_video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (data && g_display) {
        g_display->update(data, pitch, width, height);
    }
}

void CoreManager::retro_audio_sample_cb(int16_t left, int16_t right) {
    // Single audio sample drop. Modern cores primarily use the batch callback.
    int16_t sample[2] = {left, right};
    retro_audio_sample_batch_cb(sample, 1);
}

size_t CoreManager::retro_audio_sample_batch_cb(const int16_t *data, size_t frames) {
    if (g_audioDevice != 0) {
        // Stream the raw PCM audio buffer directly to the SDL sound card.
        // Format: 16-bit signed stereo -> 4 bytes per frame (2 channels * 2 bytes)
        SDL_QueueAudio(g_audioDevice, data, frames * 4);
    }
    return frames;
}

void CoreManager::retro_input_poll_cb() {
    // Core requests frontend to poll hardware input devices
}

int16_t CoreManager::retro_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    // We only support Player 1 (Port 0) and the standard 'Joypad' device abstraction
    if (port == 0 && device == RETRO_DEVICE_JOYPAD) {
        if (id < 16) {
            return g_joypad_state[id] ? 1 : 0;
        }
    }
    return 0; 
}

} // namespace talos
