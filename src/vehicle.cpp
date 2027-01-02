// Plate lookup adapted from VISE scarlett_runtime.cpp (MIT, letilav0/VISE).
// Geometry observations are not evidence that a field can safely be written.
#include "vi_stance/vehicle.hpp"
#include "vi_stance/steering.hpp"
#include "vi_stance/shop_access.hpp"
#include "vi_stance/personal_car.hpp"
#include "vi_stance/visual_scale.hpp"
#include "vi_stance/geometry_math.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace vi_stance { namespace {
constexpr std::uintptr_t resolve_rva = 0x00d35050;
constexpr std::uintptr_t c16_rva = 0x04ec8c40;
constexpr std::uintptr_t plate_data_rva = 0x0037d880;
constexpr std::uintptr_t plate_text_rva = 0x012941f0;
constexpr std::uintptr_t c32_rva = 0x0515d910;
constexpr std::uintptr_t wheel_rva = 0x0552acc0;
constexpr std::uintptr_t height_set_rva = 0x024f1dd0;
constexpr std::uintptr_t reset_travel_rva = 0x001a7430;
constexpr std::uintptr_t visual_height_rva = 0x053d5cf0;

bool read_bytes(std::uintptr_t address, void* out, std::size_t count) noexcept {
    SIZE_T got{};
    return address >= 0x10000 && ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const void*>(address), out, count, &got) && got == count;
}
template<class T> bool read(std::uintptr_t address, T& out) noexcept {
    return read_bytes(address, &out, sizeof(out));
}
constexpr DWORD title_timestamp=0x6af783d4;
constexpr DWORD classic_size=0x0b06d000;
constexpr DWORD moonshot_size=0x0b545000;
constexpr DWORD tequila_size=0x0b073000;
bool native_size(DWORD size) noexcept {return size==moonshot_size || size==tequila_size;}

GeometryBackend image_kind(std::uintptr_t base) noexcept {
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if (!read(base,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 ||
        dos.e_lfanew>=0x1000 || !read(base+static_cast<std::uintptr_t>(dos.e_lfanew),nt) ||
        nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
        nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return GeometryBackend::Searching;
    const auto size=nt.OptionalHeader.SizeOfImage;
    if(nt.FileHeader.TimeDateStamp==title_timestamp){
        if(size==classic_size)return GeometryBackend::Classic;
        if(native_size(size))return GeometryBackend::Native;
        return GeometryBackend::Unsupported;
    }
    // A changed main title must not be mistaken for a classic launcher.
    return native_size(size) || size==classic_size
        ? GeometryBackend::Unsupported : GeometryBackend::Searching;
}
bool guards_match(std::uintptr_t base) noexcept {
    struct Guard { std::uintptr_t rva; unsigned char bytes[12]; };
    constexpr Guard guards[] = {
        {resolve_rva, {0x56,0x48,0x83,0xec,0x20,0xe8,0x76,0x22,0x70,0xff,0x48,0x85}},
        {c16_rva, {0x89,0xc8,0x25,0x00,0x00,0x3e,0x00,0x3d,0x00,0x00,0x04,0x00}},
        {plate_data_rva, {0x48,0x83,0xe1,0xf0,0x48,0x8b,0x41,0x28,0x48,0x85,0xc0,0x74}},
        {plate_text_rva, {0x48,0x8b,0x81,0x88,0x00,0x00,0x00,0x48,0x8d,0x91,0x80,0x00}},
        {c32_rva, {0x89,0xc8,0x25,0x00,0x00,0x3e,0x00,0x3d,0x00,0x00,0x04,0x00}},
        {wheel_rva, {0x41,0x89,0xd0,0x41,0x8d,0x40,0xe2,0x83,0xf8,0x15,0x77,0x21}},
        {0x04e258a0, {0x56,0x48,0x83,0xec,0x20,0x48,0x89,0xce,0xe8,0x43,0x00,0x00}},
        // Cached slot 0 is consumed before steering/spin animation by these
        // exact-build rig functions. Camber never edits shared handling data.
        {0x05125b00, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48}},
        {0x04f527c0, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}},
    };
    for (const auto& guard : guards) {
        unsigned char actual[12]{};
        if (!read_bytes(base + guard.rva, actual, sizeof(actual)) ||
            std::memcmp(actual, guard.bytes, sizeof(actual)) != 0) return false;
    }
    constexpr unsigned char setter[] = {0xc5,0xfa,0x11,0x49,0x48,0xe9,0xe6,0xfc,0xd1,0x02};
    unsigned char actual_setter[sizeof(setter)]{};
    if (!read_bytes(base+height_set_rva,actual_setter,sizeof(setter)) ||
        std::memcmp(actual_setter,setter,sizeof(setter))!=0) return false;
    constexpr unsigned char visual[] = {0x56,0x48,0x83,0xec,0x40,0xc5,0xf8,0x29,0x7c,0x24,0x30,0xc5,0xf8,0x29,0x74,0x24};
    unsigned char actual_visual[sizeof(visual)]{};
    if (!read_bytes(base+visual_height_rva,actual_visual,sizeof(visual)) ||
        std::memcmp(actual_visual,visual,sizeof(visual))!=0) return false;
    std::string dimensions_error;
    return initialize_wheel_dimensions(base,dimensions_error);
}
// A converted title lives in the main module for the process lifetime.
// A classic launcher instead maps a separate image, sometimes after plugin
// startup. Keep that search incremental and out of vehicle/animation calls.
class GameImage {
    static constexpr std::uintptr_t first=0x10000;
    std::uintptr_t base_{},cursor_=first;
    ULONGLONG retry_after_{};
    GeometryBackend kind_=GeometryBackend::Searching;
public:
    explicit GameImage(std::uintptr_t main) noexcept {
        kind_=image_kind(main);
        if(kind_==GeometryBackend::Native || kind_==GeometryBackend::Classic){
            if(guards_match(main))base_=main;
            else kind_=GeometryBackend::Unsupported;
        }
    }
    std::uintptr_t current() const noexcept {
        if(kind_==GeometryBackend::Classic && image_kind(base_)!=kind_)return 0;
        return base_;
    }
    GeometryBackend poll() noexcept {
        if(kind_==GeometryBackend::Classic && !current()){
            // Report the loss before accepting another mapping, so the caller
            // can discard all vehicle pointers associated with the old one.
            *this=GameImage(0);
            return kind_;
        }
        if(kind_!=GeometryBackend::Searching || GetTickCount64()<retry_after_)return kind_;
        for(unsigned n=0;n<256;++n){
            MEMORY_BASIC_INFORMATION mbi{};
            if(!VirtualQuery(reinterpret_cast<const void*>(cursor_),&mbi,sizeof(mbi))){
                cursor_=first;
                retry_after_=GetTickCount64()+2000;
                break;
            }
            const auto base=reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
            cursor_=base+mbi.RegionSize;
            if(mbi.State==MEM_COMMIT && mbi.AllocationBase==mbi.BaseAddress &&
               !(mbi.Protect & (PAGE_GUARD|PAGE_NOACCESS)) &&
               image_kind(base)==GeometryBackend::Classic && guards_match(base)){
                base_=base;
                kind_=GeometryBackend::Classic;
                break;
            }
        }
        return kind_;
    }
};
GameImage& game_image() noexcept {
    static GameImage title(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)));
    return title;
}
std::uintptr_t image() noexcept { return game_image().current(); }
struct RawObservation {
    std::uintptr_t address{};
    std::uintptr_t component{};
    std::uint64_t model{};
    char plate[9]{};
    std::uint64_t personal_key{};
    std::uint32_t wheel_count{};
    std::uintptr_t wheels[4]{};
};
// POD-only SEH boundary: no C++ unwinding crosses an engine thunk.
bool observe_raw(std::uintptr_t base, const vise::NativeHandle* handle, RawObservation* out) noexcept {
    __try {
        const auto resolve = reinterpret_cast<std::uintptr_t (*)(const vise::NativeHandle*)>(base + resolve_rva);
        const auto c16 = reinterpret_cast<std::uintptr_t (*)(std::uint32_t)>(base + c16_rva);
        const auto plate_data = reinterpret_cast<std::uintptr_t (*)(void*)>(base + plate_data_rva);
        const auto plate_text = reinterpret_cast<const char* (*)(void*)>(base + plate_text_rva);
        const auto c32 = reinterpret_cast<std::uintptr_t (*)(std::uint32_t)>(base + c32_rva);
        const auto wheel = reinterpret_cast<std::uintptr_t (*)(void*, std::uint32_t)>(base + wheel_rva);
        out->address = resolve(handle);
        std::uintptr_t archetype{}; std::uint32_t entity{};
        if (!out->address || !read(out->address + 0x20, archetype) || !archetype ||
            !read(archetype + 0x60, out->model) || !out->model ||
            !read(out->address + 0x9c, entity) || !entity) return false;
        const auto visual = c16(entity);
        std::uintptr_t owner{};
        if (!visual || !read(visual + 8, owner) || !owner) return false;
        const auto component = c32(entity);
        out->component=component;
        if (component && !read(component + 0x94, out->wheel_count)) out->wheel_count = 0;
        const auto data = plate_data(reinterpret_cast<void*>(owner));
        const auto decoded = data ? plate_text(reinterpret_cast<void*>(data)) : nullptr;
        if (decoded) {
            if (!read_bytes(reinterpret_cast<std::uintptr_t>(decoded), out->plate, 8)) return false;
            out->plate[8] = 0;
        } else if (out->wheel_count == 2) {
            // A motorbike carries no plate: it is kept per model, under the plate BIKE.
            std::memcpy(out->plate, "BIKE", 5);
        } else if(!data && out->wheel_count==4 && (owner&~std::uintptr_t{15})==out->address) {
            const auto personal=read_personal_car(base,out->address,entity,
                [](auto address,auto& value){return read(address,value);});
            if(!personal.key)return false;
            out->personal_key=personal.key;
            std::memcpy(out->plate,personal.display_plate.data(),8);
        } else return false;
        if (!component || !supported_wheel_count(out->wheel_count)) return true;
        constexpr std::uint32_t car[] = {30,31,32,33}, bike[] = {30,32};
        for (unsigned i = 0; i != out->wheel_count; ++i)
            out->wheels[i] = wheel(reinterpret_cast<void*>(component), out->wheel_count == 4 ? car[i] : bike[i]);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace


namespace {
std::uintptr_t shop_vehicle(std::uintptr_t base,const vise::NativeHandle* handle) noexcept {
    __try {
        return reinterpret_cast<std::uintptr_t (*)(const vise::NativeHandle*)>(base+resolve_rva)(handle);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
}
auto read_shop_data(std::uintptr_t base,std::uintptr_t vehicle) noexcept {
    return read_shop(base,vehicle,[](auto address,auto& out){return read(address,out);});
}
bool swap_shop_word(std::uintptr_t address,std::uint32_t expected,std::uint32_t desired) noexcept {
    __try {
        return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(address),
            std::bit_cast<LONG>(desired),std::bit_cast<LONG>(expected))==std::bit_cast<LONG>(expected);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
}
std::optional<ShopSample> inspect_shop(vise::NativeHandle vehicle) noexcept {
    if(!vehicle.valid())return {};
    const auto base=image();
    if(!base)return {};
    return read_shop_data(base,shop_vehicle(base,&vehicle));
}
bool change_shop(const ShopTarget& expected,const ShopWords& clear,const ShopWords& set) noexcept {
    const auto now=read_shop_data(expected.base,expected.vehicle);
    if(!now || now->target!=expected)return false;
    auto desired=now->words;
    for(unsigned i=0;i<9;++i){
        std::uint32_t allowed=i==8?no_respray_mask:((i==3 || i==7)?pv_bit:0u);
        if(expected.suv_layout)allowed|=military_bits[i]|suv_bits[i];
        if(((clear[i]|set[i])&~allowed) || (clear[i]&set[i]) ||
           (i>=4 && i<8 && !expected.kit_tags && (clear[i]|set[i])))return false;
        desired[i]=(desired[i]&~clear[i])|set[i];
    }
    for(unsigned i=0;i<9;++i){
        if(now->words[i]==desired[i])continue;
        if(swap_shop_word(expected.word(i),now->words[i],desired[i]))continue;
        while(i){
            --i;
            if(now->words[i]!=desired[i])swap_shop_word(expected.word(i),desired[i],now->words[i]);
        }
        return false;
    }
    return true;
}

std::optional<SteeringSample> inspect_steering(const VehicleObservation& car) noexcept {
    return read_steering(car,image(),[](auto address,auto& out){return read(address,out);});
}
namespace {
struct GripEdit {
    std::uintptr_t address;
    LONG64 before,after;
    bool wide;
};
bool exchange_field(GripEdit edit) noexcept {
    __try {
        if(edit.wide)return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(edit.address),
            edit.after,edit.before)==edit.before;
        return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(edit.address),
            static_cast<LONG>(edit.after),static_cast<LONG>(edit.before))==edit.before;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
}
bool replace_steering(const SteeringSample& current,SteeringCalibration desired) noexcept {
    const auto& t=current.target;
    const auto part=t.part;
    if(!part || (part&7) || part==current.target.model_part || !current.live.valid() || !desired.valid())return false;
    // Two axle records or one record and two non-owning rear peak references.
    // Never edit the original model, the tire type or the suspension.
    std::array<GripEdit,11> edits{};
    std::size_t count=0;
    const auto add=[&](std::uintptr_t address,auto from,auto to){
        using Bits=std::conditional_t<sizeof(from)==8,LONG64,LONG>;
        edits[count++]={address,std::bit_cast<Bits>(from),std::bit_cast<Bits>(to),sizeof(from)==8};
    };
    add(part+8,current.live.lock,desired.lock);
    add(part+0x108,current.live.loss,desired.loss);
    add(part+0x100,current.live.bias,desired.bias);
    for(unsigned i=0;i<(t.linked()?1u:2u);++i){
        const auto address=t.axles[i];
        if(!address || (address&3))return false;
        const auto& from=current.live.grip[i];const auto& to=desired.grip[i];
        add(address+0x24,from.peak,to.peak);
        add(address+0x28,from.sliding,to.sliding);
        add(address+0x2c,from.off_peak,to.off_peak);
        add(address+0x30,from.off_sliding,to.off_sliding);
    }
    if(t.linked()){
        auto rear=desired.grip[1];rear.peak=desired.grip[0].peak;
        if(rear!=desired.grip[0])return false;
        const auto ref=desired.grip[0].peak==desired.grip[1].peak?t.axles[0]+0x24:rear_peak_address(desired.grip[1].peak);
        if(!ref || !current.rear_ref)return false;
        for(const auto wheel:t.rear_wheels){
            if(!wheel || (wheel&7))return false;
            add(wheel+0xaf0,current.rear_ref,ref);
        }
    }
    std::uintptr_t data{};std::uint16_t size{};std::uint32_t entity{};
    if(!read(t.car+0x9c,entity) || entity!=t.entity ||
       !read(part+0x1f8,data) || data!=std::min(t.axles[0],t.axles[1]) ||
       !read(part+0x200,size) || size!=(t.linked()?1:2))return false;
    for(const auto wheel:t.rear_wheels){
        std::uintptr_t owner{},handling{},axle{};
        if(!read(wheel+0x1160,owner) || owner!=t.car || !read(wheel+0x1170,handling) ||
           handling!=part || !read(wheel+0x1178,axle) || axle!=t.axles[1])return false;
    }
    for(std::size_t i=0;i<count;++i){
        if(exchange_field(edits[i]))continue;
        // A live edit raced us. Roll back only values that are still ours.
        while(i){
            auto edit=edits[--i];
            if(edit.before==edit.after)continue;
            std::swap(edit.before,edit.after);exchange_field(edit);
        }
        return false;
    }
    return true;
}

bool observe_vehicle(vise::NativeHandle handle, VehicleObservation& out, bool capture_wheels) noexcept {
    try {
        out = {};
        if (!handle.valid()) return false;
        const auto base = image();
        RawObservation raw{};
        if (!base || !observe_raw(base, &handle, &raw)) return false;
        out.handle = handle; out.address = raw.address; out.component=raw.component; out.model = raw.model;
        // A temporarily blank/undecodable plate is an observation failure,
        // not evidence that the tracked car has been replaced. Canonicalize
        // before any lifetime comparison, including retained cars on foot.
        out.personal_key=raw.personal_key;
        if(raw.personal_key){
            out.plate=raw.plate;
            if(out.plate.find_first_not_of(' ')==std::string::npos)out.plate="NO PLATE";
        }else out.plate = normalize_identity({raw.model,raw.plate}).plate;
        out.wheel_count = raw.wheel_count;
        constexpr std::uint32_t car[] = {30,31,32,33}, bike[] = {30,32,0,0};
        const auto* ids = raw.wheel_count==2 ? bike : car;
        for (unsigned i=0; i!=4; ++i) {
            auto& w = out.wheels[i]; w.hierarchy=ids[i]; w.address=raw.wheels[i];
            w.readable=capture_wheels && w.address && read_bytes(w.address, w.bytes.data(), w.bytes.size());
        }
        return true;
    } catch (...) { out={}; return false; }
}
GeometryBackend geometry_backend() noexcept { return game_image().poll(); }
namespace {
bool set_height(std::uintptr_t base, std::uintptr_t wheel, std::uintptr_t runtime, float value) noexcept {
    __try {
        reinterpret_cast<void(*)(std::uintptr_t,float)>(base+height_set_rva)(runtime,value);
        // A sleeping vehicle does not refresh its render rig every frame.
        // Use the game's own affine delta helper, not a guessed matrix Z write.
        std::uintptr_t info{};float authored{},secondary{};
        if(!read(runtime+8,info) || !info || !read(info+0x9c,authored) ||
            !read(runtime+0x4c,secondary) || !std::isfinite(authored+value+secondary)) return false;
        reinterpret_cast<void(*)(std::uintptr_t,float)>(base+visual_height_rva)(wheel+0xc00,authored+value+secondary);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool set_scalar(std::uintptr_t address,float value) noexcept {
    __try { *reinterpret_cast<volatile float*>(address)=value; return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool set_basis(std::uintptr_t address,const WheelBasis& basis) noexcept {
    __try { std::memcpy(reinterpret_cast<void*>(address),basis.data(),sizeof(basis)); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool dirty_rig(std::uintptr_t wheel) noexcept {
    // Same per-instance refresh bit set by the engine's cached-rig updater.
    __try {
        auto* flags=reinterpret_cast<volatile unsigned char*>(wheel+0x1199);
        *flags=static_cast<unsigned char>(*flags|8); return true;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool valid_basis(const WheelBasis& basis) noexcept {
    for (float v:basis) if (!std::isfinite(v) || std::abs(v)>5) return false;
    for (unsigned row=0;row<3;++row) {
        float length{};
        for(unsigned j=0;j<3;++j) length+=basis[row*4+j]*basis[row*4+j];
        if(length<0.0625f || length>16.0f) return false;
    }
    return true;
}
bool read_binding(const VehicleObservation& vehicle, unsigned index, WheelBinding& out) noexcept {
    out={}; out.wheel=vehicle.wheels[index].address;
    std::uintptr_t owner{},runtime_owner{},override_ptr{};
    std::uint32_t count{},capacity{},slot{},flags{};
    unsigned char override_flag{};
    float x{},secondary{},authored{};
    if (!out.wheel || !read(out.wheel+0x1160,owner) || owner!=vehicle.address ||
        !capture_wheel_dimensions(out.wheel,out.dimensions))return false;
    if (!read(out.wheel+0x1180,out.runtime) || !out.runtime ||
        !read(out.runtime,runtime_owner) || runtime_owner!=vehicle.address ||
        !read(out.runtime+8,out.info) || !out.info ||
        !read(out.runtime+0x48,out.original_height) || !std::isfinite(out.original_height) ||
        std::abs(out.original_height)>1 || !read(out.runtime+0x4c,secondary) || !std::isfinite(secondary) ||
        !read(out.info+0x9c,authored) || !std::isfinite(authored) ||
        !read(out.wheel+0xc10,capacity) || capacity!=7 ||
        !read(out.wheel+0xc14,count) || count==0 || count>capacity ||
        !read(out.wheel+0x1010,slot) || slot>=count) {
        // Keep the existing size-only path if the bike's suspension is
        // still streaming. A changed runtime will trigger a guarded rebind.
        out.runtime=out.info=0;out.original_height=0;
        return vehicle.wheel_count==2;
    }
    out.applied_height=out.original_height;
    // Fork and swingarm have no left/right pair. Never edit their bind basis.
    if(vehicle.wheel_count==2)return true;
    if (!read(out.wheel+0xc08,override_ptr) || !override_ptr ||
        !read(override_ptr+5,override_flag) || override_flag!=0 ||
        !read(out.wheel+0x1198,flags)) return false;
    out.root_x=out.wheel+0xc60+static_cast<std::uintptr_t>(slot)*0x90;
    if (!read(out.root_x,x) || !std::isfinite(x) || std::abs(x)>5) return false;
    out.original_x=x;
    out.applied_x=x;
    if (!read(out.root_x-0x30,out.original_basis) || !valid_basis(out.original_basis)) return false;
    out.applied_basis=out.original_basis;
    out.left=(flags&2)!=0;
    if (out.left!=(index==0 || index==2)) return false;
    return true;
}
bool validate_binding(GeometryBinding& binding,std::string& error) {
    VehicleObservation live;
    std::uint32_t mode{};
    if (!binding.bound || !observe_vehicle(binding.vehicle.handle,live) ||
        live.address!=binding.vehicle.address || live.component!=binding.vehicle.component ||
        !live.same_identity(binding.vehicle) || live.wheel_count!=binding.vehicle.wheel_count) {
        error="Vehicle lifetime changed; geometry operation refused"; return false;
    }
    if (!read(live.component+0x10,mode) || (mode&1)!=0) {
        error="Native lowered-suspension mode active; VI-Stance yields"; return false;
    }
    for(unsigned i=0;i<binding.vehicle.wheel_count;++i) {
        WheelBinding now;
        if (!read_binding(live,i,now) || now.wheel!=binding.wheels[i].wheel ||
            now.runtime!=binding.wheels[i].runtime || now.info!=binding.wheels[i].info ||
            now.root_x!=binding.wheels[i].root_x ||
            // A native reset to the captured baseline may be repaired, but an
            // unrelated suspension override must not be overwritten blindly.
            (std::abs(now.original_height-binding.wheels[i].applied_height)>0.0001f &&
             std::abs(now.original_height-binding.wheels[i].original_height)>0.0001f)) {
            error="Wheel ownership, rig or suspension changed; geometry operation refused";return false;
        }
    }
    return true;
}
}
bool bind_geometry(const VehicleObservation& observation,GeometryBinding& out,std::string& error) noexcept {
    try {
        out={};
        if (!image() || !observation.component || !supported_wheel_count(observation.wheel_count)) {
            error="No supported four-wheel car or motorbike";return false;
        }
        out.vehicle=observation;
        for(unsigned i=0;i<observation.wheel_count;++i) {
            if (!read_binding(observation,i,out.wheels[i])) {error="Wheel binding could not be verified";out={};return false;}
            for(unsigned j=0;j<i;++j) if(out.wheels[i].wheel==out.wheels[j].wheel ||
                (out.wheels[i].runtime && out.wheels[i].runtime==out.wheels[j].runtime)) {
                error="Suspension runtime is shared between wheels";out={};return false;
            }
        }
        out.bound=true;
        if (!validate_binding(out,error)) {out={};return false;}
        return true;
    } catch(...) {out={};return false;}
}
namespace {
// Travel is measured from the extended wheel, not from zero at ride height.
// Leave the native neutral compression (+3c) alone. The bump stop (+30)
// must be relative to that center, including after a preset/height change.
constexpr float static_clearance=0.00005f;
bool travel_backend_verified(std::uintptr_t base) noexcept {
    constexpr unsigned char reset[]={0xc5,0xf8,0x57,0xc0,0x84,0xd2,0x75,0x05,0xc5,0xfa,0x10,0x41,0x3c,0xc4,0xe2,0x79,0x18,0xc0,0xc5,0xf8,0x29,0x41,0x60,0xc3};
    constexpr unsigned char rebuild[]={0xc5,0xfa,0x11,0x46,0x30,0xc5,0xc8,0x57,0xc9};
    constexpr unsigned char center[]={0xc5,0xfa,0x11,0x46,0x3c,0x80,0x8e,0x94,0x00,0x00,0x00,0x01};
    const auto matches=[base](std::uintptr_t rva,const auto& expected){
        unsigned char actual[sizeof(expected)]{};
        return read_bytes(base+rva,actual,sizeof(actual)) && !std::memcmp(actual,expected,sizeof(actual));
    };
    return matches(reset_travel_rva,reset) && matches(0x05211b09,rebuild) && matches(0x05211b29,center);
}
bool reset_travel(ResetTravel reset,std::uintptr_t runtime) noexcept {
    __try {reset(runtime,false);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
bool sync_static_travel(GeometryBinding& b,ResetTravel reset,std::string& error) noexcept {
    const unsigned count=b.vehicle.wheel_count;
    if(!b.bound || !reset || !supported_wheel_count(count)){error="Static requires a supported suspension";return false;}
    std::array<float,4> lengths{},limits{};
    std::array<bool,4> update{};
    for(unsigned i=0;i<count;++i){
        const auto& w=b.wheels[i];std::uintptr_t owner{},runtime{},info{};float center{};
        if(!w.wheel || !w.runtime || (w.runtime&15) || !read(w.wheel+0x1180,runtime) || runtime!=w.runtime ||
           !read(runtime,owner) || owner!=b.vehicle.address || !read(runtime+8,info) || info!=w.info ||
           !read(runtime+0x30,lengths[i]) || !read(runtime+0x3c,center)){
            error="Static suspension ownership changed";return false;
        }
        if(!std::isfinite(lengths[i]) || lengths[i]<=0 || lengths[i]>2.0f ||
           !std::isfinite(center) || center<0 || center>lengths[i]+0.0001f){
            error="Unexpected suspension limits";return false;
        }
        if(!b.rigid){update[i]=w.travel_locked;continue;}
        limits[i]=std::min(lengths[i],center+static_clearance);
        std::array<float,4> history{};
        if(!read(runtime+0x60,history)){error="Suspension travel unavailable";return false;}
        // Rebound is still possible on unloaded wheels. Re-seat the native
        // history only if outside the tolerance, never on a settled wheel.
        update[i]=!w.travel_locked || lengths[i]!=limits[i];
        for(float compression:history){
            if(!std::isfinite(compression)){error="Invalid suspension travel";return false;}
            if(std::abs(compression-center)>static_clearance+1e-7f)update[i]=true;
        }
    }
    for(unsigned i=0;i<count;++i){
        auto& w=b.wheels[i];
        if(update[i]){
            if((b.rigid && lengths[i]!=limits[i] && !set_scalar(w.runtime+0x30,limits[i])) ||
               !reset_travel(reset,w.runtime)){
                if(b.rigid)for(unsigned j=0;j<=i;++j)if(update[j]){
                    const auto rt=b.wheels[j].runtime;
                    set_scalar(rt+0x30,lengths[j]);reset_travel(reset,rt);
                }
                error="Static suspension update failed";return false;
            }
        }
    }
    for(unsigned i=0;i<count;++i)b.wheels[i].travel_locked=b.rigid;
    return true;
}
bool suspension_targets(const GeometryBinding& binding,const Stance& frame,const std::array<int,2>* reference,
                        std::array<float,4>& current,std::array<float,4>& target,std::string& error) noexcept {
    const unsigned count=binding.vehicle.wheel_count;
    if(!binding.bound || !supported_wheel_count(count)){error="No suspension binding";return false;}
    for(unsigned i=0;i<count;++i){
        const auto& w=binding.wheels[i];
        const unsigned axle=axle_for_wheel(count,i);
        std::uintptr_t owner{};float secondary{};
        if(!w.runtime || !read(w.runtime,owner) || owner!=binding.vehicle.address ||
           !read(w.runtime+0x48,current[i]) || !std::isfinite(current[i]) ||
           !read(w.runtime+0x4c,secondary) || !std::isfinite(secondary) || std::abs(secondary)>1){
            error="Suspension not ready or owner changed";return false;
        }
        target[i]=reference?airfit_height_target(w.original_height,frame[3*axle],(*reference)[axle],secondary)
                           :w.original_height+static_cast<float>(frame[3*axle]/1000.0);
        if(!std::isfinite(target[i]) || std::abs(target[i])>1){error="Suspension target out of bounds";return false;}
    }
    return true;
}
static bool apply_geometry_frame(GeometryBinding& binding,Profile adjustment,const Stance* smooth,const std::array<int,2>* reference,bool continuous,std::string& error) noexcept {
    try {
        validate_profile(adjustment);
        const auto frame=smooth?*smooth:stance_of(adjustment);
        for(unsigned j=0;j<6;++j)if(!std::isfinite(frame[j]) || std::abs(frame[j])>(j%3==1?150:200)){error="Invalid continuous stance target";return false;}
        const auto base=image();
        if (!base || !validate_binding(binding,error)) return false;
        const unsigned count=binding.vehicle.wheel_count;
        const bool bike=count==2;
        const bool travel_control=binding.rigid || std::any_of(binding.wheels.begin(),binding.wheels.end(),[](const auto& w){return w.travel_locked;});
        if(travel_control && !travel_backend_verified(base)){error="Static suspension layout not supported";return false;}
        std::array<float,4> target_x{},target_height{},target_shift{},current_height{};
        std::array<WheelBasis,4> target_basis{},current_basis{};
        const bool sizing_only=bike && (!binding.wheels[0].runtime || !binding.wheels[1].runtime) &&
            !travel_control && !reference && frame[0]==0 && frame[3]==0;
        if(!sizing_only && !suspension_targets(binding,frame,reference,current_height,target_height,error))return false;
        if(!bike)for(unsigned i=0;i<count;++i) {
            const auto& w=binding.wheels[i];
            float current{};
            if(!read(w.root_x,current) || !std::isfinite(current)) {error="Invalid wheel translation";return false;}
            const unsigned axle=i<2?0:3;
            target_shift[i]=(w.left?-1.0f:1.0f)*static_cast<float>(frame[axle+2]/2000.0);
            target_x[i]=persistent_track_target(current,w.original_x,w.applied_width_shift,target_shift[i]);
            target_basis[i]=camber_target_precise(w.original_basis,w.left,frame[axle+1]);
            if(!valid_basis(target_basis[i])) {error="Physical wheel basis exceeds guarded limits";return false;}
            if(!read(w.root_x-0x30,current_basis[i]) || !valid_basis(current_basis[i])) {error="Invalid wheel basis";return false;}
            // Cached bind bases are static; accept only our last basis or a
            // native reset. Do not overwrite another mod's rotation/scale.
            for(unsigned j=0;j<12;++j) {
                if(std::abs(current_basis[i][j]-w.applied_basis[j])>0.00001f &&
                   std::abs(current_basis[i][j]-w.original_basis[j])>0.00001f) {
                    error="Wheel bind basis changed; geometry write refused";return false;
                }
            }
            if(!std::isfinite(target_x[i]) || std::abs(target_x[i])>5) {
                error="Adjustment exceeds guarded runtime bounds";return false;
            }
        }
        std::array<std::uintptr_t,4> wheel_addresses{};
        std::array<WheelDimensionState,4> dimension_states{};
        std::array<int,4> diameters{},widths{};
        for(unsigned i=0;i<count;++i) {
            wheel_addresses[i]=binding.wheels[i].wheel;dimension_states[i]=binding.wheels[i].dimensions;
            const auto profile_index=2*axle_for_wheel(count,i);
            diameters[i]=adjustment.diameter_for_wheel(profile_index);widths[i]=adjustment.width_for_wheel(profile_index);
        }
        const bool dimensions_ok=continuous || apply_wheel_dimensions(wheel_dimension_natives(base),binding.vehicle.address,binding.vehicle.component,
            wheel_addresses,dimension_states,diameters,widths,error,true,count,{adjustment.front_rim,adjustment.rear_rim});
        for(unsigned i=0;i<count;++i)binding.wheels[i].dimensions=dimension_states[i];
        if(!dimensions_ok)return false;
        for(unsigned i=0;i<count;++i) {
            auto& w=binding.wheels[i];
            if(sizing_only)continue;
            if(!bike){
                float current_x{};
                if(!read(w.root_x,current_x)) {error="Wheel position read failed";return false;}
                bool rig_changed=false;
                if(std::abs(current_x-target_x[i])>0.0000001f) {
                    if(!set_scalar(w.root_x,target_x[i])) {error="Wheel position write failed";return false;}
                    w.applied_width_shift=target_shift[i];
                    rig_changed=true;
                }
                w.applied_x=target_x[i];
                if(current_basis[i]!=target_basis[i]) {
                    if(!set_basis(w.root_x-0x30,target_basis[i])) {error="Wheel basis write failed";return false;}
                    w.applied_basis=target_basis[i];
                    rig_changed=true;
                }
                if(rig_changed) {
                    if(!continuous)w.dimensions.contact_pending=true;
                    if(!dirty_rig(w.wheel)) {error="Wheel rig refresh failed";return false;}
                }
            }
            // Rebuild the native range on unlock even if both modes use the same height.
            if(binding.refresh_height || (!binding.rigid && w.travel_locked) || std::abs(current_height[i]-target_height[i])>0.0000001f) {
                if(!set_height(base,w.wheel,w.runtime,target_height[i])) {
                    float actual{};
                    if(read(w.runtime+0x48,actual) && std::isfinite(actual)) w.applied_height=actual;
                    error="Engine suspension setter failed";return false;
                }
                w.applied_height=target_height[i];
            }
        }
        binding.refresh_height=false;
        if(travel_control && !sync_static_travel(binding,reinterpret_cast<ResetTravel>(base+reset_travel_rva),error))return false;
        if(continuous)return true; // Native continuous rig/height updates; no spring reset per frame.
        // Refresh contacts only after physical support, track and suspension
        // changes, so the native cache observes the complete combined target.
        for(unsigned i=0;i<count;++i)dimension_states[i]=binding.wheels[i].dimensions;
        const bool contacts_ok=refresh_wheel_contacts(wheel_dimension_natives(base),binding.vehicle.address,
            binding.vehicle.component,wheel_addresses,dimension_states,error,count);
        for(unsigned i=0;i<count;++i)binding.wheels[i].dimensions=dimension_states[i];
        return contacts_ok;
    } catch(const std::exception& e) {error=e.what();return false;} catch(...) {return false;}
}
bool apply_geometry(GeometryBinding& b,Profile p,std::string& error) noexcept {return apply_geometry_frame(b,p,nullptr,nullptr,false,error);}
bool apply_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,std::string& error) noexcept {return apply_geometry_frame(b,p,&s,nullptr,true,error);}
bool apply_controlled_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,const std::array<int,2>& reference,bool maintain,std::string& error) noexcept {return apply_geometry_frame(b,p,&s,&reference,!maintain,error);}
bool read_suspension_sample(const GeometryBinding& binding,SuspensionSample& out,std::array<float,4>& centers) noexcept {
    if(!binding.bound || binding.vehicle.wheel_count!=4)return false;
    for(unsigned i=0;i<4;++i){
        const auto& w=binding.wheels[i];
        std::uintptr_t owner{},runtime{};
        if(!w.wheel || !w.runtime || !read(w.wheel+0x1180,runtime) || runtime!=w.runtime ||
           !read(runtime,owner) || owner!=binding.vehicle.address || !read(runtime+0x60,out[i]) ||
           !read(runtime+0x3c,centers[i]) || !std::isfinite(centers[i]) || centers[i]<0 || centers[i]>2)return false;
        for(float v:out[i])if(!std::isfinite(v) || std::abs(v)>2.0f)return false;
    }
    return true;
}
bool capture_airfit_reference(const GeometryBinding& binding,std::array<int,2>& out,std::string& error) noexcept {
    if(!binding.bound){error="No suspension binding";return false;}
    const auto count=binding.vehicle.wheel_count;
    if(!supported_wheel_count(count)){error="Unsupported wheel count";return false;}
    std::array<float,4> secondary{};
    for(unsigned i=0;i<count;++i){
        const auto rt=binding.wheels[i].runtime;
        std::uintptr_t owner{};
        if(!rt || !read(rt,owner) || owner!=binding.vehicle.address || !read(rt+0x4c,secondary[i]) ||
           !std::isfinite(secondary[i]) || std::abs(secondary[i])>1){error="Native height reference unavailable";return false;}
    }
    if(count==2){
        out={static_cast<int>(std::lround(secondary[0]*1000)),static_cast<int>(std::lround(secondary[1]*1000))};
        return true;
    }
    if(std::abs(secondary[0]-secondary[1])>.001f || std::abs(secondary[2]-secondary[3])>.001f){error="Native left/right height references differ";return false;}
    out={static_cast<int>(std::lround((secondary[0]+secondary[1])*500)),static_cast<int>(std::lround((secondary[2]+secondary[3])*500))};return true;
}
bool reconcile_wheel(const WheelBinding& old,WheelBinding& now) noexcept {
    const auto close_scalar=[](float a,float b) {return std::abs(a-b)<0.00001f;};
    const auto same_basis=[&](const WheelBasis& a,const WheelBasis& b) {
        for(unsigned j=0;j<12;++j) if(!close_scalar(a[j],b[j])) return false;
        return true;
    };
    const bool same_runtime=old.runtime==now.runtime && old.info==now.info;
    now.travel_locked=same_runtime && old.travel_locked;
    const bool same_root=old.root_x==now.root_x;
    const float current_height=now.original_height;
    const bool known_height=close_scalar(current_height,old.original_height) || close_scalar(current_height,old.applied_height);
    const bool known_basis=same_basis(now.original_basis,old.original_basis) || same_basis(now.original_basis,old.applied_basis);
    if((same_runtime && !known_height) || (same_root && !known_basis)) return false;
    if(known_height) now.original_height=old.original_height;
    // now.applied_height and applied_basis remain the ACTUAL captured values
    // so the next guarded apply can reconcile a reset or carried-over offset.
    if(known_basis) now.original_basis=old.original_basis;
    if(close_scalar(now.original_x,old.original_x)) {
        now.original_x=old.original_x;now.applied_width_shift=0;
    } else if(close_scalar(now.original_x,old.applied_x) || same_root) {
        now.original_x=old.original_x;now.applied_width_shift=old.applied_width_shift;
    }
    return reconcile_wheel_dimensions(old.dimensions,now.dimensions);
}
bool recover_geometry(GeometryBinding& binding,const VehicleObservation& now,std::string& error) noexcept {
    try {
        const auto& old=binding.vehicle;
        if(!binding.bound || now.handle.lo!=old.handle.lo || now.handle.hi!=old.handle.hi ||
           now.address!=old.address || normalize_identity(now.identity())!=normalize_identity(old.identity())) {
            error="Cannot recover a replaced vehicle identity";return false;
        }
        GeometryBinding replacement;
        if(now.wheel_count!=old.wheel_count){error="Wheel count changed";return false;}
        if(!bind_geometry(now,replacement,error)) return false;
        for(unsigned i=0;i<replacement.vehicle.wheel_count;++i) {
            if(binding.wheels[i].runtime && !replacement.wheels[i].runtime){
                error="Waiting for suspension initialization";return false;
            }
            if(!reconcile_wheel(binding.wheels[i],replacement.wheels[i])) {
                error="Unknown live suspension/orientation override; recovery deferred";return false;
            }
        }
        binding=std::move(replacement);
        return true;
    }catch(...) {return false;}
}
bool restore_geometry(GeometryBinding& binding,std::string& error) noexcept {
    binding.rigid=false;
    return !binding.bound || apply_geometry(binding,{},error);
}
void write_observation(const std::filesystem::path& directory, const VehicleObservation& o) {
    std::filesystem::create_directories(directory);
    std::ofstream meta(directory/"observation.txt", std::ios::trunc);
    if (!meta) throw std::runtime_error("Cannot create diagnostic observation");
    meta << "Read-only wheel observation; no stance writes\nmodel=" << std::hex << o.model
         << "\nplate=" << o.plate << "\nhandle=" << o.handle.lo << ':' << o.handle.hi
         << "\nvehicle=" << o.address << std::dec << "\nwheel_count=" << o.wheel_count << '\n';
    for (const auto& w : o.wheels) {
        meta << "wheel_" << w.hierarchy << '=' << std::hex << w.address << std::dec << " readable=" << w.readable << '\n';
        if (!w.readable) continue;
        std::ofstream bytes(directory/("wheel_"+std::to_string(w.hierarchy)+".bin"), std::ios::binary|std::ios::trunc);
        bytes.write(reinterpret_cast<const char*>(w.bytes.data()), w.bytes.size());
        if (!bytes) throw std::runtime_error("Incomplete wheel diagnostic");
    }
    if (!meta) throw std::runtime_error("Incomplete observation metadata");
}
} // namespace vi_stance
