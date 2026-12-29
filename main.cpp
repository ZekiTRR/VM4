#include "compiler/Compiler.hpp"
#include "Memory.hpp"
#include "Loader.hpp"
#include "interpreter/Interpreter.hpp"
#include <cstdio>
#include <filesystem>
#include <iostream>

int main(int argc, char* argv[]) {
	const std::filesystem::path sourcePath = argc > 1 ? argv[1] : "VM4.asm"; // Default source file path
    Memory memory;
    const auto source = memory.loadSource(sourcePath);
    if (!source) { // Check if the source file was loaded successfully
        std::cerr << source.error() << '\n';
        std::getchar();
        return 1;
    }

    Compiler compiler;
    const auto image = compiler.compile(*source);
    if (!image) { // Check if the compilation was successful
        std::cerr << image.error() << '\n';
        std::getchar();
        return 1;
    }

    const auto saved = compiler.saveBinary(sourcePath, *image);
    if (!saved) { // Check if the binary was saved successfully
        std::cerr << saved.error() << '\n';
        std::getchar();
        return 1;
    }
#ifdef DEBUG
    Memory::DEBUG_Output_Binary(*image);
#endif

    const auto loaded = Loader::initialize(*image, memory);
    if (!loaded) { // Check if the binary was loaded successfully
        std::cerr << loaded.error() << '\n';
        std::getchar();
        return 1;
    }
    CPU cpu;
    Interpreter interpreter(memory, cpu);
    // Check if the program executed successfully
    const auto executed = interpreter.run();
    if (!executed) {
        std::cerr << executed.error() << '\n';
        std::getchar();
        return 1;
    }

    std::getchar();
    return 0;
}
