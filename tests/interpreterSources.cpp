#include "compiler/Compiler.hpp"
#include "interpreter/Interpreter.hpp"
#include "Loader.hpp"
#include "ProgramImage.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>

namespace {
using Register = CPU::Register;
using Flag = CPU::Flag;
using Bytes = std::vector<std::uint8_t>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string(message));
    }
}

void checkSameCPU(const CPU& actual, const CPU& expected) {
    for (unsigned i = 0; i < static_cast<unsigned>(Register::Count); ++i) {
        const auto reg = static_cast<Register>(i);
        check(actual.readRegister(reg) == expected.readRegister(reg), "Unexpected CPU register change");
    }
    for (const auto flag : {Flag::CF, Flag::ZF, Flag::SF, Flag::OF}) {
        check(actual.flag(flag) == expected.flag(flag), "Unexpected CPU flag change");
    }
}

Bytes compile(std::string_view source) {
    const auto image = Compiler{}.compile(source);
    check(image.has_value(), image ? "" : image.error());
    return *image;
}

void checkSources() {
    const auto image = compile(
        "mov RAX, 16\nadd RAX, 8\nimul RAX, 3\nsub RAX, 2\ndiv RAX, 7\npush RAX\npop RBX");
    Memory memory;
    check(Loader::initialize(image, memory).has_value(), "Failed to load reference image");
    CPU reference;
    Interpreter::Stack referenceStack;
    Interpreter baseline(memory, reference, &referenceStack);
    check(baseline.run().has_value(), "Reference execution failed");
    check(reference.readRegister(Register::RAX) == 10 && reference.readRegister(Register::RBX) == 10,
          "Unexpected reference result");

    CPU vectorCPU;
    Interpreter::Stack vectorStack;
    Interpreter vectorVM(vectorCPU, &vectorStack);
    check(vectorVM.run(image).has_value(), "Vector image execution failed");
    checkSameCPU(vectorCPU, reference);
    check(vectorStack == referenceStack, "Vector image changed stack behavior");

    // The image is an unaligned subrange of a heap allocation, with unrelated bytes on both sides.
    constexpr std::size_t prefix = 3;
    const auto poolSize = image.size() + prefix + 11;
    const auto pool = std::make_unique<std::byte[]>(poolSize);
    std::fill_n(pool.get(), poolSize, std::byte{0xFF});
    std::memcpy(pool.get() + prefix, image.data(), image.size());
    const std::vector<std::byte> before(pool.get(), pool.get() + poolSize);
    CPU heapCPU;
    Interpreter::Stack heapStack;
    Interpreter heapVM(heapCPU, &heapStack);
    check(heapVM.run(pool.get() + prefix, image.size()).has_value(), "Heap subrange execution failed");
    checkSameCPU(heapCPU, reference);
    check(heapStack == referenceStack, "Heap image changed stack behavior");
    check(std::equal(before.begin(), before.end(), pool.get()), "Execution modified the source pool");

    // Read-only bytes embedded in the host program, including the normal VM4 header.
    static constexpr std::uint8_t embedded[]{
        0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x02, 0, 16, 0, 0, 0, 0, 0, 0, 0,
        0x04, 0, 8, 0, 0, 0, 0, 0, 0, 0
    };
    CPU embeddedCPU;
    Interpreter embeddedVM(embeddedCPU);
    check(embeddedVM.run(embedded, sizeof(embedded)).has_value() &&
          embeddedCPU.readRegister(Register::RAX) == 24 &&
          embeddedCPU.readRegister(Register::RIP) == sizeof(embedded), "Embedded array execution failed");

    // Multiple images may live in one larger vector. Only the selected range is interpreted.
    Bytes container(5, 0xFF);
    container.insert(container.end(), std::begin(embedded), std::end(embedded));
    container.insert(container.end(), 5, 0xFF);
    CPU subrangeCPU;
    Interpreter subrangeVM(subrangeCPU);
    check(subrangeVM.run(std::span{container}.subspan(5, sizeof(embedded))).has_value() &&
          subrangeCPU.readRegister(Register::RAX) == 24 &&
          subrangeCPU.readRegister(Register::RIP) == sizeof(embedded), "Span subrange execution failed");
}

void checkSteppingAndRelocation() {
    auto image = compile("mov RAX, 16\nadd RAX, 8");
    CPU cpu;
    Interpreter vm(cpu);
    check(vm.loadProgram(image.data(), image.size()).has_value() &&
          cpu.readRegister(Register::RIP) == ProgramImage::headerSize, "Failed to attach image");
    // Changing an operand between steps demonstrates that the image was not copied.
    image[ProgramImage::headerSize + 2] = 32;
    check(vm.step() == true && cpu.readRegister(Register::RAX) == 32, "Interpreter copied the image");
    check(vm.run().has_value() && cpu.readRegister(Register::RAX) == 40, "Stepping and RUN disagree");

    // RIP values are offsets from the supplied image start, independent of its host address.
    auto ripImage = compile("mov RAX, RIP");
    for (const auto prefix : {1u, 7u, 129u}) {
        Bytes container(prefix, 0xFF);
        container.insert(container.end(), ripImage.begin(), ripImage.end());
        check(vm.run(container.data() + prefix, ripImage.size()).has_value() &&
              cpu.readRegister(Register::RAX) == ripImage.size(), "RIP depends on the host address");
    }

    // Non-empty data is skipped even if the data bytes look like invalid opcodes.
    auto codeImage = compile("mov RAX, 42");
    Bytes withData(ProgramImage::headerSize, 0);
    withData[0] = 2;
    withData.insert(withData.end(), {0xFF, 0xFE});
    withData.insert(withData.end(), codeImage.begin() + ProgramImage::headerSize, codeImage.end());
    check(vm.run(withData).has_value() && cpu.readRegister(Register::RAX) == 42 &&
          cpu.readRegister(Register::RIP) == withData.size(), "Data section was decoded as instructions");
    Bytes empty(ProgramImage::headerSize, 0);
    check(vm.run(empty).has_value() && cpu.readRegister(Register::RAX) == 42 &&
          cpu.readRegister(Register::RIP) == empty.size(), "Valid image with no code was rejected");
}

void checkBoundsAndErrors() {
    CPU cpu;
    Interpreter::Stack stack{77};
    Interpreter vm(cpu, &stack);
    const CPU initial = cpu;
    const auto noProgram = vm.step();
    check(!noProgram && noProgram.error().find("No program loaded") != std::string::npos,
          "STEP without an image was accepted");
    check(!vm.run(), "RUN without an image was accepted");
    checkSameCPU(cpu, initial);

    const auto valid = compile("mov RAX, 16\nadd RAX, 8");
    check(vm.loadProgram(valid).has_value(), "Valid image was rejected");
    cpu.setFlag(Flag::OF, true);
    const CPU before = cpu;
    for (std::size_t length = 0; length < ProgramImage::headerSize; ++length) {
        check(!vm.loadProgram(valid.data(), length), "Truncated image header was accepted");
        checkSameCPU(cpu, before);
    }
    check(!vm.loadProgram(nullptr, valid.size()) && !vm.loadProgram(nullptr, 0), "Null image was accepted");
    checkSameCPU(cpu, before);
    auto badSeparator = valid;
    badSeparator[8] = 1;
    auto missingData = valid;
    missingData[0] = 255;
    Bytes overflow(ProgramImage::headerSize, 255);
    overflow[8] = 0;
    for (const auto* bad : {&badSeparator, &missingData, &overflow}) {
        check(!vm.run(*bad), "Invalid image was accepted");
        checkSameCPU(cpu, before);
        check(stack == Interpreter::Stack{77}, "Failed load changed the stack");
    }
    // Failed loads preserve the previous view as well as its instruction pointer.
    check(vm.run().has_value() && cpu.readRegister(Register::RAX) == 24, "Failed load replaced old program");

    // The source allocation contains the missing byte, but it lies beyond byteCount.
    const auto truncated = vm.run(valid.data(), valid.size() - 1);
    check(!truncated && truncated.error().find("At address 19: Truncated instruction") == 0 &&
          cpu.readRegister(Register::RIP) == 19 && cpu.readRegister(Register::RAX) == 16,
          "Interpreter read past byteCount");
    check(stack == Interpreter::Stack{77}, "Truncated code changed stack");

    for (const auto address : {CPU::Address{0}, CPU::Address{valid.size() + 1},
                               std::numeric_limits<CPU::Address>::max()}) {
        check(vm.loadProgram(valid).has_value(), "Failed to reload image");
        cpu.writeRegister(Register::RIP, address);
        const CPU snapshot = cpu;
        check(!vm.step(), "Out-of-range RIP was accepted");
        checkSameCPU(cpu, snapshot);
    }

    const auto badRegister = compile("mov RAX, 1");
    auto malformed = badRegister;
    malformed[10] = 255;
    const auto result = vm.run(malformed);
    check(!result && cpu.readRegister(Register::RIP) == ProgramImage::headerSize,
          "Bad register did not stop at the start of the instruction");
}
}

int main() {
    try {
        checkSources();
        checkSteppingAndRelocation();
        checkBoundsAndErrors();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
