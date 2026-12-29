#pragma once

#include "CPU.hpp"
#include <vector>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>

class Memory {

private:
    std::ifstream file;
    std::string sourceBuffer;

public:
    ~Memory()
    {
        if (file.is_open()) {
            file.close();
        }
    };

    // Представление действительно до следующего loadSource() или уничтожения Memory.
    std::expected<std::string_view, std::string> loadSource(const std::filesystem::path& sourcePath);

#ifdef DEBUG
    static void DEBUG_Output_Binary(std::span<const std::uint8_t> image);
#endif

    std::vector<std::uint8_t> bytes;
    // Код занимает диапазон [codeOffset, imageSize). Остаток памяти свободен.
    CPU::Address codeOffset{};
    CPU::Address imageSize{};


};
