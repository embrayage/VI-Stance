// Exercise the real plugin tick/selection/commands against a simulated host.
// No game executable, graphics, or guessed live pointers are involved.
#include "../src/plugin.cpp"
#include <iostream>
#include <map>

namespace {
struct SimulatedCar {
    VehicleObservation observation;
    Profile value{};
    bool alive=true,available=true,readable=true;
    unsigned binds{},writes{};
};
std::map<std::uint64_t,SimulatedCar> cars;
std::uint64_t occupied{};
unsigned restores{};
void check(bool value,const char* why) {if(!value) throw std::runtime_error(why);}
vise_status_t VISE_CALL capability(void*,vise_str_view_t,int32_t* yes) { *yes=1;return VISE_OK; }
vise_status_t VISE_CALL native(void*,uint64_t hash,vise_native_ctx_v1* ctx) {
    ctx->return_count=2;
    ctx->returns[0]=0;ctx->returns[1]=0;
    if(hash==vise::natives::PLAYER::GET_PLAYER_PED || hash==vise::natives::PLAYER::PLAYER_PED_ID) {
        ctx->returns[0]=999;return VISE_OK;
    }
    if(hash==vise::natives::PED::GET_VEHICLE_PED_IS_USING) {
        ctx->returns[0]=occupied;return VISE_OK;
    }
    if(hash==vise::natives::PHYSICS::ACTIVATE_PHYSICS) return VISE_OK;
    if(hash==vise::natives::ENTITY::DOES_ENTITY_EXIST) {
        const auto it=cars.find(ctx->args[0]);
        ctx->returns[0]=it!=cars.end() && it->second.alive;return VISE_OK;
    }
    return VISE_ERR_UNAVAILABLE;
}
void make_car(std::uint64_t handle,std::uint64_t model,const char* plate) {
    auto& o=cars[handle].observation;
    o.handle={handle,0};o.address=static_cast<std::uintptr_t>(handle*4096);
    o.component=o.address+100;o.model=model;o.plate=plate;o.wheel_count=4;
    for(unsigned i=0;i<4;++i) o.wheels[i].address=o.address+200+i;
}
void step() {on_tick(nullptr,0.5);}
}
namespace vi_stance {
bool observe_vehicle(vise::NativeHandle handle,VehicleObservation& out,bool) noexcept {
    const auto it=cars.find(handle.lo);
    if(it==cars.end() || !it->second.alive || !it->second.readable) return false;
    out=it->second.observation;return true;
}
bool geometry_bindings_verified() noexcept {return true;}
bool bind_geometry(const VehicleObservation& o,GeometryBinding& out,std::string&) noexcept {
    out={};out.vehicle=o;out.bound=true;++cars[o.handle.lo].binds;return true;
}
bool apply_geometry(GeometryBinding& binding,Profile p,std::string& error) noexcept {
    auto& car=cars[binding.vehicle.handle.lo];
    if(!binding.bound || !car.alive || !same_instance(car.observation,binding.vehicle) || !car.available) {
        error="Simulated unavailable/recycled binding";return false;
    }
    car.value=p;++car.writes;return true;
}
bool restore_geometry(GeometryBinding& binding,std::string& error) noexcept {
    ++restores;return apply_geometry(binding,{},error);
}
void write_observation(const std::filesystem::path&,const VehicleObservation&) {}
}
int main() {
    try {
        vise_host_api_v1 host{};host.size=sizeof(host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;
        host.query_capability=capability;host.invoke_native=native;
        g.host=&host;
        // All accesses are reads of absent profiles; no test writes beside the plugin.
        g.store=std::make_unique<ProfileStore>(std::filesystem::temp_directory_path()/
            ("vi-stance-absent-"+std::to_string(GetCurrentProcessId())));
        make_car(1,123,"CAR A");make_car(2,123,"CAR B");
        occupied=1;step();check(g.identity.has_value(),"Initial selection unavailable");
        execute(Command::FrontHeightDown);execute(Command::RearWidthUp);
        execute(Command::FrontCamberDown);execute(Command::RearCamberUp);
        const Profile tuned{-5,0,0,5,-1,1};
        check(cars[1].value==tuned,"Camber commands must change only the selected axle by 0.1 degree");
        check(!std::filesystem::exists(g.store->directory()),"Unsaved edits wrote a profile");
        const auto stale=g.selection.stamp(Command::Reset);
        occupied=0;step();
        check(!g.identity && g.retained.size()==1,"Exit did not retain the instance");
        check(cars[1].value==tuned && restores==0,"Exit restored vanilla geometry");
        check(!g.selection.accepts(stale),"Exit did not invalidate queued UI commands");
        cars[1].value={};step();
        check(cars[1].value==tuned,"On-foot ticks did not reapply a native reset");
        occupied=2;step();execute(Command::RearCamberDown);
        check(cars[1].value==tuned && cars[2].value==Profile{0,0,0,0,0,-1},"Switch leaked changes across cars");
        occupied=1;step();
        check(cars[1].binds==1 && g.pending==tuned,"Re-entry recaptured an adjusted baseline or lost unsaved edits");
        for(unsigned n=0;n<100;++n) {occupied=0;step();occupied=1;step();}
        check(cars[1].binds==1 && cars[1].value==tuned,"Repeated exit/re-entry accumulated/rebound offsets");
        execute(Command::Reset);
        check(cars[1].value==Profile{},"Explicit Reset failed to zero all six offsets");
        check(cars[2].value==Profile{0,0,0,0,0,-1},"Reset changed another car");
        for(unsigned n=0;n<200;++n) execute(Command::FrontCamberDown);
        check(g.pending.front_camber_tenths==-150 && g.pending.rear_camber_tenths==0,"Negative camber clamp/axle isolation");
        for(unsigned n=0;n<400;++n) execute(Command::FrontCamberUp);
        check(g.pending.front_camber_tenths==150,"Positive camber clamp");
        occupied=0;step();cars[1].available=false;step();
        check(g.retained.size()==2,"Transient unavailability discarded a live tuned vehicle");
        cars[1].available=true;cars[1].value={};step();
        check(cars[1].value.front_camber_tenths==150,"Live vehicle did not recover after temporary override");
        cars[1].readable=false;step();
        check(g.retained.size()==2,"Temporary observation failure discarded a live baseline");
        cars[1].readable=true;occupied=1;step();
        check(cars[1].binds==1 && g.pending.front_camber_tenths==150,"Observation recovery recaptured an adjusted baseline");
        occupied=0;step();
        const auto before=cars[1].writes;
        cars[1].observation.address+=1000;step();
        check(cars[1].writes==before && g.retained.size()==1,"Recycled handle received old geometry");
        const auto other_before=cars[2].writes;
        cars[2].alive=false;step();
        check(g.retained.empty() && cars[2].writes==other_before,"Despawn wrote through stale pointers");
        g.host=nullptr;g.store.reset();
        std::cout<<"PASS: real tick exit/re-entry/switch persistence, 0.1-degree commands, reset, override recovery, despawn/recycled handles; simulated backend only\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
