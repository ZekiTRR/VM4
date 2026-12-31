#pragma once

#include "CPU.hpp"
#include "AddressSpace.hpp"
#include "Memory.hpp"
#include <expected>
#include <span>
#include <string>
#include <vector>

class Interpreter {
public:
    using Stack = std::vector<CPU::QWord>;

private:
    // Non-owning view: the caller keeps the underlying byte buffer alive.
    std::span<const std::uint8_t> bytes;
    CPU::Address codeOffset{};
    CPU::Address imageSize{};
    bool programLoaded{};
    CPU& cpu;
    Stack* stack;
    AddressSpace* addressSpace;

    std::expected<bool, std::string> executeMemoryMov(CPU::Opcode opcode);

    void executeMov(CPU::Register destination, CPU::QWord source);
    void executeAdd(CPU::Register destination, CPU::QWord source);
    void executeSub(CPU::Register destination, CPU::QWord source);
    void executeImul(CPU::Register destination, CPU::QWord source);
    std::expected<void, std::string> executeDiv(CPU::Register destination, CPU::QWord source);
    std::expected<void, std::string> validateStack(const Stack* values) const;
    std::expected<void, std::string> executePush(Stack* values, CPU::QWord source);
    std::expected<void, std::string> executePop(Stack* values, CPU::Register destination);

public:
    // The caller owns the stack and must keep it alive while the interpreter uses it.
    // A null pointer permits arithmetic but makes PUSH/POP return an error.
    explicit Interpreter(CPU& cpu, Stack* stack = nullptr, AddressSpace* addressSpace = nullptr)
        : cpu(cpu), stack(stack), addressSpace(addressSpace) {
        if (stack) {
            cpu.writeRegister(CPU::Register::RSP, stack->size() * sizeof(CPU::QWord));
        }
    }

    // Compatibility with images already placed in Memory by Loader::initialize().
    explicit Interpreter(Memory& memory, CPU& cpu, Stack* stack = nullptr, AddressSpace* addressSpace = nullptr)
        : Interpreter(cpu, stack, addressSpace) {
        bytes = memory.bytes;
        codeOffset = memory.codeOffset;
        imageSize = memory.imageSize;
        programLoaded = true;
        cpu.writeRegister(CPU::Register::RIP, codeOffset);
    }

    /// Returns a reference to the CPU.
    const CPU& get_CPU() const { return cpu; }

    // Read a complete VM4 image (header + data + code) directly from caller memory.
    // byteCount is in bytes; begin must point to that many readable bytes.
    // Keep the buffer alive and at a stable address until execution finishes.
    // Success resets only RIP; a failed load preserves the previous program and CPU.
    std::expected<void, std::string> loadProgram(const void* begin, std::size_t byteCount);
    std::expected<void, std::string> loadProgram(std::span<const std::uint8_t> image);

    // true: executed one instruction; false: RIP reached the end of code.
    // Decode and execution errors leave registers, flags, RIP and stack unchanged.
    std::expected<bool, std::string> step();
    std::expected<void, std::string> run();
    std::expected<void, std::string> run(const void* begin, std::size_t byteCount);
    std::expected<void, std::string> run(std::span<const std::uint8_t> image);

#ifdef DEBUG
    void PrintCountOfInstructions(const Memory& memory);
#endif
};
