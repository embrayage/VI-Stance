#pragma once
#include <vise.hpp>
#include <array>
#include <cstdint>
#include <optional>

namespace vi_stance {
// 1.0.2.1: VEHICLE::_DOES_VEHICLE_HAVE_ANY_TAG uses component 0x0d+0x680
// and the tag registry. SET_CAN_RESPRAY_VEHICLE uses inverted bit 8 in
// component 0x16+0x10. The mod kit has a separate tag set at 0x1e+0x2e8.
// Never change the model, kit identity, installed parts, or ownership data.
constexpr std::uint32_t pv_blocked_hash=0xd21f1e31; // joaat("pvblocked")
constexpr std::uint32_t no_respray_mask=0x100;
constexpr std::uint64_t patriot_model=0x4f973e5e23201eb3ULL;
using ShopWords=std::array<std::uint32_t,9>; // live tags 0..3, kit tags 4..7, paint 8
constexpr std::uint32_t pv_bit=1u<<(111%32);
constexpr ShopWords military_bits={1u<<23,0,1u<<30,0,1u<<23,0,1u<<30,0,0};
constexpr ShopWords suv_bits={0,1u<<8,0,1u<<27,0,1u<<8,0,1u<<27,0};
struct ShopTarget {
    std::uintptr_t base{},vehicle{},tags{},kit_tags{},paint_word{};
    std::uint64_t model{};
    std::uint32_t entity{},kit{};
    bool suv_layout{};
    std::uintptr_t word(unsigned i) const noexcept {
        if(i==8)return paint_word;
        return (i<4?tags:kit_tags)+4*(i%4);
    }
    bool operator==(const ShopTarget&) const = default;
};
struct ShopSample {
    ShopTarget target{};
    ShopWords words{};
    bool military() const noexcept {
        if(target.model!=patriot_model || !target.suv_layout)return false;
        for(unsigned i=0;i<8;++i)
            if((words[i]&(military_bits[i]|suv_bits[i]))!=military_bits[i])return false;
        return true;
    }
};
enum class ShopStatus : std::uint32_t { Off,Waiting,Ready,Personal,Paint,Both,Unavailable };

template<class Read>
std::optional<ShopSample> read_shop(std::uintptr_t base,std::uintptr_t vehicle,Read read) noexcept {
    ShopSample result;
    auto& t=result.target;t.base=base;t.vehicle=vehicle;
    std::uintptr_t model{},table{},pools{},registry{},list{},hashes{};
    std::uint32_t stride{},count{},capacity{};
    if(!base || !vehicle || !read(vehicle+0x9c,t.entity) || (t.entity&0x3e0000)!=0x40000 ||
       !read(vehicle+0x20,model) || !model || !read(model+0x60,t.model) || !t.model ||
       !read(base+0xabbdfe4,stride) || stride<=0x1e || stride>4096 ||
       !read(base+0xabbdff0,table) || !table || !read(base+0xabbe000,pools) || !pools)return {};
    const auto component=[&](unsigned slot,std::uintptr_t minimum)->std::uintptr_t {
        std::uint16_t index{};std::uintptr_t storage{},size{},owner{};
        if(!read(table+2*((t.entity&0x1ffff)*stride+slot),index) || index==0xffff ||
           !read(pools+slot*16,storage) || !storage || !read(pools+slot*16+8,size) ||
           size<minimum || size>0x10000)return 0;
        const auto address=storage+size*index;
        if((address&3) || !read(address+8,owner) || (owner&~std::uintptr_t{15})!=vehicle)return 0;
        return address;
    };
    const auto tags=component(0x0d,0x694),paint=component(0x16,0x14);
    const auto mods=component(0x1e,0x310);
    if(!tags || !paint || !read(base+0x8566280,registry) || !registry ||
       !read(registry+0x3c,capacity) || capacity!=160 ||
       !read(registry+0x10,list) || !list || !read(list+0x14,count) || !count || count>capacity ||
       !read(list+0x18,hashes) || !hashes)return {};
    // Index 111 in the observed registry. Require the exact tag at that
    // position before touching a single bit, even on a matching executable.
    constexpr unsigned index=111;
    std::uint32_t hash{};
    if(count<=index || !read(hashes+4*index,hash) || hash!=pv_blocked_hash)return {};
    t.tags=tags+0x680;t.paint_word=paint+0x10;
    if(mods){
        std::uint32_t parts{};
        if(!read(mods+0x2e0,t.kit) || !read(mods+0x304,parts) || parts>512)return {};
        t.kit_tags=mods+0x2e8;
    }
    const auto matches=[&](unsigned pos,std::uint32_t expected){
        std::uint32_t v{};
        return count>pos && read(hashes+4*pos,v) && v==expected;
    };
    t.suv_layout=t.model==patriot_model && mods && matches(23,0x6999a47c) &&
        matches(40,0x389a1d6a) && matches(94,0xad7b8c13) && matches(123,0xb9835cc6);
    for(unsigned i=0;i<9;++i){
        if(i>=4 && i<8 && !t.kit_tags)continue;
        if(!read(t.word(i),result.words[i]))return {};
    }
    std::uint32_t check{};
    if(!read(vehicle+0x9c,check) || check!=t.entity)return {};
    return result;
}

std::optional<ShopSample> inspect_shop(vise::NativeHandle) noexcept;
bool change_shop(const ShopTarget&,const ShopWords& clear,const ShopWords& set) noexcept;

struct ShopAccess {
    bool enabled{},suv_requested{},suv_available{},suv_active{};
    ShopStatus status=ShopStatus::Off;
    std::optional<ShopTarget> active;
    ShopWords removed{},added{};
    bool personal() const noexcept {return (removed[3]&pv_bit)!=0;}
    bool kit() const noexcept {return (removed[7]&pv_bit)!=0;}
    bool paint() const noexcept {return (removed[8]&no_respray_mask)!=0;}
    void release() noexcept {
        if(active && (removed!=ShopWords{} || added!=ShopWords{}))change_shop(*active,added,removed);
        active.reset();removed={};added={};
        suv_requested=false;suv_active=false;suv_available=false;
        status=enabled?ShopStatus::Waiting:ShopStatus::Off;
    }
    void update(vise::NativeHandle driver_vehicle) noexcept {
        if(!enabled || !driver_vehicle.valid()){release();return;}
        const auto sample=inspect_shop(driver_vehicle);
        if(!sample){status=ShopStatus::Unavailable;return;}
        if(active && *active!=sample->target)release();
        suv_available=suv_active || sample->military();
        const bool test=suv_available && suv_requested;
        ShopWords clear{},set{};
        clear[3]=sample->words[3]&pv_bit;
        clear[7]=sample->words[7]&pv_bit;
        clear[8]=sample->words[8]&no_respray_mask;
        for(unsigned i=0;i<8;++i){
            if(test){
                clear[i]|=sample->words[i]&military_bits[i];
                set[i]|=~sample->words[i]&suv_bits[i];
            }else if(suv_active){
                clear[i]|=added[i]&suv_bits[i];
                set[i]|=removed[i]&military_bits[i];
            }
        }
        if((clear!=ShopWords{} || set!=ShopWords{}) && !change_shop(sample->target,clear,set)){
            status=ShopStatus::Unavailable;return;
        }
        active=sample->target;
        for(unsigned i=0;i<9;++i){
            removed[i]=(removed[i]|clear[i])&~suv_bits[i];
            added[i]=(added[i]|set[i])&suv_bits[i];
            if(!test){removed[i]&=~military_bits[i];added[i]=0;}
        }
        suv_active=test;
        status=(personal() || kit())?(paint()?ShopStatus::Both:ShopStatus::Personal):
            (paint()?ShopStatus::Paint:ShopStatus::Ready);
    }
};
}
