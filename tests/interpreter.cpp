#include "compiler/Compiler.hpp"
#include "interpreter/Interpreter.hpp"
#include "Loader.hpp"
#include "ProgramImage.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using Register = CPU::Register;
using Flag = CPU::Flag;
using QWord = CPU::QWord;
using Bytes = std::vector<std::uint8_t>;
constexpr std::array flagIds{Flag::CF, Flag::ZF, Flag::SF, Flag::OF};

void check(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string(message));
    }
}

void loadProgram(Memory& memory, std::string_view source) {
    const auto image = Compiler{}.compile(source);
    check(image.has_value(), image ? "" : image.error());
    const auto loaded = Loader::initialize(*image, memory);
    check(loaded.has_value(), loaded ? "" : loaded.error());
}

void checkMoves() {
    for (unsigned mask = 0; mask < 16; ++mask) {
        Memory memory;
        loadProgram(memory, "mov AX, 72623859790382856\nmov RBX, RAX");
        CPU cpu;
        Interpreter interpreter(memory, cpu);
        for (std::size_t i = 0; i < flagIds.size(); ++i) {
            cpu.setFlag(flagIds[i], (mask & (1u << i)) != 0);
        }
        check(interpreter.step() == true, "MOV immediate did not execute");
        check(cpu.readRegister(Register::RAX) == 0x0102030405060708ULL,
              "MOV did not decode a full little-endian QWord");
        check(cpu.readRegister(Register::RIP) == memory.codeOffset + 10, "Incorrect MOV immediate length");
        check(interpreter.step() == true, "MOV register did not execute");
        check(cpu.readRegister(Register::RBX) == cpu.readRegister(Register::RAX), "MOV register failed");
        for (std::size_t i = 0; i < flagIds.size(); ++i) {
            check(cpu.flag(flagIds[i]) == ((mask & (1u << i)) != 0), "MOV changed a flag");
        }
        check(cpu.readRegister(Register::RIP) == memory.imageSize, "Incorrect MOV register length");
        check(interpreter.step() == false && interpreter.run().has_value(), "End of code did not stop execution");
    }
}

void checkArithmetic() {
    constexpr QWord max = std::numeric_limits<QWord>::max();
    constexpr QWord sign = QWord{1} << 63;
    struct Case {
        std::string_view instruction;
        QWord left, right, result;
        std::array<bool, 4> flags; // CF, ZF, SF, OF
    };
    const std::array cases{
        Case{"add", 0, 0, 0, {false, true, false, false}},
        Case{"add", 5, 7, 12, {false, false, false, false}},
        Case{"add", max, 1, 0, {true, true, false, false}},
        Case{"add", max, 0, max, {false, false, true, false}},
        Case{"add", sign - 1, 1, sign, {false, false, true, true}},
        Case{"add", sign, sign, 0, {true, true, false, true}},
        Case{"add", sign, max, sign - 1, {true, false, false, true}},
        Case{"add", sign, 1, sign + 1, {false, false, true, false}},
        Case{"sub", 0, 0, 0, {false, true, false, false}},
        Case{"sub", 7, 5, 2, {false, false, false, false}},
        Case{"sub", 0, 1, max, {true, false, true, false}},
        Case{"sub", max, 0, max, {false, false, true, false}},
        Case{"sub", sign, 1, sign - 1, {false, false, false, true}},
        Case{"sub", sign - 1, max, sign, {true, false, true, true}},
        Case{"sub", sign, max, sign + 1, {true, false, true, false}}
    };
    for (const auto& test : cases) {
        for (const bool immediate : {false, true}) {
            Memory memory;
            const auto source = std::string(test.instruction) + " RAX, " +
                (immediate ? std::to_string(test.right) : "RBX");
            loadProgram(memory, source);
            CPU cpu;
            Interpreter interpreter(memory, cpu);
            cpu.writeRegister(Register::RAX, test.left);
            cpu.writeRegister(Register::RBX, test.right);
            for (std::size_t i = 0; i < flagIds.size(); ++i) {
                cpu.setFlag(flagIds[i], !test.flags[i]);
            }
            const auto result = interpreter.run();
            check(result.has_value(), result ? "" : result.error());
            check(cpu.readRegister(Register::RAX) == test.result, "Incorrect arithmetic result: " + source);
            check(cpu.readRegister(Register::RBX) == test.right, "Arithmetic changed the source register");
            for (std::size_t i = 0; i < flagIds.size(); ++i) {
                check(cpu.flag(flagIds[i]) == test.flags[i], "Incorrect arithmetic flag: " + source);
            }
        }
    }
}

void checkProgram() {
    Memory memory;
    loadProgram(memory,
        "mov RAX, 10\nmov RBX, 7\nadd RAX, RBX\nsub RAX, 2\n"
        "add RAX, RAX\nsub RBX, RBX\nmov RCX, RAX");
    CPU cpu;
    Interpreter interpreter(memory, cpu);
    check(interpreter.run().has_value(), "Mixed instruction program failed");
    check(cpu.readRegister(Register::RAX) == 30 && cpu.readRegister(Register::RBX) == 0 &&
          cpu.readRegister(Register::RCX) == 30 && cpu.flag(Flag::ZF), "Incorrect mixed program state");

    // Code starts after two data bytes, not after the fixed image header.
    Bytes image(ProgramImage::headerSize, 0);
    image[0] = 2;
    image.insert(image.end(), {0xFF, 0xFF, 0x01, 0, 8}); // mov RAX, RIP
    check(Loader::initialize(image, memory).has_value(), "Failed to load data-prefixed program");
    Interpreter next(memory, cpu);
    check(next.run().has_value() && cpu.readRegister(Register::RAX) == memory.imageSize,
          "RIP operand did not read the next instruction address");

    // A write to RIP must not be overwritten by the automatic advance.
    loadProgram(memory, "mov RIP, 19");
    Interpreter jump(memory, cpu);
    check(jump.run().has_value() && cpu.readRegister(Register::RIP) == memory.imageSize,
          "MOV to RIP was overwritten");
    loadProgram(memory, "add RIP, 3\nmov RAX, RAX");
    Interpreter skip(memory, cpu);
    check(skip.run().has_value() && cpu.readRegister(Register::RIP) == memory.imageSize,
          "ADD to RIP did not use the next instruction address");
}

void checkMultiplyAndDivide() {
    constexpr QWord max = std::numeric_limits<QWord>::max();
    constexpr QWord sign = QWord{1} << 63;
    struct Case {
        QWord left, right, result;
        bool overflow;
    };
    const std::array products{
        Case{0, max, 0, false}, Case{sign, 0, 0, false},
        Case{6, 7, 42, false}, Case{max - 5, 7, max - 41, false},
        Case{max - 5, max - 6, 42, false}, Case{max, max, 1, false},
        Case{sign - 1, 1, sign - 1, false}, Case{sign - 1, max, sign + 1, false},
        Case{sign - 1, 2, max - 1, true}, Case{sign, 1, sign, false},
        Case{sign, max, sign, true}, Case{sign, 2, 0, true},
        Case{sign, sign, 0, true}, Case{sign, max - 1, 0, true},
        Case{sign / 2, 2, sign, true}, Case{sign / 2, max - 1, sign, false},
        Case{sign + sign / 2, 2, sign, false},
        Case{3037000499ULL, 3037000499ULL, 9223372030926249001ULL, false},
        Case{3037000500ULL, 3037000500ULL, 9223372037000250000ULL, true}
    };
    const std::array quotients{
        Case{0, 1, 0, false}, Case{17, 5, 3, false}, Case{5, 17, 0, false},
        Case{max, 1, max, false}, Case{max, 2, sign - 1, false},
        Case{sign, max, 0, false}, Case{max, max, 1, false},
        Case{sign, 1, sign, false}, Case{sign, 2, sign / 2, false},
        Case{42, 7, 6, false}
    };
    const auto checkCases = [](std::string_view operation, const auto& cases) {
        for (const auto& test : cases) {
            for (const bool immediate : {false, true}) {
                Memory memory;
                const auto source = std::string(operation) + " RAX, " +
                    (immediate ? std::to_string(test.right) : "RBX");
                loadProgram(memory, source);
                for (unsigned mask = 0; mask < 16; ++mask) {
                    CPU cpu;
                    Interpreter interpreter(memory, cpu);
                    cpu.writeRegister(Register::RAX, test.left);
                    cpu.writeRegister(Register::RBX, test.right);
                    for (std::size_t i = 0; i < flagIds.size(); ++i) {
                        cpu.setFlag(flagIds[i], (mask & (1u << i)) != 0);
                    }
                    check(interpreter.run().has_value(), "IMUL/DIV execution failed");
                    check(cpu.readRegister(Register::RAX) == test.result, "Incorrect result: " + source);
                    check(cpu.readRegister(Register::RBX) == test.right, "IMUL/DIV changed source register");
                    for (std::size_t i = 0; i < flagIds.size(); ++i) {
                        const auto flag = flagIds[i];
                        const bool expected = operation == "imul" && (flag == Flag::CF || flag == Flag::OF)
                            ? test.overflow : (mask & (1u << i)) != 0;
                        check(cpu.flag(flag) == expected, "Incorrect flags: " + source);
                    }
                }
            }
        }
    };
    checkCases("imul", products);
    checkCases("div", quotients);

    Memory memory;
    loadProgram(memory, "mov RAX, -3\nimul RAX, RAX\ndiv RAX, RAX");
    CPU cpu;
    Interpreter interpreter(memory, cpu);
    check(interpreter.step() == true && interpreter.step() == true &&
          cpu.readRegister(Register::RAX) == 9, "IMUL with identical operands failed");
    check(interpreter.run().has_value() && cpu.readRegister(Register::RAX) == 1,
          "DIV with identical operands failed");

    loadProgram(memory, "imul RIP, 1");
    Interpreter multiplyRip(memory, cpu);
    check(multiplyRip.run().has_value() && cpu.readRegister(Register::RIP) == memory.imageSize,
          "IMUL RIP did not use next instruction address");
    loadProgram(memory, "div RIP, 1");
    Interpreter divideRip(memory, cpu);
    check(divideRip.run().has_value() && cpu.readRegister(Register::RIP) == memory.imageSize,
          "DIV RIP did not use next instruction address");
    loadProgram(memory, "imul RAX, RIP\ndiv RAX, RIP");
    Interpreter sourceRip(memory, cpu);
    cpu.writeRegister(Register::RAX, 15);
    check(sourceRip.step() == true && cpu.readRegister(Register::RAX) == 180, "IMUL source RIP failed");
    check(sourceRip.run().has_value() && cpu.readRegister(Register::RAX) == 12, "DIV source RIP failed");
}

void checkStack() {
    for (unsigned mask = 0; mask < 16; ++mask) {
        Memory memory;
        loadProgram(memory, "push RAX\npush -1\npop RBX\npop RCX");
        CPU cpu;
        Interpreter::Stack stack;
        Interpreter interpreter(memory, cpu, &stack);
        cpu.writeRegister(Register::RAX, 0xFEDCBA9876543210ULL);
        for (std::size_t i = 0; i < flagIds.size(); ++i) {
            cpu.setFlag(flagIds[i], (mask & (1u << i)) != 0);
        }
        const auto checkFlags = [&] {
            for (std::size_t i = 0; i < flagIds.size(); ++i) {
                check(cpu.flag(flagIds[i]) == ((mask & (1u << i)) != 0), "PUSH/POP changed a flag");
            }
        };
        check(interpreter.step() == true && stack == Interpreter::Stack{0xFEDCBA9876543210ULL} &&
              cpu.readRegister(Register::RSP) == 8 &&
              cpu.readRegister(Register::RAX) == 0xFEDCBA9876543210ULL, "PUSH register failed");
        checkFlags();
        check(interpreter.step() == true && stack == Interpreter::Stack{0xFEDCBA9876543210ULL, ~QWord{0}} &&
              cpu.readRegister(Register::RSP) == 16, "PUSH immediate or stack growth failed");
        checkFlags();
        check(interpreter.step() == true && cpu.readRegister(Register::RBX) == ~QWord{0} &&
              stack.size() == 1 && cpu.readRegister(Register::RSP) == 8, "First POP failed");
        checkFlags();
        check(interpreter.run().has_value() && stack.empty() && cpu.readRegister(Register::RSP) == 0 &&
              cpu.readRegister(Register::RCX) == 0xFEDCBA9876543210ULL, "Stack LIFO order failed");
        checkFlags();
        check(cpu.readRegister(Register::RIP) == memory.imageSize, "Incorrect stack instruction lengths");
    }
    Memory memory;
    CPU cpu;
    Interpreter::Stack stack{11, 22};
    loadProgram(memory, "push RSP\npop RAX\npop RBX\npop RCX");
    Interpreter existing(memory, cpu, &stack);
    check(cpu.readRegister(Register::RSP) == 16, "Existing stack did not initialize RSP");
    check(existing.step() == true && stack.back() == 16 && cpu.readRegister(Register::RSP) == 24,
          "PUSH RSP did not save the old pointer");
    check(existing.run().has_value() && cpu.readRegister(Register::RAX) == 16 &&
          cpu.readRegister(Register::RBX) == 22 && cpu.readRegister(Register::RCX) == 11 && stack.empty(),
          "Existing stack or PUSH RSP corrupted values");

    loadProgram(memory, "push RIP\npop RAX");
    Interpreter pushRip(memory, cpu, &stack);
    check(pushRip.run().has_value() && cpu.readRegister(Register::RAX) == memory.codeOffset + 2,
          "PUSH RIP did not save the next instruction address");
    stack = {memory.codeOffset + 2};
    loadProgram(memory, "pop RIP");
    Interpreter popRip(memory, cpu, &stack);
    check(popRip.run().has_value() && stack.empty() && cpu.readRegister(Register::RSP) == 0,
          "POP RIP did not replace the instruction pointer");

    stack = {0};
    loadProgram(memory, "pop RSP\npush 42");
    Interpreter popRsp(memory, cpu, &stack);
    check(popRsp.run().has_value() && stack == Interpreter::Stack{42} &&
          cpu.readRegister(Register::RSP) == 8, "POP RSP value was overwritten");

    loadProgram(memory, "mov RAX, -6\nimul RAX, 7\npush RAX\npush 2\npop RBX\n"
                        "div RBX, 2\npop RCX\nadd RCX, 42\nsub RAX, RAX");
    stack.clear();
    Interpreter mixed(memory, cpu, &stack);
    check(mixed.run().has_value() && stack.empty() && cpu.readRegister(Register::RSP) == 0 &&
          cpu.readRegister(Register::RAX) == 0 && cpu.readRegister(Register::RBX) == 1 &&
          cpu.readRegister(Register::RCX) == 0 && cpu.flag(Flag::ZF) &&
          !cpu.flag(Flag::CF) && !cpu.flag(Flag::SF) && !cpu.flag(Flag::OF),
          "Mixed arithmetic and stack program failed");
}

void checkExecutionErrors() {
    const auto unchangedOnError = [](Interpreter& interpreter, CPU& cpu, Interpreter::Stack* stack,
                                     std::string_view error) {
        const CPU before = cpu;
        const auto beforeStack = stack ? *stack : Interpreter::Stack{};
        const auto result = interpreter.step();
        check(!result && result.error().find(error) != std::string::npos &&
              result.error().find("At address ") == 0, "Missing execution error or address");
        for (unsigned i = 0; i < static_cast<unsigned>(Register::Count); ++i) {
            const auto reg = static_cast<Register>(i);
            check(cpu.readRegister(reg) == before.readRegister(reg), "Execution error changed register");
        }
        for (const auto flag : flagIds) {
            check(cpu.flag(flag) == before.flag(flag), "Execution error changed flag");
        }
        check(!stack || *stack == beforeStack, "Execution error changed stack");
    };
    for (const auto source : {"div RAX, 0", "div RAX, RBX", "div RIP, 0", "div RBX, RBX"}) {
        Memory memory;
        loadProgram(memory, source);
        CPU cpu;
        Interpreter::Stack stack{9};
        Interpreter interpreter(memory, cpu, &stack);
        cpu.writeRegister(Register::RAX, 42);
        for (const auto flag : flagIds) { cpu.setFlag(flag, true); }
        unchangedOnError(interpreter, cpu, &stack, "Division by zero");
    }
    for (const auto source : {"push 1", "push RAX", "pop RAX"}) {
        Memory memory;
        loadProgram(memory, source);
        CPU cpu;
        Interpreter missing(memory, cpu);
        unchangedOnError(missing, cpu, nullptr, "Stack is not attached");
        Interpreter::Stack stack;
        Interpreter mismatched(memory, cpu, &stack);
        cpu.writeRegister(Register::RSP, 1);
        unchangedOnError(mismatched, cpu, &stack, "RSP does not match");
    }
    Memory memory;
    loadProgram(memory, "pop RSP");
    CPU cpu;
    Interpreter::Stack stack;
    Interpreter underflow(memory, cpu, &stack);
    unchangedOnError(underflow, cpu, &stack, "Stack underflow");
    stack = {123};
    loadProgram(memory, "pop RSP\npush 1");
    Interpreter popRsp(memory, cpu, &stack);
    check(popRsp.step() == true && cpu.readRegister(Register::RSP) == 123 && stack.empty(),
          "POP RSP must write the popped value after decreasing RSP");
    unchangedOnError(popRsp, cpu, &stack, "RSP does not match");

    loadProgram(memory, "push 7\ndiv RAX, 0");
    Interpreter partial(memory, cpu, &stack);
    const auto result = partial.run();
    check(!result && stack == Interpreter::Stack{7} && cpu.readRegister(Register::RSP) == 8 &&
          cpu.readRegister(Register::RIP) == memory.codeOffset + 9, "RUN did not stop at failing instruction");
}

void checkFailure(Memory& memory, CPU::Address address) {
    CPU cpu;
    Interpreter interpreter(memory, cpu);
    for (unsigned i = 0; i < static_cast<unsigned>(Register::Count); ++i) {
        cpu.writeRegister(static_cast<Register>(i), 100 + i);
    }
    cpu.writeRegister(Register::RIP, address);
    cpu.setFlag(Flag::CF, true);
    cpu.setFlag(Flag::OF, true);
    const CPU before = cpu;
    const auto result = interpreter.step();
    check(!result && !result.error().empty(), "Malformed instruction or bounds were accepted");
    for (unsigned i = 0; i < static_cast<unsigned>(Register::Count); ++i) {
        const auto reg = static_cast<Register>(i);
        check(cpu.readRegister(reg) == before.readRegister(reg), "Decode error changed a register");
    }
    for (const auto flag : flagIds) {
        check(cpu.flag(flag) == before.flag(flag), "Decode error changed a flag");
    }
}

void checkErrors() {
    for (unsigned opcode = 0x01; opcode <= 0x0D; ++opcode) {
        const unsigned size = opcode == 0x0D ? 2
            : (opcode % 2 == 0 ? 10 : 3) - (opcode >= 0x0B ? 1 : 0);
        for (unsigned length = 1; length < size; ++length) {
            Bytes image(ProgramImage::headerSize + length, 0);
            image[ProgramImage::headerSize] = static_cast<std::uint8_t>(opcode);
            Memory memory;
            check(Loader::initialize(image, memory).has_value(), "Failed to load truncated code");
            memory.bytes.resize(128); // Extra capacity must not hide truncation in the image.
            checkFailure(memory, memory.codeOffset);
        }
    }
    for (unsigned opcode = 0x01; opcode <= 0x0D; ++opcode) {
        if (opcode == 0x0C) { continue; } // PUSH immediate has no register field.
        const unsigned size = opcode == 0x0D ? 2
            : (opcode % 2 == 0 ? 10 : 3) - (opcode >= 0x0B ? 1 : 0);
        for (const unsigned operand : {1u, 2u}) {
            // Byte 2 is a register only in binary register-source forms.
            if (operand == 2 && (opcode % 2 == 0 || opcode >= 0x0B)) { continue; }
            Bytes image(ProgramImage::headerSize + size, 0);
            image[ProgramImage::headerSize] = static_cast<std::uint8_t>(opcode);
            image[ProgramImage::headerSize + operand] = 255;
            Memory memory;
            check(Loader::initialize(image, memory).has_value(), "Failed to load invalid operand");
            checkFailure(memory, memory.codeOffset);
        }
    }
    for (const auto& code : {Bytes{0xFF}, Bytes{0x0B, 0}, Bytes{0x01, 9, 0}, Bytes{0x03, 0, 9},
                             Bytes{0x05, 0, 255}, Bytes{0x02, 255, 0, 0, 0, 0, 0, 0, 0, 0}}) {
        Bytes image(ProgramImage::headerSize, 0);
        image.insert(image.end(), code.begin(), code.end());
        Memory memory;
        check(Loader::initialize(image, memory).has_value(), "Failed to load malformed code");
        checkFailure(memory, memory.codeOffset);
    }
    Memory memory;
    loadProgram(memory, "mov RAX, 0");
    checkFailure(memory, memory.codeOffset - 1);
    checkFailure(memory, memory.imageSize + 1);
    checkFailure(memory, std::numeric_limits<QWord>::max());
    memory.imageSize = memory.bytes.size() + 1;
    checkFailure(memory, memory.codeOffset);
    memory.codeOffset = memory.imageSize + 1;
    checkFailure(memory, memory.codeOffset);

    Memory empty;
    loadProgram(empty, "");
    CPU cpu;
    Interpreter interpreter(empty, cpu);
    check(interpreter.run().has_value(), "Empty program did not stop");
}
}

int main() {
    try {
        checkMoves();
        checkArithmetic();
        checkProgram();
        checkMultiplyAndDivide();
        checkStack();
        checkExecutionErrors();
        checkErrors();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
