#pragma once

#include "CPU.hpp"
#include "Memory.hpp"
#include <expected>
#include <string>

class Interpreter {
private:
    Memory& memory;
    CPU& cpu;

    void executeMov(CPU::Register destination, CPU::QWord source);
    void executeAdd(CPU::Register destination, CPU::QWord source);
    void executeSub(CPU::Register destination, CPU::QWord source);

public:
    // Memory and CPU are passed by reference and can be created in main().
    explicit Interpreter(Memory& memory, CPU& cpu) : memory(memory), cpu(cpu) {
        cpu.writeRegister(CPU::Register::RIP, memory.codeOffset); // Set RIP on `Entry Point` code offset is Entry Point by default
    }

    /// Returns a reference to the CPU.
    const CPU& get_CPU() const { return cpu; }

    // true: executed one instruction; false: RIP reached the end of code.
    // Decode errors leave registers, flags and RIP unchanged.
    std::expected<bool, std::string> step();
    std::expected<void, std::string> run();

#ifdef DEBUG
    void PrintCountOfInstructions(const Memory& memory);
#endif
};
