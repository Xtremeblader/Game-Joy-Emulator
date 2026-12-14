#include "Cartridge.h"
#include <fstream>
#include <iostream>
#include <iomanip>
#include <filesystem>
#include <cerrno>
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif
#include <cstdio>

bool Cartridge::loadFromFile(const std::string& filepath){
    if(!saveBattery()) return false;
    save_ready = false;
    ram_dirty = false;
    ram_data.clear();
    rom_data.clear();
    rom_banks = ram_size = 0;
    has_ram = has_battery = ram_enabled = false;
    type = ROM_ONLY;
    title.clear();
    std::ifstream file(std::filesystem::u8path(filepath), std::ios::binary);
    if(!file.is_open()){
        std::cerr << "Failed to open ROM: " << filepath << std::endl;
        return false;
    }
    
    // Read entire file
    file.seekg(0, std::ios::end);
    auto end = file.tellg();
    if(end < 0x150 || end > 8 * 1024 * 1024){
        std::cerr << "Invalid ROM file size: " << filepath << '\n';
        return false;
    }
    size_t file_size = static_cast<size_t>(end);
    file.seekg(0, std::ios::beg);
    
    rom_data.resize(file_size);
    if(!file.read(reinterpret_cast<char*>(rom_data.data()), file_size)){
        std::cerr << "Failed to read complete ROM: " << filepath << '\n';
        return false;
    }
    file.close();
    
    if(rom_data.size() < 0x150){
        std::cerr << "ROM too small(not a valid Game Boy ROM)" << std::endl;
        return false;
    }
    
    // Parse cartridge header(0x100-0x150)
    // Title is at 0x134-0x143(10 bytes) or 0x134-0x142 for CGB games
    title.clear();
    for(int i = 0x134; i < 0x144; i++){
        char c = static_cast<char>(rom_data[i]);
        if(c < 32 || c > 126) break;  // Stop at non-printable
        title += c;
    }
    
    // Cartridge type at 0x147
    uint8_t type_byte = rom_data[0x147];
    type = parseCartridgeType(type_byte);
    if(type != ROM_ONLY && type != ROM_RAM && type != ROM_RAM_BATTERY &&
       !isMBC1() && !isMBC2() && !isMBC3() && !isMBC5()){
        std::cerr << "Unsupported cartridge controller: " << static_cast<int>(type_byte) << '\n';
        return false;
    }
    
    // ROM size at 0x148(in 16KB banks)
    uint8_t rom_size_byte = rom_data[0x148];
    rom_banks = parseRomSize(rom_size_byte);
    if(!rom_banks || rom_data.size() < static_cast<size_t>(rom_banks) * 0x4000){
        std::cerr << "Invalid ROM size code or truncated cartridge image\n";
        return false;
    }
    
    // RAM size at 0x149
    uint8_t ram_size_byte = rom_data[0x149];
    RamSize parsed_ram = parseRamSize(ram_size_byte);
    ram_size = static_cast<int>(parsed_ram);
    
    // Determine if it has battery
    has_battery = (type_byte == 0x03 || type_byte == 0x06 || type_byte == 0x09 || 
                   type_byte == 0x0F || type_byte == 0x10 || type_byte == 0x13 ||
                   type_byte == 0x1B || type_byte == 0x1E);
    
    has_ram = (type_byte == 0x02 || type_byte == 0x03 || type_byte == 0x08 || type_byte == 0x09 ||
               type_byte == 0x0C || type_byte == 0x0D || type_byte == 0x10 || type_byte == 0x12 ||
               type_byte == 0x13 || type_byte == 0x1A || type_byte == 0x1B || type_byte == 0x1D || type_byte == 0x1E);
    
    if(isMBC2()){
        // MBC2 has 512 built-in nibbles; the header RAM size is ignored.
        has_ram = true;
        ram_size = 512;
    }

    // Allocate RAM
    if(has_ram && ram_size > 0){
        ram_data.resize(ram_size, 0);
    }
    
    // Initialize banking
    current_rom_bank = 1;
    current_ram_bank = 0;
    mbc1_upper = 0;
    mbc1_mode = false;
    rumble_active = false;
    ram_enabled = type == ROM_RAM || type == ROM_RAM_BATTERY;
    std::error_code path_error;
    auto rom_path = std::filesystem::absolute(std::filesystem::u8path(filepath), path_error);
    if(path_error){ std::cerr << "Cannot resolve ROM path: " << path_error.message() << '\n'; return false; }
    auto battery_path = rom_path;
    battery_path.replace_extension(".sav");
    if(battery_path == rom_path) battery_path += ".sav";
    save_path = battery_path.u8string();
    if(!loadBattery()) return false;

    
    // Print info
    std::cout << "==== Cartridge Loaded ====" << std::endl;
    std::cout << "Title: " << title << std::endl;
    std::cout << "Type: 0x" << std::hex << std::setfill('0') << std::setw(2) << (int)type_byte << std::dec << " ";
    
    switch(type){
        case ROM_ONLY: std::cout << "(ROM only)"; break;
        case MBC1: std::cout << "(MBC1)"; break;
        case MBC1_RAM: std::cout << "(MBC1+RAM)"; break;
        case MBC1_RAM_BATTERY: std::cout << "(MBC1+RAM+Battery)"; break;
        case MBC2: std::cout << "(MBC2)"; break;
        case MBC2_BATTERY: std::cout << "(MBC2+Battery)"; break;
        case MBC3: std::cout << "(MBC3)"; break;
        case MBC3_RAM: std::cout << "(MBC3+RAM)"; break;
        case MBC3_RAM_BATTERY: std::cout << "(MBC3+RAM+Battery)"; break;
        case MBC5: std::cout << "(MBC5)"; break;
        case MBC5_RAM: std::cout << "(MBC5+RAM)"; break;
        case MBC5_RAM_BATTERY: std::cout << "(MBC5+RAM+Battery)"; break;
        default: std::cout << (isMBC3() ? "(MBC3+RTC)" : isMBC5() ? "(MBC5+Rumble)" : "(ROM+RAM)"); break;
    }
    std::cout << std::endl;
    
    std::cout << "ROM: " << rom_banks << " banks(" << (rom_banks * 16) << "KB)" << std::endl;
    if(has_ram){
        std::cout << "RAM: " << ram_size << " bytes" << std::endl;
    }
    if(has_battery){
        std::cout << "Battery: Yes" << std::endl;
    }
    std::cout << "=========================" << std::endl;
    
    return true;
}

Cartridge::CartridgeType Cartridge::parseCartridgeType(uint8_t type_byte){
    return static_cast<CartridgeType>(type_byte);
}

int Cartridge::parseRomSize(uint8_t rom_size_byte){
    // Each bank is 16KB
    switch(rom_size_byte){
        case 0x00: return 2;      // 32KB
        case 0x01: return 4;      // 64KB
        case 0x02: return 8;      // 128KB
        case 0x03: return 16;     // 256KB
        case 0x04: return 32;     // 512KB
        case 0x05: return 64;     // 1MB
        case 0x06: return 128;    // 2MB
        case 0x07: return 256;    // 4MB
        case 0x08: return 512;    // 8MB
        case 0x52: return 72;     // 1.1MB 
        case 0x53: return 80;     // 1.2MB 
        case 0x54: return 96;     // 1.5MB
        default: return 0;
    }
}

Cartridge::RamSize Cartridge::parseRamSize(uint8_t ram_size_byte){
    switch(ram_size_byte){
        case 0x00: return RAM_NONE;
        case 0x01: return RAM_2KB;
        case 0x02: return RAM_8KB;
        case 0x03: return RAM_32KB;
        case 0x04: return RAM_128KB;
        case 0x05: return RAM_64KB;
        default: return RAM_NONE;
    }
}

bool Cartridge::isMBC1() const { return type >= MBC1 && type <= MBC1_RAM_BATTERY; }
bool Cartridge::isMBC2() const { return type == MBC2 || type == MBC2_BATTERY; }
bool Cartridge::isMBC3() const { return type >= MBC3_TIMER_BATTERY && type <= MBC3_RAM_BATTERY; }
bool Cartridge::isMBC5() const { return type >= MBC5 && type <= MBC5_RUMBLE_RAM_BATTERY; }
bool Cartridge::hasRumble() const { return type >= MBC5_RUMBLE && type <= MBC5_RUMBLE_RAM_BATTERY; }

int Cartridge::maskRomBank(int bank) const {
    // Unconnected upper address lines are ignored, rather than clamping to the
    // final bank. For non-power-of-two images, unmapped holes return FF.
    int lines = 1;
    while(lines < rom_banks) lines <<= 1;
    return bank & (lines - 1);
}

int Cartridge::getCurrentRomBank() const {
    int bank = current_rom_bank;
    if(isMBC1()) bank |= mbc1_upper << 5;
    if(type == ROM_ONLY || type == ROM_RAM || type == ROM_RAM_BATTERY) bank = 1;
    return maskRomBank(bank);
}

int Cartridge::getCurrentRamBank() const {
    int bank = isMBC1() ? (mbc1_mode ? mbc1_upper : 0) : current_ram_bank;
    if(isMBC3() && bank > 3) return bank; // RTC/unimplemented selectors aren't SRAM.
    int banks = (ram_size + 0x1FFF) / 0x2000;
    return banks ? bank & (banks - 1) : 0;
}

uint8_t Cartridge::readRomByte(uint16_t address) const {
    if(address >= 0x8000 || rom_banks == 0) return 0xFF;
    int bank = address < 0x4000 ?
        (isMBC1() && mbc1_mode ? maskRomBank(mbc1_upper << 5) : 0) : getCurrentRomBank();
    size_t offset = static_cast<size_t>(bank) * 0x4000 + (address & 0x3FFF);
    return bank < rom_banks && offset < rom_data.size() ? rom_data[offset] : 0xFF;
}

void Cartridge::writeRomByte(uint16_t address, uint8_t value){
    if(address >= 0x8000 || type == ROM_ONLY || type == ROM_RAM || type == ROM_RAM_BATTERY) return;
    if(isMBC2()){
        if(address < 0x4000){
            if(address & 0x100) setRomBank(value);
            else ram_enabled = (value & 15) == 10;
        }
        return;
    }
    if(address < 0x2000){ ram_enabled = (value & 15) == 10; return; }
    if(isMBC1()){
        if(address < 0x4000) setRomBank(value);
        else if(address < 0x6000) mbc1_upper = value & 3;
        else mbc1_mode = value & 1;
    } else if(isMBC3()){
        if(address < 0x4000) setRomBank(value);
        else if(address < 0x6000) setRamBank(value);
        // RTC latching is not implemented. RTC selections never alias SRAM.
    } else if(isMBC5()){
        if(address < 0x3000) setRomBank((current_rom_bank & 0x100) | value);
        else if(address < 0x4000) setRomBank((current_rom_bank & 0xFF) | ((value & 1) << 8));
        else if(address < 0x6000){
            rumble_active = hasRumble() && (value & 8);
            setRamBank(value);
        }
    }
}

int Cartridge::ramOffset(uint16_t address) const {
    if(!ram_enabled || ram_data.empty() || address < 0xA000 || address >= 0xC000) return -1;
    if(isMBC2()) return address & 0x1FF;
    if(isMBC3() && current_ram_bank > 3) return -1;
    int offset = getCurrentRamBank() * 0x2000 + (address - 0xA000);
    // Small RAM chips mirror the unconnected address bits within the window.
    return offset & (ram_size - 1);
}

uint8_t Cartridge::readRamByte(uint16_t address) const {
    int offset = ramOffset(address);
    if(offset < 0) return 0xFF;
    return isMBC2() ? 0xF0 | (ram_data[offset] & 15) : ram_data[offset];
}

void Cartridge::writeRamByte(uint16_t address, uint8_t value){
    int offset = ramOffset(address);
    if(offset < 0) return;
    if(isMBC2()) value &= 15;
    if(ram_data[offset] != value){
        ram_data[offset] = value;
        ram_dirty = true;
    }
}

void Cartridge::setRomBank(int bank){
    if(isMBC1()) bank &= 31;
    else if(isMBC2()) bank &= 15;
    else if(isMBC3()) bank &= 127;
    else if(isMBC5()) bank &= 511;
    else return;
    if(!isMBC5() && bank == 0) bank = 1;
    current_rom_bank = bank;
}

void Cartridge::setRamBank(int bank){
    if(isMBC1()) mbc1_upper = bank & 3;
    else if(isMBC3()) current_ram_bank = bank & 255;
    else if(isMBC5()) current_ram_bank = bank & (hasRumble() ? 7 : 15);
}

bool Cartridge::validateChecksum(){
    // TODO: Implement checksum validation
    return true;
}

Cartridge::~Cartridge(){
    saveBattery();
}

bool Cartridge::loadBattery(){
    if(!has_battery || ram_data.empty()) return true;
    std::error_code error;
    bool exists = std::filesystem::exists(std::filesystem::u8path(save_path), error);
    if(error){
        std::cerr << "Cannot inspect save " << save_path << ": " << error.message() << '\n';
        return false;
    }
    if(exists){
        auto size = std::filesystem::file_size(std::filesystem::u8path(save_path), error);
        if(error || size != ram_data.size()){
            std::cerr << "Cannot load save " << save_path << ": expected "
                      << ram_data.size() << " bytes. Existing save left unchanged.\n";
            return false;
        }
        std::ifstream input(std::filesystem::u8path(save_path), std::ios::binary);
        if(!input.read(reinterpret_cast<char*>(ram_data.data()), ram_data.size())){
            std::cerr << "Cannot read save: " << save_path << '\n';
            return false;
        }
        std::cout << "Loaded battery save: " << save_path << '\n';
    }
    save_ready = true;
    return true;
}

bool Cartridge::saveBattery(){
    if(!save_ready || !ram_dirty) return true;
    // Unique temporary file in the same directory: a failed write never truncates
    // the previous save, and rename replaces it only after the full write succeeds.
#ifdef _WIN32
    auto destination = std::filesystem::u8path(save_path);
    std::filesystem::path temporary;
    HANDLE file = INVALID_HANDLE_VALUE;
    for(unsigned attempt = 0; attempt < 100; ++attempt){
        temporary = destination;
        temporary += L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(attempt);
        file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
        if(file != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) break;
    }
    if(file == INVALID_HANDLE_VALUE){
        std::cerr << "Cannot create battery save: " << save_path << " (Windows error " << GetLastError() << ")\n";
        return false;
    }
    DWORD written = 0;
    bool ok = WriteFile(file, ram_data.data(), static_cast<DWORD>(ram_data.size()), &written, nullptr)
              && written == ram_data.size();
    if(ok && !FlushFileBuffers(file)) ok = false;
    if(!CloseHandle(file)) ok = false;
    if(ok && !MoveFileExW(temporary.c_str(), destination.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = false;
    if(!ok){
        std::cerr << "Failed to write battery save: " << save_path << ". Previous save left unchanged.\n";
        DeleteFileW(temporary.c_str());
        return false;
    }
#else
    std::string pattern = save_path + ".tmp.XXXXXX";
    std::vector<char> name(pattern.begin(), pattern.end());
    name.push_back('\0');
    int fd = mkstemp(name.data());
    if(fd < 0){
        std::cerr << "Cannot create battery save " << save_path << ": " << std::strerror(errno) << '\n';
        return false;
    }
    size_t written = 0;
    bool ok = true;
    while(written < ram_data.size()){
        ssize_t count = ::write(fd, ram_data.data() + written, ram_data.size() - written);
        if(count < 0 && errno == EINTR) continue;
        if(count <= 0){ ok = false; break; }
        written += static_cast<size_t>(count);
    }
    if(ok && fsync(fd) != 0) ok = false;
    if(close(fd) != 0) ok = false;
    if(ok && std::rename(name.data(), save_path.c_str()) != 0) ok = false;
    if(!ok){
        std::cerr << "Failed to write battery save: " << save_path << ". Previous save left unchanged.\n";
        std::remove(name.data());
        return false;
    }
#endif
    ram_dirty = false;
    return true;
}
