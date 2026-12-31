# VM4

[Русский](README.md) · English

VM4 compiles simple assembly into bytecode and runs it inside an application.
VM4 has its own instruction set and bytecode format.

**[VM guide →](VM.md)** — C++ integration, examples, and every API method.
The guide is written in English.

## What works today

- Nine 64-bit registers and four flags: `CF`, `ZF`, `SF`, `OF`.
- Compiling text into bytes and saving it as a `.bin` file.
- Running from a vector, an array, or another buffer using a pointer and size.
- Running one instruction with `step()` or a program with `run()`.
- A stack stored in a caller-owned `std::vector<CPU::QWord>`.
- Reading and changing application memory through `AddressSpace`.

| Instruction | Action |
| --- | --- |
| `MOV` | Copies a value between registers or between a register and memory; also stores a number. |
| `ADD`, `SUB` | Add and subtract. |
| `IMUL` | Multiplies signed integers. |
| `DIV` | Divides unsigned integers and keeps the integer quotient. |
| `PUSH`, `POP` | Put a value on the stack and take it off. |

All values and memory accesses are **8 bytes** wide.
Only `MOV` supports memory operands for now. Comparisons, conditional jumps,
labels, and assembly variable declarations are not implemented yet.

## Example program

Create `example.asm`:

```asm
mov RAX, 16
add RAX, 8
push RAX
pop RBX
imul RBX, 2
```

After execution, `RAX = 24`, `RBX = 48`, and the stack is empty.
Instruction and register names are case-insensitive.
Comments start with `;`.

## Build and run

The current target is Windows x64 with MSVC. You need CMake **4.3+**, Ninja,
and a compiler that supports C++26 mode. (tested only with MSVC)

```powershell
cmake -S . -B out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build/release
ctest --test-dir out/build/release --output-on-failure
```

Compile and run the example:

```powershell
.\out\build\release\VM4.exe .\example.asm
```

The application saves `example.bin`, runs the program, and waits for Enter.
Without an argument, it reads `VM4.asm` from the current directory.
Release builds do not print register values; C++ code can read them
through `CPU::readRegister()`.

## Change application variables

`AddressSpace` connects a VM address to memory supplied by the application.
For example, if a variable named `value` is mapped at address `4096`,
and `RBX` contains that address:

```asm
mov RAX, [RBX]   ; read value
add RAX, 8       ; change the copy in the register
mov [RBX], RAX   ; write the result to the original variable
```

The ready-to-run [C++ example](examples/hostVariables.cpp) changes a variable from `16` to `24`:

```powershell
.\out\build\release\hostVariablesExample.exe
```

```text
Before VM: 16
After VM: 24
RAX result: 24
```

## Documentation and code

| File or directory | Contents |
| --- | --- |
| [VM.md](VM.md) | Usage guide, instructions, flags, and the complete method reference. In English. |
| [DEV.md](DEV.md) | The author's notes and ideas; some sections describe plans. |
| [src/](src/) | CPU, compiler, interpreter, loader, and memory access. |
| [examples/](examples/) | Examples of embedding the VM. |
| [tests/](tests/) | Checks for instructions, flags, stack, loading, and application memory. |
