#include "compiler/Compiler.hpp"
#include "Loader.hpp"
#include <algorithm>
#include <iostream>

int main() {
    Compiler compiler;
    const auto image = compiler.compile(
        "; all instruction forms\r\n\n"
        "MoV rax,72623859790382856 ; little-endian\r\n"
        "add RBX, RAX\n"
        "mov RCX, RBX\n"
        "ADD rdx, -1\n"
        "sub RBP, RSI\n"
        "sub RDI, 18446744073709551615\n"
        "imul RSP, RIP\n"
        "imul RAX, -9223372036854775808\n"
        "div RBX, RCX\n"
        "div RCX, 4294967296\n"
        "push RAX\n"
        "push 0\n"
        "\tpop rbx ; no trailing newline");
    const std::vector<std::uint8_t> expected{
        0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x02, 0, 8, 7, 6, 5, 4, 3, 2, 1,
        0x03, 1, 0,
        0x01, 2, 1,
        0x04, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
        0x05, 4, 5,
        0x06, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
        0x07, 7, 8,
        0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0x80,
        0x09, 1, 2,
        0x0A, 2, 0, 0, 0, 0, 1, 0, 0, 0,
        0x0B, 0,
        0x0C, 0, 0, 0, 0, 0, 0, 0, 0,
        0x0D, 1
    };
    if (!image || *image != expected) {
        std::cerr << (image ? "Unexpected bytecode" : image.error()) << '\n';
        return 1;
    }
    Memory memory;
    if (!Loader::initialize(*image, memory) || memory.codeOffset != 9 ||
        memory.imageSize != expected.size() || !std::equal(expected.begin(), expected.end(), memory.bytes.begin())) {
        std::cerr << "Failed to load compiled image\n";
        return 1;
    }

    for (auto source : {"movx RAX, 1", "mov2 RAX, 1", "mov ZZ, 1", "add RAX, ZZ", "mov RAX 300",
                        "mov RAX,", "push", "pop 1", "pop RAX, RBX", "push -RAX", "push -", "push 300abc",
                        "push 18446744073709551616", "push -9223372036854775809",
                        "push RAX RBX", "add RAX,\nBX", "mov RAX, 1 @"}) {
        if (compiler.compile(source)) {
            std::cerr << "Accepted invalid instruction: " << source << '\n';
            return 1;
        }
    }

    const auto alias = compiler.compile("mov ax, 4294967296");
    if (!alias || alias != compiler.compile("mov RAX, 4294967296")) {
        std::cerr << "Short register name does not encode the full register\n";
        return 1;
    }

    std::string source;
    for (int i = 0; i < 10000; ++i) {
        source += "push 1\n";
    }
    const auto large = compiler.compile(source);
    if (!large || large->size() != 90009 || !Loader::initialize(*large, memory) || memory.bytes != *large) {
        std::cerr << "Failed to compile and load a large program\n";
        return 1;
    }
    return 0;
}
