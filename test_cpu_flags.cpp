#include "CPU.h"
#include "Joypad.h"
#include "Timer.h"
#include <cassert>
#include <iostream>

static int bcd(int n){ return (n / 10) * 16 + n % 10; }
int main(){
    MMU m; CPU c(m);
    // Exercise every low-byte carry combination at wraparound and sign boundaries.
    for(int op : {0xE8, 0xF8})
        for(int high : {0, 0x7F00, 0xFF00})
            for(int low=0; low<256; ++low)
                for(int imm=0; imm<256; ++imm){
                    int sp=high+low, offset=imm<128 ? imm : imm-256;
                    uint16_t result=sp+offset;
                    int carries=sp ^ offset ^ result;
                    int flags=((carries & 0x10) ? 0x20 : 0) | ((carries & 0x100) ? 0x10 : 0);
                    c.PC=0xC000; c.SP=sp; c.HL.reg=0x1234; c.AF.reg=0x42F0;
                    m.writeByte(0xC000,op); m.writeByte(0xC001,imm);
                    assert(c.step()==(op==0xE8 ? 16 : 12));
                    assert(c.PC==0xC002 && c.AF.reg==(0x4200|flags));
                    assert(c.SP==(op==0xE8 ? result : sp));
                    assert(c.HL.reg==(op==0xF8 ? result : 0x1234));
                }
    for(int word=0; word<65536; ++word){
        c.PC=0xC000; c.SP=0xD000;
        m.writeByte(0xC000,0xF1); m.writeWord(c.SP,word);
        assert(c.step()==12 && c.AF.reg==(word & 0xFFF0));
        assert(c.SP==0xD002 && c.PC==0xC001);
    }
    // Decimal arithmetic properties independently verify DAA after ADC and SBC.
    for(bool subtract : {false,true})
        for(int a=0; a<100; ++a)
            for(int b=0; b<100; ++b)
                for(int carry=0; carry<2; ++carry){
                    c.PC=0xC000; c.AF.reg=(bcd(a)<<8)|(carry<<4);
                    m.writeByte(0xC000,subtract ? 0xDE : 0xCE);
                    m.writeByte(0xC001,bcd(b)); m.writeByte(0xC002,0x27);
                    assert(c.step()==8); assert(c.step()==4);
                    int decimal=subtract ? a-b-carry : a+b+carry;
                    int result=(decimal+100)%100;
                    int flags=(subtract ? 0x40 : 0) | (result==0 ? 0x80 : 0)
                        | ((decimal<0 || decimal>=100) ? 0x10 : 0);
                    assert(c.AF.reg==((bcd(result)<<8)|flags));
                }
    // Subtraction must not infer corrections from A, even outside valid BCD states.
    for(int a=0; a<256; ++a){
        c.PC=0xC000; c.AF.reg=(a<<8)|0x40; m.writeByte(c.PC,0x27);
        assert(c.step()==4 && c.AF.reg==((a<<8)|0x40|(a==0 ? 0x80 : 0)));
    }
    for(bool interrupts : {false,true}){
        MMU bus; CPU cpu(bus); Joypad joy; Timer timer;
        bus.linkJoypad(&joy); bus.linkTimer(&timer);
        joy.write(0x10); // Select action buttons only.
        cpu.PC=0xC000; cpu.SP=0xD000; cpu.IME=interrupts;
        cpu.IE=interrupts ? 0x10 : 0;
        bus.writeByte(0xC000,0x10); bus.writeByte(0xC001,0x04);
        bus.writeByte(0xC002,0x00); timer.update(1024);
        auto af=cpu.AF.reg;
        assert(cpu.step()==4 && cpu.isStopped() && cpu.PC==0xC002);
        assert(timer.readDIV()==0 && cpu.AF.reg==af);
        cpu.IF=0x1F; // Pending interrupts alone cannot wake STOP.
        for(int i=0;i<100;++i) assert(cpu.step()==0 && cpu.PC==0xC002);
        joy.press(Joypad::RIGHT); assert(cpu.step()==0);
        cpu.IF=0; joy.press(Joypad::A); bus.syncJoypadInterrupt();
        assert(cpu.step()==(interrupts ? 20 : 4));
        assert(!cpu.isStopped() && cpu.PC==(interrupts ? 0x60 : 0xC003));
        if(interrupts) assert(bus.readWord(cpu.SP)==0xC002 && cpu.IF==0);
        else assert(cpu.IF==0x10);
    }
    std::cout << "CPU flags and STOP tests passed\n";
}
