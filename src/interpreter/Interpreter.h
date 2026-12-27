//
// Created by User on 27.12.2026.
//

#ifndef VM4_INTERPRETER_H
#define VM4_INTERPRETER_H
#include <array>


class Interpreter {
private:
    std::array<uint8_t, 65536> &program_binary;
public:
    // Кто-то должен вызвать конструктор, т.е создать обьект (main.cpp)
    Interpreter(std::array<uint8_t, 65536> &program_binary) : program_binary(program_binary) {

    };
    ~Interpreter() = default;

#ifdef DEBUG
    void PrintCountOfInstructions(std::array<uint8_t, 65536> &program_binary);
#endif



};


#endif //VM4_INTERPRETER_H