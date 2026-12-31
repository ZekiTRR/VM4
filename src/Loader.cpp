#include "Loader.hpp"
#include "ProgramImage.hpp"
#include <algorithm>
#include <cstring>

std::expected<CPU::QWord, std::string> Loader::howManyBytesCostData(std::span<const std::uint8_t> image) {
    if (image.size() < ProgramImage::dataSizeBytes) {
        return std::unexpected("Missing data section size");
    }
    CPU::QWord size = 0;
    for (std::size_t i = 0; i < ProgramImage::dataSizeBytes; ++i) {
        size |= static_cast<CPU::QWord>(image[i]) << (8 * i);
    }
    return size;
}

std::expected<CPU::Address, std::string> Loader::findCodeOffset(std::span<const std::uint8_t> image) {
    using ProgramImage::headerSize;
    const auto dataSize = howManyBytesCostData(image);
    if (!dataSize) {
        return std::unexpected(dataSize.error());
    }
    if (image.size() < headerSize || image[ProgramImage::dataSizeBytes] != 0) {
        return std::unexpected("Missing 00 separator after data section size");
    }
    if (*dataSize > image.size() - headerSize) {
        return std::unexpected("Data section exceeds program image");
    }
    return headerSize + *dataSize;
}

std::expected<void, std::string> Loader::initialize(std::span<const std::uint8_t> image, Memory& memory) {
    const auto codeOffset = findCodeOffset(image);
    if (!codeOffset) {
        return std::unexpected(codeOffset.error());
    }

    if (memory.bytes.size() < image.size()) {
        memory.bytes.resize(image.size());
    }
    std::memmove(memory.bytes.data(), image.data(), image.size());
    std::fill(memory.bytes.begin() + image.size(), memory.bytes.end(), std::uint8_t{0}); // std::uint8_t{0} to avoid warning 
    memory.codeOffset = *codeOffset;
    memory.imageSize = image.size();
    return {};
}
