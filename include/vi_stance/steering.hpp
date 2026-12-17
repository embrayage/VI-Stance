#pragma once
#include "vi_stance/vehicle.hpp"
#include <bit>
#include <cmath>
#include <optional>
#include <algorithm>
#include <new>

namespace vi_stance {
// The two floats are a single calibration. Keep the exact original inverse,
// including any rounding introduced by the game.
struct SteeringLock {
    float radians{}, inverse{};
    bool valid() const noexcept {
        return radians>=0.2f && radians<=1.55f && std::abs(radians*inverse-1.f)<0.0001f;
    }
    bool operator==(const SteeringLock&) const = default;
};
struct SteeringTarget {
    std::uintptr_t car{}, root{}, part{}, model_part{};
    std::uint32_t entity{};
    std::array<std::uintptr_t,2> axles{},rear_wheels{};
    bool linked() const noexcept {return axles[0]==axles[1];}
    bool operator==(const SteeringTarget&) const = default;
};
struct Grip {
    float peak{},sliding{},off_peak{},off_sliding{};
    bool valid() const noexcept {
        for(float value:{peak,sliding,off_peak,off_sliding})
            if(!(value>=0 && value<=10))return false;
        return true;
    }
    bool operator==(const Grip&) const = default;
};
static_assert(sizeof(Grip)==16);
inline constexpr int grip_min=50,grip_max=250,grip_step=5,grip_reset=115;
inline constexpr Grip drift_grip{1.15f,1.30f,1.05f,1.23f};
// Some models have a single private axle record. Only when peaks differ,
// use the wheel's own road-peak reference on the rear pair. Immutable records
// have process lifetime so even a late physics reader cannot see freed data.
inline const Grip* rear_peaks() noexcept {
    using Table=std::array<Grip,1+(grip_max-grip_min)/grip_step>;
    static const Table* const table=[]{
        auto* values=new(std::nothrow) Table{};
        if(values)for(int i=grip_min;i<=grip_max;i+=grip_step){
            auto& g=(*values)[(i-grip_min)/grip_step];g=drift_grip;g.peak=i/100.f;
        }
        return values;
    }();
    return table?table->data():nullptr;
}
inline std::uintptr_t rear_peak_address(float value) noexcept {
    if(!(value>=grip_min/100.f && value<=grip_max/100.f))return 0;
    const auto i=static_cast<int>(std::lround(value*100));
    const auto table=rear_peaks();
    if(!table || i%grip_step || i/100.f!=value)return 0;
    return reinterpret_cast<std::uintptr_t>(table+(i-grip_min)/grip_step);
}
struct SteeringCalibration {
    SteeringLock lock;
    float loss{};
    float bias{};
    std::array<Grip,2> grip{};
    bool valid() const noexcept {return lock.valid() && loss>=0.f && loss<=10.f && bias>=0 && bias<=1 &&
        grip[0].valid() && grip[1].valid();}
    bool operator==(const SteeringCalibration&) const = default;
};
// Vectre Mod Shop measurements. No suspension, engine or gearing edits.
inline constexpr SteeringCalibration drift_calibration{{1.31f,1.f/1.31f},0.f,.5245f,{drift_grip,drift_grip}};
struct SteeringSample {
    SteeringTarget target;
    SteeringCalibration live,stock;
    std::uintptr_t rear_ref{};
    SteeringCalibration baseline() const noexcept {
        // Returning the suspension to stock can leave the Drift lock behind.
        // Use the model's own lock only for that signature, not for other tunes.
        auto result=live;
        if(live.lock==drift_calibration.lock && live.loss>0 && live.loss==stock.loss &&
           stock.valid() && stock.lock.radians<live.lock.radians)result.lock=stock.lock;
        return result;
    }
};
// Never write a model's shared handling. The runtime list must contain the
// steering part, and neither of its two authored parent lists may contain it.
template<class Read>
std::optional<SteeringSample> read_steering(const VehicleObservation& car,std::uintptr_t base,Read read) noexcept {
    if(!base || !car.address || car.wheel_count!=4)return {};
    SteeringSample sample{};
    auto& t=sample.target;
    t.car=car.address;
    if(!read(t.car+0x9c,t.entity) || (t.entity&0x3e0000)!=0x40000)return {};
    for(const auto& wheel:car.wheels){
        std::uintptr_t owner{},root{},part{};
        if(!wheel.address || !read(wheel.address+0x1160,owner) || owner!=t.car ||
           !read(wheel.address+0x1168,root) || !root || !read(wheel.address+0x1170,part) ||
           !part || (part&7) || (t.root && (root!=t.root || part!=t.part)))return {};
        t.root=root;t.part=part;
    }
    std::uintptr_t type{};
    std::uint32_t private_copy{};
    if(!read(t.part,type) || type!=base+0x65594c0 ||
       !read(t.root+0x50,private_copy) || private_copy!=1)return {};
    std::uintptr_t data{};
    std::uint16_t size{};
    if(!read(t.part+0x1f8,data) || !data || (data&3) || !read(t.part+0x200,size) || (size!=1 && size!=2))return {};
    for(unsigned offset:{0u,0x30u,0x48u}){
        auto list=t.root;
        if(offset && (!read(t.root+offset,list) || !list || list==t.root))return {};
        std::uint32_t count{};
        std::uintptr_t array{};
        if(!read(list,type) || type!=base+0x6559a90 ||
           !read(list+0x14,count) || !count || count>64 || !read(list+0x18,array) || !array)return {};
        unsigned matches=0;
        for(unsigned i=0;i<count;++i){
            std::uintptr_t element{};
            if(!read(array+8*i,element))return {};
            if(element==t.part)++matches;
            if(offset && element){
                if(!read(element,type))return {};
                if(type==base+0x65594c0){
                    std::uintptr_t shared{};std::uint16_t n{};
                    if(!read(element+0x1f8,shared) || !read(element+0x200,n) || n>64 ||
                       (shared && data<shared+0x34u*n && shared<data+0x34u*size))return {};
                    if(offset==0x48){
                        if(t.model_part)return {};
                        t.model_part=element;
                    }
                }
            }
        }
        if(matches!=(offset?0u:1u))return {};
    }
    // Follow actual wheel links; never assume the array is in axle order.
    for(unsigned i=0;i<4;++i){
        const auto w=car.wheels[i].address;
        std::uintptr_t record{},peak{},slide{};
        if(!read(w+0x1178,record) || (record!=data && !(size==2 && record==data+0x34)) ||
           !read(w+0xaf0,peak) || !read(w+0xaf8,slide) || slide!=record+0x28)return {};
        auto& slot=t.axles[i/2];
        if(i%2 && slot!=record)return {};
        slot=record;
        if(i>=2){
            t.rear_wheels[i-2]=w;
            if(i==3 && peak!=sample.rear_ref)return {};
            sample.rear_ref=peak;
        }
        Grip grip{};
        if(!read(record+0x24,grip))return {};
        if(peak!=record+0x24){
            if(size!=1 || i<2 || !peak || !read(peak,grip.peak) || rear_peak_address(grip.peak)!=peak)return {};
        }
        if(i%2 && sample.live.grip[i/2]!=grip)return {};
        sample.live.grip[i/2]=grip;
    }
    if(t.linked()!=(size==1) || !read(t.part+8,sample.live.lock) || !read(t.part+0x100,sample.live.bias) ||
       !read(t.part+0x108,sample.live.loss) || !sample.live.valid())return {};
    if(t.model_part && (!read(t.model_part+8,sample.stock.lock) || !read(t.model_part+0x108,sample.stock.loss)))return {};
    return sample;
}

std::optional<SteeringSample> inspect_steering(const VehicleObservation&) noexcept;
bool replace_steering(const SteeringSample&,SteeringCalibration) noexcept;

struct SteeringOverride {
    std::optional<SteeringSample> original;
    SteeringCalibration applied=drift_calibration;
    bool active() const noexcept {return original.has_value();}
    bool enable(const VehicleObservation& car) noexcept {
        if(active() || car.wheel_count!=4)return false;
        const auto current=inspect_steering(car);
        if(!current || (current->live!=drift_calibration && !replace_steering(*current,drift_calibration)))return false;
        original=current;applied=drift_calibration;
        return true;
    }
    int peak(unsigned axle) const noexcept {
        return static_cast<int>(std::lround(applied.grip[axle].peak*100));
    }
    bool adjust(const VehicleObservation& car,unsigned axle,int step) noexcept {
        if(!active() || axle>1)return false;
        const auto current=inspect_steering(car);
        if(!current || current->target!=original->target || current->live!=applied)return false;
        auto desired=applied;
        desired.grip[axle].peak=(step?std::clamp(peak(axle)+step*grip_step,grip_min,grip_max):grip_reset)/100.f;
        if(desired!=applied && !replace_steering(*current,desired))return false;
        applied=desired;return true;
    }
    bool release(const SteeringSample& current) noexcept {
        if(!active())return true;
        if(current.target!=original->target){original.reset();return false;}
        // Preserve external edits while returning any still-owned field.
        auto desired=current.live;
        const auto before=original->baseline();
        if(desired.lock==applied.lock)desired.lock=before.lock;
        if(desired.loss==applied.loss)desired.loss=before.loss;
        if(desired.bias==applied.bias)desired.bias=before.bias;
        for(unsigned i=0;i<2;++i){
            for(auto field:{&Grip::peak,&Grip::sliding,&Grip::off_peak,&Grip::off_sliding})
                if(desired.grip[i].*field==applied.grip[i].*field)desired.grip[i].*field=before.grip[i].*field;
        }
        if(current.target.linked())desired.grip[1]=desired.grip[0];
        if((desired!=current.live || (current.target.linked() && current.rear_ref!=current.target.axles[1]+0x24)) &&
           !replace_steering(current,desired))return false;
        original.reset();return true;
    }
    bool restore(const VehicleObservation& car) noexcept {
        if(!active())return true;
        const auto current=inspect_steering(car);
        return current && release(*current);
    }
    bool reconcile(const VehicleObservation& car) noexcept {
        if(!active())return true;
        const auto current=inspect_steering(car);
        if(!current || (current->target==original->target && current->live==applied))return true;
        release(*current);
        return active();
    }
};
}
