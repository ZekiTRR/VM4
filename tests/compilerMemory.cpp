#include "compiler/Compiler.hpp"
#include "ProgramImage.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using Bytes = std::vector<std::uint8_t>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string(message));
    }
}

void checkEncoding(std::string_view source, const Bytes& code) {
    const auto image = Compiler{}.compile(source);
    check(image.has_value(), image ? "" : image.error());
    Bytes expected(ProgramImage::headerSize, 0);
    expected.insert(expected.end(), code.begin(), code.end());
    check(*image == expected, "Unexpected memory MOV encoding: " + std::string(source));
}

void checkForms() {
    checkEncoding("mov RAX,[RBX]", {0x0E, 0, 1});
    checkEncoding("mov RAX,[4096]", {0x0F, 0, 0, 0x10, 0, 0, 0, 0, 0, 0});
    checkEncoding("mov [RBX],RAX", {0x10, 1, 0});
    checkEncoding("mov [RBX],42", {0x11, 1, 42, 0, 0, 0, 0, 0, 0, 0});
    checkEncoding("mov [4096],RAX", {0x12, 0, 0x10, 0, 0, 0, 0, 0, 0, 0});
    checkEncoding("mov [4096],42", {0x13, 0, 0x10, 0, 0, 0, 0, 0, 0, 42, 0, 0, 0, 0, 0, 0, 0});
    checkEncoding("MoV AX, [ bx ] ; aliases and whitespace\r\n", {0x0E, 0, 1});
    checkEncoding("mov [ RSP ], -9223372036854775808", {0x11, 7, 0, 0, 0, 0, 0, 0, 0, 0x80});
    checkEncoding("mov [RIP], 18446744073709551615", {0x11, 8, 255, 255, 255, 255, 255, 255, 255, 255});
    checkEncoding("mov [0],-1", {0x13, 0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255});
    checkEncoding("mov RAX,[18446744073709551615]", {0x0F, 0, 255, 255, 255, 255, 255, 255, 255, 255});
    checkEncoding("mov RAX, [72623859790382856]", {0x0F, 0, 8, 7, 6, 5, 4, 3, 2, 1});
    checkEncoding("mov [RBX],72623859790382856", {0x11, 1, 8, 7, 6, 5, 4, 3, 2, 1});
    checkEncoding("mov RAX,[RBX]\nmov [RCX],RAX", {0x0E, 0, 1, 0x10, 2, 0});
}

void checkInvalid() {
    for (const auto source : {
        "mov RAX, []", "mov [], RAX", "mov RAX, [", "mov [, 1", "mov RAX, [RBX", "mov [RBX, 1",
        "mov RAX, RBX]", "mov [RBX]], 1", "mov [[RBX]], 1", "mov [RBX], [RAX]", "mov [0], [8]",
        "mov RAX, [-1]", "mov [-0], RAX", "mov [-RBX], RAX", "mov RAX, [RBX - 1]", "mov [RBX + 8], 1",
        "mov RAX, [ZZ]", "mov [ZZ], 1", "mov RAX, [18446744073709551616]",
        "mov [4096], 18446744073709551616", "mov [4096], -9223372036854775809",
        "mov [RAX] 1", "mov [RAX],", "mov RAX, [RBX] 1", "mov [RAX], 1, 2", "mov [RAX], -RBX",
        "mov [RAX], -", "mov [RAX], --1", "mov 4096, RAX", "mov -1, RAX", "mov RAX, [1 2]",
        "add RAX, [RBX]", "sub [RBX], 1", "imul RAX, [8]", "div [8], RAX", "push [RAX]", "pop [RAX]",
        "mov RAX,\n[RBX]", "mov [RAX], RBX RCX", "mov [RBX], RAX]", "mov [RAX], @"
    }) {
        const auto image = Compiler{}.compile(source);
        check(!image, "Accepted malformed memory instruction: " + std::string(source));
        check(image.error().starts_with("Line "), "Compiler error omitted its line number");
    }
}
}

int main() {
    try {
        checkForms();
        checkInvalid();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
