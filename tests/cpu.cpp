#include "CPU.hpp"
#include <iostream>

int main() {
    using Register = CPU::Register;
    using Flag = CPU::Flag;
    static_assert(sizeof(CPU::QWord) == 8 && sizeof(CPU::Address) == 8);
    static_assert(sizeof(CPU::Opcode) == 1 && sizeof(Register) == 1);

    CPU cpu;
    CPU other;
    constexpr CPU::QWord high = 0xFEDCBA9876543210ULL;
    for (unsigned i = 0; i < 9; ++i) {
        cpu.writeRegister(static_cast<Register>(i), high + i);
    }
    for (unsigned i = 0; i < 9; ++i) {
        const auto reg = static_cast<Register>(i);
        if (cpu.readRegister(reg) != high + i || other.readRegister(reg) != 0) {
            std::cerr << "Incorrect register state at index " << i << '\n';
            return 1;
        }
    }
    for (auto flag : {Flag::CF, Flag::ZF, Flag::SF, Flag::OF}) {
        cpu.setFlag(flag, true);
        for (auto check : {Flag::CF, Flag::ZF, Flag::SF, Flag::OF}) {
            if (cpu.flag(check) != (flag == check) || other.flag(check)) {
                std::cerr << "Incorrect flag state\n";
                return 1;
            }
        }
        cpu.setFlag(flag, false);
        if (cpu.flag(flag)) {
            std::cerr << "Flag was not cleared\n";
            return 1;
        }
    }
    return 0;
}
