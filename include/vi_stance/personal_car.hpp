#pragma once
#include <array>
#include <cstdint>

namespace vi_stance {
// 1.0.2.1: only used when a car has no plate controller. These two values
// survived a full restart of the unplated Penumbra FF. Neither one alone is
// a vehicle ID. In particular, the low 16-bit seed repeats in traffic.
struct PersonalCar {
    std::uint64_t key{};
    std::array<char,9> display_plate{};
};
template<class Read>
PersonalCar read_personal_car(std::uintptr_t base,std::uintptr_t car,std::uint32_t entity,Read read) noexcept {
    if(!base || !car || (entity&0x3e0000)!=0x40000)return {};
    // Missing streaming data must not turn a normal plated car into a PV.
    std::uintptr_t fragment{},groups{};
    std::uint32_t group_count{};
    if(!read(car+0x28,fragment) || !fragment || !read(fragment+0x854,group_count) ||
       !group_count || group_count>256 || !read(fragment+0x858,groups) || !groups)return {};
    for(unsigned i=0;i<group_count;++i){
        std::uintptr_t group{};std::uint16_t flags{};
        if(!read(groups+8*i,group) || !group || !read(group+0x9a,flags) || (flags&0x200))return {};
    }
    // Generic vehicle ECS row, distinct from the wheel component table.
    const auto row=base+0xabbf3b0+2*0x238;
    std::uint32_t stride{};
    std::uintptr_t table{},pools{};
    if(!read(row+0x14,stride) || stride!=63 || !read(row+0x20,table) || !table ||
       !read(row+0x30,pools) || !pools)return {};
    const auto component=[&](unsigned selector,unsigned slot,std::uintptr_t size,std::uintptr_t type)->std::uintptr_t{
        std::uint8_t actual{};std::uint16_t idx{};
        std::uintptr_t start{},bytes{},owner{},vtable{};
        if(!read(row+selector,actual) || actual!=slot ||
           !read(table+2*((entity&0x1ffff)*stride+slot),idx) || idx==0xffff ||
           !read(pools+16*slot,start) || !start || !read(pools+16*slot+8,bytes) || bytes!=size)return 0;
        const auto address=start+idx*bytes;
        if(!read(address,vtable) || vtable!=base+type || !read(address+8,owner) ||
           (owner&~std::uintptr_t{15})!=car)return 0;
        return address;
    };
    const auto history=component(0x56,0x21,0x180,0x65a3ba0);
    std::uint32_t flags{},count{},capacity{},stamp{},check{};
    std::uint16_t seed{};
    std::uintptr_t records{},verify{};
    if(!history || !read(history+0xe0,flags) || !(flags&2) ||
       !read(history+0x10,count) || !read(history+0x14,capacity) || !count || count>capacity || capacity>256 ||
       !read(history+0x18,records) || !records ||
       !read(records+0x14,stamp) || !stamp || stamp==0xffffffff ||
       !read(car+0xf8,seed) || !seed || seed==0xffff)return {};
    PersonalCar out{};
    out.key=(std::uint64_t{seed}<<32)|stamp;
    // The registration text may be empty until the car is reloaded.
    // It is for display only, never part of the fallback key.
    const auto mods=component(0x78,0x3b,0x530,0x6564e30);
    std::array<char,8> plate{};
    if(mods && read(mods+0x508,plate)){
        for(unsigned i=0;i<plate.size() && plate[i];++i){
            char c=plate[i];
            if(c>='a' && c<='z')c=static_cast<char>(c-'a'+'A');
            if(!(c==' ' || (c>='0' && c<='9') || (c>='A' && c<='Z'))){out.display_plate={};break;}
            out.display_plate[i]=c;
        }
    }
    if(!read(history+0x18,verify) || verify!=records || !read(records+0x14,check) || check!=stamp ||
       !read(car+0x9c,check) || check!=entity)return {};
    return out;
}
}
