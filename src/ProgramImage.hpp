#pragma once

#include "CPU.hpp"
#include <cstddef>

namespace ProgramImage {
    // [размер секции данных в little-endian][00][данные][код]
    inline constexpr std::size_t dataSizeBytes = sizeof(CPU::QWord);
    inline constexpr std::size_t headerSize = dataSizeBytes + 1;
    // 0xA address is separator
    // 0xB address is data section (or code section if data section is empty)
}
