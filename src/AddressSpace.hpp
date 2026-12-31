#pragma once

#include "CPU.hpp"
#include <cstddef>
#include <expected>
#include <string>
#include <vector>

// A non-owning connection between VM addresses and buffers supplied by the host.
// Buffers must stay alive and at a stable address while their mapping is in use.
// QWords in mapped memory use little-endian byte order and need no alignment.
class AddressSpace {                                    


public:
    enum class Access { ReadOnly, ReadWrite };

    // Maps a writable memory region
    std::expected<void, std::string> map(CPU::Address base, void* begin, std::size_t size);
    // Maps a read-only memory region
    std::expected<void, std::string> mapReadOnly(CPU::Address base, const void* begin, std::size_t size);
    // free the address space
    std::expected<void, std::string> unmap(CPU::Address base);
    // free all mapped regions
    void clear() { regions.clear(); }

    std::expected<CPU::QWord, std::string> readQWord(CPU::Address address) const;
    std::expected<void, std::string> writeQWord(CPU::Address address, CPU::QWord value);

private:
    struct Region {
        CPU::Address base;
        const std::byte* data;
        std::byte* writableData;
        std::size_t size;
        Access access;
    };
    std::vector<Region> regions;

    std::expected<void, std::string> addRegion(
        CPU::Address base, const void* begin, void* writableBegin, std::size_t size, Access access);
    std::expected<const Region*, std::string> findQWord(CPU::Address address) const;


};
