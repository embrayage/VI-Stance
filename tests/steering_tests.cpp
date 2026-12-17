#include "vi_stance/steering.hpp"
#include <cstring>
#include <iostream>

using namespace vi_stance;
int main(){
    // One instance, four wheels, a private part and two parent templates.
    alignas(8) std::array<std::byte,0x8000> bytes{};
    const auto base=reinterpret_cast<std::uintptr_t>(bytes.data());
    const auto put=[](auto address,auto value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));};
    VehicleObservation car;car.wheel_count=4;car.address=base;
    const auto root=base+0x100,part=base+0x600;
    put(base+0x9c,0x40003u);
    for(unsigned i=0;i<4;++i){
        const auto w=base+0x1000+i*0x1400;
        car.wheels[i].address=w;
        put(w+0x1160,base);put(w+0x1168,root);put(w+0x1170,part);
    }
    for(unsigned i=0;i<3;++i){
        const auto list=root+i*0x100;
        put(list,base+0x6559a90);put(list+0x14,1u);put(list+0x18,list+0x80);
        put(list+0x80,part+i*0x300);
    }
    put(root+0x30,root+0x100);put(root+0x48,root+0x200);put(root+0x50,1u);
    const SteeringCalibration initial{{.72f,1.f/.72f},.82f,.4975f,
        {Grip{1.91f,1.56f,0,0},Grip{1.75f,1.42f,0,0}}},target=drift_calibration;
    const auto records=base+0xf00;
    for(auto offset:{0,0x600}){
        const auto array=records+(offset?0x80:0);
        put(part+offset,base+0x65594c0);put(part+offset+8,initial.lock);
        put(part+offset+0x100,initial.bias);
        put(part+offset+0x108,initial.loss);
        put(part+offset+0x1f8,array);put(part+offset+0x200,2u);
        for(unsigned j=0;j<2;++j)put(array+j*0x34+0x24,initial.grip[j]);
    }
    for(unsigned i=0;i<4;++i){
        const auto w=car.wheels[i].address,record=records+(i/2)*0x34;
        put(w+0x1178,record);put(w+0xaf0,record+0x24);put(w+0xaf8,record+0x28);
    }
    const auto sample=[&]{
        return read_steering(car,base,[&](auto address,auto& out){
            if(address==rear_peak_address(1.05f)){std::memcpy(&out,reinterpret_cast<void*>(address),sizeof(out));return true;}
            if(address<base || address-base>bytes.size()-sizeof(out))return false;
            std::memcpy(&out,reinterpret_cast<void*>(address),sizeof(out));return true;
        });
    };
    const auto before=bytes;
    const auto a=sample();
    if(!a || a->live!=initial || a->stock.lock!=initial.lock || !replace_steering(*a,target))return 1;
    const auto b=sample();
    if(!b || b->live!=target || b->stock.lock!=initial.lock || replace_steering(*a,initial))return 2;
    if(!replace_steering(*b,initial) || bytes!=before)return 3;
    put(root+0x50,0u);if(sample())return 4;
    bytes=before;put(root+0x180,part);if(sample())return 5;
    bytes=before;put(root+0x280,part);if(sample())return 6;
    bytes=before;put(car.wheels[2].address+0x1170,part+8);if(sample())return 7;
    bytes=before;put(part+12,1.f);if(sample())return 8;
    bytes=before;put(root+0x14,1000u);if(sample())return 9;
    bytes=before;put(car.wheels[3].address+0x1160,base+8);if(sample())return 10;
    bytes=before;put(part+0x108,.61f);
    if(replace_steering(*a,target) || !sample() || sample()->live.lock!=initial.lock)return 11;
    bytes=before;put(part+8,target.lock);
    if(!sample() || sample()->baseline()!=initial)return 12;
    bytes=before;car.wheel_count=2;if(sample())return 13;car.wheel_count=4;
    put(part+0x200,3u);if(sample())return 14;
    bytes=before;put(part+0x600+0x1f8,records);if(sample())return 15;
    bytes=before;put(car.wheels[1].address+0xaf0,records+0x58);if(sample())return 16;
    bytes=before;put(records+0x34+0x30,.76f);
    const auto raced=bytes;
    if(replace_steering(*a,target) || bytes!=raced)return 17;
    bytes=before;put(part+0x200,1u);
    for(unsigned i=2;i<4;++i){
        const auto w=car.wheels[i].address;
        put(w+0x1178,records);put(w+0xaf0,records+0x24);put(w+0xaf8,records+0x28);
    }
    const auto linked_before=bytes;
    const auto linked=sample();
    auto split=drift_calibration;split.grip[1].peak=1.05f;
    if(!linked || !linked->target.linked() || !replace_steering(*linked,split))return 18;
    const auto custom=sample();
    if(!custom || custom->live!=split || !replace_steering(*custom,linked->live) || bytes!=linked_before)return 19;
    put(car.address+0x9c,0x440003u);
    if(replace_steering(*linked,target))return 20;
    bytes=linked_before;put(car.wheels[3].address+0xaf0,records+0x28);
    const auto changed=bytes;
    if(replace_steering(*linked,split) || bytes!=changed)return 21;
    std::cout<<"PASS: private steering, exact restoration, stale/shared/invalid rejection\n";
}
