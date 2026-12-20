#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "vi_stance/shop_access.hpp"
#include <cstring>
#include <iostream>
using namespace vi_stance;

int main(){
    // Reserve the layout, but commit only the three pages containing globals.
    const auto mem=VirtualAlloc(nullptr,0xac00000,MEM_RESERVE,PAGE_NOACCESS);
    if(!mem)return 1;
    const auto base=reinterpret_cast<std::uintptr_t>(mem);
    for(unsigned offset:{0x8566000u,0xabbd000u,0xabbe000u})
        if(!VirtualAlloc(reinterpret_cast<void*>(base+offset),4096,MEM_COMMIT,PAGE_READWRITE))return 2;
    alignas(16) std::byte bytes[0x3000]{};
    const auto car=reinterpret_cast<std::uintptr_t>(bytes);
    const auto table=car+0x200,pools=car+0x500,registry=car+0x800,list=car+0x900,hashes=car+0xa00;
    const auto tags=car+0x1000,paint=car+0x2000;
    const auto put=[](auto addr,auto value){std::memcpy(reinterpret_cast<void*>(addr),&value,sizeof(value));};
    put(car+0x9c,0x5040001u);put(car+0x20,car+0x100);put(car+0x160,0x4f973e5e23201eb3ULL);
    put(base+0xabbdfe4,64u);put(base+0xabbdff0,table);put(base+0xabbe000,pools);
    put(pools+0xd0,tags);put(pools+0xd8,std::uintptr_t{0x700});put(tags+8,car|1u);
    put(pools+0x160,paint);put(pools+0x168,std::uintptr_t{0xe0});put(paint+8,car);
    put(base+0x8566280,registry);put(registry+0x3c,160u);put(registry+0x10,list);
    put(list+0x14,133u);put(list+0x18,hashes);put(hashes+4*111,pv_blocked_hash);
    const auto mods=car+0x2400;
    put(pools+0x1e0,mods);put(pools+0x1e8,std::uintptr_t{0x530});put(mods+8,car);
    put(mods+0x2e0,0xd62c3613u);put(mods+0x304,132u);
    put(hashes+4*23,0x6999a47cu);put(hashes+4*40,0x389a1d6au);
    put(hashes+4*94,0xad7b8c13u);put(hashes+4*123,0xb9835cc6u);
    for(const auto addr:{tags+0x680,mods+0x2e8}){
        put(addr,0x00801000u);put(addr+8,0x40020000u);put(addr+12,pv_bit);
    }
    put(paint+0x10,0x10au);
    const auto sample=[&]{
        return read_shop(base,car,[](auto addr,auto& out){
            return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(addr),&out,sizeof(out),nullptr)!=0;
        });
    };
    const auto initial=sample();
    if(!initial || !initial->military() || initial->words[3]!=pv_bit || initial->words[7]!=pv_bit)return 3;
    ShopWords bits{};bits[3]=bits[7]=pv_bit;bits[8]=no_respray_mask;
    if(!change_shop(initial->target,bits,{}))return 4;
    const auto cleared=sample();
    if(!cleared || cleared->words[3] || cleared->words[7] || cleared->words[8]!=0xa)return 5;
    if(!change_shop(initial->target,military_bits,suv_bits))return 6;
    const auto suv=sample();
    if(!suv || suv->military() || suv->words[0]!=0x1000 || suv->words[1]!=0x100 ||
       suv->words[2]!=0x20000 || suv->words[3]!=0x08000000 || suv->words[7]!=suv->words[3])return 7;
    put(tags+0x68c,0x0800000cu);
    if(!change_shop(initial->target,suv_bits,military_bits) || !change_shop(initial->target,{},bits))return 8;
    const auto restored=sample();
    if(!restored || !restored->military() || restored->words[3]!=0x800c || restored->words[7]!=pv_bit ||
       restored->words[8]!=0x10a)return 9;
    put(car+0x9c,0x6040001u);
    if(change_shop(initial->target,bits,{}))return 10;
    put(car+0x9c,0x5040001u);put(hashes+4*111,0u);
    if(sample() || change_shop(initial->target,bits,{}))return 11;
    put(hashes+4*111,pv_blocked_hash);put(hashes+4*40,0u);
    const auto unknown=sample();
    if(!unknown || unknown->military() || change_shop(unknown->target,military_bits,suv_bits))return 12;
    put(hashes+4*40,0x389a1d6au);put(mods+8,car+0x100);
    if(change_shop(initial->target,bits,{}))return 13;
    put(mods+8,car);put(tags+8,car+0x100);
    if(sample())return 14;
    put(tags+8,car);put(table+2*(64+13),std::uint16_t{0xffff});
    if(sample())return 15;
    VirtualFree(mem,0,MEM_RELEASE);
    std::cout<<"Shop access: Patriot layout, independent flags, owner, tag and lifetime guards passed\n";
}
