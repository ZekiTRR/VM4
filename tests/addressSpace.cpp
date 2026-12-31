#include "AddressSpace.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool value, std::string_view message) {
    if (!value) {
        throw std::runtime_error(std::string(message));
    }
}

void checkMemory() {
    AddressSpace memory;
    std::array<std::uint8_t, 18> buffer{};
    check(memory.map(100, buffer.data() + 1, 16).has_value(), "Unaligned mapping was rejected");
    check(memory.writeQWord(100, 0x0102030405060708ULL).has_value(), "QWord write failed");
    check(buffer[0] == 0 && buffer[1] == 8 && buffer[8] == 1 && buffer[17] == 0,
          "Write did not use little endian or corrupted guard bytes");
    check(memory.readQWord(100) == 0x0102030405060708ULL, "QWord read failed");
    check(memory.writeQWord(108, 0xFFEEDDCCBBAA9988ULL).has_value() &&
          memory.readQWord(108) == 0xFFEEDDCCBBAA9988ULL, "Last QWord access failed");
    const auto before = buffer;
    for (const auto address : {CPU::Address{99}, CPU::Address{109}, CPU::Address{116},
                               std::numeric_limits<CPU::Address>::max()}) {
        check(!memory.readQWord(address) && !memory.writeQWord(address, 0), "Invalid access was accepted");
        check(buffer == before, "Invalid write partially changed memory");
    }
    check(!memory.map(99, buffer.data(), 2) && !memory.map(100, buffer.data(), 1) &&
          !memory.map(115, buffer.data(), 2), "Overlapping memory region was accepted");
    check(!memory.map(1, nullptr, 8) && !memory.map(1, buffer.data(), 0), "Invalid mapping was accepted");
    check(memory.map(116, buffer.data(), 1).has_value(), "Adjacent region was rejected");
    check(!memory.writeQWord(109, 0) && buffer == before, "Access crossed adjacent regions");

    const std::array<std::uint8_t, 8> source{8, 7, 6, 5, 4, 3, 2, 1};
    check(memory.mapReadOnly(200, source.data(), source.size()).has_value(), "Read-only mapping failed");
    check(memory.readQWord(200) == 0x0102030405060708ULL && !memory.writeQWord(200, 0),
          "Read-only access permissions failed");
    check(!memory.unmap(201) && memory.readQWord(200).has_value(), "Failed unmap changed a region");
    check(memory.unmap(200).has_value() && !memory.readQWord(200), "Unmap did not remove region");
    check(memory.map(200, buffer.data(), 8).has_value(), "Unmapped address could not be reused");
    memory.clear();
    check(!memory.readQWord(100) && !memory.readQWord(200), "Clear left mapped regions");
}

void checkAddressEdges() {
    constexpr auto max = std::numeric_limits<CPU::Address>::max();
    std::array<std::uint8_t, 8> buffer{};
    AddressSpace memory;
    check(!memory.map(max, buffer.data(), 2), "Wrapping memory mapping was accepted");
    check(memory.map(max, buffer.data(), 1).has_value() && !memory.readQWord(max),
          "Last address mapping or QWord bounds are wrong");
    check(!memory.map(max - 7, buffer.data(), 8), "Overlap at UINT64_MAX was accepted");
    check(memory.unmap(max).has_value(), "Could not unmap last address");
    check(memory.map(max - 7, buffer.data(), 8).has_value(), "Last full QWord mapping failed");
    check(memory.writeQWord(max - 7, 42).has_value() && memory.readQWord(max - 7) == 42,
          "QWord ending at UINT64_MAX failed");
    check(!memory.readQWord(max - 6), "QWord read wrapped the address space");
}
}

int main() {
    try {
        checkMemory();
        checkAddressEdges();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
