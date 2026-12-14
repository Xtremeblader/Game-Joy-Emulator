#include "Cartridge.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <algorithm>
#include <cassert>
#include <iostream>
#include <unistd.h>
namespace fs=std::filesystem;
fs::path makeROM(const fs::path& dir,int type,int banks,int ram,const std::string& name){
    std::vector<char> data(static_cast<size_t>(banks)*16384);
    for(int bank=0;bank<banks;++bank){
        std::fill(data.begin()+bank*16384,data.begin()+(bank+1)*16384,bank&255);
        data[bank*16384+1]=bank>>8;
    }
    int code=0;for(int n=2;n<banks;n*=2)++code;
    data[0x147]=type;data[0x148]=code;data[0x149]=ram;
    auto path=dir/(name+".gb");std::ofstream f(path,std::ios::binary);
    f.write(data.data(),data.size());return path;
}
int bank(Cartridge& c,int address){return c.readRomByte(address)|(c.readRomByte(address+1)<<8);}
int main(){
    char tmp[]="/tmp/gb-banking-XXXXXX";assert(mkdtemp(tmp));fs::path dir(tmp);
    for(int type : {1,2,3}){
        auto path=makeROM(dir,type,128,type==1?0:2,"mbc1-"+std::to_string(type));
        Cartridge c;assert(c.loadFromFile(path.string()));
        assert(bank(c,0)==0 && bank(c,0x4000)==1);
        for(int upper=0;upper<4;++upper){
            c.writeRomByte(0x4000,upper);
            for(int low=0;low<32;++low){
                c.writeRomByte(0x2000,low);
                assert(bank(c,0x4000)==upper*32+(low?low:1));
            }
            c.writeRomByte(0x6000,1);
            assert(bank(c,0)==upper*32 && bank(c,0x4000)==upper*32+31);
            c.writeRomByte(0x6000,0);assert(bank(c,0)==0);
        }
        assert(c.loadFromFile(path.string())); // All bank registers reset on reload.
        assert(bank(c,0)==0 && bank(c,0x4000)==1);
    }
    auto m1=makeROM(dir,3,32,3,"mbc1-ram");
    {
        Cartridge c;assert(c.loadFromFile(m1.string()));
        c.writeRamByte(0xA000,99);assert(c.readRamByte(0xA000)==255);
        c.writeRomByte(0,0x1A);c.writeRomByte(0x6000,1);
        for(int b=0;b<4;++b){c.writeRomByte(0x4000,b);c.writeRamByte(0xA000,40+b);}
        c.writeRomByte(0x6000,0);assert(c.readRamByte(0xA000)==40);
        c.writeRomByte(0x6000,1);assert(c.readRamByte(0xA000)==43);
        c.writeRomByte(0,0);c.writeRamByte(0xA000,0);
        assert(c.readRamByte(0xA000)==255);assert(c.saveBattery());
    }
    {Cartridge c;assert(c.loadFromFile(m1.string()));c.writeRomByte(0,10);c.writeRomByte(0x6000,1);
     for(int b=0;b<4;++b){c.writeRomByte(0x4000,b);assert(c.readRamByte(0xA000)==40+b);}}
    { // Missing address lines mirror, including the MBC1 low-register zero quirk.
        Cartridge c;assert(c.loadFromFile(makeROM(dir,1,16,0,"small").string()));
        c.writeRomByte(0x2000,0x10);assert(bank(c,0x4000)==0);
        c.writeRomByte(0x2000,0xFF);assert(bank(c,0x4000)==15);
        c.writeRomByte(0x2000,0x20);assert(bank(c,0x4000)==1);
    }
    for(int type : {5,6}){
        auto path=makeROM(dir,type,16,0,"mbc2-"+std::to_string(type));
        {
            Cartridge c;assert(c.loadFromFile(path.string()));assert(c.getRamSize()==512 && c.hasRam());
            c.writeRomByte(0x0100,0);assert(bank(c,0x4000)==1 && !c.isRamEnabled());
            c.writeRomByte(0x2100,0xF7);assert(bank(c,0x4000)==7);
            c.writeRomByte(0x2000,0x0A);assert(c.isRamEnabled() && bank(c,0x4000)==7);
            c.writeRamByte(0xA000,0xAB);assert(c.readRamByte(0xA200)==0xFB);
            c.writeRamByte(0xBFFF,0xC5);assert(c.readRamByte(0xA1FF)==0xF5);
            c.writeRomByte(0x4100,3);assert(bank(c,0x4000)==7);
            c.writeRomByte(0x0000,0);c.writeRamByte(0xA000,1);
            c.writeRomByte(0,10);assert(c.readRamByte(0xA000)==0xFB);
        }
        auto save=path;save.replace_extension(".sav");
        if(type==6){
            assert(fs::file_size(save)==512);Cartridge c;assert(c.loadFromFile(path.string()));
            c.writeRomByte(0,10);assert(c.readRamByte(0xA000)==0xFB && c.readRamByte(0xBFFF)==0xF5);
        }else assert(!fs::exists(save));
    }
    { // Exercise every ninth-bit combination, in both register write orders.
        Cartridge c;assert(c.loadFromFile(makeROM(dir,0x1B,512,4,"mbc5").string()));
        for(int b=0;b<512;++b){
            c.writeRomByte(0x3000,b>>8);c.writeRomByte(0x2000,b&255);
            assert(bank(c,0x4000)==b && bank(c,0)==0);
        }
        c.writeRomByte(0x2000,0x23);c.writeRomByte(0x3000,0);assert(bank(c,0x4000)==0x23);
        c.writeRomByte(0x3000,1);assert(bank(c,0x4000)==0x123);
        c.writeRomByte(0x2000,0);assert(bank(c,0x4000)==0x100);
        c.writeRomByte(0x3000,0);assert(bank(c,0x4000)==0);
        c.writeRomByte(0,10);
        for(int b=0;b<16;++b){c.writeRomByte(0x4000,b);c.writeRamByte(0xA000,b+1);}
        for(int b=0;b<16;++b){c.writeRomByte(0x4000,b);assert(c.readRamByte(0xA000)==b+1);}
    }
    for(int type : {0x1C,0x1D,0x1E}){
        Cartridge c;assert(c.loadFromFile(makeROM(dir,type,4,type==0x1C?0:5,"rumble-"+std::to_string(type)).string()));
        c.writeRomByte(0,10);c.writeRomByte(0x4000,3);c.writeRamByte(0xA000,42);
        c.writeRomByte(0x4000,0x0B);assert(c.isRumbleActive());
        if(type!=0x1C)assert(c.readRamByte(0xA000)==42 && c.getCurrentRamBank()==3);
        c.writeRomByte(0x4000,3);assert(!c.isRumbleActive());
        c.writeRomByte(0x2000,7);assert(bank(c,0x4000)==3);
    }
    for(int type : {0x0F,0x10,0x11,0x12,0x13}){
        Cartridge c;assert(c.loadFromFile(makeROM(dir,type,8,3,"mbc3-"+std::to_string(type)).string()));
        c.writeRomByte(0x2000,0);assert(bank(c,0x4000)==1);
        c.writeRomByte(0x2000,0x7F);assert(bank(c,0x4000)==7);
        c.writeRomByte(0,10);c.writeRomByte(0x4000,3);c.writeRamByte(0xA000,77);
        for(int sel : {4,8,9,12,255}){
            c.writeRomByte(0x4000,sel);assert(c.readRamByte(0xA000)==255);c.writeRamByte(0xA000,0);
        }
        c.writeRomByte(0x4000,3);if(c.hasRam())assert(c.readRamByte(0xA000)==77);
    }
    {Cartridge c;assert(c.loadFromFile(makeROM(dir,8,2,1,"plain").string()));
     c.writeRomByte(0x2000,0);assert(bank(c,0x4000)==1);
     c.writeRamByte(0xA000,88);assert(c.readRamByte(0xA800)==88);}
    {
        auto path=makeROM(dir,1,2,0,"truncated");fs::resize_file(path,0x150);
        Cartridge c;assert(!c.loadFromFile(path.string()));assert(c.readRomByte(0x3FFF)==255);
        assert(!c.loadFromFile(makeROM(dir,0x0B,2,0,"unsupported").string()));
    }
    fs::remove_all(dir);
    std::cout<<"MBC1/2/3/5 banking, mirroring, rumble selection, and battery tests passed\n";
}
