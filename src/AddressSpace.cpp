#include "AddressSpace.hpp"
#include <algorithm>
#include <limits>

std::expected<void, std::string> AddressSpace::map(CPU::Address base, void* begin, std::size_t size) {
    return addRegion(base, begin, begin, size, Access::ReadWrite);
}

std::expected<void, std::string> AddressSpace::mapReadOnly(
    CPU::Address base, const void* begin, std::size_t size) {
    return addRegion(base, begin, nullptr, size, Access::ReadOnly);
}

std::expected<void, std::string> AddressSpace::addRegion(
    CPU::Address base, const void* begin, void* writableBegin, std::size_t size, Access access) {
    static_assert(sizeof(std::size_t) <= sizeof(CPU::Address));
    if (size == 0) {
        return std::unexpected("Cannot map an empty memory region");
    }
    if (!begin) {
        return std::unexpected("Cannot map a null memory pointer");
    }
    // Inclusive ranges allow a one-byte mapping at UINT64_MAX without wrapping.
    if (size - 1 > std::numeric_limits<CPU::Address>::max() - base) {
        return std::unexpected("Mapped memory range exceeds the VM address range");
    }
    for (const auto& region : regions) {
        const bool overlap = base <= region.base
            ? region.base - base < size
            : base - region.base < region.size;
        if (overlap) {
            return std::unexpected("Mapped memory regions overlap");
        }
    }
    regions.push_back(Region{base, static_cast<const std::byte*>(begin),
                             static_cast<std::byte*>(writableBegin), size, access});
    return {};
}

std::expected<void, std::string> AddressSpace::unmap(CPU::Address base) {
    const auto region = std::ranges::find(regions, base, &Region::base);
    if (region == regions.end()) {
        return std::unexpected("No memory region starts at VM address " + std::to_string(base));
    }
    regions.erase(region);
    return {};
}

std::expected<const AddressSpace::Region*, std::string> AddressSpace::findQWord(CPU::Address address) const {
    for (const auto& region : regions) {
        if (address < region.base) {
            continue;
        }
        const auto offset = address - region.base;
        if (offset >= region.size) {
            continue;
        }
        if (sizeof(CPU::QWord) > region.size - offset) {
            return std::unexpected("QWord access crosses mapped memory bounds at VM address " +
                                   std::to_string(address));
        }
        return &region;
    }
    return std::unexpected("Unmapped VM memory address " + std::to_string(address));
}

std::expected<CPU::QWord, std::string> AddressSpace::readQWord(CPU::Address address) const {
    const auto found = findQWord(address);
    if (!found) {
        return std::unexpected(found.error());
    }
    const auto& region = **found;
    const auto offset = static_cast<std::size_t>(address - region.base);
    CPU::QWord value = 0;
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        value |= std::to_integer<CPU::QWord>(region.data[offset + i]) << (8 * i);
    }
    return value;
}

std::expected<void, std::string> AddressSpace::writeQWord(CPU::Address address, CPU::QWord value) {
    const auto found = findQWord(address);
    if (!found) {
        return std::unexpected(found.error());
    }
    const auto& region = **found;
    if (region.access != Access::ReadWrite) {
        return std::unexpected("Cannot write read-only VM memory at address " + std::to_string(address));
    }
    const auto offset = static_cast<std::size_t>(address - region.base);
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        region.writableData[offset + i] = static_cast<std::byte>(value >> (8 * i));
    }
    return {};
}
