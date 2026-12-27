//
// Created by User on 27.12.2026.
//

#ifndef VM4_COMPILER_H
#define VM4_COMPILER_H
#include <array>
#include <expected>
#include <string>


class Compiler {
private:
    // Нужна память исходника, для компиляции в бинарник
    std::array<uint8_t, 65536> &sourceMemory;

public:
    Compiler(std::array<uint8_t, 65536> &sourceMemory) : sourceMemory(sourceMemory) {

    }
    ~Compiler() = default;

#ifdef DEBUG
    void compileDebug(const std::array<uint8_t, 65536> &sourceMemory);
#endif

    std::expected<void, std::string> compile(std::array<uint8_t, 65536> &sourceMemory);
    std::expected<std::string, std::string> debug(std::array<uint8_t, 65536> &sourceMemory);
    std::expected<uint16_t, std::string> howManyBytesCostData(std::array<uint8_t, 65536> &sourceMemory);

};


#endif //VM4_COMPILER_H