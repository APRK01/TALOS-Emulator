#include "Display.hpp"
#include "CPU.hpp"
#include <iostream>
#include <exception>
#include <chrono>
#include <thread>
#include "CoreManager.hpp"
#include "imgui.h"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_sdlrenderer2.h"

// Global display pointer to allow Libretro callbacks to access the hardware interface
talos::Interface* g_display = nullptr;

// Global input state array mapped to the standard Libretro RETRO_DEVICE_ID_JOYPAD macro indices
bool g_joypad_state[16] = { false };

// Global audio device handle
SDL_AudioDeviceID g_audioDevice = 0;

/**
 * @brief Entry point for the Project TALOS Emulator.
 * 
 * Orchestrates the bootstrapping of the core emulation subsystems. It initializes
 * the display interface and drops the primary execution thread into a non-blocking 
 * event polling loop. This architecture allows simultaneous handling of OS-level 
 * interrupts (like quit signals) while continuously cycling the emulation engine.
 */
int main(int argc, char* argv[]) {
    // Ensure the user provides both a Core and a ROM
    if (argc < 3) {
        std::cerr << "TALOS Usage Error: Please provide a valid Libretro Core and a ROM file." << std::endl;
        std::cerr << "Example: ./talos gambatte_libretro.dylib roms/pokemon.gb" << std::endl;
        return EXIT_FAILURE;
    }

    // -------------------------------------------------------------
    // Dynamic Core Injection Pipeline
    // -------------------------------------------------------------
    talos::CoreManager coreLoader;
    
    // Attempt to load the requested module into host memory space
    if (coreLoader.loadCore(argv[1])) {
        // Output architectural diagnostics from the kernel
        coreLoader.printCoreInfo();
        
        // Execute the foreign binary code within the frontend context
        if (coreLoader.retro_init) {
            coreLoader.retro_init();
        }
    }

    try {
        talos::Interface display("Project TALOS Emulator", 64, 32, 15);
        g_display = &display;

        // -------------------------------------------------------------
        // ImGui OS Overlay Subsystem
        // -------------------------------------------------------------
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();
        ImGui_ImplSDL2_InitForSDLRenderer(display.getWindow(), display.getRenderer());
        ImGui_ImplSDLRenderer2_Init(display.getRenderer());

        // Instruct the loaded Libretro core to digest the provided ROM payload
        if (!coreLoader.loadGame(argv[2])) {
            return EXIT_FAILURE;
        }

        // Inject persistent memory into the core
        coreLoader.loadSaveRAM(argv[2]);

        // -------------------------------------------------------------
        // Audio Hardware Subsystem Initialization
        // -------------------------------------------------------------
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
            std::cerr << "[!] TALOS Audio Error: " << SDL_GetError() << std::endl;
        } else {
            // Interrogate the core for its exact native audio sample rate
            retro_system_av_info av_info = {};
            if (coreLoader.retro_get_system_av_info) {
                coreLoader.retro_get_system_av_info(&av_info);
            }

            SDL_AudioSpec desiredSpec, obtainedSpec;
            SDL_zero(desiredSpec);
            
            // Typical Libretro Cores default to ~32000Hz or ~44100Hz
            desiredSpec.freq = (av_info.timing.sample_rate > 0) ? av_info.timing.sample_rate : 44100;
            desiredSpec.format = AUDIO_S16SYS; // 16-bit signed PCM
            desiredSpec.channels = 2; // Stereo audio
            desiredSpec.samples = 1024; // Hardware buffer latency
            
            g_audioDevice = SDL_OpenAudioDevice(nullptr, 0, &desiredSpec, &obtainedSpec, 0);
            if (g_audioDevice == 0) {
                std::cerr << "[!] TALOS Audio Error: Failed to mount sound card - " << SDL_GetError() << std::endl;
            } else {
                std::cout << "[+] TALOS CORE: Audio Pipeline established at " << obtainedSpec.freq << "Hz." << std::endl;
                SDL_PauseAudioDevice(g_audioDevice, 0); // Open the floodgates
            }
        }

        bool isRunning = true;
        SDL_Event event;

        // -------------------------------------------------------------
        // The Primary Emulation Event Loop (Libretro Engine)
        // -------------------------------------------------------------
        while (isRunning) {
            
            // 1. Event Polling & System Interrupts
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL2_ProcessEvent(&event);
                
                if (event.type == SDL_QUIT) {
                    isRunning = false;
                } else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
                    // Extract binary state (true for down, false for up)
                    bool state = (event.type == SDL_KEYDOWN);
                    
                    // Map modern keyboard layout to the Libretro "Retropad" abstraction
                    switch (event.key.keysym.sym) {
                        case SDLK_w:      g_joypad_state[RETRO_DEVICE_ID_JOYPAD_UP]     = state; break;
                        case SDLK_s:      g_joypad_state[RETRO_DEVICE_ID_JOYPAD_DOWN]   = state; break;
                        case SDLK_a:      g_joypad_state[RETRO_DEVICE_ID_JOYPAD_LEFT]   = state; break;
                        case SDLK_d:      g_joypad_state[RETRO_DEVICE_ID_JOYPAD_RIGHT]  = state; break;
                        
                        // Action Buttons
                        case SDLK_k:      g_joypad_state[RETRO_DEVICE_ID_JOYPAD_A]      = state; break;
                        case SDLK_j:      g_joypad_state[RETRO_DEVICE_ID_JOYPAD_B]      = state; break;
                        
                        // Meta Buttons
                        case SDLK_RETURN: g_joypad_state[RETRO_DEVICE_ID_JOYPAD_START]  = state; break;
                        case SDLK_SPACE:  g_joypad_state[RETRO_DEVICE_ID_JOYPAD_SELECT] = state; break;
                    }
                }
            }

            // Prepare ImGui Frame Overlay
            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            
            ImGui::Begin("TALOS OS / System Monitor");
            ImGui::Text("Core Status: ONLINE");
            ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
            ImGui::End();
            
            ImGui::Render();

            // 2. Fire the Libretro core execution cycle
            coreLoader.runFrame();

            // 3. Render the OS UI overlay onto the hardware buffer
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), display.getRenderer());
            
            // 4. Present the composited frame to the physical display
            display.present();

            // 5. Temporary Artificial VSync Throttle (roughly 60Hz)
            SDL_Delay(16);
        }
        
        // Flush persistent memory to disk before severing the core
        coreLoader.saveSaveRAM(argv[2]);

        // Tear down the ImGui OS Overlay safely
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();

    } catch (const std::exception& e) {
        // Top-level exception handling safely traps fatal initialization failures
        // preventing silent crashes and providing stack diagnostics.
        std::cerr << "Fatal Error: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }

    // Returning EXIT_SUCCESS correctly signals to the OS that the application 
    // terminated gracefully, executing all RAII destructors.
    return EXIT_SUCCESS;
}
