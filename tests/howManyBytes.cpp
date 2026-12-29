#include "Loader.hpp"
#include "interpreter/Interpreter.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <vector>

int main() {
    using Bytes = std::vector<std::uint8_t>;
    const std::array<std::uint8_t, 8> header{0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE};
    if (Loader::howManyBytesCostData(header) != 0xFEDCBA9876543210ULL) {
        std::cerr << "Incorrect little-endian data size\n";
        return 1;
    }
    Memory memory;
    for (std::size_t size = 0; size < header.size(); ++size) {
        if (Loader::howManyBytesCostData(std::span{header}.first(size))) {
            std::cerr << "Truncated size field was accepted\n";
            return 1;
        }
    }
    Bytes large(9 + 131072 + 2);
    CPU cpu;
    large[2] = 2;
    large[large.size() - 2] = 0x0B;
    if (!Loader::initialize(large, memory) || memory.codeOffset != 131081 ||
        memory.imageSize != large.size() || memory.bytes != large ||
        Interpreter(memory, cpu).get_CPU().readRegister(CPU::Register::RIP) != memory.codeOffset) {
        std::cerr << "Incorrect load or instruction pointer for a large data section\n";
        return 1;
    }

    const Bytes badSeparator{0, 0, 0, 0, 0, 0, 0, 0, 1};
    const Bytes missingData{1, 0, 0, 0, 0, 0, 0, 0, 0};
    const Bytes overflow{255, 255, 255, 255, 255, 255, 255, 255, 0};
    if (Loader::initialize(header, memory) || Loader::initialize(badSeparator, memory) ||
        Loader::initialize(missingData, memory) || Loader::initialize(overflow, memory) ||
        memory.bytes != large || memory.codeOffset != 131081 || memory.imageSize != large.size()) {
        std::cerr << "Invalid image accepted or previous image corrupted\n";
        return 1;
    }

    const Bytes image{2, 0, 0, 0, 0, 0, 0, 0, 0, 0xAB, 0xCD, 0x0B, 0};
    if (!Loader::initialize(image, memory) || memory.codeOffset != 11 || memory.imageSize != image.size() ||
        !std::equal(image.begin(), image.end(), memory.bytes.begin()) || memory.bytes[large.size() - 2] != 0) {
        std::cerr << "Failed to replace the image or clear unused memory\n";
        return 1;
    }
    return 0;
}
