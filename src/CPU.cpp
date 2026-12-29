#include "CPU.hpp"
#include <algorithm>
#include <cctype>
#include <iterator>

namespace {
bool equalIgnoreCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
        return std::tolower(x) == std::tolower(y);
    });
}
}

const CPU::Instruction* CPU::findInstruction(std::string_view name) {
    static constexpr std::array instructions{
        Instruction{"MOV",  2, Opcode::MovReg,  Opcode::MovImm},
        Instruction{"ADD",  2, Opcode::AddReg,  Opcode::AddImm},
        Instruction{"SUB",  2, Opcode::SubReg,  Opcode::SubImm},
        Instruction{"IMUL", 2, Opcode::ImulReg, Opcode::ImulImm},
        Instruction{"DIV",  2, Opcode::DivReg,  Opcode::DivImm},
        Instruction{"PUSH", 1, Opcode::PushReg, Opcode::PushImm},
        Instruction{"POP",  1, Opcode::PopReg,  std::nullopt},
    };
    for (const auto& instruction : instructions) {
        if (equalIgnoreCase(name, instruction.name)) {
            return &instruction;
        }
    }
    return nullptr;
}

std::optional<CPU::Register> CPU::findRegister(std::string_view name) {
    static constexpr std::string_view names[]{
        "RAX", "RBX", "RCX", "RDX", "RBP", "RSI", "RDI", "RSP", "RIP"
    };
    static_assert(std::size(names) == static_cast<std::size_t>(Register::Count));
    for (std::size_t i = 0; i < std::size(names); ++i) {
        // Короткие имена из старых исходников обозначают тот же полный регистр.
        if (equalIgnoreCase(name, names[i]) || equalIgnoreCase(name, names[i].substr(1))) {
            return static_cast<Register>(i);
        }
    }
    return std::nullopt;
}
