#pragma once

#include "libretro.h"
#include <dlfcn.h>
#include <string>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace talos {

/**
 * @class CoreManager
 * @brief Dynamic Libretro Core Injection and Execution Manager.
 * 
 * Orchestrates the low-level POSIX dynamic linking pipeline to hot-load shared 
 * object (.so) or dynamically loaded (.dylib) libraries directly into the 
 * host process's memory space. Acts as the primary translation layer between
 * the TALOS OS frontend and arbitrary backend architectures.
 */
class CoreManager {
public:
    /**
     * @brief Instantiates the core manager, initializing the raw pointer state.
     */
    CoreManager() : m_coreHandle(nullptr) {}

    /**
     * @brief Safely unloads any injected core before system teardown.
     */
    ~CoreManager() {
        unloadCore();
    }

    /**
     * @brief Maps a dynamic library binary into the process address space.
     * 
     * Uses dlopen() with RTLD_LAZY to defer function symbol resolution until 
     * execution time, reducing immediate injection latency overhead.
     * 
     * @param corePath Absolute or relative POSIX filepath to the .dylib/.so binary.
     * @return True if the library was successfully mapped, false otherwise.
     */
    bool loadCore(const std::string& corePath);

    /**
     * @brief Unmaps the current core from the host memory space.
     * 
     * Invokes dlclose() to cleanly sever the POSIX link and reclaim 
     * allocated physical memory, preventing memory leakage across hot-swaps.
     */
    void unloadCore();

    /**
     * @brief Extracts system diagnostics from the loaded core and logs them.
     */
    void printCoreInfo();

    /**
     * @brief Loads a ROM file and feeds it into the Libretro core.
     * @param romPath Path to the ROM file.
     * @return True if the core successfully loaded the game.
     */
    bool loadGame(const std::string& romPath);

    /**
     * @brief Maps a persistent .sav file from the disk directly into the core's SRAM.
     */
    void loadSaveRAM(const std::string& romPath);

    /**
     * @brief Dumps the core's volatile SRAM out to a persistent .sav file on disk.
     */
    void saveSaveRAM(const std::string& romPath);

    /**
     * @brief Executes a single frame iteration of the loaded Libretro core.
     */
    void runFrame();

    /**
     * @brief Extracts a raw C-style function pointer from the injected binary.
     * 
     * @tparam T The expected function pointer signature (e.g., void(*)(void)).
     * @param symName The precise string identifier of the exported C-symbol.
     * @return A strongly-typed callable function pointer, or nullptr if unresolved.
     */
    template <typename T>
    T getFunction(const std::string& symName) {
        if (!m_coreHandle) {
            std::cerr << "TALOS Kernel Error: Attempted to resolve symbol '" 
                      << symName << "' but no core is currently loaded." << std::endl;
            return nullptr;
        }

        // Clear any pre-existing POSIX dynamic linking error flags
        dlerror();

        // Extract the raw memory address of the target symbol from the dynamic linker
        void* symbolAddress = dlsym(m_coreHandle, symName.c_str());

        const char* dlsymError = dlerror();
        if (dlsymError) {
            std::cerr << "TALOS Kernel Error: Symbol resolution failed for '" 
                      << symName << "'. POSIX Trace: " << dlsymError << std::endl;
            return nullptr;
        }

        // Explicitly cast the raw void pointer to the expected function signature.
        return reinterpret_cast<T>(symbolAddress);
    }

    // -------------------------------------------------------------
    // Libretro Host Callback Interfaces
    // -------------------------------------------------------------
    static bool retro_environment_cb(unsigned cmd, void *data);
    static void retro_video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch);
    static void retro_audio_sample_cb(int16_t left, int16_t right);
    static size_t retro_audio_sample_batch_cb(const int16_t *data, size_t frames);
    static void retro_input_poll_cb();
    static int16_t retro_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id);

    // -------------------------------------------------------------
    // Standard Libretro API Lifecycle Function Pointers
    // -------------------------------------------------------------
    void (*retro_init)(void) = nullptr;
    void (*retro_deinit)(void) = nullptr;
    unsigned (*retro_api_version)(void) = nullptr;
    void (*retro_get_system_info)(struct retro_system_info *info) = nullptr;
    void (*retro_get_system_av_info)(struct retro_system_av_info *info) = nullptr;
    void* (*retro_get_memory_data)(unsigned id) = nullptr;
    size_t (*retro_get_memory_size)(unsigned id) = nullptr;
    bool (*retro_load_game)(const struct retro_game_info *game) = nullptr;
    void (*retro_unload_game)(void) = nullptr;
    void (*retro_run)(void) = nullptr;

    void (*retro_set_environment)(retro_environment_t) = nullptr;
    void (*retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
    void (*retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
    void (*retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
    void (*retro_set_input_poll)(retro_input_poll_t) = nullptr;
    void (*retro_set_input_state)(retro_input_state_t) = nullptr;

private:
    void* m_coreHandle; ///< Raw handle to the POSIX dynamically loaded binary module.
};

} // namespace talos
