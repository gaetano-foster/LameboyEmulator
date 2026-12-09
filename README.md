# Lameboy Emulator

*Like a GameBoy, but really lame.*

Lameboy is a custom 8-bit game console built around a virtual CPU and a 16x16 monochrome display. This repository contains a Windows emulator written in C and HAMAD, a two-pass assembler written in C++ for the Lameboy instruction set.

The emulator allows programs to be developed and tested on a PC before running them on the Arduino-based console. Lameboy uses its own instruction set and ROM format; it does not run Nintendo Game Boy ROMs.

## Architecture

| Component | Specification |
| :--- | :--- |
| General-purpose registers | 16 x 8-bit (`R0` through `R15`) |
| Program counter | 16-bit |
| Status register | Zero (`Z`) and carry/borrow (`C`) flags |
| RAM | 256 bytes |
| Program memory | Up to 65,535 bytes of read-only bytecode |
| Call stack | 16 x 16-bit return addresses |
| Display | 16x16 pixels, monochrome |
| Framebuffer | 32 bytes, 1 bit per pixel |
| Controller input | 8-bit button mask |
| Random number generator | 16-bit xorshift |
| Instruction set | 49 instructions |

The emulator renders the framebuffer directly in the Windows console using `@` for lit pixels and `.` for unlit pixels. The host polls the keyboard, executes bytecode until `YIELD`, and updates the display. A 100 ms delay follows each display update.

## HAMAD assembler

HAMAD translates assembly source into raw bytecode (`.rom`) executable by the Lameboy virtual machine. It resolves labels in its first pass and encodes instructions in its second pass.

The assembler supports:

- Decimal and hexadecimal literals.
- Labels prefixed with `@`.
- Named constants and register aliases through `EQU`.
- Semicolon-delimited comments.
- Line-numbered assembly errors.

### Instruction set

| Category | Instructions |
| :--- | :--- |
| CPU control | `HALT`, `NOP`, `YIELD` |
| Data movement | `LDI`, `MOV` |
| Arithmetic | `ADD`, `SUB`, `MUL`, `DIV`, `MOD`, `INC`, `DEC` |
| Bitwise operations | `AND`, `OR`, `XOR`, `NOT`, `SHL`, `SHR` |
| Control flow | `CMP`, `JMP`, `JE`, `JNE`, `JLT`, `JLE`, `JGT`, `JGE` |
| Memory access | `LD`, `ST`, `LDA`, `STA` |
| Immediate operations | `ADDI`, `SUBI`, `MULI`, `DIVI`, `MODI`, `ANDI`, `ORI`, `XORI`, `SHLI`, `SHRI`, `CMPI` |
| Graphics | `ON`, `OFF`, `CLR`, `PR` |
| Controller input | `IN` |
| Random numbers | `RNG` |
| Subroutines | `CALL`, `RET` |

Instructions occupy one to three bytes. Two-register operands are packed into a single byte, and jump and call addresses are encoded as 16-bit little-endian values. See [`isa.h`](LameboyEmulator/isa.h) for opcode definitions.

### Example program

The following program moves a single pixel across the center row of the display, wrapping around when it reaches the right edge.

```asm
EQU X, R0
EQU Y, R1

LDI X, 0
LDI Y, 8

@LOOP
    CLR
    ON X, Y
    YIELD
    INC X
    ANDI X, 0x0F
    JMP @LOOP
```

## Building

Requires Windows and Visual Studio 2022 with the Desktop development with C++ workload installed. The emulator uses the Win32 API directly and has no third-party dependencies.

Clone the repository:

```sh
git clone https://github.com/gaetano-foster/LameboyEmulator.git
cd LameboyEmulator
```

### Command line

Open the x64 Native Tools Command Prompt for VS 2022 in the repository root and run:

```bat
cl /nologo /EHsc /I LameboyEmulator HAMAD\assembler.cpp /FeHAMAD.exe
cl /nologo LameboyEmulator\main.c user32.lib /FeLameboyEmulator.exe
```

### Visual Studio

Open `LameboyEmulator.sln`, select the `Release | x64` configuration, and build the solution. HAMAD uses the shared instruction definitions in `LameboyEmulator/isa.h`. If needed, set its additional include directory to `$(SolutionDir)LameboyEmulator`.

## Usage

Save the example program as `example.asm`. From the directory containing both executables, assemble and run it:

```bat
HAMAD.exe example.asm example.rom
LameboyEmulator.exe example.rom
```

If the output path is omitted, HAMAD writes to `game.rom`. The emulator also loads `game.rom` by default.

### Controls

Programs read the current keyboard state using `IN`. Each of the eight supported keys occupies a separate bit in the input register.

| Key | Bit mask |
| :--- | :--- |
| W | `0x01` |
| A | `0x02` |
| S | `0x04` |
| D | `0x08` |
| Up arrow | `0x10` |
| Left arrow | `0x20` |
| Down arrow | `0x40` |
| Right arrow | `0x80` |

The behavior assigned to each key is determined by the running program. Multiple keys can be held simultaneously.

## Repository structure

```text
LameboyEmulator/
|-- HAMAD/
|   |-- assembler.cpp          # Two-pass assembler
|   `-- HAMAD.vcxproj
|-- LameboyEmulator/
|   |-- main.c                 # Virtual CPU, VM and Windows host
|   |-- isa.h                  # Shared opcode definitions
|   `-- LameboyEmulator.vcxproj
|-- LameboyEmulator.sln
`-- LICENSE.txt
```

## Snake Demo

[![Watch the video](https://youtube.com)](https://youtu.be/GXzZOWg9E8w?si=lB7wb-In7bxfy8u4&t=15)

## License

Distributed under the [MIT License](LICENSE.txt).
