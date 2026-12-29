// Exercise the real plugin tick/selection/commands against a simulated host.
// No game executable, graphics, or guessed live pointers are involved.
#include "../src/plugin.cpp"
#include <iostream>
#include <map>
#include <fstream>
#include <bit>

namespace {
struct SimulatedCar {
    VehicleObservation observation;
    Profile value{};
    bool alive=true,available=true,readable=true;
    unsigned generation{},bound_generation{};
    unsigned binds{},writes{};
    float speed{};
    bool engine_running=true,engine_readable=true;
    int native_secondary{};double world_height{};
    bool sleepy_physics{},wake_available=true;unsigned wakes{};Profile body_pose{};
    bool initialize_on_wake{};
    bool waiting_for_collision{},attached{},static_body{};
    unsigned dynamic_requests{};
    bool ignores_wake{},velocity_available=true;
    vise::Vec3 velocity{};
    unsigned velocity_writes{};
    SuspensionSample travel{};
    std::array<float,4> neutral{};
};
std::map<std::uint64_t,SimulatedCar> cars;
std::uint64_t occupied{};
unsigned restores{};
bool switching{};
GeometryBackend simulated_backend=GeometryBackend::Classic;
unsigned native_calls{};
std::uint64_t last_vehicle{},active_ped=999;
std::vector<vise::NativeHandle> nearby_cars;
std::vector<std::uint64_t> nearby_array;
std::map<std::uint64_t,vise::Vec3> scene_positions;
std::map<std::uint64_t,int> interiors;
bool nearby_available=true;
void check(bool value,const char* why) {if(!value) throw std::runtime_error(why);}
vise_status_t VISE_CALL capability(void*,vise_str_view_t,int32_t* yes) { *yes=1;return VISE_OK; }
vise_status_t VISE_CALL native(void*,uint64_t hash,vise_native_ctx_v1* ctx) {
    ++native_calls;
    ctx->return_count=2;
    ctx->returns[0]=0;ctx->returns[1]=0;
    if(hash==vise::natives::PLAYER::GET_PLAYER_PED || hash==vise::natives::PLAYER::PLAYER_PED_ID) {
        ctx->returns[0]=active_ped;return VISE_OK;
    }
    if(hash==vise::natives::PED::GET_VEHICLE_PED_IS_USING) {
        ctx->returns[0]=occupied;return VISE_OK;
    }
    if(hash==vise::natives::PHYSICS::ACTIVATE_PHYSICS){
        auto& car=cars[ctx->args[0]];if(!car.wake_available)return VISE_ERR_UNAVAILABLE;
        ++car.wakes;if(car.initialize_on_wake)car.available=true;
        if(car.sleepy_physics && !car.waiting_for_collision && !car.static_body && !car.ignores_wake)car.body_pose=car.value;
        return VISE_OK;
    }
    if(hash==vise::natives::VEHICLE::IS_VEHICLE_SEAT_FREE){ctx->returns[0]=ctx->args[0]!=occupied;return VISE_OK;}
    if(hash==vise::natives::ENTITY::IS_ENTITY_WAITING_FOR_WORLD_COLLISION){ctx->returns[0]=cars.at(ctx->args[0]).waiting_for_collision;return VISE_OK;}
    if(hash==vise::natives::ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY){ctx->returns[0]=!cars.at(ctx->args[0]).waiting_for_collision;return VISE_OK;}
    if(hash==vise::natives::ENTITY::IS_ENTITY_ATTACHED){ctx->returns[0]=cars.at(ctx->args[0]).attached;return VISE_OK;}
    if(hash==vise::natives::ENTITY::DOES_ENTITY_HAVE_PHYSICS){ctx->returns[0]=cars.at(ctx->args[0]).available;return VISE_OK;}
    if(hash==vise::natives::ENTITY::IS_ENTITY_STATIC){ctx->returns[0]=cars.at(ctx->args[0]).static_body;return VISE_OK;}
    if(hash==vise::natives::ENTITY::IS_ENTITY_IN_AIR){ctx->returns[0]=0;return VISE_OK;}
    if(hash==vise::natives::ENTITY::SET_ENTITY_DYNAMIC){
        if(ctx->arg_count!=3 || ctx->args[2]!=1)return VISE_ERR_INVALID_ARG;
        auto& car=cars.at(ctx->args[0]);++car.dynamic_requests;car.static_body=false;return VISE_OK;
    }
    if(hash==vise::natives::ENTITY::GET_ENTITY_VELOCITY){
        const auto& car=cars.at(ctx->args[0]);
        if(!car.velocity_available || ctx->arg_count!=3 || std::int32_t(ctx->args[2])!=-1)return VISE_ERR_UNAVAILABLE;
        ctx->returns[0]=std::bit_cast<std::uint32_t>(car.velocity.x)|(std::uint64_t(std::bit_cast<std::uint32_t>(car.velocity.y))<<32);
        ctx->returns[1]=std::bit_cast<std::uint32_t>(car.velocity.z);return VISE_OK;
    }
    if(hash==vise::natives::ENTITY::SET_ENTITY_VELOCITY){
        auto& car=cars.at(ctx->args[0]);++car.velocity_writes;
        if(ctx->arg_count!=4 || std::bit_cast<float>(std::uint32_t(ctx->args[2]))!=car.velocity.x ||
           std::bit_cast<float>(std::uint32_t(ctx->args[2]>>32))!=car.velocity.y ||
           std::bit_cast<float>(std::uint32_t(ctx->args[3]))!=-0.05f)return VISE_ERR_INVALID_ARG;
        car.ignores_wake=false;return VISE_OK;
    }
    if(hash==vise::natives::ENTITY::GET_ENTITY_SPEED){ctx->returns[0]=std::bit_cast<std::uint32_t>(cars[ctx->args[0]].speed);return VISE_OK;}
    if(hash==vise::natives::VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING){const auto& car=cars[ctx->args[0]];if(!car.engine_readable)return VISE_ERR_UNAVAILABLE;ctx->returns[0]=car.engine_running;return VISE_OK;}
    if(hash==vise::natives::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS) {ctx->returns[0]=switching;return VISE_OK;}
    if(hash==vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE) {ctx->returns[0]=last_vehicle;return VISE_OK;}
    if(hash==vise::natives::PED::GET_PED_NEARBY_VEHICLES){
        if(!nearby_available)return VISE_ERR_UNAVAILABLE;
        if(ctx->arg_count!=3 || !ctx->args[2])return VISE_ERR_INVALID_ARG;
        nearby_array.assign(5+nearby_cars.size()*2,0);nearby_array[2]=nearby_cars.size();
        for(std::size_t i=0;i<nearby_cars.size();++i){nearby_array[5+i*2]=nearby_cars[i].lo;nearby_array[6+i*2]=nearby_cars[i].hi;}
        reinterpret_cast<std::uint64_t*>(ctx->args[2])[0]=reinterpret_cast<std::uintptr_t>(nearby_array.data());return VISE_OK;
    }
    if(hash==vise::natives::ENTITY::GET_ENTITY_MODEL){const auto it=cars.find(ctx->args[0]);ctx->returns[0]=it!=cars.end() && it->second.alive?it->second.observation.model:0;return VISE_OK;}
    if(hash==vise::natives::INTERIOR::GET_INTERIOR_FROM_ENTITY){
        const auto it=interiors.find(ctx->args[0]);if(it==interiors.end())return VISE_ERR_UNAVAILABLE;
        ctx->returns[0]=it->second;return VISE_OK;
    }
    if(hash==vise::natives::ENTITY::GET_ENTITY_COORDS){
        const auto it=scene_positions.find(ctx->args[0]);if(it==scene_positions.end())return VISE_ERR_UNAVAILABLE;
        ctx->returns[0]=std::bit_cast<std::uint32_t>(it->second.x)|(static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(it->second.y))<<32);
        ctx->returns[1]=std::bit_cast<std::uint32_t>(it->second.z);return VISE_OK;
    }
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
std::optional<ShopSample> inspect_shop(vise::NativeHandle) noexcept {return {};}
bool change_shop(const ShopTarget&,const ShopWords&,const ShopWords&) noexcept {return false;}
std::optional<SteeringSample> inspect_steering(const VehicleObservation&) noexcept {return {};}
bool replace_steering(const SteeringSample&,SteeringCalibration) noexcept {return false;}
bool observe_vehicle(vise::NativeHandle handle,VehicleObservation& out,bool) noexcept {
    const auto it=cars.find(handle.lo);
    if(it==cars.end() || !it->second.alive || !it->second.readable) return false;
    out=it->second.observation;return true;
}
GeometryBackend geometry_backend() noexcept {return simulated_backend;}
bool read_suspension_sample(const GeometryBinding& b,SuspensionSample& out,std::array<float,4>& centers) noexcept {
    const auto& car=cars.at(b.vehicle.handle.lo);out=car.travel;centers=car.neutral;return true;
}
bool bind_geometry(const VehicleObservation& o,GeometryBinding& out,std::string&) noexcept {
    auto& car=cars[o.handle.lo];
    if(!car.available) return false;
    out={};out.vehicle=o;out.bound=true;car.bound_generation=car.generation;++car.binds;return true;
}
bool apply_geometry(GeometryBinding& binding,Profile p,std::string& error) noexcept {
    auto& car=cars[binding.vehicle.handle.lo];
    if(!binding.bound || !car.alive || !same_instance(car.observation,binding.vehicle) || !car.available || car.bound_generation!=car.generation) {
        error="Simulated unavailable/recycled binding";return false;
    }
    car.value=p;car.world_height=p.front_height_mm+car.native_secondary;++car.writes;return true;
}
bool apply_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,std::string& e) noexcept {return apply_geometry(b,with_stance(p,s),e);}
bool capture_airfit_reference(const GeometryBinding& b,std::array<int,2>& out,std::string&) noexcept {out={cars[b.vehicle.handle.lo].native_secondary,cars[b.vehicle.handle.lo].native_secondary};return true;}
bool apply_controlled_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,const std::array<int,2>& refs,bool,std::string& e) noexcept {const bool ok=apply_airfit_geometry(b,p,s,e);if(ok)cars[b.vehicle.handle.lo].world_height=cars[b.vehicle.handle.lo].value.front_height_mm+refs[0];return ok;}
bool recover_geometry(GeometryBinding& binding,const VehicleObservation& now,std::string& error) noexcept {
    return binding.bound && same_instance(binding.vehicle,now) && bind_geometry(now,binding,error);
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
        make_car(99,123,"BOOT");occupied=99;
        for(auto mode:{GeometryBackend::Unsupported,GeometryBackend::Searching}){
            simulated_backend=mode;
            g.queue.push_back(g.selection.stamp(MenuChange{Command::FrontHeightUp}));
            g.air_queue.push_back(g.selection.stamp(std::string("air_apply_1")));
            for(int i=0;i<6;++i)step();
            check(!native_calls && !g.identity && g.queue.empty() && g.air_queue.empty(),
                  "Unverified game image allowed vehicle calls or retained edits");
        }
        simulated_backend=GeometryBackend::Classic;
        step();check(g.identity.has_value(),"Initial selection unavailable");
        check(cars[99].value==Profile{},"Queued edit replayed on late detection");
        simulated_backend=GeometryBackend::Searching;
        const auto calls=native_calls;
        step();
        check(!g.identity && g.retained.empty() && calls==native_calls,"Lost image retained stale game references");
        cars.erase(99);
        make_car(1,123,"CAR A");make_car(2,123,"CAR B");occupied=1;
        simulated_backend=GeometryBackend::Native;
        step();check(g.identity.has_value(),"Native vehicle unavailable");
        execute(Command::FrontHeightDown);execute(Command::RearWidthUp);
        execute(Command::FrontCamberDown);execute(Command::RearCamberUp);
        execute(Command::FrontDiameterUp);execute(Command::RearDiameterDown);
        execute(Command::FrontWheelWidthDown);execute(Command::RearWheelWidthUp);
        const Profile tuned{-5,0,0,5,-1,1,101,99,99,101};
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
        check(cars[1].value==Profile{},"Explicit Reset failed to restore all ten values (scales to 100 percent)");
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
        // Simulate a mission rebuilding internal wheel/suspension storage while
        // preserving the car's logical handle/model/plate.
        occupied=1;step();execute(Command::RearCamberDown);
        const auto mission_profile=g.pending;
        ++cars[1].generation;cars[1].value={};step();
        check(g.geometry_applied && cars[1].value==mission_profile,"Mission rebuild remained stuck on stale bindings");
        switching=true;const auto before_switch=cars[1].writes;step();
        check(!g.identity && cars[1].writes==before_switch,"Character switch wrote during transition");
        ++active_ped;++cars[1].generation;cars[1].value={};switching=false;step();
        check(g.pending==mission_profile && cars[1].value==mission_profile,"Character switch lost desired settings/recovery");
        // Every row reset must leave the other nine values unchanged.
        for(const auto& row:settings) {
            g.pending={-20,15,30,-10,-12,7,110,95,120,90};apply_pending();
            auto expected=g.pending;expected.*(row.field)=row.neutral;
            g.queue.push_back(g.selection.stamp(MenuChange{row.reset}));on_tick(nullptr,0.01);
            check(g.pending==expected && cars[1].value==expected,"Per-setting RESET affected another field");
        }
        for(const auto* bad:{"set_9_76","set_3_46","set_0_81","set_6_301","set_0_-1","set_10_0","set_2_1x","set_3_9999"})
            check(!slider_change(bad),"Invalid absolute slider request accepted");
        const auto before_sliders=g.pending;
        for(unsigned index=0;index<10;++index){
            const auto& row=settings[index];
            const auto command=slider_change("set_"+std::to_string(index)+"_1");
            auto expected=g.pending;
            expected.*row.field=row.camber?-149:row.neutral?76:-195;
            check(command.has_value(),"Slider position missing");
            g.queue.push_back(g.selection.stamp(*command));on_tick(nullptr,.05);
            check(g.pending==expected && cars[1].value==expected,"Absolute edit changed the wrong setting");
        }
        g.pending=before_sliders;apply_pending();
        for(unsigned n=0;n<200;++n)execute(Command::FrontDiameterDown);
        check(g.pending.front_wheel_diameter_percent==75,"Minimum diameter clamp");
        for(unsigned n=0;n<200;++n){execute(Command::FrontDiameterUp);execute(Command::RearDiameterUp);}
        check(g.pending.front_wheel_diameter_percent==120 && g.pending.rear_wheel_diameter_percent==120,
              "Both diameter controls must stop at +20 percent");
        for(unsigned n=0;n<200;++n)execute(Command::RearWheelWidthUp);
        check(g.pending.rear_wheel_width_percent==150 && g.pending.front_wheel_width_percent==120,"Wheel-width clamp/axle isolation");
        for(unsigned n=0;n<100;++n){execute(Command::FrontHeightDown);execute(Command::RearHeightUp);execute(Command::FrontWidthUp);execute(Command::RearWidthDown);}
        check(g.pending.front_height_mm==-200 && g.pending.rear_height_mm==200 &&
              g.pending.front_track_width_mm==200 && g.pending.rear_track_width_mm==-200,
              "Extended independent height/track bounds must clamp at +/-200 mm");
        // A recreated last-player vehicle is discovered while on foot, without
        // forcing the player to re-enter it just to apply an existing profile.
        g.store->save({123,"CAR A"},mission_profile);
        cars[1].alive=false;make_car(3,123,"CAR A");occupied=0;last_vehicle=3;step();
        check(!g.identity && cars[3].value==mission_profile,"Recreated last-player car did not load its saved profile on foot");
        make_car(4,456,"LATEIO");last_vehicle=0;occupied=4;
        g.store->save({456,"LATEIO"},mission_profile);
        {std::ofstream broken(g.store->path_for({456,"LATEIO"}));broken<<"schema=3\n";}
        step();check(!g.profile_loaded && !g.geometry_applied,"Corrupt initial profile silently applied zero offsets");
        g.store->save({456,"LATEIO"},mission_profile);step();
        check(g.geometry_applied && cars[4].value==mission_profile,"Profile read was not retried on the same selection");
        make_car(5,789,"LATERIG");g.store->save({789,"LATERIG"},mission_profile);
        cars[5].available=false;occupied=5;step();occupied=0;step();
        cars[5].available=true;step();
        check(cars[5].value==mission_profile,"Failed initial binding lost its profile when player exited");
        // Real plugin Airfit flow: explicit slot saves, smooth endpoints,
        // retained animation on foot, automatic state changes and stale actions.
        g.air_store=std::make_unique<AirfitStore>(g.store->directory()/"airlift");
        make_car(6,999,"AIR TEST");occupied=6;step();
        g.pending={-10,15,20,25,-5,10,110,115,130,140};apply_pending();
        const auto initial=g.pending;air_command("air_mode_static");cars[6].native_secondary=20;step();
        check(g.geometry.rigid && cars[6].value==initial && cars[6].world_height==initial.front_height_mm &&
            g.air_store->load({999,"AIR TEST"}).is_static(),"Enabling Static without presets changed the stance");
        cars[6].native_secondary=0;air_command("air_mode_airfit");
        air_command("air_save_1");const auto preset1=g.pending;
        g.pending={-80,-50,60,55,-35,-20,110,115,130,140};apply_pending();air_command("air_save_2");const auto preset2=g.pending;
        g.pending=preset1;apply_pending();air_command("air_order_front");air_command("air_apply_2");
        for(int i=0;i<20;++i)on_tick(nullptr,.05);
        check(cars[6].value.front_height_mm==preset2.front_height_mm && cars[6].value.rear_height_mm==preset1.rear_height_mm,"Plugin sequencing moved the rear before front completed");
        for(int i=0;i<22;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2 && !g.air.transition.active(),"Plugin transition failed exact endpoint or changed wheel dimensions");
        air_command("air_apply_1");on_tick(nullptr,.05);occupied=0;
        for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1,"Airfit stopped when leaving the vehicle");
        occupied=6;step();check(g.air.config.presets[1].saved,"Re-entry lost the per-vehicle presets");
        air_command("air_auto");cars[6].speed=2;cars[6].native_secondary=40;
        for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Moving preset not selected automatically");
        check(cars[6].world_height==preset2.front_height_mm,"Native moving offset was added on top of Airfit");
        air_command("air_apply_1");for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1 && g.air.automatic.manual(),"Auto defeated a manual preset before a speed-state change");
        cars[6].speed=0;cars[6].native_secondary=0;for(int i=0;i<90;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1 && !g.air.automatic.manual(),"Stopped state failed to release manual override");
        check(cars[6].world_height==preset1.front_height_mm,"Native stopped offset changed the saved stance");
        g.pending.front_height_mm=-120;g.pending.rear_height_mm=-100;apply_pending();air_command("air_save_3");const auto preset3=g.pending;
        air_command("air_parked");air_command("air_parked");air_command("air_parked");
        check(g.air.config.parked==2 && g.air_store->load({999,"AIR TEST"}).parked==2,"Parked selector was not persisted");
        cars[6].speed=2;for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Engine-running vehicle did not use moving mode");
        cars[6].engine_readable=false;for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2 && g.air.automatic.state()==AirMotion::Moving,"Unavailable engine native was treated as engine off");
        cars[6].engine_readable=true;cars[6].engine_running=false;on_tick(nullptr,.05);
        for(int i=0;i<9;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2 && !g.air.transition.active(),"Engine-off animation started before 0.5 seconds");
        on_tick(nullptr,.05);
        check(g.air.automatic.state()==AirMotion::Parked && g.air.transition.active() && cars[6].value!=preset3,"Engine-off preset was not a smooth transition");
        occupied=0;for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset3,"Parked transition stopped after leaving the vehicle");
        cars[6].engine_running=true;cars[6].speed=0;for(int i=0;i<10;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset3,"Retained car started raising before the restart delay");
        for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1,"Restart at rest did not return to stopped preset");
        cars[6].speed=2;for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Restart did not recover moving preset");
        occupied=6;step();air_command("air_parked");check(g.air.config.parked==-1,"Parked selector did not cycle back to Off");
        cars[6].engine_running=false;for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Disabled Parked changed existing automatic behavior");
        air_command("air_parked");air_command("air_apply_3");on_tick(nullptr,.05);
        check(g.air.transition.active(),"Missing active Airfit transition before Static");
        cars[6].available=false;
        bool refused=false;
        try{air_command("air_static_1");}catch(const std::exception&){refused=true;}
        check(refused && !g.air_store->load({999,"AIR TEST"}).is_static() && g.air.transition.active(),"Failed Static activation was persisted");
        cars[6].available=true;apply_pending();
        air_command("air_static_1");
        check(g.air.config.static_slot==0 && g.geometry.rigid && !g.air.transition.active() && cars[6].value==preset1,"Static did not immediately supersede a transition");
        check(g.air_store->load({999,"AIR TEST"}).static_slot==0,"Static selection was not saved");
        air_command("air_apply_3");check(cars[6].value==preset3 && g.geometry.rigid && !g.air.transition.active(),"Static recall did not switch instantly");
        air_command("air_apply_1");air_command("air_auto");
        execute(Command::FrontHeightUp);execute(Command::RearWidthDown);execute(Command::FrontCamberDown);
        auto edited=preset1;edited.front_height_mm+=5;edited.rear_track_width_mm-=5;--edited.front_camber_tenths;
        cars[6].native_secondary=50;cars[6].speed=0;
        for(int i=0;i<60;++i)on_tick(nullptr,.05);
        cars[6].engine_running=true;cars[6].speed=5;
        for(int i=0;i<60;++i)on_tick(nullptr,.05);
        check(cars[6].value==edited && cars[6].world_height==edited.front_height_mm &&
            g.air.config.automatic && g.air.config.presets[0].values==stance_of(preset1),"Static edits did not persist at runtime or changed the saved slot");
        air_command("air_apply_1");check(cars[6].value==preset1,"Reapplying the same slot did not discard edits");
        execute(Command::FrontHeightUp);air_command("air_save_1");execute(Command::Reset);
        check(g.geometry.rigid && cars[6].value==Profile{},"Reset all should not unlock Static");
        air_command("air_apply_1");check(cars[6].value.front_height_mm==edited.front_height_mm &&
            g.air_store->load({999,"AIR TEST"}).presets[0].values==stance_of(cars[6].value),"Static save/recall failed");
        g.pending=preset1;apply_pending();
        execute(Command::FrontDiameterUp);check(cars[6].value.front_wheel_diameter_percent==111 && g.air.selected==0,"Static blocked wheel sizing");
        execute(Command::FrontDiameterDown);
        air_command("air_static_3");check(cars[6].value==preset3 && g.air.selected==2,"Static slot change failed");
        occupied=0;step();cars[6].value={};step();
        check(cars[6].value==preset3,"Static was lost after exit");
        occupied=6;step();air_command("air_mode_airfit");
        for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(!g.air.config.is_static() && !g.geometry.rigid && cars[6].value==preset2 && g.air.config.automatic,"Returning to Airfit lost the original automatic settings");
        g.air_queue.push_back(g.selection.stamp(std::string("air_apply_2")));make_car(7,111,"AIROTHER");occupied=7;on_tick(nullptr,.05);
        check(g.air.selected==-1 && g.feedback.find("ignored")!=std::string::npos,"Stale Airfit action affected another vehicle");
        g.air_store->erase({999,"AIR TEST"});
        make_car(8,808,"BIKE");auto& bike=cars[8];bike.observation.wheel_count=2;
        const VehicleIdentity bikeId{808,"BIKE"};
        g.store->save(bikeId,{0,0,50,45,20,10,110,95,115,125});
        occupied=8;step();
        const Profile bikeHigh{0,0,0,0,0,0,110,95,115,125};
        check(g.pending==bikeHigh,"Legacy bike did not keep wheel sizes or retained car channels");
        air_command("air_save_1");
        execute(Command::FrontHeightDown);execute(Command::RearHeightUp);execute(Command::RearHeightUp);
        const Profile bikeLow{-5,10,0,0,0,0,110,95,115,125};
        check(bike.value==bikeLow,"Bike height adjustments affected another channel");
        air_command("air_save_2");air_command("air_order_rear");air_command("air_apply_1");
        execute(Command::RearCamberUp);execute(Command::FrontWidthDown);
        for(int i=0;i<20;++i)on_tick(nullptr,.05);
        check(bike.value.front_height_mm==-5 && bike.value.rear_height_mm==0 && g.air.transition.active(),"Bike rear-first sequence or car command guard failed");
        for(int i=0;i<22;++i)on_tick(nullptr,.05);
        check(bike.value==bikeHigh,"Bike Airfit endpoint changed wheel dimensions");
        air_command("air_parked");air_command("air_parked");air_command("air_auto");
        bike.engine_running=false;occupied=0;step();
        for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(bike.value==bikeLow,"Bike did not reach Parked after exit");
        occupied=8;step();air_command("air_mode_static");air_command("air_apply_1");
        check(g.geometry.rigid && bike.value==bikeHigh && g.air_store->load(bikeId).static_slot==0,"Bike Static recall failed");
        occupied=0;step();bike.observation.address+=1000;bike.observation.component+=1000;step();
        occupied=8;step();check(g.geometry.rigid && bike.value==bikeHigh,"Bike Static did not survive re-creation");
        air_command("air_apply_2");g.store->erase(bikeId);occupied=0;last_vehicle=0;step();
        bike.observation.address+=1000;bike.observation.component+=1000;bike.value={};
        last_vehicle=8;g.discovery_dirty=true;step();step();
        check(!g.identity && bike.value.front_height_mm==-5 && bike.value.rear_height_mm==10 &&
              bike.value.front_wheel_diameter_percent==100,"Last bike lost Static preset without a base profile");
        occupied=8;last_vehicle=0;step();
        air_command("air_mode_airfit");check(!g.geometry.rigid,"Bike suspension not released");
        execute(Command::Erase);g.air_store.reset();
        // A programmed suspension target is not the physical body's pose.
        // Let the solver sleep between the two axle phases: no driver nudge
        // is supplied, so the real frame updater must reactivate physics.
        make_car(9,909,"SLEEPY");auto& sleepy=cars[9];sleepy.sleepy_physics=true;
        const Profile high{-30,-25,10,15},low{-70,-55,10,15};
        for(const auto order:{AirOrder::FrontFirst,AirOrder::RearFirst,AirOrder::AllFour})for(bool rise:{false,true}){
            const auto from=rise?low:high,to=rise?high:low;
            GeometryBinding binding;std::string error;check(bind_geometry(sleepy.observation,binding,error),"Sleepy physics binding");
            Profile profile=from;check(apply_geometry(binding,profile,error),"Sleepy physics baseline");sleepy.body_pose=from;
            AirVehicle air;air.loaded=true;air.config.order=order;air.transition.reset(stance_of(from));air.config.presets[0]={true,stance_of(to)};
            start_air_preset(air,profile,sleepy.observation,0,true);bool applied=true;
            for(int i=0;i<20;++i){tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);sleepy.body_pose=sleepy.value;}
            const auto halfway=sleepy.body_pose;
            if(order==AirOrder::FrontFirst)check(halfway.front_height_mm==to.front_height_mm && halfway.rear_height_mm==from.rear_height_mm,"Front-first physical phase ordering changed");
            if(order==AirOrder::RearFirst)check(halfway.rear_height_mm==to.rear_height_mm && halfway.front_height_mm==from.front_height_mm,"Rear-first physical phase ordering changed");
            for(int i=0;i<22;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(sleepy.value==to,"Programmed endpoint missed the preset");
            check(sleepy.body_pose==to,"Second axle physical pose stayed asleep despite correct preset values");
            for(int i=0;i<20;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            const auto wakes=sleepy.wakes;
            for(int i=0;i<20;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(sleepy.wakes==wakes,"Idle Airfit keeps physics awake after settling");
        }
        {
            GeometryBinding binding;std::string error;bind_geometry(sleepy.observation,binding,error);
            Profile profile=low;apply_geometry(binding,profile,error);sleepy.body_pose=low;
            AirVehicle air;air.loaded=true;air.transition.reset(stance_of(low));air.config.presets[0]={true,stance_of(high)};
            start_air_preset(air,profile,sleepy.observation,0,true);bool applied=true;sleepy.wake_available=false;
            tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(!applied && air.transition.active() && air.transition.progress()==0,"Failed physics wake falsely advanced the transition");
            sleepy.wake_available=true;
            for(int i=0;i<42;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(applied && sleepy.body_pose==high,"Transition did not recover from a temporary wake failure");
            sleepy.body_pose=low;start_air_preset(air,profile,sleepy.observation,0,true);
            check(!air.transition.active(),"Reapplying the same preset restarted its animation");
            tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(sleepy.body_pose==high,"Same-preset apply could not wake a body stuck at an old pose");
        }
        // First appearance: never entered, never returned as the last vehicle.
        invalidate_selection();g.retained.clear();occupied=0;last_vehicle=0;scene_positions[active_ped]={0,0,0};
        g.air_store=std::make_unique<AirfitStore>(g.store->directory()/"discovery-air");
        const Profile delivered{-60,-40,30,20,-10,5,110,105,115,120};
        make_car(10,1001,"DELIVER");make_car(11,1001,"NPC");make_car(12,1002,"FAR");make_car(13,1003,"AIRONLY");
        make_car(14,1004,"BIKE");cars[14].observation.wheel_count=2;
        make_car(15,1005,"DELAYED");cars[15].readable=false;cars[15].available=false;
        make_car(16,1006,"BROKEN");
        make_car(21,1021,"WAKEINIT");cars[21].available=false;cars[21].initialize_on_wake=true;scene_positions[21]={10,0,0};
        for(auto id:{10,11,13,14,15,16})scene_positions[id]={10,0,0};scene_positions[12]={200,0,0};
        cars[10].sleepy_physics=true;cars[13].sleepy_physics=true;cars[13].engine_running=false;
        for(const VehicleIdentity id:std::array<VehicleIdentity,4>{{{1001,"DELIVER"},{1002,"FAR"},{1004,"BIKE"},{1005,"DELAYED"}}})g.store->save(id,delivered);
        g.store->save({1021,"WAKEINIT"},delivered);
        {std::ofstream broken(g.store->path_for({1006,"BROKEN"}),std::ios::binary);broken<<"schema=4\n";}
        const Stance parked_pose={-90,-10,20,-80,-5,10};
        g.air_store->save_preset({1003,"AIRONLY"},2,parked_pose);
        AirConfig air_only;air_only.automatic=true;air_only.parked=2;air_only.duration_ms=250;g.air_store->save_settings({1003,"AIRONLY"},air_only);
        nearby_cars={{16,0},{10,0},{11,0},{12,0},{13,0},{14,0},{15,0},{10,0},{21,0}};
        g.discovery_dirty=true;step();for(int i=0;i<12;++i)on_tick(nullptr,.05);
        check(cars[10].value==delivered && cars[10].body_pose==delivered,"Unentered delivered car did not apply/wake its saved profile");
        check(!g.identity && occupied==0 && last_vehicle==0,"Nearby discovery changed the UI selection or needed a last-vehicle hint");
        check(cars[11].writes==0 && cars[11].wakes==0,"An NPC of the same model but a different plate was tuned or woken");
        check(cars[12].writes==0 && cars[14].writes==0 && cars[16].writes==0,"Far/model-wide bike/corrupt candidates were tuned");
        check(cars[13].value==with_stance({},parked_pose) && !g.store->load({1003,"AIRONLY"}),"Airfit-only automatic car required a base profile or player entry");
        check(cars[15].writes==0,"An unreadable spawn was bound too early");
        check(cars[21].value==delivered && cars[21].available,"A sleeping first spawn never initialized its wheels without entry");
        check(std::count_if(g.retained.begin(),g.retained.end(),[](const auto& entry){return entry.observation.handle.lo==10;})==1,"Nearby duplicate handles created duplicate ownership");
        cars[15].readable=true;step();check(cars[15].writes==0,"Half-built geometry was modified");
        cars[15].available=true;step();check(cars[15].value==delivered,"Delayed wheel initialization never retried without entry");
        scene_positions[12]={90,0,0};step();check(cars[12].value==delivered,"A saved car moving into range stayed undiscovered");
        make_car(17,1007,"SEATED");scene_positions[17]={12,0,0};g.store->save({1007,"SEATED"},delivered);
        make_car(18,1018,"CURRENT");occupied=18;step();const auto ui_epoch=g.selection.stamp(Command::Status);nearby_cars.push_back({17,0});g.discovery_dirty=true;step();
        check(cars[17].value==delivered && g.observation.handle.lo==18 && g.selection.accepts(ui_epoch),"Discovery stole the current car's UI epoch");
        cars[10].generation++;cars[10].observation.address+=1000;cars[10].observation.component+=1000;cars[10].value={};
        step();step();check(cars[10].value==delivered,"Recreated delivered instance was not reacquired safely");
        nearby_available=false;cars[10].value={};step();check(cars[10].value==delivered,"Unavailable nearby native broke existing retained maintenance");
        nearby_available=true;
        make_car(19,1019,"MANUAL");scene_positions[19]={10,0,0};nearby_cars.push_back({19,0});
        g.air_store->save_preset({1019,"MANUAL"},0,parked_pose);g.discovery_dirty=true;step();
        check(cars[19].writes==0,"A manual-only preset was arbitrarily selected before entry");
        AirConfig fixed=g.air_store->load({1019,"MANUAL"});fixed.static_slot=0;
        g.air_store->save_settings({1019,"MANUAL"},fixed);step();
        check(cars[19].value==with_stance({},parked_pose) && !g.store->load({1019,"MANUAL"}),"Static-only car failed on first appearance");
        make_car(20,1020,"EXTERNAL");scene_positions[20]={10,0,0};nearby_cars.push_back({20,0});step();
        g.store->save({1020,"EXTERNAL"},delivered);
        for(int i=0;i<50;++i)on_tick(nullptr,.05);
        check(cars[20].value==delivered,"An externally added profile never refreshed into the discovery index");
        // A delivery can expose a temporary plate before the final saved one.
        // Never borrow a profile until both model and normalized plate match.
        make_car(22,1022,"TEMP  01");scene_positions[22]={15,0,0};nearby_cars.push_back({22,0});
        g.store->save({1022,"FINAL 01"},delivered);g.discovery_dirty=true;step();
        check(!cars[22].writes && !cars[22].wakes,"Temporary delivery plate inherited a different car's setup");
        cars[22].observation.plate="FINAL 01";step();
        check(cars[22].value==delivered,"Final delivery plate was not revisited after initial mismatch");
        // The script can program all four wheels while the delivery still
        // owns a static body. No subsequent change of stance wakes it.
        make_car(23,1023,"SHIP");auto& shipment=cars[23];scene_positions[23]={12,0,0};
        nearby_cars.push_back({23,0});shipment.sleepy_physics=true;shipment.static_body=true;
        shipment.waiting_for_collision=true;g.store->save({1023,"SHIP"},delivered);
        g.discovery_dirty=true;step();
        const auto run_frames=[](int n){for(int i=0;i<n;++i)on_tick(nullptr,.05);};
        run_frames(60);
        check(shipment.value==delivered && shipment.body_pose!=delivered && !shipment.dynamic_requests,"Delivery was forced before world collision was ready");
        shipment.waiting_for_collision=false;shipment.attached=true;run_frames(30);
        check(!shipment.dynamic_requests,"Attached delivery was made dynamic");
        shipment.attached=false;shipment.speed=3;run_frames(30);
        check(!shipment.dynamic_requests,"Moving delivery was made dynamic");
        shipment.speed=0;run_frames(70);
        check(shipment.body_pose==delivered && shipment.dynamic_requests==1,"Static delivery remained asleep after handoff");
        run_frames(60);const auto resting_wakes=shipment.wakes;run_frames(90);
        check(shipment.wakes==resting_wakes && shipment.dynamic_requests==1,"Finished delivery was continuously reactivated");
        // Captured at first delivery: the same unequal pair persisted on
        // every corner even after successful SET_ENTITY_DYNAMIC + wake.
        const SuspensionSample frozen={{{.11073f,.10321f,.11073f,.10321f},{.11335f,.10574f,.11335f,.10574f},
            {.11832f,.11052f,.11832f,.11052f},{.11810f,.11030f,.11810f,.11030f}}};
        for(int id=24;id<=29;++id){
            make_car(id,1000+id,"TEST");scene_positions[id]={9,0,0};nearby_cars.push_back({std::uint64_t(id),0});
            auto& car=cars[id];car.static_body=car.sleepy_physics=car.ignores_wake=true;
            car.velocity={.002f,-.003f,0};car.travel=frozen;g.store->save({car.observation.model,"TEST"},delivered);
        }
        cars[25].travel={};cars[26].velocity_available=false;cars[27].velocity.x=.5f;
        cars[28].attached=true;
        g.discovery_dirty=true;step();
        for(int i=0;i<120;++i){cars[29].travel[0][0]+=.00001f;on_tick(nullptr,.05);}
        check(cars[24].body_pose==delivered && cars[24].velocity_writes==1,"Stale parked suspension did not receive exactly one vertical wake");
        for(int id=25;id<=29;++id)check(!cars[id].velocity_writes,"Unexpected nudge on settled, unreadable, moving, attached or changing car");
        run_frames(80);check(cars[24].velocity_writes==1 && !shipment.velocity_writes,"Repeated or unnecessary parked nudge");
        // A save can stream both personal cars long before the player gets
        // downstairs. The same handles stay live, without any second spawn.
        invalidate_selection();g.retained.clear();occupied=last_vehicle=0;
        scene_positions[active_ped]={0,0,45};interiors[active_ped]=10;
        nearby_cars={{30,0},{31,0},{32,0}};
        for(int id:{30,31,32}){
            make_car(id,1030,id==30?"LEFT":id==31?"RIGHT":"OTHER");
            scene_positions[id]={float(id-25),0,0};interiors[id]=0;
            cars[id].sleepy_physics=true;cars[id].static_body=true;
        }
        g.store->save({1030,"LEFT"},delivered);
        g.air_store->save_preset({1030,"RIGHT"},2,parked_pose);
        g.air_store->save_settings({1030,"RIGHT"},air_only);
        cars[31].engine_running=false;cars[31].ignores_wake=true;cars[31].travel=frozen;
        g.discovery_dirty=true;
        for(int i=0;i<180;++i)step();
        check(g.retained.size()==2 && !cars[30].dynamic_requests && !cars[31].dynamic_requests,"Distant cars used up their parking wake");
        scene_positions[active_ped]={0,0,0};interiors[active_ped]=0;
        cars[31].waiting_for_collision=true;run_frames(90);
        check(cars[30].body_pose==delivered && !cars[31].dynamic_requests,"Late arrival did not wake the ready car independently");
        cars[31].waiting_for_collision=false;run_frames(110);
        check(cars[31].body_pose==with_stance({},parked_pose) && cars[31].velocity_writes==1,"Second car lost its Parked wake during loading");
        check(!g.identity && !cars[32].writes && !cars[32].wakes,"Parking wake selected a car or affected a different plate");
        const auto parked_wakes=cars[30].wakes;
        for(int i=0;i<90;++i)step();
        check(cars[30].wakes==parked_wakes && cars[31].velocity_writes==1,"Parking wake kept firing at rest");
        scene_positions[active_ped]={0,0,12};interiors[active_ped]=10;
        cars[30].static_body=true;cars[30].body_pose={};
        run_frames(80);check(cars[30].dynamic_requests==1,"A car below the apartment was activated upstairs");
        scene_positions[active_ped]={0,0,2};run_frames(80);
        check(cars[30].dynamic_requests==1,"Interior boundary consumed the next wake");
        interiors[active_ped]=0;run_frames(90);
        check(cars[30].dynamic_requests==2 && cars[30].body_pose==delivered,"Returning downstairs did not rearm the same car");
        check(cars[31].velocity_writes==1,"Re-entering the parking area repeated a vertical nudge");
        // A sleeping car can have a completely flat history at its old stock
        // pose. Reject ordinary uneven loading and actual suspension motion.
        for(int id:{33,34,35}){
            make_car(id,id+1000,"GARAGE");scene_positions[id]={float(id-30),0,0};
            nearby_cars.push_back({std::uint64_t(id),0});auto& parked=cars[id];
            parked.sleepy_physics=parked.static_body=parked.ignores_wake=true;
            parked.neutral={.19f,.19f,.17f,.17f};
            for(auto& wheel:parked.travel)wheel.fill(.13f);
            g.store->save({parked.observation.model,"GARAGE"},delivered);
        }
        cars[34].travel[1].fill(.25f);cars[34].travel[3].fill(.21f);
        cars[35].velocity_available=false;g.discovery_dirty=true;run_frames(90);
        check(cars[33].velocity_writes==1 && cars[33].body_pose==delivered,"A flat frozen axle at the old stance was missed");
        check(!cars[34].velocity_writes && !cars[35].velocity_writes,"A loaded or unverified car received a vertical wake");
        cars[35].velocity_available=true;run_frames(50);
        check(cars[35].velocity_writes==1,"Temporary velocity failure consumed the parking wake");
        nearby_cars.clear();scene_positions.clear();g.retained.clear();
        // A registered car without a plate mesh acquires display text only after
        // reloading. The key must survive that change, not leak to a twin.
        make_car(70,1070,"NO PLATE");
        cars[70].observation.personal_key=0x123400100001ULL;
        const auto personal=cars[70].observation.identity();
        g.store->save(personal,delivered);
        g.air_store->save_preset(personal,1,parked_pose);
        occupied=70;step();
        check(g.identity==personal && cars[70].value==delivered && g.air.config.presets[1].saved,
              "Missing plate prevented personal profile or Airfit selection");
        const auto epoch=g.selection.stamp(Command::Status).generation;
        cars[70].observation.plate="TEST 01";step();
        check(g.selection.stamp(Command::Status).generation==epoch,"Display-only change invalidated tuning");
        occupied=0;last_vehicle=0;cars[70].alive=false;step();
        make_car(71,1070,"TEST 01");make_car(72,1070,"TEST 01");make_car(73,1070,"TEST 01");
        cars[71].observation.personal_key=personal.personal_key;
        cars[72].observation.personal_key=personal.personal_key+1;
        scene_positions[active_ped]={0,0,0};
        for(unsigned handle:{71u,72u,73u})scene_positions[handle]={5,0,0};
        nearby_cars={{71,0},{72,0},{73,0}};g.discovery_dirty=true;run_frames(90);
        check(cars[71].value==delivered && !cars[72].writes && !cars[73].writes,
              "Recreated personal vehicle not distinguished from same-model twins");
        occupied=71;step();
        check(g.identity==personal && g.air.config.presets[1].saved,"Personal preset not recovered");
        occupied=72;step();
        check(g.identity!=personal && !g.air.config.presets[1].saved,"Personal preset leaked to a different car");
        nearby_cars.clear();g.retained.clear();g.air_store.reset();
        for(const VehicleIdentity identity:std::array<VehicleIdentity,3>{{{123,"CAR A"},{456,"LATEIO"},{789,"LATERIG"}}})
            g.store->erase(identity);
        const auto test_directory=g.store->directory();
        check(std::filesystem::weakly_canonical(test_directory.parent_path())==std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()) && test_directory.filename().string().starts_with("vi-stance-absent-"),"Unsafe test cleanup path");
        std::filesystem::remove_all(test_directory); // Verified exact test-owned temporary directory.
        g.host=nullptr;g.store.reset();
        std::cout<<"PASS: real tick exit/re-entry/switch persistence, 0.1-degree commands, reset, override recovery, despawn/recycled handles; simulated backend only\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
