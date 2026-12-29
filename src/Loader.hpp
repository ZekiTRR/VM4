#pragma once

#include "Memory.hpp"
#include <expected>
#include <span>
#include <string>

namespace Loader {
    std::expected<CPU::QWord, std::string> howManyBytesCostData(std::span<const std::uint8_t> image);
    std::expected<void, std::string> initialize(std::span<const std::uint8_t> image, Memory& memory);
}
