# Using VM4

[Russian README](README.md) · [English README](README.en.md)

[First program](#first-program) · [Application memory](#application-memory) ·
[Buffers and stepping](#buffers-and-stepping) · [Stack](#stack) ·
[Instructions and flags](#instructions-and-flags) · [API reference](#api-reference) ·
[Bytecode format](#bytecode-format)

## The main parts

| Part | Purpose |
| --- | --- |
| `CPU` | Holds VM registers and flags. Each CPU has its own state, initially zero. |
| `Compiler` | Turns assembly text into a complete VM4 program image. |
| `Interpreter` | Reads the image and runs instructions against a CPU. |
| `AddressSpace` | Connects VM addresses to application variables or buffers. |
| `Interpreter::Stack` | A `std::vector<CPU::QWord>` supplied by the application. |

A VM register is a value inside `CPU`. To return a result to the application,
read a register from C++, write to mapped memory, or inspect the stack.

## First program

This complete example compiles two instructions, runs them, and prints `24`.
Link it with `vm4_compiler` and `vm4_interpreter`.

```cpp
#include "compiler/Compiler.hpp"
#include "interpreter/Interpreter.hpp"
#include <iostream>

int main() {
    const auto image = Compiler{}.compile(
        "mov RAX, 16\n"
        "add RAX, 8\n");
    if (!image) {
        std::cerr << image.error() << '\n';
        return 1;
    }

    CPU cpu;
    Interpreter vm(cpu);
    const auto result = vm.run(image->data(), image->size());
    if (!result) {
        std::cerr << result.error() << '\n';
        return 1;
    }

    std::cout << cpu.readRegister(CPU::Register::RAX) << '\n';
    // prefer to use print (C++ >= 20) btw :)
}
```

To pass input through a register, call `cpu.writeRegister()` before execution.
For example, set `RAX` to `16` and compile only `add RAX, 8`.

For an application in another CMake project, add VM4 as a subdirectory:

```cmake
add_subdirectory(path/to/VM4 vm4)
target_link_libraries(your_app PRIVATE vm4_compiler vm4_interpreter)
```

The application must use the same C++26-capable MSVC toolchain. Set its C++
standard to 26 as well. If it already has a compiled image, it only needs
`vm4_interpreter`; runtime compilation is optional.

## Application memory

`AddressSpace` maps a VM address to existing application memory. The address
is a number you choose; it does not have to match a real pointer.

This complete example changes the original C++ variable from `16` to `24`:

```cpp
#include "AddressSpace.hpp"
#include "compiler/Compiler.hpp"
#include "interpreter/Interpreter.hpp"
#include <bit>
#include <iostream>

int main() {
    static_assert(std::endian::native == std::endian::little);
    CPU::QWord value = 16;
    AddressSpace memory;
    const auto mapped = memory.map(4096, &value, sizeof(value));
    if (!mapped) {
        std::cerr << mapped.error() << '\n';
        return 1;
    }

    const auto image = Compiler{}.compile(
        "mov RAX, [RBX]\n"
        "add RAX, 8\n"
        "mov [RBX], RAX\n");
    if (!image) {
        std::cerr << image.error() << '\n';
        return 1;
    }

    CPU cpu;
    Interpreter vm(cpu, nullptr, &memory);
    cpu.writeRegister(CPU::Register::RBX, 4096);
    const auto result = vm.run(*image);
    if (!result) {
        std::cerr << result.error() << '\n';
        return 1;
    }
    std::cout << value << '\n'; // 24
}
```

Here `RBX` holds the address, `[RBX]` accesses the variable, and `RAX` holds a
copy of its value. Changing `RAX` only updates that copy. The final `MOV` writes
back to the application. The VM never sees the C++ name `value`.

You can also use a fixed address: `mov RAX, [4096]` or `mov [4096], 24`.
To select the next 8-byte value in a mapped array, add `8` to the address register.
Use `mapReadOnly()` for input that the VM may read but must not change.

Memory rules:

- Mapping sizes and addresses use bytes. Every load or store accesses 8 bytes.
- A full access must fit inside one mapping. Two adjacent mappings cannot share an access.
- Empty regions, null pointers, overlapping VM ranges, and address overflow are rejected.
- Reads from unmapped memory and writes to read-only memory return an error.
- The caller owns the mapped objects. Keep them alive at stable addresses; a mapped vector must not reallocate.
- Values use little-endian byte order, matching the supported Windows target. A 4-byte `int` is too small for an 8-byte access.

The program image, mapped memory, and vector stack are separate. Loading an image
does not map its data section or the stack into `AddressSpace`.

See [examples/hostVariables.cpp](examples/hostVariables.cpp) for the built-in example.

## Buffers and stepping

The interpreter reads a **complete VM4 image**, including its header. It can borrow
bytes from a vector, array, embedded resource, or a range inside a heap buffer.
It does not copy the program.

These calls are equivalent; choose one:

```cpp
auto result = vm.run(image->data(), image->size());
// Or: auto result = vm.run(std::span<const std::uint8_t>{*image});
```

For example, this embedded image contains `mov RAX, 42`:

```cpp
const std::uint8_t embedded[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, // Header: no data, then separator.
    0x02, 0x00,                 // MOV immediate, destination RAX.
    42, 0, 0, 0, 0, 0, 0, 0    // 8-byte value.
};
auto result = vm.run(embedded, sizeof(embedded));
```

The buffer must remain readable, unchanged, and at the same address while in use.
The pointer overload reads only the supplied byte count and needs no 8-byte
alignment. A null pointer with a nonzero size and an empty image are rejected.

For stepping, load the image once, then call `step()`:

```cpp
bool runStepByStep(Interpreter& vm, std::span<const std::uint8_t> image) {
    const auto loaded = vm.loadProgram(image);
    if (!loaded) {
        std::cerr << loaded.error() << '\n';
        return false;
    }
    for (;;) {
        const auto executed = vm.step();
        if (!executed) {
            std::cerr << executed.error() << '\n';
            return false;
        }
        if (!*executed) {
            return true; // End of code.
        }
        // Inspect CPU registers and flags here.
    }
}
```

`step()` has three outcomes: a successful `true` means one instruction ran;
a successful `false` means the end of code; an error means execution failed.
Checking only `if (!executed)` checks for an error, not the end of code.

`run()` continues from the current `RIP`. `run(image)` and `run(pointer, size)`
load first, so they start again at the beginning of code. Loading resets only
`RIP`; other registers, flags, and stack values remain. A failed load preserves
the previous program and CPU state.

VM-reported decode and execution errors leave the failing instruction's registers,
flags, stack, and mapped memory unchanged. Earlier instructions keep their changes.
Instruction errors include the image offset, such as `At address 9: Division by zero`.

## Stack

Pass a vector to the interpreter to enable `PUSH` and `POP`:

```cpp
CPU cpu;
Interpreter::Stack stack;
Interpreter vm(cpu, &stack);
```

```asm
push 11
push 22
pop RBX         ; RBX = 22
pop RCX         ; RCX = 11
```

The stack grows toward the vector's end; `back()` is the top. `RSP` is the byte
offset of the next free slot: `stack.size() * 8`. It is neither a host pointer
nor an address in `AddressSpace`. Attaching a stack sets `RSP` to match its size.

`PUSH` adds one value and increases `RSP` by 8. `POP` removes the last value and
decreases it by 8. Missing stacks, empty pops, and a mismatch between `RSP` and
the vector size return errors. Keep the vector alive and keep its size in sync
with `RSP` if you change either from the application.

`PUSH RSP` saves its value before the increase. `POP RSP` first performs the
normal decrease, then replaces `RSP` with the popped value. The next stack
operation requires that value to match the new vector size.

## Instructions and flags

Write one instruction per line. Two operands need a comma. Names are
case-insensitive; `;` starts a comment. Numbers are decimal integers in the range
`-9223372036854775808` through `18446744073709551615`.

The registers are `RAX`, `RBX`, `RCX`, `RDX`, `RBP`, `RSI`, `RDI`, `RSP`, `RIP`.
Their byte IDs are `0` through `8` in that order. Names without the initial `R`,
such as `AX` or `SP`, refer to the same whole 64-bit register.

| Instruction | Accepted operands | Result |
| --- | --- | --- |
| `MOV` | Register and register/number/memory; memory and register/number | Copies the source into the destination. |
| `ADD` | Register, register/number | Adds the source to the destination. |
| `SUB` | Register, register/number | Subtracts the source from the destination. |
| `IMUL` | Register, register/number | Signed multiplication; stores the low 64 bits. |
| `DIV` | Register, register/number | Unsigned division; stores only the integer quotient. |
| `PUSH` | Register or number | Appends a value to the stack. |
| `POP` | Register | Removes the top value and stores it in the register. |

Memory syntax is `[RBX]` or `[4096]`. To do arithmetic on memory, load a register,
change it, and store it back. Memory-to-memory `MOV`, `[RBX + 8]`, hexadecimal
literals, labels, variable declarations, partial registers, `CMP`, jumps,
`CALL`, `RET`, and `HALT` are not implemented. Execution stops at the end of code.

| Flag | A value of `true` means |
| --- | --- |
| `CF` | Addition produced an unsigned carry, or subtraction needed a borrow. For `IMUL`, signed multiplication overflowed. |
| `ZF` | The arithmetic result is zero. |
| `SF` | Bit 63 of the result is set. |
| `OF` | The signed result does not fit in 64 bits. |

| Instruction | Flags changed |
| --- | --- |
| `MOV`, `PUSH`, `POP`, `DIV` | None. Existing flags are preserved. |
| `ADD`, `SUB` | Set or clear `CF`, `ZF`, `SF`, and `OF` from the result. |
| `IMUL` | Set or clear `CF` and `OF`; preserve `ZF` and `SF`. |

`ADD`, `SUB`, and `IMUL` keep the low 64 bits on overflow. `DIV` treats both
operands as unsigned, divides the destination by the source, and discards the
remainder. It does not use a `RDX:RAX` pair. A zero divisor returns an error.

`RIP` is an offset from the start of the complete image. An instruction reading
`RIP` sees the next instruction's offset. Writing to `RIP` replaces that offset.
An offset outside code fails on the next step. `run()` has no instruction limit;
use `step()` with your own counter if you need one.

## API reference

The tables list every explicit public method. `Result<T>` below is shorthand
for `std::expected<T, std::string>` in this document, not a VM4 type. Check it
before reading `*result`; call `.error()` only after failure.

### CPU — `CPU.hpp`

`QWord` is `std::uint64_t`; `Address` is the same type. `Register`, `Flag`, and
`Opcode` are enums. `Count` is a size marker, not a valid register or flag.

| Method | Returns | Purpose |
| --- | --- | --- |
| `readRegister(Register reg) const` | `QWord` | Reads a register. |
| `writeRegister(Register reg, QWord value)` | `void` | Writes a register. |
| `flag(Flag id) const` | `bool` | Reads a flag. |
| `setFlag(Flag id, bool value)` | `void` | Sets a flag to `true` or clears it with `false`. |
| `static findInstruction(std::string_view name)` | `const Instruction*` | Finds a name, ignoring case; returns `nullptr` if absent. |
| `static findRegister(std::string_view name)` | `std::optional<Register>` | Finds a full name or short alias; empty if absent. |

Construction starts all registers and flags at zero. Invalid enum indices passed
directly to the accessors can throw `std::out_of_range`. `findInstruction()`
returns a pointer into a static table. Its `Instruction` entries contain `name`,
`operandCount`, `registerOpcode`, and optional `immediateOpcode`.

### Compiler — `compiler/Compiler.hpp`

All three methods are `const`.

| Method | Returns | Purpose |
| --- | --- | --- |
| `compile(std::string_view sourceCode)` | `Result<std::vector<std::uint8_t>>` | Compiles text into a full program image; errors include a source line. |
| `saveBinary(const std::filesystem::path& sourcePath, std::span<const std::uint8_t> image)` | `Result<void>` | Replaces the path's extension with `.bin` and writes the image. |
| `debug(std::string_view sourceCode)` | `Result<std::string>` | Placeholder: always returns `Debug listing is not implemented`. |

For example, `compiler.saveBinary("example.asm", *image)` writes `example.bin`.
It can replace an existing binary, but refuses to overwrite the source file.

### Interpreter — `interpreter/Interpreter.hpp`

`Stack` is `std::vector<CPU::QWord>`. Both constructors are `explicit`:

```cpp
Interpreter(CPU& cpu, Stack* stack = nullptr, AddressSpace* addressSpace = nullptr);
Interpreter(Memory& memory, CPU& cpu, Stack* stack = nullptr, AddressSpace* addressSpace = nullptr);
```

The first constructor needs `loadProgram()` or a `run()` overload with an image.
The second uses `Memory` already filled by `Loader::initialize()` and sets `RIP`
to `memory.codeOffset`; it does not validate that header itself. Both borrow
the CPU, stack, and address space. Keep them alive while the interpreter uses them.
The optional pointers may be null when their features are not needed.

| Method | Returns | Purpose |
| --- | --- | --- |
| `get_CPU() const` | `const CPU&` | Gives read-only access to the attached CPU. |
| `loadProgram(const void* begin, std::size_t byteCount)` | `Result<void>` | Borrows and validates an image range; resets only `RIP`. |
| `loadProgram(std::span<const std::uint8_t> image)` | `Result<void>` | Same operation for a byte span. |
| `step()` | `Result<bool>` | Runs one instruction; `false` means end of code. |
| `run()` | `Result<void>` | Continues the loaded program until completion or an error. |
| `run(const void* begin, std::size_t byteCount)` | `Result<void>` | Loads the range, then runs it. |
| `run(std::span<const std::uint8_t> image)` | `Result<void>` | Loads the span, then runs it. |

Calling `step()` or `run()` before loading a program returns an error.

### AddressSpace — `AddressSpace.hpp`

`Access` has `ReadOnly` and `ReadWrite`; the mapping methods choose the mode.

| Method | Returns | Purpose |
| --- | --- | --- |
| `map(CPU::Address base, void* begin, std::size_t size)` | `Result<void>` | Maps writable host memory at a VM base address. |
| `mapReadOnly(CPU::Address base, const void* begin, std::size_t size)` | `Result<void>` | Maps host memory for reads only. |
| `unmap(CPU::Address base)` | `Result<void>` | Removes the region with this exact starting address; errors if absent. |
| `clear()` | `void` | Removes every mapping; leaves the host objects alive. |
| `readQWord(CPU::Address address) const` | `Result<CPU::QWord>` | Reads 8 little-endian bytes. |
| `writeQWord(CPU::Address address, CPU::QWord value)` | `Result<void>` | Validates the access, then writes 8 little-endian bytes. |

Mapping does not copy, allocate, or free the host buffer. Allocation failures
inside containers are not all converted to `Result` errors.

### Loader — `Loader.hpp`

These are namespace functions, not class methods. All take an
`image` of type `std::span<const std::uint8_t>`.

| Function | Returns | Purpose |
| --- | --- | --- |
| `Loader::howManyBytesCostData(image)` | `Result<CPU::QWord>` | Reads the first 8 bytes as the data size; does not validate the full image. |
| `Loader::findCodeOffset(image)` | `Result<CPU::Address>` | Checks the header and data bounds; returns the start of code without copying. |
| `Loader::initialize(image, Memory& memory)` | `Result<void>` | Copies a valid image into `memory.bytes`, grows the vector if needed, clears spare bytes, and sets image offsets. |

For the copy-based path, check `Loader::initialize(*image, memory)` before
constructing `Interpreter vm(memory, cpu, &stack)`. Changing `memory.bytes`
storage or reloading it requires reconnecting the interpreter to the image.

### Memory — `Memory.hpp`

| Method | Returns | Purpose |
| --- | --- | --- |
| `loadSource(const std::filesystem::path& sourcePath)` | `Result<std::string_view>` | Reads assembly text into internal storage. |
| `~Memory()` | — | Closes the source file if it is open. |

The source view lasts until the next `loadSource()` call or destruction of
`Memory`. Use a fresh `Memory` for each source file: the current implementation
keeps the stream open and does not reliably support a second load on one object.

Public fields are `bytes` (`std::vector<std::uint8_t>`), `codeOffset`, and
`imageSize` (both `CPU::Address`). Code occupies `[codeOffset, imageSize)`.

### Debug helpers

These declarations exist only when `DEBUG` is defined:

| Method | Returns | Status |
| --- | --- | --- |
| `static constexpr CPU::RegisterToString(Register reg)` | `std::string_view` | Returns a register name. |
| `static constexpr CPU::FlagToString(Flag flag)` | `std::string_view` | Returns a flag name. |
| `static constexpr CPU::OpcodeToString(Opcode opcode)` | `std::string_view` | Returns an instruction name or `UNKNOWN`. |
| `static Memory::DEBUG_Output_Binary(std::span<const std::uint8_t> image)` | `void` | Prints image bytes in hexadecimal. |
| `Interpreter::PrintCountOfInstructions(const Memory& memory)` | `void` | Declared only; no implementation. Calling it causes a link error. |

`CPU::RegisterNames` and `CPU::FlagNames` are also available under `DEBUG`.
The interpreter contains a trace of instruction addresses, source and destination
values, flags, and stack changes.

The README uses Release build commands. Select the Debug configuration to enable
these helpers and instruction tracing.

### Internal methods

These methods are private. They are listed for reading the implementation;
applications should use the public API above.

| Class | Method | Role |
| --- | --- | --- |
| `Compiler` | `static nextToken(std::string_view& remainingSource)` | Returns the next token and advances the source view. |
| `Compiler` | `static encodeInstruction(const CPU::Instruction&, std::span<const std::string_view>, std::vector<std::uint8_t>&)` | Encodes one instruction. |
| `Compiler` | `compileDebug(std::string_view sourceCode)` | `DEBUG` declaration only; not implemented. |
| `Interpreter` | `executeMemoryMov(CPU::Opcode opcode)` | Decodes and runs a memory `MOV`. |
| `Interpreter` | `executeMov(CPU::Register destination, CPU::QWord source)` | Copies into a register. |
| `Interpreter` | `executeAdd(CPU::Register destination, CPU::QWord source)` | Adds and updates flags. |
| `Interpreter` | `executeSub(CPU::Register destination, CPU::QWord source)` | Subtracts and updates flags. |
| `Interpreter` | `executeImul(CPU::Register destination, CPU::QWord source)` | Multiplies and updates overflow flags. |
| `Interpreter` | `executeDiv(CPU::Register destination, CPU::QWord source)` | Checks the divisor and divides. |
| `Interpreter` | `validateStack(const Stack* values) const` | Checks the attached stack and `RSP`. |
| `Interpreter` | `executePush(Stack* values, CPU::QWord source)` | Appends a stack value. |
| `Interpreter` | `executePop(Stack* values, CPU::Register destination)` | Removes a stack value into a register. |
| `AddressSpace` | `addRegion(CPU::Address base, const void* begin, void* writableBegin, std::size_t size, Access access)` | Validates and adds a mapping. |
| `AddressSpace` | `findQWord(CPU::Address address) const` | Finds a region containing the full 8-byte access. |

## Bytecode format

Every program image has this layout:

| Byte offset | Contents |
| --- | --- |
| `0..7` | Data section length `N`, an 8-byte little-endian unsigned integer. |
| `8` | Separator byte `00`. |
| `9..9+N-1` | Data bytes, if any. |
| `9+N` onward | Instructions, through the end of the image. |

The compiler currently emits an empty data section, so code starts at offset `9`.
`ProgramImage::dataSizeBytes` is `8`; `ProgramImage::headerSize` is `9`
(`ProgramImage.hpp`).

Each opcode and register ID takes 1 byte. Each immediate number or literal address
takes 8 bytes in little-endian order. Encoded operands follow assembly order.
In the table, `reg` is a register, `imm` is a number, and `addr` is a literal address.

| Opcode (hex) | Form | Total bytes |
| --- | --- | --- |
| `01` | `mov reg, reg` | 3 |
| `02` | `mov reg, imm` | 10 |
| `03` | `add reg, reg` | 3 |
| `04` | `add reg, imm` | 10 |
| `05` | `sub reg, reg` | 3 |
| `06` | `sub reg, imm` | 10 |
| `07` | `imul reg, reg` | 3 |
| `08` | `imul reg, imm` | 10 |
| `09` | `div reg, reg` | 3 |
| `0A` | `div reg, imm` | 10 |
| `0B` | `push reg` | 2 |
| `0C` | `push imm` | 9 |
| `0D` | `pop reg` | 2 |
| `0E` | `mov reg, [reg]` | 3 |
| `0F` | `mov reg, [addr]` | 10 |
| `10` | `mov [reg], reg` | 3 |
| `11` | `mov [reg], imm` | 10 |
| `12` | `mov [addr], reg` | 10 |
| `13` | `mov [addr], imm` | 17 |
