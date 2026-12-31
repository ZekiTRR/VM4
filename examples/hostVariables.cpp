#include "AddressSpace.hpp"
#include "compiler/Compiler.hpp"
#include "interpreter/Interpreter.hpp"
#include <bit>
#include <iostream>

int main() {
    // VM4 QWords are little-endian, like native integers on the Windows target.
    static_assert(std::endian::native == std::endian::little);
    CPU::QWord applicationValue = 16;
    AddressSpace variables;
    constexpr CPU::Address valueAddress = 4096;
    const auto mapped = variables.map(valueAddress, &applicationValue, sizeof(applicationValue));
    if (!mapped) {
        std::cerr << mapped.error() << std::endl;
        return 1;
    }
    const auto image = Compiler{}.compile(
        "mov RAX, [RBX]\n"
        "add RAX, 8\n"
        "mov [RBX], RAX\n");
    if (!image) {
        std::cerr << image.error() << std::endl;
        return 1;
    }
    CPU cpu;
    Interpreter::Stack stack;
    Interpreter vm(cpu, &stack, &variables);
    cpu.writeRegister(CPU::Register::RBX, valueAddress);
    std::cout << "Before VM: " << applicationValue << std::endl;
    const auto executed = vm.run(image->data(), image->size());
    if (!executed) {
        std::cerr << executed.error() << std::endl;
        return 1;
    }
    // This is the original application variable, changed directly by the VM.
    std::cout << "After VM: " << applicationValue << std::endl;
    std::cout << "RAX result: " << cpu.readRegister(CPU::Register::RAX) << std::endl;
    return applicationValue == 24 ? 0 : 1;
}
