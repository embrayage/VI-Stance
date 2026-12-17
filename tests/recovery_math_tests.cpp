#include <vi_stance/vehicle.hpp>
#include <iostream>
#include <stdexcept>
#include <cstring>
using namespace vi_stance;
void check(bool value) {if(!value) throw std::runtime_error("Recovery baseline regression");}
struct alignas(16) Runtime {
    std::uintptr_t owner,info;
    std::byte padding[0x20]{};
    float stroke=.26f,unused{},extra{},center=.20f;
    std::byte before_height[8]{};
    float primary{},secondary{};
    std::byte after_height[0x10]{};
    std::array<float,4> history{};
};
static_assert(offsetof(Runtime,center)==0x3c && offsetof(Runtime,history)==0x60);
unsigned resets{};
void reset_history(std::uintptr_t address,bool zero){
    auto& r=*reinterpret_cast<Runtime*>(address);
    r.history.fill(zero?0.0f:r.center);++resets;
}
void check_rigid_travel(){
    GeometryBinding b;b.bound=b.rigid=true;b.vehicle.address=0x100000;b.vehicle.wheel_count=4;
    std::array<Runtime,4> runtimes{};
    std::array<std::array<std::byte,0x1190>,4> wheels{};
    for(unsigned i=0;i<4;++i){
        auto& w=b.wheels[i];auto& r=runtimes[i];r.owner=b.vehicle.address;
        w.info=r.info=0x200000+(i/2)*0x100;
        w.runtime=reinterpret_cast<std::uintptr_t>(&r);w.wheel=reinterpret_cast<std::uintptr_t>(wheels[i].data());
        std::memcpy(wheels[i].data()+0x1180,&w.runtime,sizeof(w.runtime));
    }
    std::string error;
    runtimes[3].owner=0;
    check(!sync_static_travel(b,reset_history,error) && resets==0 && runtimes[0].stroke==.26f);
    runtimes[3].owner=b.vehicle.address;
    check(sync_static_travel(b,reset_history,error) && resets==4);
    for(const auto& r:runtimes)check(r.stroke>.20f && r.stroke<=.200051f && r.center==.20f && r.history[3]==r.center);
    check(sync_static_travel(b,reset_history,error) && resets==4);
    // Measured front/rear neutral position at 0 mm: 130 mm, not 0.05 mm.
    for(unsigned i=0;i<4;++i){runtimes[i].stroke=i<2?.205f:.215f;runtimes[i].center=.13f;}
    check(sync_static_travel(b,reset_history,error) && resets==8);
    for(const auto& r:runtimes)check(r.center==.13f && r.history[0]==.13f && r.stroke>.13f && r.stroke<=.130051f);
    runtimes[1].history[1]=.09f;
    check(sync_static_travel(b,reset_history,error) && resets==9 && runtimes[1].history[1]==.13f);
    b.rigid=false;
    for(auto& r:runtimes){r.stroke=.26f;r.center=.16f;}
    check(sync_static_travel(b,reset_history,error) && resets==13);
    for(const auto& r:runtimes)check(r.history[0]==.16f && r.stroke==.26f);
    check(sync_static_travel(b,reset_history,error) && resets==13);
    // The second bike wheel is the rear, not the right front.
    b.vehicle.wheel_count=2;b.wheels[2]={};b.wheels[3]={};b.rigid=true;
    runtimes[0].secondary=.013f;runtimes[1].secondary=-.007f;
    runtimes[0].primary=.015f;runtimes[1].primary=-.025f;
    b.wheels[0].original_height=.01f;b.wheels[1].original_height=-.02f;
    std::array<int,2> refs{};
    check(capture_airfit_reference(b,refs,error) && refs[0]==13 && refs[1]==-7);
    const Stance stance={-30,55,80,40,90,-120};
    std::array<float,4> current{},target{};
    check(suspension_targets(b,stance,nullptr,current,target,error));
    check(current[0]==.015f && current[1]==-.025f && std::abs(target[0]+.02f)<1e-6f && std::abs(target[1]-.02f)<1e-6f);
    runtimes[0].secondary=.023f;runtimes[1].secondary=-.037f;
    check(suspension_targets(b,stance,&refs,current,target,error));
    check(std::abs(target[0]+.03f)<1e-6f && std::abs(target[1]-.05f)<1e-6f);
    check(sync_static_travel(b,reset_history,error) && resets==15);
    check(b.wheels[0].travel_locked && b.wheels[1].travel_locked && !b.wheels[2].travel_locked && !b.wheels[3].travel_locked);
    check(runtimes[2].stroke==.26f && runtimes[3].stroke==.26f);
    b.rigid=false;
    for(auto& r:runtimes){r.stroke=.22f;r.center=.12f;}
    check(sync_static_travel(b,reset_history,error) && resets==17 && !b.wheels[1].travel_locked);
    runtimes[1].owner=0;
    check(!suspension_targets(b,stance,&refs,current,target,error) && !capture_airfit_reference(b,refs,error));
}
int main() {
    try {
        check_rigid_travel();
        WheelBinding old{};old.wheel=1;old.runtime=2;old.info=3;old.root_x=4;
        old.original_height=0.01f;old.applied_height=-0.04f;
        old.original_x=-0.02f;old.applied_x=-0.04f;old.applied_width_shift=-0.02f;
        old.original_basis={1,0,0,0,0,1,0,0,0,0,1,0};
        old.applied_basis=camber_target(old.original_basis,true,-25);
        old.dimensions.original={0.433f,0.2367f,0.325f,0.325f};
        old.dimensions.source={0.433f,0.2367f,0.325f,0.845357f};
        wheel_dimension_target(old.dimensions,120,135,old.dimensions.applied,old.dimensions.applied_source);
        for(bool carry_offsets:{false,true}) {
            WheelBinding fresh{};fresh.wheel=10;fresh.runtime=20;fresh.info=30;fresh.root_x=40;
            fresh.original_height=fresh.applied_height=carry_offsets?old.applied_height:old.original_height;
            fresh.original_x=fresh.applied_x=carry_offsets?old.applied_x:old.original_x;
            fresh.original_basis=fresh.applied_basis=carry_offsets?old.applied_basis:old.original_basis;
            fresh.dimensions.original=fresh.dimensions.applied=carry_offsets?old.dimensions.applied:old.dimensions.original;
            fresh.dimensions.source=fresh.dimensions.applied_source=carry_offsets?old.dimensions.applied_source:old.dimensions.source;
            check(reconcile_wheel(old,fresh));
            check(fresh.original_height==old.original_height && fresh.original_basis==old.original_basis && fresh.original_x==old.original_x);
            check(fresh.dimensions.original==old.dimensions.original && fresh.dimensions.source==old.dimensions.source);
            check(std::abs(height_target(fresh.original_height,-50)-old.applied_height)<0.000001f);
            check(camber_target(fresh.original_basis,true,-25)==old.applied_basis);
            check(std::abs(persistent_track_target(fresh.applied_x,fresh.original_x,fresh.applied_width_shift,-0.02f)-old.applied_x)<0.000001f);
        }
        auto override=old;override.original_height=0.2f;
        check(!reconcile_wheel(old,override)); // Same live storage, unknown override.
        auto authored=old;authored.runtime=200;authored.info=300;authored.original_height=0.2f;
        check(reconcile_wheel(old,authored) && authored.original_height==0.2f);
        std::cout<<"PASS: rebuilt storage with vanilla/carried offsets, no double height/track/camber/diameter/tire width, live override guard\n";
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
