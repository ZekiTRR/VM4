#include "Compiler.hpp"
#include "ProgramImage.hpp"
#include <array>
#include <charconv>
#include <fstream>
#include <limits>
#include <optional>

namespace {
enum class OperandKind { Register, Immediate, MemoryRegister, MemoryImmediate };

struct Operand {
    OperandKind kind;
    CPU::Register reg{};
    CPU::QWord value{};
};

std::expected<Operand, std::string> readOperand(std::span<const std::string_view>& tokens) {
    if (tokens.empty()) {
        return std::unexpected("Expected an operand");
    }
    const bool memory = tokens.front() == "[";
    if (memory) {
        tokens = tokens.subspan(1);
    }
    const bool negative = !tokens.empty() && tokens.front() == "-";
    if (negative) {
        if (memory) {
            return std::unexpected("Memory address must be an unsigned integer or register");
        }
        tokens = tokens.subspan(1);
    }
    if (tokens.empty()) {
        return std::unexpected("Expected a register or integer");
    }
    const auto token = tokens.front();
    tokens = tokens.subspan(1);
    Operand operand{};
    if (const auto reg = CPU::findRegister(token)) {
        if (negative) {
            return std::unexpected("Cannot negate a register");
        }
        operand.kind = memory ? OperandKind::MemoryRegister : OperandKind::Register;
        operand.reg = *reg;
    } else {
        if (token.empty() || token.front() < '0' || token.front() > '9') {
            return std::unexpected("Expected register or integer, got " + std::string(token));
        }
        const auto end = token.data() + token.size();
        const auto [ptr, error] = std::from_chars(token.data(), end, operand.value);
        constexpr auto signBit = CPU::QWord{1} << (std::numeric_limits<CPU::QWord>::digits - 1);
        if (error != std::errc{} || ptr != end || (negative && operand.value > signBit)) {
            return std::unexpected("Integer outside the range -9223372036854775808..18446744073709551615");
        }
        if (negative) {
            operand.value = CPU::QWord{0} - operand.value;
        }
        operand.kind = memory ? OperandKind::MemoryImmediate : OperandKind::Immediate;
    }
    if (memory) {
        if (tokens.empty() || tokens.front() != "]") {
            return std::unexpected("Expected closing ] after memory address");
        }
        tokens = tokens.subspan(1);
    }
    return operand;
}

bool isMemory(const Operand& operand) {
    return operand.kind == OperandKind::MemoryRegister || operand.kind == OperandKind::MemoryImmediate;
}

void emitOperand(const Operand& operand, std::vector<std::uint8_t>& image) {
    if (operand.kind == OperandKind::Register || operand.kind == OperandKind::MemoryRegister) {
        image.push_back(static_cast<std::uint8_t>(operand.reg));
    } else {
        for (std::size_t i = 0; i < sizeof(operand.value); ++i) {
            image.push_back(static_cast<std::uint8_t>(operand.value >> (8 * i)));
        }
    }
}
}

std::expected<void, std::string> Compiler::encodeInstruction(
    const CPU::Instruction& instruction,
    std::span<const std::string_view> operands,
    std::vector<std::uint8_t>& image) {
    std::optional<Operand> destination;
    if (instruction.operandCount == 2) {
        const auto parsed = readOperand(operands);
        if (!parsed) {
            return std::unexpected(parsed.error());
        }
        destination = *parsed;
        if (destination->kind == OperandKind::Immediate) {
            return std::unexpected("Expected destination register or memory address");
        }
        if (operands.empty() || operands.front() != ",") {
            return std::unexpected("Expected comma after destination operand");
        }
        operands = operands.subspan(1);
    }
    const auto source = readOperand(operands);
    if (!source) {
        return std::unexpected(source.error());
    }
    if (!operands.empty()) {
        return std::unexpected("Unexpected tokens after the final operand");
    }

    CPU::Opcode opcode{};
    if (isMemory(*source) || (destination && isMemory(*destination))) {
        if (instruction.registerOpcode != CPU::Opcode::MovReg) {
            return std::unexpected("Memory operands are currently supported only by MOV");
        }
        if (isMemory(*source) && isMemory(*destination)) {
            return std::unexpected("MOV cannot use two memory operands");
        }
        if (isMemory(*source)) {
            opcode = source->kind == OperandKind::MemoryRegister
                ? CPU::Opcode::MovRegMemReg : CPU::Opcode::MovRegMemImm;
        } else if (destination->kind == OperandKind::MemoryRegister) {
            opcode = source->kind == OperandKind::Register
                ? CPU::Opcode::MovMemRegReg : CPU::Opcode::MovMemRegImm;
        } else {
            opcode = source->kind == OperandKind::Register
                ? CPU::Opcode::MovMemImmReg : CPU::Opcode::MovMemImmImm;
        }
    } else if (source->kind == OperandKind::Register) {
        opcode = instruction.registerOpcode;
    } else {
        if (!instruction.immediateOpcode) {
            return std::unexpected("Expected register for " + std::string(instruction.name));
        }
        opcode = *instruction.immediateOpcode;
    }
    image.push_back(static_cast<std::uint8_t>(opcode));
    if (destination) {
        emitOperand(*destination, image);
    }
    emitOperand(*source, image);
    return {};
}

std::expected<std::vector<std::uint8_t>, std::string> Compiler::compile(std::string_view sourceCode) const {
    std::vector<std::uint8_t> image(ProgramImage::headerSize, 0); // Пустая секция данных и разделитель.
    const CPU::Instruction* instruction = nullptr;
    std::array<std::string_view, 8> operands; // Bracketed addresses and signed immediates.
    std::size_t count = 0;
    std::size_t line = 1;
    const auto fail = [&](std::string message) {
        return std::unexpected("Line " + std::to_string(line) + ": " + message);
    };

    while (true) {
        const auto token = nextToken(sourceCode);
        if (!token) {
            return fail(token.error());
        }
        if (token->empty() || token->front() == '\r' || token->front() == '\n') {
            if (instruction) {
                const auto result = encodeInstruction(*instruction, std::span{operands}.first(count), image);
                if (!result) {
                    return fail(result.error());
                }
            }
            if (token->empty()) {
                return image;
            }
            instruction = nullptr;
            count = 0;
            ++line;
            continue;
        }
        if (token->front() == ';') {
            continue;
        }
        if (!instruction) {
            if (token->find_first_of("0123456789") != std::string_view::npos) {
                return fail("Digit in instruction name (incorrect instruction): " + std::string(*token));
            }
            instruction = CPU::findInstruction(*token);
            if (!instruction) {
                return fail("Unknown instruction: " + std::string(*token));
            }
            continue;
        }
        if (count == operands.size()) {
            return fail("Too many tokens in instruction");
        }
        operands[count++] = *token;
    }

}

std::expected<void, std::string> Compiler::saveBinary(const std::filesystem::path& sourcePath,
                                                       std::span<const std::uint8_t> image) const {
    auto binaryPath = sourcePath;
	binaryPath.replace_extension(".bin"); // test.asm -> test.bin

    std::error_code error;
    if (binaryPath == sourcePath || std::filesystem::equivalent(sourcePath, binaryPath, error)) {
        return std::unexpected("Cannot overwrite the source file");
    }

    std::ofstream output(binaryPath, std::ios::binary);
    if (!output) {
        return std::unexpected("Cannot open binary file: " + binaryPath.string());
    }
    output.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size()));
    output.close();
    if (!output) {
        return std::unexpected("Cannot write binary file: " + binaryPath.string());
    }
    return {};
}

std::expected<std::string, std::string> Compiler::debug(std::string_view) const {
    // TODO: Сформировать листинг программы.
    return std::unexpected("Debug listing is not implemented");
}

std::expected<std::string_view, std::string> Compiler::nextToken(std::string_view& remainingSource) {
    // После пропуска отступов начало окна всегда находится на позиции 0.
    while (!remainingSource.empty() && (remainingSource.front() == ' ' || remainingSource.front() == '\t')) {
		remainingSource.remove_prefix(1); // Remove one character from the front of the string view
    }
    if (remainingSource.empty()) { // When we analyze the last token
        return std::string_view{};
    }

    constexpr std::string_view letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_";
    constexpr std::string_view digits = "0123456789";
    const char first = remainingSource.front();
    std::size_t right = 1; // second char

    if (letters.contains(first)) { // leters in the first char
        while (right < remainingSource.size() &&
               (letters.contains(remainingSource[right]) || digits.contains(remainingSource[right]))) {
            ++right;
        }
    } else if (digits.contains(first)) { // digit in the first char
        while (right < remainingSource.size() && digits.contains(remainingSource[right])) {
            ++right;
        }
    } else if (first == ';') {
        // Комментарий возвращаем целиком, перевод строки оставляем для следующего вызова.
        while (right < remainingSource.size() && remainingSource[right] != '\r' && remainingSource[right] != '\n') {
            ++right;
        }
    } else if (remainingSource.starts_with("\r\n")) {
        right = 2;
    } else if (first != ',' && first != '-' && first != '[' && first != ']' && first != '\n' && first != '\r') {
        return std::unexpected(std::string("Unexpected character: ") + first);
    }

    // Окно [0, right) заканчивается перед первым символом следующего токена.
    const auto token = remainingSource.substr(0, right);
    remainingSource.remove_prefix(right);
    return token;
}
