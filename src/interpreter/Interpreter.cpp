//
// Created by User on 27.12.2026.
//

#include "Interpreter.hpp"

#ifdef DEBUG
#include <iostream>
#include <sstream>
#endif

std::expected<bool, std::string> Interpreter::step() {
    using Opcode = CPU::Opcode;
    using Register = CPU::Register;
    using QWord = CPU::QWord;

    const auto address = cpu.readRegister(Register::RIP);
    const auto fail = [address](const std::string& message) -> std::expected<bool, std::string> {
        return std::unexpected(
            "At address " + std::to_string(address) + ": " + message);
    };
    if (memory.codeOffset > memory.imageSize || memory.imageSize > memory.bytes.size()) {
        return fail("Invalid code section bounds");
    }
    if (address < memory.codeOffset || address > memory.imageSize) {
        return fail("RIP is outside the code section");
    }
    if (address == memory.imageSize) { // RIP reached the end of code
        return false;
    }

    const auto opcode = static_cast<Opcode>(memory.bytes[address]); // we grasp the opcode from memory by address of RIP
    bool immediate = false;

    // This switch is how validate opcode
    switch (opcode) { // currently only mov, add and sub are supported 29.12.2026
        case Opcode::MovReg:
        case Opcode::AddReg:
        case Opcode::SubReg:
            break;
        case Opcode::MovImm:
        case Opcode::AddImm:
        case Opcode::SubImm:
            immediate = true;
            break;
        default:
            return fail("Unsupported opcode: " + std::to_string(memory.bytes[address]));
    }

    // opcode + destination register + (source register or little-endian QWord).
    const std::size_t size = immediate ? 2 + sizeof(QWord) : 3;
    if (size > memory.imageSize - address) {
        return fail("Truncated instruction");
    }
    const auto destinationByte = memory.bytes[address + 1];
    if (destinationByte >= static_cast<std::uint8_t>(Register::Count)) {
        return fail("Invalid destination register: " + std::to_string(destinationByte));
    }
    const auto destination = static_cast<Register>(destinationByte);
    QWord source = 0;
    if (immediate) {
        for (std::size_t i = 0; i < sizeof(QWord); ++i) {
            source |= static_cast<QWord>(memory.bytes[address + 2 + i]) << (8 * i);
        }
    } else if (memory.bytes[address + 2] >= static_cast<std::uint8_t>(Register::Count)) {
        return fail("Invalid source register: " + std::to_string(memory.bytes[address + 2]));
    }

    // Operands that refer to RIP see the next instruction's address.
    // A handler writing to RIP replaces this address.
    cpu.writeRegister(Register::RIP, address + size);
    if (!immediate) {
        source = cpu.readRegister(static_cast<Register>(memory.bytes[address + 2]));
    }
#ifdef DEBUG
    const auto destinationBefore = cpu.readRegister(destination);
#endif

    // This switch is how execute opcode
    switch (opcode) {
        case Opcode::MovReg:
        case Opcode::MovImm:
            executeMov(destination, source);
            break;
        case Opcode::AddReg:
        case Opcode::AddImm:
            executeAdd(destination, source);
            break;
        case Opcode::SubReg:
        case Opcode::SubImm:
            executeSub(destination, source);
            break;
        default:
            // Only the six opcodes validated above can reach this switch.
            break;
    }
#ifdef DEBUG
    // Build a line separately so tracing does not change std::cout formatting.
    std::ostringstream trace;
    trace << '[' << address << "] " << CPU::OpcodeToString(opcode)
          << ' ' << CPU::RegisterToString(destination) << ", ";
    if (immediate) {
        trace << source;
    } else {
        trace << CPU::RegisterToString(static_cast<Register>(memory.bytes[address + 2]));
    }
    trace << " | destination: " << CPU::RegisterToString(destination)
          << '=' << destinationBefore << " -> " << cpu.readRegister(destination)
          << " | source: ";
    if (immediate) {
        trace << "imm";
    } else {
        trace << CPU::RegisterToString(static_cast<Register>(memory.bytes[address + 2]));
    }
    trace << '=' << source << " |";
    for (const auto flag : {CPU::Flag::CF, CPU::Flag::ZF, CPU::Flag::SF, CPU::Flag::OF}) {
        trace << ' ' << CPU::FlagToString(flag) << '=' << cpu.flag(flag);
    }
    std::cout << trace.str() << '\n';
#endif
    return true;
}

std::expected<void, std::string> Interpreter::run() {
    while (true) {
        const auto executed = step();
        if (!executed) {
            return std::unexpected(executed.error());
        }
        if (!*executed) {
            return {};
        }
    }
}

void Interpreter::executeMov(CPU::Register destination, CPU::QWord source) {
    cpu.writeRegister(destination, source);
}

void Interpreter::executeAdd(CPU::Register destination, CPU::QWord source) {
    using Flag = CPU::Flag;
    using QWord = CPU::QWord;

    constexpr QWord signBit = QWord{1} << 63; // signBit = 0x8000000000000000
    const auto left = cpu.readRegister(destination);
    const auto result = left + source;

    cpu.writeRegister(destination, result);
    cpu.setFlag(Flag::CF, result < left);
    cpu.setFlag(Flag::ZF, result == 0);
    cpu.setFlag(Flag::SF, (result & signBit) != 0);
    cpu.setFlag(Flag::OF, (~(left ^ source) & (left ^ result) & signBit) != 0);
}

void Interpreter::executeSub(CPU::Register destination, CPU::QWord source) {
    using Flag = CPU::Flag;
    using QWord = CPU::QWord;

    constexpr QWord signBit = QWord{1} << 63;
    const auto left = cpu.readRegister(destination);
    const auto result = left - source;

    cpu.writeRegister(destination, result);
    cpu.setFlag(Flag::CF, left < source);
    cpu.setFlag(Flag::ZF, result == 0);
    cpu.setFlag(Flag::SF, (result & signBit) != 0);
    cpu.setFlag(Flag::OF, ((left ^ source) & (left ^ result) & signBit) != 0);
}
