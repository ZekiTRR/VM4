#include "AddressSpace.hpp"
#include "compiler/Compiler.hpp"
#include "interpreter/Interpreter.hpp"
#include "ProgramImage.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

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

Bytes compile(std::string_view source) {
    const auto image = Compiler{}.compile(source);
    check(image.has_value(), image ? "" : image.error());
    return *image;
}

void checkSameCPU(const CPU& actual, const CPU& expected) {
    for (unsigned i = 0; i < static_cast<unsigned>(Register::Count); ++i) {
        const auto reg = static_cast<Register>(i);
        check(actual.readRegister(reg) == expected.readRegister(reg), "Failed memory access changed a register");
    }
    for (const auto flag : flagIds) {
        check(actual.flag(flag) == expected.flag(flag), "Failed memory access changed a flag");
    }
}

void expectAtomicError(Interpreter& vm, CPU& cpu, Interpreter::Stack& stack, QWord& variable) {
    const CPU before = cpu;
    const auto oldStack = stack;
    const auto oldVariable = variable;
    const auto result = vm.step();
    check(!result && result.error().find("At address ") == 0, "Expected instruction-addressed memory error");
    checkSameCPU(cpu, before);
    check(stack == oldStack && variable == oldVariable, "Failed memory access changed stack or host data");
}

void checkAllFormsAndFlags() {
    struct Case {
        std::string_view source;
        QWord registerResult;
        QWord memoryResult;
    };
    const std::array cases{
        Case{"mov RAX, [RBX]", 9, 9},
        Case{"mov RAX, [4096]", 9, 9},
        Case{"mov [RBX], RAX", 66, 66},
        Case{"mov [RBX], 42", 66, 42},
        Case{"mov [4096], RAX", 66, 66},
        Case{"mov [4096], 42", 66, 42}
    };
    for (const auto& test : cases) {
        const auto image = compile(test.source);
        const auto beforeImage = image;
        for (unsigned mask = 0; mask < 16; ++mask) {
            QWord variable = 9;
            AddressSpace memory;
            check(memory.map(4096, &variable, sizeof(variable)).has_value(), "Failed to map host variable");
            CPU cpu;
            Interpreter::Stack stack{11, 22};
            Interpreter vm(cpu, &stack, &memory);
            cpu.writeRegister(Register::RAX, 66);
            cpu.writeRegister(Register::RBX, 4096);
            for (std::size_t i = 0; i < flagIds.size(); ++i) {
                cpu.setFlag(flagIds[i], (mask & (1u << i)) != 0);
            }
            const auto result = vm.run(image);
            check(result.has_value(), result ? "" : result.error());
            check(variable == test.memoryResult && cpu.readRegister(Register::RAX) == test.registerResult,
                  "Incorrect memory MOV result: " + std::string(test.source));
            check(cpu.readRegister(Register::RBX) == 4096, "Memory MOV changed address register");
            check(cpu.readRegister(Register::RSP) == 16 && stack == Interpreter::Stack{11, 22},
                  "Memory MOV changed stack state");
            check(cpu.readRegister(Register::RIP) == image.size(), "Incorrect memory MOV instruction length");
            for (std::size_t i = 0; i < flagIds.size(); ++i) {
                check(cpu.flag(flagIds[i]) == ((mask & (1u << i)) != 0), "Memory MOV changed a flag");
            }
        }
        check(image == beforeImage, "Execution modified the bytecode image");
    }
}

void checkHostInteraction() {
    QWord variable = 16;
    AddressSpace memory;
    check(memory.map(4096, &variable, sizeof(variable)).has_value(), "Variable map failed");
    CPU cpu;
    Interpreter::Stack stack;
    Interpreter vm(cpu, &stack, &memory);
    cpu.writeRegister(Register::RBX, 4096);
    const auto image = compile("mov RAX, [RBX]\nadd RAX, 8\nmov [RBX], RAX");
    check(vm.run(image).has_value() && variable == 24 && cpu.readRegister(Register::RAX) == 24,
          "VM did not update the original host variable");
    variable = 100;
    check(vm.run(image).has_value() && variable == 108, "VM used stale host data");

    // Address registers hold byte addresses; adding eight selects the next QWord.
    std::vector<QWord> values{3, 5, 7};
    check(memory.map(8192, values.data(), values.size() * sizeof(QWord)).has_value(), "Heap buffer map failed");
    cpu.writeRegister(Register::RBX, 8192);
    const auto bufferImage = compile(
        "mov RAX, [RBX]\nadd RBX, 8\nmov RCX, [RBX]\nadd RAX, RCX\n"
        "add RBX, 8\nmov [RBX], RAX\npush RAX\npop RDX");
    check(vm.run(bufferImage).has_value() && values == std::vector<QWord>{3, 5, 8} &&
          cpu.readRegister(Register::RDX) == 8 && stack.empty(), "VM did not update mapped heap buffer");

    std::int64_t signedVariable = -1;
    check(memory.map(12288, &signedVariable, sizeof(signedVariable)).has_value(), "Signed variable map failed");
    const auto signedImage = compile("mov RAX, [12288]\nadd RAX, 2\nmov [12288], RAX");
    check(vm.run(signedImage).has_value() && signedVariable == 1, "Signed host variable bits were mishandled");

    const QWord input = 37;
    check(memory.mapReadOnly(16384, &input, sizeof(input)).has_value(), "Read-only map failed");
    const auto readOnlyImage = compile("mov RAX, [16384]\nmov [4096], RAX");
    check(vm.run(readOnlyImage).has_value() && variable == input, "Reading a read-only variable failed");

    cpu.writeRegister(Register::RAX, 4096);
    const auto aliased = compile("mov RAX, [RAX]");
    check(vm.run(aliased).has_value() && cpu.readRegister(Register::RAX) == variable,
          "Register destination clobbered its memory address before reading");

    QWord upperVariable = 0;
    constexpr auto upperAddress = std::numeric_limits<QWord>::max() - 7;
    check(memory.map(upperAddress, &upperVariable, sizeof(upperVariable)).has_value(),
          "Failed to map the final QWord in the VM address range");
    const auto upperImage = compile(
        "mov [18446744073709551608], -1\nmov RAX, [18446744073709551608]");
    check(vm.run(upperImage).has_value() && upperVariable == std::numeric_limits<QWord>::max() &&
          cpu.readRegister(Register::RAX) == upperVariable, "High address or negative stored immediate was truncated");
}

void checkRipOperands() {
    // RIP is the next instruction's image-relative offset, even when used as an address.
    {
        QWord variable = 123;
        AddressSpace memory;
        const auto image = compile("mov RAX, [RIP]");
        check(memory.map(image.size(), &variable, sizeof(variable)).has_value(), "RIP load map failed");
        CPU cpu;
        Interpreter vm(cpu, nullptr, &memory);
        check(vm.run(image).has_value() && cpu.readRegister(Register::RAX) == 123,
              "Memory load used the wrong RIP address");
    }
    {
        QWord variable = 0;
        AddressSpace memory;
        const auto image = compile("mov [RIP], RAX");
        check(memory.map(image.size(), &variable, sizeof(variable)).has_value(), "RIP store map failed");
        CPU cpu;
        cpu.writeRegister(Register::RAX, 456);
        Interpreter vm(cpu, nullptr, &memory);
        check(vm.run(image).has_value() && variable == 456, "Memory store used the wrong RIP address");
    }
    {
        const auto image = compile("mov RIP, [RBX]");
        QWord target = image.size();
        AddressSpace memory;
        check(memory.map(4096, &target, sizeof(target)).has_value(), "RIP target map failed");
        CPU cpu;
        cpu.writeRegister(Register::RBX, 4096);
        Interpreter vm(cpu, nullptr, &memory);
        check(vm.run(image).has_value() && cpu.readRegister(Register::RIP) == image.size(),
              "Memory load into RIP was overwritten");
    }
    {
        const auto image = compile("mov [RBX], RIP");
        QWord saved = 0;
        AddressSpace memory;
        check(memory.map(4096, &saved, sizeof(saved)).has_value(), "RIP source map failed");
        CPU cpu;
        cpu.writeRegister(Register::RBX, 4096);
        Interpreter vm(cpu, nullptr, &memory);
        check(vm.run(image).has_value() && saved == image.size(), "Memory store saved the old RIP");
    }
}

void checkAccessErrors() {
    for (const auto source : {"mov RAX, [RBX]", "mov [RBX], RAX", "mov [RBX], 42"}) {
        const auto image = compile(source);
        for (const auto address : {QWord{0}, QWord{4095}, QWord{4097}, QWord{4104},
                                   std::numeric_limits<QWord>::max()}) {
            QWord variable = 55;
            AddressSpace memory;
            check(memory.map(4096, &variable, sizeof(variable)).has_value(), "Error-test map failed");
            CPU cpu;
            Interpreter::Stack stack{7};
            Interpreter vm(cpu, &stack, &memory);
            check(vm.loadProgram(image).has_value(), "Failed to load invalid-access program");
            cpu.writeRegister(Register::RAX, 789);
            cpu.writeRegister(Register::RBX, address);
            for (const auto flag : flagIds) { cpu.setFlag(flag, true); }
            expectAtomicError(vm, cpu, stack, variable);
        }
    }
    for (const auto source : {"mov [4096], RAX", "mov [4096], 42"}) {
        QWord variable = 55;
        AddressSpace memory;
        check(memory.mapReadOnly(4096, &variable, sizeof(variable)).has_value(), "Read-only error map failed");
        CPU cpu;
        Interpreter::Stack stack{7};
        Interpreter vm(cpu, &stack, &memory);
        const auto image = compile(source);
        check(vm.loadProgram(image).has_value(), "Failed to load read-only store program");
        expectAtomicError(vm, cpu, stack, variable);
    }
    for (const auto source : {"mov RAX, [4096]", "mov [4096], 42"}) {
        QWord variable = 55;
        CPU cpu;
        Interpreter::Stack stack{7};
        Interpreter vm(cpu, &stack);
        const auto image = compile(source);
        check(vm.loadProgram(image).has_value(), "Failed to load unattached memory program");
        expectAtomicError(vm, cpu, stack, variable);
    }
}

void checkMalformedMemoryInstructions() {
    // Opcode, encoded instruction size, offsets containing register IDs.
    struct Format {
        std::uint8_t opcode;
        std::size_t size;
        std::vector<std::size_t> registerOffsets;
    };
    const std::array formats{
        Format{0x0E, 3, {1, 2}}, Format{0x0F, 10, {1}},
        Format{0x10, 3, {1, 2}}, Format{0x11, 10, {1}},
        Format{0x12, 10, {9}}, Format{0x13, 17, {}}
    };
    QWord variable = 55;
    AddressSpace memory;
    check(memory.map(4096, &variable, sizeof(variable)).has_value(), "Malformed test map failed");
    for (const auto& format : formats) {
        for (std::size_t length = 1; length < format.size; ++length) {
            Bytes image(ProgramImage::headerSize + length, 0);
            image[ProgramImage::headerSize] = format.opcode;
            CPU cpu;
            Interpreter::Stack stack{7};
            Interpreter vm(cpu, &stack, &memory);
            check(vm.loadProgram(image).has_value(), "Truncated code header should remain valid");
            expectAtomicError(vm, cpu, stack, variable);
        }
        for (const auto offset : format.registerOffsets) {
            Bytes image(ProgramImage::headerSize + format.size, 0);
            image[ProgramImage::headerSize] = format.opcode;
            image[ProgramImage::headerSize + offset] = 255;
            CPU cpu;
            Interpreter::Stack stack{7};
            Interpreter vm(cpu, &stack, &memory);
            check(vm.loadProgram(image).has_value(), "Bad-register code header should remain valid");
            expectAtomicError(vm, cpu, stack, variable);
        }
    }
}
}

int main() {
    try {
        checkAllFormsAndFlags();
        checkHostInteraction();
        checkRipOperands();
        checkAccessErrors();
        checkMalformedMemoryInstructions();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
