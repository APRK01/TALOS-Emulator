#pragma once

#include <cstdint>
#include <array>
#include <random>

namespace talos {

/**
 * @class CPU
 * @brief Represents the central processing unit of the TALOS Emulator.
 * 
 * The CPU encapsulates the entire hardware state required for execution, 
 * including system memory, architectural registers, stack memory, and 
 * execution pointers.
 */
class CPU {
public:
    /**
     * @brief Constructs the CPU and prepares it for initialization.
     */
    CPU();

    /**
     * @brief Loads a CHIP-8 ROM binary file directly into memory at 0x200.
     * @param filename Path to the ROM file to inject.
     */
    void loadROM(const std::string& filename);

    /**
     * @brief Decrements the delay and sound hardware timers at exactly 60Hz.
     */
    void decrementTimers();

    /**
     * @brief Mutates the hardware keypad state.
     * @param key The mapped hex key index (0x0 to 0xF).
     * @param state 1 for key down (pressed), 0 for key up (released).
     */
    void setKey(uint8_t key, uint8_t state);

    /**
     * @brief Hard resets the CPU state to power-on defaults.
     * 
     * Zeroes out all memory banks, execution registers, and stack pointers.
     * Sets the Program Counter (PC) to the standard entry point of 0x200.
     */
    void reset();

    /**
     * @brief Fetches the next 16-bit instruction opcode from memory.
     * 
     * Reads two consecutive bytes from memory starting at the current PC, 
     * shifts and bitwise ORs them together into a 16-bit opcode, and increments
     * the PC by 2 to point to the subsequent instruction.
     * 
     * @return The 16-bit operational code (opcode) to be decoded.
     */
    uint16_t fetch();

    /**
     * @brief Executes a single clock cycle: fetching and decoding the next opcode.
     */
    void cycle();

    /**
     * @brief Decodes and executes the fetched 16-bit opcode.
     * 
     * @param opcode The assembled 16-bit instruction.
     */
    void execute(uint16_t opcode);

    /**
     * @brief Grants read-only access to the internal video buffer.
     * @return Pointer to the raw pixel data array.
     */
    const uint32_t* getVideoBuffer() const { return m_video.data(); }

    /// Flag asserted when the video buffer has been mutated and requires a GPU update.
    bool m_drawFlag{false};

private:
    std::array<uint8_t, 4096> m_memory;   ///< Total accessible system memory space.
    std::array<uint8_t, 16> m_V;          ///< Core 8-bit general-purpose data registers.
    uint16_t m_I;                         ///< 16-bit index register, generally used to point at memory locations.
    uint16_t m_PC;                        ///< Program Counter, holds the memory address of the next instruction.
    
    std::array<uint16_t, 16> m_stack;     ///< Hardware stack used to remember the current location before a jump.
    uint8_t m_SP;                         ///< Stack pointer, pointing to the topmost level of the stack.

    std::array<uint32_t, 64 * 32> m_video;///< Raw pixel buffer mapping to the 64x32 monochrome display.
    std::array<uint8_t, 16> m_keypad;     ///< Represents the 16-key hexadecimal keypad (0x0 - 0xF).

    uint8_t m_delayTimer;                 ///< 60Hz hardware timer. Counts down to 0. Used for timing game logic.
    uint8_t m_soundTimer;                 ///< 60Hz hardware timer. Emits a tone as long as value is > 0.
    
    std::mt19937 m_randGen;               ///< Hardware random number generator
    std::uniform_int_distribution<uint16_t> m_randByte; ///< Uniform distribution for 0x00-0xFF
};

} // namespace talos
