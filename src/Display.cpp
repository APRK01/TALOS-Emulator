#include "Display.hpp"
#include <stdexcept>
#include <iostream>

namespace talos {

Interface::Interface(const std::string& title, int baseWidth, int baseHeight, int scale)
    : m_baseWidth(baseWidth), m_baseHeight(baseHeight), m_scale(scale) {
    
    // 1. Initialize SDL2 Video Subsystem
    // We strictly request only the video subsystem to conserve memory overhead.
    // Audio or input systems can be independently bootstrapped later if needed.
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        throw std::runtime_error(std::string("TALOS Core Error: SDL_Init Failed - ") + SDL_GetError());
    }

    // 2. Instantiate the Application Window
    // The physical window dimensions are a product of the internal base resolution
    // and the scale multiplier. This grants a crisp, scaled pixel look suitable for 
    // retro system emulators.
    m_window = SDL_CreateWindow(
        title.c_str(),
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        m_baseWidth * m_scale,
        m_baseHeight * m_scale,
        SDL_WINDOW_SHOWN
    );

    if (!m_window) {
        SDL_Quit();
        throw std::runtime_error(std::string("TALOS Core Error: SDL_CreateWindow Failed - ") + SDL_GetError());
    }

    // 3. Instantiate the Hardware-Accelerated Renderer
    // The renderer uses SDL_RENDERER_ACCELERATED to leverage host GPU silicon.
    // We also pass SDL_RENDERER_PRESENTVSYNC to synchronize our render dispatch
    // rate with the host monitor's refresh rate, mitigating screen tearing artifacts.
    m_renderer = SDL_CreateRenderer(
        m_window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );

    if (!m_renderer) {
        SDL_DestroyWindow(m_window);
        SDL_Quit();
        throw std::runtime_error(std::string("TALOS Core Error: SDL_CreateRenderer Failed - ") + SDL_GetError());
    }
    
    // 4. Allocate the Streaming GPU Texture
    // The texture acts as a VRAM bridge. By creating an ARGB8888 streaming texture,
    // we can blast raw uint32_t arrays from the emulator's core directly to the GPU 
    // memory with exceptional zero-copy or fast-copy throughput.
    texture = SDL_CreateTexture(
        m_renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        64, 32
    );

    if (!texture) {
        SDL_DestroyRenderer(m_renderer);
        SDL_DestroyWindow(m_window);
        SDL_Quit();
        throw std::runtime_error(std::string("TALOS Core Error: SDL_CreateTexture Failed - ") + SDL_GetError());
    }
}

Interface::~Interface() {
    // Strict Resource De-allocation & Memory Management Protocol
    // Pointers are verified against nullity to prevent undefined behavior during destruction.
    // The renderer must strictly be deallocated before its parent window context.
    
    if (texture) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }

    if (m_renderer) {
        SDL_DestroyRenderer(m_renderer);
        m_renderer = nullptr;
    }

    if (m_window) {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }

    // Safely unmount the SDL subsystem once all allocated pointers are wiped.
    SDL_Quit();
}

void Interface::clear() {
    // Overwrite the backbuffer with absolute black (R:0, G:0, B:0, A:255)
    SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
    SDL_RenderClear(m_renderer);
}

void Interface::present() {
    // Execute buffer swap, propagating the backbuffer onto the display
    SDL_RenderPresent(m_renderer);
}

void Interface::update(const void* buffer, int pitch, unsigned width, unsigned height) {
    if (width != m_texWidth || height != m_texHeight) {
        if (texture) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }

        texture = SDL_CreateTexture(
            m_renderer,
            SDL_PIXELFORMAT_RGB565, // Gambatte explicitly negotiated format 2 (RGB565)
            SDL_TEXTUREACCESS_STREAMING,
            width, height
        );

        m_texWidth = width;
        m_texHeight = height;
    }

    if (texture && buffer) {
        // Execute a direct memory overwrite, locking the texture on the GPU 
        // and transferring the raw pixel data from the host CPU RAM.
        SDL_UpdateTexture(texture, nullptr, buffer, pitch);
        
        // Purge the current renderer backbuffer to absolute black to avoid ghosting
        SDL_RenderClear(m_renderer);
        
        // Dynamically calculate the destination rectangle to scale the internal core
        // texture up to the native OS window boundaries, preserving its aspect ratio.
        int winW, winH;
        SDL_GetWindowSize(m_window, &winW, &winH);
        
        float scaleX = static_cast<float>(winW) / m_texWidth;
        float scaleY = static_cast<float>(winH) / m_texHeight;
        float scale = std::min(scaleX, scaleY); // Maintain aspect ratio
        
        SDL_Rect destRect;
        destRect.w = static_cast<int>(m_texWidth * scale);
        destRect.h = static_cast<int>(m_texHeight * scale);
        destRect.x = (winW - destRect.w) / 2; // Center horizontally
        destRect.y = (winH - destRect.h) / 2; // Center vertically
        
        // Project the scaled texture onto the native-resolution renderer
        SDL_RenderCopy(m_renderer, texture, nullptr, &destRect);
        
        // -------------------------------------------------------------
        // Retro CRT Engine (Post-Processing)
        // -------------------------------------------------------------
        // Enable alpha blending for primitive drawing
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
        
        // 1. CRT Shadow Mask (Scanlines)
        // Draw semi-transparent black horizontal lines across the entire window
        SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 60); // Alpha 60
        for (int y = 0; y < winH; y += 3) {
            SDL_RenderDrawLine(m_renderer, 0, y, winW, y);
        }
        
        // 2. Phosphor LCD Glow
        // Apply a warm, faint green tint across the entire display to mimic the Game Boy backlight
        SDL_SetRenderDrawColor(m_renderer, 15, 35, 15, 20); // Alpha 20
        SDL_RenderFillRect(m_renderer, nullptr);
    }
}

} // namespace talos
