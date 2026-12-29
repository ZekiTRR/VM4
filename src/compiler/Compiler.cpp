#include "Compiler.hpp"
#include "ProgramImage.hpp"
#include <array>
#include <charconv>
#include <fstream>
#include <limits>
#include <optional>

std::expected<void, std::string> Compiler::encodeInstruction(
    const CPU::Instruction& instruction,
    std::span<const std::string_view> operands,
    std::vector<std::uint8_t>& image) {
    std::optional<CPU::Register> destination;
    if (instruction.operandCount == 2) {
        if (operands.empty()) {
            return std::unexpected("Expected destination register");
        }
        destination = CPU::findRegister(operands.front());
        if (!destination) {
            return std::unexpected("Unknown destination register: " + std::string(operands.front()));
        }
        if (operands.size() < 2 || operands[1] != ",") {
            return std::unexpected("Expected comma after destination register");
        }
        operands = operands.subspan(2);
    }

    // Остался источник для MOV/арифметики или единственный операнд PUSH/POP.
    const bool negative = !operands.empty() && operands.front() == "-";
    if (negative) {
        operands = operands.subspan(1); // `-` `30`; so subspan get `30`
    }
    if (operands.size() != 1) {
        return std::unexpected("Expected one operand at end of instruction");
    }
    const auto last = operands.front();
    const auto reg = CPU::findRegister(last);
    CPU::QWord value{};
    if (reg) {
        if (negative) {
            return std::unexpected("Cannot negate a register");
        }
    } else {
        if (!instruction.immediateOpcode) {
            return std::unexpected("Expected register for " + std::string(instruction.name));
        }
        if (last.front() < '0' || last.front() > '9') {
            return std::unexpected("Expected register or integer, got " + std::string(last));
        }
        const auto end = last.data() + last.size();
        const auto [ptr, error] = std::from_chars(last.data(), end, value);
        constexpr auto signBit = CPU::QWord{1} << (std::numeric_limits<CPU::QWord>::digits - 1);
        if (error != std::errc{} || ptr != end || (negative && value > signBit)) {
            return std::unexpected("Integer outside the range -9223372036854775808..18446744073709551615");
        }
        if (negative) {
            value = CPU::QWord{0} - value;
        }
    }

    const auto opcode = reg ? instruction.registerOpcode : *instruction.immediateOpcode;
    image.push_back(static_cast<std::uint8_t>(opcode)); // Put instruction opcode into image
    if (destination) {
        image.push_back(static_cast<std::uint8_t>(*destination));
    }
    if (reg) {
        image.push_back(static_cast<std::uint8_t>(*reg));
    } else {
        for (std::size_t i = 0; i < sizeof(value); ++i) {
            image.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
        }
    }
    return {};
}

std::expected<std::vector<std::uint8_t>, std::string> Compiler::compile(std::string_view sourceCode) const {
    std::vector<std::uint8_t> image(ProgramImage::headerSize, 0); // Пустая секция данных и разделитель.
    const CPU::Instruction* instruction = nullptr;
    std::array<std::string_view, 4> operands; // Максимум четыре токена, например RAX , - 1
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
    } else if (first != ',' && first != '-' && first != '\n' && first != '\r') {
        return std::unexpected(std::string("Unexpected character: ") + first);
    }

    // Окно [0, right) заканчивается перед первым символом следующего токена.
    const auto token = remainingSource.substr(0, right);
    remainingSource.remove_prefix(right);
    return token;
}
