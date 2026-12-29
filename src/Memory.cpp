#include "Memory.hpp"

#ifdef DEBUG
#include <iomanip>
#include <iostream>

void Memory::DEBUG_Output_Binary(std::span<const std::uint8_t> image) {
    const auto flags = std::cout.flags();
    const auto fill = std::cout.fill();
    std::cout << std::hex << std::uppercase << std::setfill('0');
    for (const auto byte : image) {
        std::cout << std::setw(2) << static_cast<unsigned>(byte) << ' ';
    }
    std::cout << '\n';
    std::cout.flags(flags);
    std::cout.fill(fill);
}
#endif

std::expected<std::string_view, std::string> Memory::loadSource(const std::filesystem::path& sourcePath) {
    sourceBuffer.clear();
    file.open(sourcePath, std::ios::binary);
    if (!file) {
        return std::unexpected("Cannot open " + sourcePath.string());
    }

    std::string line;
    while (std::getline(file, line)) {
        sourceBuffer += line;
        if (!file.eof()) {
            sourceBuffer += '\n';
        }
    }
    if (file.bad() || !file.eof()) {
        return std::unexpected("Cannot read " + sourcePath.string());
    }
    return std::string_view{sourceBuffer};
}
