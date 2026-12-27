//
// Created by User on 27.12.2026.
//

#include "Compiler.h"
#include <span>
#include <utility>


std::expected<void, std::string> Compiler::compile(std::array<uint8_t, 65536> &sourceMemory) {
    // TODO: Implement the compilation logic

    auto sizeOfDataResult = howManyBytesCostData(sourceMemory);
    if (!sizeOfDataResult) {
        return std::unexpected(std::move(sizeOfDataResult).error());
    }

    // We can safely dereference sizeOfDataResult here because we checked for errors above
    // We do not catch UB
    const size_t sizeOfData = *sizeOfDataResult;
    // Check if the size of the data section exceeds the bounds of sourceMemory
    if (sizeOfData > sourceMemory.size() - 3) {
        return std::unexpected(std::string("Data section size exceeds source memory bounds"));
    }

    // sourceMemory[sizeOfData + 3] is the first byte of code section
    // 02 03 00 - 00 is the separator between data and code sections
    std::span<uint8_t> dataSection(sourceMemory.data() + 3, sizeOfData);
    std::span<uint8_t> codeSection(sourceMemory.data() + sizeOfData + 3, sourceMemory.size() - sizeOfData - 3);

    return {};
}

std::expected<std::string, std::string> Compiler::debug(std::array<uint8_t, 65536> &sourceMemory) {
    // TODO: Implement the debug logic

    return {};
}

std::expected<uint16_t, std::string> Compiler::howManyBytesCostData(std::array<uint8_t, 65536> &sourceMemory) {

    // First 2 bytes are size of data "section" in bytes, little-endian
    uint16_t size {};
    for (size_t i = 0; i < 2; ++i) {
        size |= static_cast<uint16_t>(sourceMemory[i]) << (8 * i);
    }

    return size;
}