#pragma once

#include "Memory.hpp"
#include <expected>
#include <span>
#include <string>

namespace Loader {
    std::expected<CPU::QWord, std::string> howManyBytesCostData(std::span<const std::uint8_t> image);
    // Validate the image header and data bounds without copying the image.
    std::expected<CPU::Address, std::string> findCodeOffset(std::span<const std::uint8_t> image);
    std::expected<void, std::string> initialize(std::span<const std::uint8_t> image, Memory& memory);
}
