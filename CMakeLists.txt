cmake_minimum_required(VERSION 3.10)
project(TALOS VERSION 1.0.0 LANGUAGES CXX)

# Enforce Modern C++17 Standards
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Ensure CMake looks in the standard Homebrew paths on Apple Silicon and Intel Macs
list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew" "/usr/local")

# Locate SDL2 Library
find_package(SDL2 REQUIRED)

# Define the emulator executable
add_executable(talos
    src/main.cpp
    src/Display.cpp
    src/CPU.cpp
    src/CoreManager.cpp
    lib/imgui/imgui.cpp
    lib/imgui/imgui_draw.cpp
    lib/imgui/imgui_tables.cpp
    lib/imgui/imgui_widgets.cpp
    lib/imgui/backends/imgui_impl_sdl2.cpp
    lib/imgui/backends/imgui_impl_sdlrenderer2.cpp
)

# Set include directories for the project
target_include_directories(talos PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/imgui/backends
    ${SDL2_INCLUDE_DIRS}
)

# Link the SDL2 library securely, along with POSIX dynamic linking primitives
target_link_libraries(talos PRIVATE ${SDL2_LIBRARIES} ${CMAKE_DL_LIBS})

# -------------------------------------------------------------
# Module: Dummy Libretro Core
# -------------------------------------------------------------
# Compiles the standalone test core as a dynamically loaded shared object (.dylib / .so)
add_library(dummy_core SHARED src/dummy_core.cpp)
