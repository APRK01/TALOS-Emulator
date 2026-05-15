#include "CPU.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <chrono>

namespace talos {

const unsigned int FONTSET_SIZE = 80;
const uint8_t fontset[FONTSET_SIZE] = {
    0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
    0x20, 0x60, 0x20, 0x20, 0x70, // 1
    0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
    0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
    0x90, 0x90, 0xF0, 0x10, 0x10, // 4
    0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
    0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
    0xF0, 0x10, 0x20, 0x40, 0x40, // 7
    0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
    0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
    0xF0, 0x90, 0xF0, 0x90, 0x90, // A
    0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
    0xF0, 0x80, 0x80, 0x80, 0xF0, // C
    0xE0, 0x90, 0x90, 0x90, 0xE0, // D
    0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
    0xF0, 0x80, 0xF0, 0x80, 0x80  // F
};

CPU::CPU() : m_randGen(std::chrono::system_clock::now().time_since_epoch().count()), m_randByte(0, 255u) {
    reset();
}

void CPU::loadROM(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw std::runtime_error("TALOS Core Error: Failed to open ROM file - " + filename);
    }
    std::streampos size = file.tellg();
    if (size > (4096 - 0x200)) {
        throw std::runtime_error("TALOS Core Error: ROM binary size exceeds available memory.");
    }
    file.seekg(0, std::ios::beg);
    file.read(reinterpret_cast<char*>(&m_memory[0x200]), size);
    file.close();
}

void CPU::reset() {
    m_memory.fill(0);
    m_V.fill(0);
    m_I = 0;
    m_stack.fill(0);
    m_SP = 0;
    m_PC = 0x200;
    m_video.fill(0);
    m_drawFlag = false;
    m_keypad.fill(0);
    m_delayTimer = 0;
    m_soundTimer = 0;

    // Inject system fontset into the 0x050 - 0x0A0 block
    for (unsigned int i = 0; i < FONTSET_SIZE; ++i) {
        m_memory[0x50 + i] = fontset[i];
    }
}

void CPU::decrementTimers() {
    if (m_delayTimer > 0) --m_delayTimer;
    if (m_soundTimer > 0) --m_soundTimer;
}

void CPU::setKey(uint8_t key, uint8_t state) {
    if (key < 16) m_keypad[key] = state;
}

uint16_t CPU::fetch() {
    if (m_PC >= 4094) m_PC = 0x200; 
    uint16_t opcode = (m_memory[m_PC] << 8) | m_memory[m_PC + 1];
    m_PC += 2;
    return opcode;
}

void CPU::cycle() {
    uint16_t opcode = fetch();
    execute(opcode);
}

void CPU::execute(uint16_t opcode) {
    uint8_t X = (opcode & 0x0F00) >> 8;
    uint8_t Y = (opcode & 0x00F0) >> 4;
    uint8_t NN = opcode & 0x00FF;
    uint16_t NNN = opcode & 0x0FFF;

    switch (opcode & 0xF000) {
        case 0x0000:
            if (opcode == 0x00E0) {
                // 00E0: Clear display
                m_video.fill(0);
                m_drawFlag = true;
            } else if (opcode == 0x00EE) {
                // 00EE: Return from subroutine
                --m_SP;
                m_PC = m_stack[m_SP];
            }
            break;

        case 0x1000:
            // 1NNN: Jump to NNN
            m_PC = NNN;
            break;

        case 0x2000:
            // 2NNN: Call subroutine at NNN
            m_stack[m_SP] = m_PC;
            ++m_SP;
            m_PC = NNN;
            break;

        case 0x3000:
            // 3XNN: Skip next instruction if VX == NN
            if (m_V[X] == NN) m_PC += 2;
            break;

        case 0x4000:
            // 4XNN: Skip next instruction if VX != NN
            if (m_V[X] != NN) m_PC += 2;
            break;

        case 0x5000:
            // 5XY0: Skip next instruction if VX == VY
            if (m_V[X] == m_V[Y]) m_PC += 2;
            break;

        case 0x6000:
            // 6XNN: Set VX = NN
            m_V[X] = NN;
            break;

        case 0x7000:
            // 7XNN: Add NN to VX (no carry)
            m_V[X] += NN;
            break;

        case 0x8000: {
            switch (opcode & 0x000F) {
                case 0x0: m_V[X] = m_V[Y]; break; // 8XY0: Set VX = VY
                case 0x1: m_V[X] |= m_V[Y]; break; // 8XY1: Set VX = VX OR VY
                case 0x2: m_V[X] &= m_V[Y]; break; // 8XY2: Set VX = VX AND VY
                case 0x3: m_V[X] ^= m_V[Y]; break; // 8XY3: Set VX = VX XOR VY
                case 0x4: {
                    // 8XY4: Add VY to VX. Set VF to 1 if carry, else 0
                    uint16_t sum = m_V[X] + m_V[Y];
                    m_V[X] = sum & 0xFF;
                    m_V[0xF] = (sum > 255) ? 1 : 0;
                    break;
                }
                case 0x5: {
                    // 8XY5: Subtract VY from VX. Set VF to 1 if VX > VY, else 0
                    uint8_t flag = (m_V[X] >= m_V[Y]) ? 1 : 0;
                    m_V[X] -= m_V[Y];
                    m_V[0xF] = flag;
                    break;
                }
                case 0x6: {
                    // 8XY6: Shift VX right by 1. VF is set to the LSB of VX prior to shift
                    uint8_t flag = m_V[X] & 0x1;
                    m_V[X] >>= 1;
                    m_V[0xF] = flag;
                    break;
                }
                case 0x7: {
                    // 8XY7: Set VX = VY - VX. Set VF to 1 if VY > VX, else 0
                    uint8_t flag = (m_V[Y] >= m_V[X]) ? 1 : 0;
                    m_V[X] = m_V[Y] - m_V[X];
                    m_V[0xF] = flag;
                    break;
                }
                case 0xE: {
                    // 8XYE: Shift VX left by 1. VF is set to the MSB of VX prior to shift
                    uint8_t flag = (m_V[X] & 0x80) >> 7;
                    m_V[X] <<= 1;
                    m_V[0xF] = flag;
                    break;
                }
            }
            break;
        }

        case 0x9000:
            // 9XY0: Skip next instruction if VX != VY
            if (m_V[X] != m_V[Y]) m_PC += 2;
            break;

        case 0xA000:
            // ANNN: Set Index Register I to address NNN
            m_I = NNN;
            break;

        case 0xB000:
            // BNNN: Jump to address NNN + V0
            m_PC = NNN + m_V[0];
            break;

        case 0xC000:
            // CXNN: Set VX to RandomByte AND NN
            m_V[X] = (m_randByte(m_randGen) & NN);
            break;

        case 0xD000: {
            uint8_t N = opcode & 0x000F;
            uint8_t xPos = m_V[X] % 64;
            uint8_t yPos = m_V[Y] % 32;
            m_V[0xF] = 0;

            for (unsigned int row = 0; row < N; ++row) {
                uint8_t spriteByte = m_memory[m_I + row];
                for (unsigned int col = 0; col < 8; ++col) {
                    if ((xPos + col) >= 64 || (yPos + row) >= 32) continue;
                    uint8_t spritePixel = spriteByte & (0x80 >> col);
                    if (spritePixel) {
                        uint32_t* screenPixel = &m_video[(yPos + row) * 64 + (xPos + col)];
                        if (*screenPixel == 0xFFFFFFFF) m_V[0xF] = 1;
                        *screenPixel ^= 0xFFFFFFFF;
                    }
                }
            }
            m_drawFlag = true;
            break;
        }

        case 0xE000: {
            if (NN == 0x9E) {
                if (m_keypad[m_V[X]]) m_PC += 2;
            } else if (NN == 0xA1) {
                if (!m_keypad[m_V[X]]) m_PC += 2;
            }
            break;
        }

        case 0xF000: {
            switch (NN) {
                case 0x07: m_V[X] = m_delayTimer; break;
                case 0x0A: {
                    bool keyPressed = false;
                    for (uint8_t i = 0; i < 16; ++i) {
                        if (m_keypad[i]) {
                            m_V[X] = i;
                            keyPressed = true;
                            break;
                        }
                    }
                    if (!keyPressed) m_PC -= 2;
                    break;
                }
                case 0x15: m_delayTimer = m_V[X]; break;
                case 0x18: m_soundTimer = m_V[X]; break;
                case 0x1E: m_I += m_V[X]; break; // Add VX to I
                case 0x29: m_I = 0x50 + (m_V[X] * 5); break; // Set I to font char address
                case 0x33: // Store BCD
                    m_memory[m_I] = m_V[X] / 100;
                    m_memory[m_I + 1] = (m_V[X] / 10) % 10;
                    m_memory[m_I + 2] = m_V[X] % 10;
                    break;
                case 0x55: // Store V0-VX in memory
                    for (int i = 0; i <= X; ++i) m_memory[m_I + i] = m_V[i];
                    break;
                case 0x65: // Load V0-VX from memory
                    for (int i = 0; i <= X; ++i) m_V[i] = m_memory[m_I + i];
                    break;
            }
            break;
        }
        
        default: break;
    }
}

} // namespace talos
