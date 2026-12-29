#pragma once

#include "CPU.hpp"
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class Compiler {
public:
    std::expected<std::vector<std::uint8_t>, std::string> compile(std::string_view sourceCode) const;
    std::expected<void, std::string> saveBinary(const std::filesystem::path& sourcePath,
                                                std::span<const std::uint8_t> image) const;
    std::expected<std::string, std::string> debug(std::string_view sourceCode) const;

private:
    static std::expected<std::string_view, std::string> nextToken(std::string_view& remainingSource);
    static std::expected<void, std::string> encodeInstruction(
        const CPU::Instruction& instruction,
        std::span<const std::string_view> operands,
        std::vector<std::uint8_t>& image);

#ifdef DEBUG
    void compileDebug(std::string_view sourceCode);
#endif
};
