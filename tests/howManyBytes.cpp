#include <array>
#include <cstdint>
#include <iostream>

#include "compiler/Compiler.h"

int main() {
    std::array<uint8_t, 65536> sourceMemory{};
    Compiler compiler(sourceMemory);

    // Check every possible little-endian byte pair.
    for (unsigned low = 0; low < 256; ++low) {
        for (unsigned high = 0; high < 256; ++high) {
            sourceMemory[0] = static_cast<uint8_t>(low);
            sourceMemory[1] = static_cast<uint8_t>(high);

            const auto expected = low + 256 * high;
            const auto actual = compiler.howManyBytesCostData(sourceMemory);
            if (actual != expected) {
                std::cerr << "low=" << low << ", high=" << high
                          << ": expected " << expected << ", got " << actual << std::endl;

                return 1;
            }
        }
    }
    return 0;
}
