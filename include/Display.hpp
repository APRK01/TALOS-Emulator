#pragma once

#include <SDL.h>
#include <string>

namespace talos {

/**
 * @class Interface
 * @brief Core display and rendering shell for the TALOS System Emulator.
 *
 * The Interface class encapsulates the SDL2 window and hardware-accelerated
 * renderer. It establishes the foundational graphics pipeline, handling the
 * initialization and safe teardown of display subsystems. It ensures strict
 * memory management, enforcing clean resource release within its destructor
 * to prevent any memory leaks over the lifecycle of the emulator.
 */
class Interface {
public:
    /**
     * @brief Constructs the display interface and initializes the SDL2 video subsystem.
     * 
     * @param title The title of the emulator window.
     * @param baseWidth The internal native resolution width (e.g., 64).
     * @param baseHeight The internal native resolution height (e.g., 32).
     * @param scale The geometric scaling factor applied to the base resolution.
     */
    Interface(const std::string& title, int baseWidth, int baseHeight, int scale);

    /**
     * @brief Destructor ensures strict cleanup of SDL2 context and memory.
     * 
     * Safely destroys the hardware-accelerated renderer and the application window,
     * finally dispatching the SDL_Quit signal to cleanly terminate the subsystem.
     */
    ~Interface();

    /**
     * @brief Clears the backbuffer screen with a default clear color (pitch black).
     */
    void clear();

    /**
     * @brief Presents the fully rendered backbuffer frame to the visible screen.
     */
    void present();

    /**
     * @brief Pushes a raw array of pixel data directly into VRAM for rendering.
     * 
     * @param buffer Void pointer to the raw pixel array.
     * @param pitch The byte width of a single row of pixels.
     * @param width The width of the video frame in pixels.
     * @param height The height of the video frame in pixels.
     */
    void update(const void* buffer, int pitch, unsigned width, unsigned height);

    /**
     * @brief Exposes the SDL Window pointer for overlay rendering (ImGui).
     */
    SDL_Window* getWindow() const { return m_window; }

    /**
     * @brief Exposes the SDL Renderer pointer for overlay rendering (ImGui).
     */
    SDL_Renderer* getRenderer() const { return m_renderer; }

private:
    SDL_Window* m_window{nullptr};     ///< Pointer to the SDL2 window context.
    SDL_Renderer* m_renderer{nullptr}; ///< Pointer to the hardware-accelerated SDL2 renderer.
    SDL_Texture* texture{nullptr};     ///< Streaming texture serving as the GPU backbuffer.
    
    unsigned m_texWidth = 0;           ///< Track current hardware texture width
    unsigned m_texHeight = 0;          ///< Track current hardware texture height
    int m_baseWidth;                   ///< The native/base width of the emulated display.
    int m_baseHeight;                  ///< The native/base height of the emulated display.
    int m_scale;                       ///< The integer scaling multiplier for the OS window output.
};

} // namespace talos
