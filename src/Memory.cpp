#include "Memory.hpp"

void Memory::initialize(const std::array<uint8_t, 65536>& initialData) {
    memory = initialData;
}