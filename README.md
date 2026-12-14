# Game Joy: A Game Boy Emulator in C++

A C++ Game Boy emulator with instruction-level CPU timing, graphics, audio, controls, and battery saves. Hardware timing is still being refined.

## Project Status

### Completed ✓
- **CPU Core**
  - Game Boy SM83 instruction decoding
  - CB-prefixed opcodes (all 256 extended instructions)
  - Full flag system (Zero, Subtract, Half-Carry, Carry)
  - Interrupt handling (V-Blank, LCD STAT, Timer, Serial, Joypad)
  - EI/DI interrupt control with a one-instruction EI delay
  - Stack operations (PUSH/POP)
  - All arithmetic operations (ADD, SUB, INC, DEC, etc.)
  - All bitwise operations (AND, OR, XOR, bit ops)
  - All shift/rotate operations (RLC, RRC, RL, RR, SLA, SRA, SRL)

- **Memory Management (MMU)**
  - Complete memory map implementation (0x0000-0xFFFF)
  - ROM area (0x0000-0x7FFF)
  - VRAM (0x8000-0x9FFF)
  - Work RAM (0xC000-0xDFFF) with echo (0xE000-0xFDFF)
  - External RAM (0xA000-0xBFFF)
  - OAM (0xFE00-0xFE9F)
  - I/O Registers (0xFF00-0xFF7F)
  - High RAM (0xFF80-0xFFFF)

- **Cartridge Support**
  - ROM-only cartridges
  - MBC1 ROM/RAM banking modes and upper ROM bank bits
  - MBC2 built-in nibble RAM and battery saves
  - MBC3 (with RTC support planned)
  - MBC5 nine-bit ROM banking, RAM banking, and rumble-register decoding
  - Header parsing and validation
  - ROM and RAM banking
  - Battery-backed RAM loading, periodic saves, and shutdown saves

- **Audio**
  - Pulse, wave, and noise channels with SDL3 stereo playback

- **Peripherals**
  - **Timer**: TAC/TIMA/TMA registers with falling-edge detection
  - **Joypad**: Button input interface (D-Pad and action buttons)
  - **PPU** (Partial): 
    - LCD control registers (LCDC, STAT, etc.)
    - Scanline rendering pipeline (OAM search, pixel transfer, H-Blank, V-Blank)
    - Background and window tile rendering
    - 8×8/8×16 sprites, palettes, flips, and DMG priority
    - OAM DMA transfers (one byte per four CPU clocks)
    - Palette support (BGP, OBP0, OBP1)

### In Progress 🔄
- Audio hardware edge cases and waveform accuracy
- Graphics timing accuracy and memory-access restrictions
- Serial communication interface
- Real-time clock (RTC) in MBC3 cartridges

### Planned 📋
- HDMA transfers
- Double-speed mode (CGB)
- Full game compatibility testing

## Building

### Windows desktop build (Visual Studio)

Install Visual Studio 2022 (Community or Build Tools) with **Desktop development with C++**, including the Windows SDK and C++ CMake tools. Install Git for Windows as well. Open **Developer PowerShell for VS 2022** in this repository's Windows folder (not the WSL terminal), then run:

```powershell
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64 -DGB_FETCH_SDL=ON
cmake --build build/windows --config Release --parallel
ctest --test-dir build/windows -C Release --output-on-failure
cmake --install build/windows --config Release --prefix dist/GameBoyEmulator
```

The first configure downloads SDL 3.2.10 from its official repository; internet access is required. The build uses SDL's [CMake integration](https://wiki.libsdl.org/SDL3/README-cmake) and [Windows entry point](https://wiki.libsdl.org/SDL3/README-windows).

Double-click **`dist/GameBoyEmulator/emulator.exe`**, then choose a `.gb` ROM in the file picker. Cancel closes the app. You can also drag a ROM onto the executable or pass its path as a command-line argument. Keep `SDL3.dll` beside `emulator.exe`; distribute the whole folder, including the licenses. The default build embeds the MSVC runtime. ROMs and saves are not packaged.

Battery saves remain beside the selected ROM, so keep ROMs in a writable folder. Windows file paths with spaces and Unicode characters are supported. Errors appear in a dialog for the Windows graphical executable. For command-line diagnostics or automated runs, use `build/windows/Release/emulator-headless.exe` with `--headless` and an explicit ROM path.

The **Windows build** GitHub Actions workflow builds, tests, and uploads a `GameBoyEmulator-Windows-x64` artifact on pushes and pull requests. Once the workflow succeeds, download its artifact from the Actions page and extract it before launching. This workflow does not publish a release.

### CMake on Linux / headless builds

With CMake 3.24+ and SDL3 development files installed:

```bash
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release -DGB_FETCH_SDL=OFF
cmake --build build/linux --parallel
ctest --test-dir build/linux --output-on-failure
```

Use `-DGB_BUILD_GUI=OFF` to build without SDL. The original Makefile commands below are still supported. Graphical launches without a ROM now open a file picker; headless launches require a ROM or `--test-pattern`.

### Linux/WSL requirements
- C++17 compiler and Make
- Linux/WSL; a working graphical session (such as WSLg) for the window
- SDL3 development files and pkg-config for the graphical build

On Ubuntu versions that provide SDL3:
```bash
sudo apt-get install build-essential libsdl3-dev pkg-config
make
./emulator 'Tetris (JUE) (V1.1) [!].gb'
```

If your distribution does not package SDL3, install it using the
[official SDL instructions](https://wiki.libsdl.org/SDL3/Installation).
The display uses the SDL3 API, not SDL2.

The window displays the 160×144 framebuffer at 4× size initially. Resize the
window as needed; Escape or closing the window exits. Emulation is paced to
approximately 59.73 host frames per second. Keyboard input is connected. Click the emulator window to give it focus.

| Keyboard | Game Boy |
| --- | --- |
| Arrow keys | D-pad |
| Z | A |
| X | B |
| Enter | Start |
| Backspace | Select |
| Escape | Close emulator |

Z/X use physical key positions. Keys stay pressed until released; switching
away from the window releases all buttons. Audio is enabled by default; full
game compatibility remains unfinished. Tetris and Pokémon Red reach their title screens; press
Enter to advance, then use Z to confirm choices. Full gameplay has not been verified. Battery-backed cartridge RAM is saved
automatically as described below.

### Graphics smoke test (no ROM needed)
```bash
./emulator --test-pattern
```
Expect repeating white, light-gray, dark-gray, and black vertical stripes.

### Headless build and frame capture
No SDL dependency is required for this build:
```bash
make headless
./emulator-headless --headless --test-pattern --frames 1 --screenshot pattern.ppm
./emulator-headless --headless 'Tetris (JUE) (V1.1) [!].gb' --frames 120 --screenshot tetris.ppm
```

`--frames N` limits execution to N host intervals of 70,224 CPU clock cycles,
including when the emulated LCD is disabled. Headless mode defaults to 60 such
intervals. `--screenshot` saves the final framebuffer as a binary PPM image.
The normal graphical run continues until you close it. Use `--help` for options.

### Audio
The graphical build plays 48 kHz stereo audio through SDL3 by default:
```bash
./emulator 'Tetris (JUE) (V1.1) [!].gb'
./emulator 'Pokemon Red.gb'
```
Use `--mute` to disable playback. Headless mode never opens an audio device.
If the device cannot be opened or audio submission fails, the emulator reports
the error and continues muted. Use your operating system's volume controls;
the mixer applies conservative gain.

Implemented: two pulse channels with duty cycles and envelopes, channel 1
frequency sweep, the 32-sample wave channel, 15/7-bit noise, length counters,
NR50 volume and NR51 stereo routing, NR52 power/status, and wave RAM. The APU
runs from CPU clock cycles, including HALT; its 512 Hz sequencer follows the
divider and DIV resets. Samples use clock-interval averaging and a simple
DC-removal filter. The playback queue is bounded to limit stale audio after
host stalls.

This is an initial DMG audio implementation, not a cycle-exact reproduction.
Active wave-RAM access/corruption quirks, envelope write glitches, exact analog
DAC/filter behavior, and CGB-specific behavior remain simplified. CPU register
writes still occur at instruction boundaries. Game smoke tests verify nonzero,
finite audio with all four channels used; host-speaker listening is not covered
by automated tests. See [Pan Docs audio registers](https://gbdev.io/pandocs/Audio_Registers.html)
for the hardware reference.

`make test` includes audio pitch/sample-rate and channel tests.
`make test-audio-sdl` exercises the output stream with SDL's dummy audio driver.

### Cartridge banking
Supported controllers are ROM-only/ROM+RAM, standard MBC1, MBC2, MBC3 (RAM/ROM
only), and MBC5, including their battery variants.

- MBC1 implements both modes, bank-zero remapping, upper ROM bits, and four RAM
  banks on standard small-ROM/32 KiB RAM cartridges.
- MBC2 decodes address bit 8 for control writes and mirrors its 512 nibbles of
  internal RAM throughout A000–BFFF; RAM reads return high bits set.
- MBC5 supports all 512 ROM banks, including bank zero. Low/high ROM bank
  writes preserve the other register. Rumble variants separate the motor bit
  from the three RAM bank bits; host-controller vibration is not implemented.
- Unconnected address bits mirror smaller ROM/RAM chips instead of selecting
  the last bank. MBC3 RTC/unsupported selectors return FF and ignore writes,
  rather than aliasing SRAM.

Unsupported controller types and truncated ROM images produce explicit load
errors. MBC1M multicarts, MBC30 extensions, and MBC3 RTC are not implemented.
Unusual non-power-of-two ROM board wiring is not modeled; unmapped banks return
FF. Header checksum validation is still pending. `make test` includes synthetic
bank-signature and battery-save tests, without commercial ROM dependencies.

### Battery saves
Use the game's own SAVE command first (for example, SAVE in Pokémon's menu).
Battery-backed cartridge RAM is restored automatically on launch from a raw
`.sav` file next to the ROM: `Pokemon Red.gb` uses `Pokemon Red.sav`.

Changed RAM is written every 300 emulated frames (about five seconds), when
you close the window or press Escape, and on Ctrl+C/SIGTERM. Headless runs
also save when their frame limit is reached. These are cartridge saves, not
snapshots of the CPU or the current screen. Games without battery-backed RAM
(such as Tetris) do not create save files.

Saves contain all allocated RAM banks. Writes go to a unique temporary file
in the same directory, then replace the old save after a successful write and
flush. Save failures are reported; malformed or unreadable existing saves
stop ROM loading instead of being overwritten. The ROM directory must be
writable. Save files and temporary save files are ignored by Git.

MBC2 saves contain 512 bytes, one RAM nibble in the low four bits of each byte.
RTC state is not persisted. Avoid running two instances with the same ROM/save path at once.
A forced kill can lose changes since the last periodic save.

### CPU HALT and interrupt timing
HALT pauses instruction fetches while the emulator continues advancing the
PPU, timer, and DMA in four-clock steps. Enabled pending interrupts wake the
CPU; IME determines whether it services the interrupt or resumes execution.
The DMG HALT bug and EI/HALT interaction are modeled. EI enables interrupts
after the next instruction, DI cancels a pending enable, and RETI enables
interrupts immediately. `make test` includes wakeup and peripheral-clock tests.
Instruction-internal interrupt sampling and STOP remain simplified.

### Timer integration
The CPU clock advances DIV and TIMA after each instruction. FF04–FF07 are
mapped to the timer, and overflow requests the timer interrupt in IF. DIV
continues counting when TIMA is disabled, so games can use it for randomness.
A scripted Tetris run reproduced only square pieces without the timer and all
seven piece types with it connected.

The timer models selectable frequencies, DIV/TAC falling-edge ticks, a
four-clock overflow reload delay, and cancellation by a TIMA write during that
delay. CPU bus accesses still happen at instruction boundaries; exact writes
during the reload cycle and STOP behavior are not yet modeled.

### Graphics implementation
The CPU's elapsed clock cycles advance the PPU; MMU graphics register accesses
are forwarded to it. VBlank and STAT requests set the CPU interrupt flags.
The background renderer supports scrolling, both tile maps, signed/unsigned
tile addressing, and the DMG background palette. The window uses its own tile
map and line counter. Sprites support both sizes, flipping, transparency,
palettes, the ten-per-line limit, and DMG overlap/background priority. Writes
to FF46 start a 160-byte OAM DMA transfer, advanced by CPU clock cycles.
Timing currently uses fixed
80/172/204-dot visible-line phases and ten VBlank lines; variable pixel-transfer
timing, exact window-trigger quirks, CPU VRAM/OAM access restrictions, and DMA
bus restrictions/startup timing are not yet implemented.

## Testing

Run the regression suites with `make test`. Use `make test-input-sdl` to
exercise real SDL keyboard events with the dummy video driver. Input tests
cover all buttons, row selection, simultaneous inputs, interrupts, key repeat,
and focus loss. It checks tile decoding,
register mapping, scanline/frame timing, LCD disable behavior, and STAT edges.
It also checks nested CALL/RET, taken and untaken conditional returns, RETI,
and released joypad reads. Pokémon regression tests exhaustively check CP
flags and exercise DMA timing/restarts, sprite transparency/priority/flipping,
and window positioning/line counting. Timer tests check DIV, all four clock
selections, register-write edges, delayed reload/cancellation, and CPU timer
interrupt delivery.

Test suites are also provided for individual components:

```bash
# Test CPU opcodes
g++ -std=c++17 test_opcodes.cpp CPU.cpp Cartridge.cpp MMU.cpp PPU.cpp Joypad.cpp Timer.cpp APU.cpp -o test_opcodes
./test_opcodes

# Test CB-prefixed opcodes
g++ -std=c++17 test_cb_opcodes.cpp CPU.cpp Cartridge.cpp MMU.cpp PPU.cpp Joypad.cpp Timer.cpp APU.cpp -o test_cb_opcodes
./test_cb_opcodes

# Test interrupt system
g++ -std=c++17 test_interrupts.cpp CPU.cpp Cartridge.cpp MMU.cpp PPU.cpp Joypad.cpp Timer.cpp APU.cpp -o test_interrupts
./test_interrupts

# Test timer
g++ -std=c++17 test_timer.cpp Timer.cpp -o test_timer
./test_timer

# Test joypad
g++ -std=c++17 test_joypad.cpp Joypad.cpp -o test_joypad
./test_joypad

# Test ROM loading
g++ -std=c++17 test_rom_loading.cpp MMU.cpp Cartridge.cpp PPU.cpp Joypad.cpp Timer.cpp APU.cpp -o test_rom_loading
./test_rom_loading
```

## Project Structure

```
gb_emulatorproj/
├── CPU.cpp/h          # SM83 CPU core with instruction set
├── MMU.cpp/h          # Memory management unit
├── Cartridge.cpp/h    # Cartridge/ROM loading and banking
├── PPU.cpp/h          # Graphics processor (partial)
├── Timer.cpp/h        # Timer hardware
├── Joypad.cpp/h       # Input handling
├── main.cpp           # Emulator entry point
├── test_*.cpp         # Test suites for each component
└── README.md          # This file
```

## Architecture Notes

### CPU Implementation
- SM83 instruction decode and execution
- Proper flag handling for all arithmetic operations
- Support for all addressing modes
- Instruction-level timing; hardware edge cases remain

### Memory Model
- Linear 16-bit address space
- Proper memory banking for cartridge support
- I/O register mapping for hardware peripherals

### Interrupt System
- Five interrupt types with priority handling
- Interrupt Master Enable (IME) flag
- EI takes effect after the following instruction completes
- Signed SP arithmetic, POP AF flag masking, and BCD adjustment have focused regression tests
- Normal DMG STOP consumes its padding byte, resets DIV, and pauses hardware clocks until a selected joypad input is pressed

## Known Limitations
- Graphics timing and bus-access restrictions are simplified
- STOP uses instruction-level timing; unusual STOP entry conditions and CGB speed switching are not modeled
- Audio hardware quirks and analog filtering are simplified
- Limited game compatibility (mainly CPU-focused)
- No save state support

## Future Improvements
- Complete graphics pipeline
- Serial port emulation
- Save/load game state
- Debug interface/debugger
- Performance optimization
- Support for Game Boy Color (CGB) extensions

## License
MIT License - See [LICENSE](LICENSE) file for details

This project is free to use, modify, and distribute. See the LICENSE file for full terms.

## References
- [Pan Docs](https://gbdev.io/pandocs/) - Game Boy technical reference
- [Opcode reference](https://www.pastraiser.com/cpu/gameboy/gameboy_opcodes.html)
- [Hardware specifications](https://github.com/gbdev/hardware.json)
