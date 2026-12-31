//
// Created by User on 27.12.2026.
//

#include "Interpreter.hpp"
#include "Loader.hpp"
#include <limits>
#include <new>
#include <stdexcept>

#ifdef DEBUG
#include <iostream>
#include <sstream>
#endif

std::expected<void, std::string> Interpreter::loadProgram(const void* begin, std::size_t byteCount) {
    if (!begin && byteCount != 0) {
        return std::unexpected("Null program pointer with non-zero byte count");
    }
    if (byteCount == 0) {
        return loadProgram(std::span<const std::uint8_t>{});
    }
    return loadProgram(std::span{static_cast<const std::uint8_t*>(begin), byteCount});
}

std::expected<void, std::string> Interpreter::loadProgram(std::span<const std::uint8_t> image) {
    const auto start = Loader::findCodeOffset(image);
    if (!start) {
        return std::unexpected(start.error());
    }
    bytes = image;
    codeOffset = *start;
    imageSize = image.size();
    programLoaded = true;
    cpu.writeRegister(CPU::Register::RIP, codeOffset);
    return {};
}

std::expected<bool, std::string> Interpreter::step() {
    using Opcode = CPU::Opcode;
    using Register = CPU::Register;
    using QWord = CPU::QWord;

    const auto address = cpu.readRegister(Register::RIP);
    const auto fail = [address](const std::string& message) -> std::expected<bool, std::string> {
        return std::unexpected(
            "At address " + std::to_string(address) + ": " + message);
    };
    if (!programLoaded) {
        return fail("No program loaded");
    }
    if (codeOffset > imageSize || imageSize > bytes.size()) {
        return fail("Invalid code section bounds");
    }
    if (address < codeOffset || address > imageSize) {
        return fail("RIP is outside the code section");
    }
    if (address == imageSize) { // RIP reached the end of code
        return false;
    }

    const auto opcode = static_cast<Opcode>(bytes[address]); // RIP is an offset within the image.
    bool immediate = false;
    bool push = false;
    bool pop = false;

    // Determine the operand format before reading any operand bytes.
    switch (opcode) {
        case Opcode::MovReg:
        case Opcode::AddReg:
        case Opcode::SubReg:
        case Opcode::ImulReg:
        case Opcode::DivReg:
            break;
        case Opcode::MovImm:
        case Opcode::AddImm:
        case Opcode::SubImm:
        case Opcode::ImulImm:
        case Opcode::DivImm:
            immediate = true;
            break;
        case Opcode::PushReg:
            push = true;
            break;
        case Opcode::PushImm:
            push = true;
            immediate = true;
            break;
        case Opcode::PopReg:
            pop = true;
            break;
        case Opcode::MovRegMemReg:
        case Opcode::MovRegMemImm:
        case Opcode::MovMemRegReg:
        case Opcode::MovMemRegImm:
        case Opcode::MovMemImmReg:
        case Opcode::MovMemImmImm:
            return executeMemoryMov(opcode);
        default:
            return fail("Unsupported opcode: " + std::to_string(bytes[address]));
    }

    const std::size_t operandOffset = push || pop ? 1 : 2;
    const std::size_t size = pop ? 2 : operandOffset + (immediate ? sizeof(QWord) : 1);
    if (size > imageSize - address) {
        return fail("Truncated instruction");
    }
    std::optional<Register> destination;
    if (!push) {
        const auto destinationByte = bytes[address + 1];
        if (destinationByte >= static_cast<std::uint8_t>(Register::Count)) {
            return fail("Invalid destination register: " + std::to_string(destinationByte));
        }
        destination = static_cast<Register>(destinationByte);
    }
    std::optional<Register> sourceRegister;
    QWord source = 0;
    if (immediate) {
        for (std::size_t i = 0; i < sizeof(QWord); ++i) {
            source |= static_cast<QWord>(bytes[address + operandOffset + i]) << (8 * i);
        }
    } else if (!pop) {
        const auto sourceByte = bytes[address + operandOffset];
        if (sourceByte >= static_cast<std::uint8_t>(Register::Count)) {
            return fail("Invalid source register: " + std::to_string(sourceByte));
        }
        sourceRegister = static_cast<Register>(sourceByte);
    }

    // Operands that refer to RIP see the next instruction's address.
    // A handler writing to RIP replaces this address.
    cpu.writeRegister(Register::RIP, address + size);
    if (sourceRegister) {
        source = cpu.readRegister(*sourceRegister);
    }
#ifdef DEBUG
    const auto destinationBefore = destination ? cpu.readRegister(*destination) : 0;
    const auto stackSizeBefore = stack ? stack->size() : 0;
    const auto rspBefore = cpu.readRegister(Register::RSP);
    if (pop && stack && !stack->empty()) {
        source = stack->back();
    }
#endif

    std::expected<void, std::string> execution;
    switch (opcode) {
        case Opcode::MovReg:
        case Opcode::MovImm:
            executeMov(*destination, source);
            break;
        case Opcode::AddReg:
        case Opcode::AddImm:
            executeAdd(*destination, source);
            break;
        case Opcode::SubReg:
        case Opcode::SubImm:
            executeSub(*destination, source);
            break;
        case Opcode::ImulReg:
        case Opcode::ImulImm:
            executeImul(*destination, source);
            break;
        case Opcode::DivReg:
        case Opcode::DivImm:
            execution = executeDiv(*destination, source);
            break;
        case Opcode::PushReg:
        case Opcode::PushImm:
            execution = executePush(stack, source);
            break;
        case Opcode::PopReg:
            execution = executePop(stack, *destination);
            break;
        default:
            // The first switch rejected every unsupported opcode.
            break;
    }
    if (!execution) {
        // Failing handlers have not changed flags, operands or the vector.
        cpu.writeRegister(Register::RIP, address);
        return fail(execution.error());
    }
#ifdef DEBUG
    // Build a line separately so tracing does not change std::cout formatting.
    std::ostringstream trace;
    const auto sourceName = pop ? "stack[" + std::to_string(stackSizeBefore - 1) + "]"
        : sourceRegister ? std::string(CPU::RegisterToString(*sourceRegister)) : "imm";
    trace << '[' << address << "] " << CPU::OpcodeToString(opcode) << ' ';
    if (destination) {
        trace << CPU::RegisterToString(*destination);
        if (!pop) {
            trace << ", ";
        }
    }
    if (!pop) {
        if (sourceRegister) {
            trace << sourceName;
        } else {
            trace << source;
        }
    }
    trace << " | destination: ";
    if (push) {
        trace << "stack[" << stackSizeBefore << "]=" << source;
    } else {
        trace << CPU::RegisterToString(*destination)
              << '=' << destinationBefore << " -> " << cpu.readRegister(*destination);
    }
    trace << " | source: " << sourceName << '=' << source;
    if (push || pop) {
        trace << " | RSP=" << rspBefore << " -> " << cpu.readRegister(Register::RSP);
    }
    trace << " |";
    for (const auto flag : {CPU::Flag::CF, CPU::Flag::ZF, CPU::Flag::SF, CPU::Flag::OF}) {
        trace << ' ' << CPU::FlagToString(flag) << '=' << cpu.flag(flag);
    }
    std::cout << trace.str() << '\n';
#endif
    return true;
}

std::expected<bool, std::string> Interpreter::executeMemoryMov(CPU::Opcode opcode) {
    using Opcode = CPU::Opcode;
    using Register = CPU::Register;
    using QWord = CPU::QWord;
    const auto instructionAddress = cpu.readRegister(Register::RIP);
    const auto fail = [instructionAddress](const std::string& message) -> std::expected<bool, std::string> {
        return std::unexpected("At address " + std::to_string(instructionAddress) + ": " + message);
    };
    const bool load = opcode == Opcode::MovRegMemReg || opcode == Opcode::MovRegMemImm;
    const bool addressImmediate = opcode == Opcode::MovRegMemImm ||
        opcode == Opcode::MovMemImmReg || opcode == Opcode::MovMemImmImm;
    const bool valueImmediate = opcode == Opcode::MovMemRegImm || opcode == Opcode::MovMemImmImm;
    const std::size_t addressSize = addressImmediate ? sizeof(QWord) : 1;
    const std::size_t valueSize = valueImmediate ? sizeof(QWord) : 1;
    const std::size_t size = 1 + addressSize + valueSize;
    if (size > imageSize - instructionAddress) {
        return fail("Truncated instruction");
    }
    const auto nextAddress = instructionAddress + size;
    const auto readImmediate = [&](std::size_t offset) {
        QWord value = 0;
        for (std::size_t i = 0; i < sizeof(QWord); ++i) {
            value |= static_cast<QWord>(bytes[instructionAddress + offset + i]) << (8 * i);
        }
        return value;
    };
    // RIP operands observe the next instruction, without changing CPU on a failed access.
    const auto readRegister = [&](Register reg) {
        return reg == Register::RIP ? nextAddress : cpu.readRegister(reg);
    };
    const std::size_t addressOffset = load ? 2 : 1;
    const std::size_t valueOffset = load ? 1 : 1 + addressSize;
    std::optional<Register> addressRegister;
    CPU::Address dataAddress = 0;
    if (addressImmediate) {
        dataAddress = readImmediate(addressOffset);
    } else {
        const auto id = bytes[instructionAddress + addressOffset];
        if (id >= static_cast<std::uint8_t>(Register::Count)) {
            return fail("Invalid address register: " + std::to_string(id));
        }
        addressRegister = static_cast<Register>(id);
        dataAddress = readRegister(*addressRegister);
    }
    std::optional<Register> valueRegister;
    if (!valueImmediate) {
        const auto id = bytes[instructionAddress + valueOffset];
        if (id >= static_cast<std::uint8_t>(Register::Count)) {
            return fail("Invalid value register: " + std::to_string(id));
        }
        valueRegister = static_cast<Register>(id);
    }
    if (!addressSpace) {
        return fail("No address space attached");
    }
    QWord source = 0;
    if (load) {
        const auto value = addressSpace->readQWord(dataAddress);
        if (!value) {
            return fail(value.error());
        }
        source = *value;
    } else {
        source = valueImmediate ? readImmediate(valueOffset) : readRegister(*valueRegister);
    }
#ifdef DEBUG
    const auto memoryName = "[" + (addressRegister ? std::string(CPU::RegisterToString(*addressRegister))
                                                   : std::to_string(dataAddress)) + "]";
    const auto destinationName = load ? std::string(CPU::RegisterToString(*valueRegister)) : memoryName;
    const auto sourceName = load ? memoryName
        : valueImmediate ? std::string("imm") : std::string(CPU::RegisterToString(*valueRegister));
    const auto oldMemory = load ? std::expected<QWord, std::string>{QWord{0}}
                                : addressSpace->readQWord(dataAddress);
    const auto destinationBefore = load ? readRegister(*valueRegister) : oldMemory.value_or(0);
#endif
    if (!load) {
        const auto written = addressSpace->writeQWord(dataAddress, source);
        if (!written) {
            return fail(written.error());
        }
    }
    cpu.writeRegister(Register::RIP, nextAddress);
    if (load) {
        executeMov(*valueRegister, source);
    }
#ifdef DEBUG
    std::ostringstream trace;
    trace << '[' << instructionAddress << "] MOV " << destinationName << ", ";
    if (valueImmediate) {
        trace << source;
    } else {
        trace << sourceName;
    }
    trace << " | destination: " << destinationName << '=' << destinationBefore << " -> " << source
          << " | source: " << sourceName << '=' << source << " | address=" << dataAddress << " |";
    for (const auto flag : {CPU::Flag::CF, CPU::Flag::ZF, CPU::Flag::SF, CPU::Flag::OF}) {
        trace << ' ' << CPU::FlagToString(flag) << '=' << cpu.flag(flag);
    }
    std::cout << trace.str() << char{10};
#endif
    return true;
}

std::expected<void, std::string> Interpreter::run(const void* begin, std::size_t byteCount) {
    const auto loaded = loadProgram(begin, byteCount);
    if (!loaded) {
        return loaded;
    }
    return run();
}

std::expected<void, std::string> Interpreter::run(std::span<const std::uint8_t> image) {
    const auto loaded = loadProgram(image);
    if (!loaded) {
        return loaded;
    }
    return run();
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

void Interpreter::executeImul(CPU::Register destination, CPU::QWord source) {
    using QWord = CPU::QWord;
    constexpr QWord signBit = QWord{1} << 63;
    const auto left = cpu.readRegister(destination);
    // Unsigned magnitudes also represent abs(INT64_MIN) without signed overflow.
    const auto leftMagnitude = (left & signBit) ? QWord{0} - left : left;
    const auto sourceMagnitude = (source & signBit) ? QWord{0} - source : source;
    const bool negative = ((left ^ source) & signBit) != 0;
    const auto limit = negative ? signBit : signBit - 1;
    const bool overflow = sourceMagnitude != 0 && leftMagnitude > limit / sourceMagnitude;

    cpu.writeRegister(destination, left * source); // Low 64 bits of the product.
    cpu.setFlag(CPU::Flag::CF, overflow);
    cpu.setFlag(CPU::Flag::OF, overflow);
    // VM4 preserves SF and ZF for IMUL.
}

std::expected<void, std::string> Interpreter::executeDiv(
    CPU::Register destination, CPU::QWord source) {
    if (source == 0) {
        return std::unexpected("Division by zero");
    }
    // DIV is unsigned; this VM stores only the quotient and preserves all flags.
    cpu.writeRegister(destination, cpu.readRegister(destination) / source);
    return {};
}

std::expected<void, std::string> Interpreter::validateStack(const Stack* values) const {
    if (!values) {
        return std::unexpected("Stack is not attached");
    }
    if (values->size() > std::numeric_limits<CPU::QWord>::max() / sizeof(CPU::QWord)) {
        return std::unexpected("Stack size exceeds the address range");
    }
    if (cpu.readRegister(CPU::Register::RSP) != values->size() * sizeof(CPU::QWord)) {
        return std::unexpected("RSP does not match the stack size");
    }
    return {};
}

std::expected<void, std::string> Interpreter::executePush(Stack* values, CPU::QWord source) {
    const auto valid = validateStack(values);
    if (!valid) {
        return valid; // return string error
    }
    if (values->size() == values->max_size() || // max_size for vector
        values->size() == std::numeric_limits<CPU::QWord>::max() / sizeof(CPU::QWord)) {
        return std::unexpected("Stack overflow"); // I think is impossible to reach, but just in case
    }

    // A failed vector allocation leaves the vector and CPU unchanged.
    try {
        values->push_back(source);
    } catch (const std::bad_alloc&) {
        return std::unexpected("Cannot allocate stack memory");
    } catch (const std::length_error&) {
        return std::unexpected("Stack overflow");
    }
    cpu.writeRegister(CPU::Register::RSP, values->size() * sizeof(CPU::QWord));
    return {};
}

std::expected<void, std::string> Interpreter::executePop(Stack* values, CPU::Register destination) {
    const auto valid = validateStack(values);
    if (!valid) {
        return valid;
    }
    if (values->empty()) {
        return std::unexpected("Stack underflow");
    }
    const auto value = values->back();
    values->pop_back();
    cpu.writeRegister(CPU::Register::RSP, values->size() * sizeof(CPU::QWord));
    // POP RSP writes the popped value after the automatic stack-pointer update.
    cpu.writeRegister(destination, value);
    return {};
}
