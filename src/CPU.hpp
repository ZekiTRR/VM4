#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

class CPU {
public:
    using QWord = std::uint64_t; // QWord = 8 bytes = 64 bits (in WINAPI is DWORD64), or QWORD in some decompilers
    using Address = QWord;

	// Order of registers and flags is indexed
    enum class Register : std::uint8_t { RAX, RBX, RCX, RDX, RBP, RSI, RDI, RSP, RIP, Count }; // register = 1 byte
	enum class Flag : std::uint8_t { CF, ZF, SF, OF, Count }; // flag = 1 byte
	
#ifdef DEBUG
    static constexpr std::array RegisterNames = {
    "RAX", "RBX", "RCX", "RDX", "RBP",
    "RSI", "RDI", "RSP", "RIP"
    };

    static constexpr std::array FlagNames = {
        "CF", "ZF", "SF", "OF"
    };

    static constexpr std::string_view RegisterToString(Register reg) {
        return RegisterNames.at(static_cast<std::size_t>(reg));
    }

    static constexpr std::string_view FlagToString(Flag flag) {
        return FlagNames.at(static_cast<std::size_t>(flag));
    }
#endif

	enum class Opcode : std::uint8_t { // opcode = 1 byte
        MovReg  = 0x01, MovImm  = 0x02,
        AddReg  = 0x03, AddImm  = 0x04,
        SubReg  = 0x05, SubImm  = 0x06,
        ImulReg = 0x07, ImulImm = 0x08,
        DivReg  = 0x09, DivImm  = 0x0A,
        PushReg = 0x0B, PushImm = 0x0C,
        PopReg  = 0x0D,
        // Memory operands always read/write a complete QWord.
        MovRegMemReg = 0x0E, MovRegMemImm = 0x0F,
        MovMemRegReg = 0x10, MovMemRegImm = 0x11,
        MovMemImmReg = 0x12, MovMemImmImm = 0x13
    };

#ifdef DEBUG
    static constexpr std::string_view OpcodeToString(Opcode opcode) {
        switch (opcode) {
            case Opcode::MovReg: case Opcode::MovImm: return "MOV";
            case Opcode::MovRegMemReg: case Opcode::MovRegMemImm:
            case Opcode::MovMemRegReg: case Opcode::MovMemRegImm:
            case Opcode::MovMemImmReg: case Opcode::MovMemImmImm: return "MOV";
            case Opcode::AddReg: case Opcode::AddImm: return "ADD";
            case Opcode::SubReg: case Opcode::SubImm: return "SUB";
            case Opcode::ImulReg: case Opcode::ImulImm: return "IMUL";
            case Opcode::DivReg: case Opcode::DivImm: return "DIV";
            case Opcode::PushReg: case Opcode::PushImm: return "PUSH";
            case Opcode::PopReg: return "POP";
        }
        return "UNKNOWN";
    }
#endif



    // unsigned = UINT what I know :)

    struct Instruction {
        std::string_view name;
        // Two operands separated by a comma, one for PUSH/POP.
        // Future instructions such as NOP and HALT may have no operands.
        unsigned operandCount;
        
		Opcode registerOpcode; // opcode for register operand
        std::optional<Opcode> immediateOpcode;

    };

    static const Instruction* findInstruction(std::string_view name);
    static std::optional<Register> findRegister(std::string_view name);

    // read and write registers
    QWord readRegister(Register reg) const { return registers.at(static_cast<std::size_t>(reg)); } // read register
    void writeRegister(Register reg, QWord value) { registers.at(static_cast<std::size_t>(reg)) = value; } // write register
    bool flag(Flag id) const { return flags.test(static_cast<std::size_t>(id)); } // get flag value
    void setFlag(Flag id, bool value) { flags.set(static_cast<std::size_t>(id), value); } // set flag value

private:
    std::array<QWord, static_cast<std::size_t>(Register::Count)> registers{};
    std::bitset<static_cast<std::size_t>(Flag::Count)> flags{};
};
