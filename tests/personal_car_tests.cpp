#include "vi_stance/personal_car.hpp"
#include "vi_stance/vehicle.hpp"
#include "vi_stance/discovery.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace vi_stance;

namespace {
void check(bool condition,const char* msg){if(!condition)throw std::runtime_error(msg);}
struct Layout {
    std::map<std::uintptr_t,std::vector<unsigned char>> memory;
    std::uintptr_t base=0x100000000,car=0x800000,history=0x400000,mods=0x600000,records=0x900000;
    std::uint32_t entity{};
    void put(std::uintptr_t addr,auto value){
        auto& dst=memory[addr];dst.resize(sizeof(value));std::memcpy(dst.data(),&value,sizeof(value));
    }
    Layout(std::uint32_t id,std::uintptr_t address,bool registered):car(address),entity(id){
        const auto row=base+0xabbf3b0+2*0x238;
        const std::uintptr_t table=0x100000,pools=0x200000;
        put(car+0x9c,entity);put(car+0xf8,std::uint16_t{0x1234});
        put(car+0x28,car+0x1000);put(car+0x1000+0x854,1u);put(car+0x1000+0x858,car+0x2000);
        put(car+0x2000,car+0x3000);put(car+0x3000+0x9a,std::uint16_t{0});
        put(row+0x14,63u);put(row+0x20,table);put(row+0x30,pools);
        const auto component=[&](unsigned selector,std::uint8_t slot,std::uintptr_t address0,std::uintptr_t size,std::uintptr_t vt){
            put(row+selector,slot);put(table+2*((id&0x1ffff)*63+slot),std::uint16_t{4});
            put(pools+16*slot,address0-4*size);put(pools+16*slot+8,size);
            put(address0,base+vt);put(address0+8,car|1u);
        };
        component(0x56,0x21,history,0x180,0x65a3ba0);
        component(0x78,0x3b,mods,0x530,0x6564e30);
        put(history+0xe0,2u);put(history+0x10,1u);put(history+0x14,1u);put(history+0x18,records);
        put(records+0x14,1048577u);
        std::array<char,8> text{};
        if(registered)std::memcpy(text.data(),"TEST 01",7);
        put(mods+0x508,text);
    }
    PersonalCar sample(){
        return read_personal_car(base,car,entity,[&](auto addr,auto& out){
            auto it=memory.find(addr);
            if(it==memory.end() || it->second.size()!=sizeof(out))return false;
            std::memcpy(&out,it->second.data(),sizeof(out));return true;
        });
    }
};
}
int main()try{
    Layout first(0x0a04001a,0x180000000,false),second(0x0044001b,0x280000000,true);
    const auto a=first.sample(),b=second.sample();
    check(a.key && a.key==b.key && !a.display_plate[0] && std::string(b.display_plate.data())=="TEST 01",
          "Penumbra key changed across recreation or missing display plate");
    VehicleObservation car;car.model=0xab82b7e169e2278e;car.personal_key=a.key;car.plate="NO PLATE";
    const auto id=car.identity();
    auto reloaded=car;reloaded.plate="TEST 01";
    check(car.same_identity(reloaded) && reloaded.identity()==id,"Display plate changed the identity");
    second.put(second.records+0x14,1048578u);reloaded.personal_key=second.sample().key;
    check(!car.same_identity(reloaded) && reloaded.personal_key,"Cars sharing a seed merged");
    second.put(second.records+0x14,1048577u);second.put(second.car+0xf8,std::uint16_t{0x1235});
    check(second.sample().key && second.sample().key!=a.key,"Cars sharing a history stamp merged");
    first.put(first.history+0xe0,0u);check(!first.sample().key,"Traffic accepted");
    first.put(first.history+0xe0,2u);first.put(first.car+0x3000+0x9a,std::uint16_t{0x200});
    check(!first.sample().key,"Temporarily unreadable physical plate accepted");
    second.put(second.history+8,second.car+0x200);check(!second.sample().key,"Wrong owner accepted");
    const auto temp=std::filesystem::temp_directory_path()/("vi-personal-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(temp),"Cannot create isolated test directory");
    ProfileStore profiles(temp/"profiles");AirfitStore air(temp/"air");
    const Profile pose{-40,-30,10,20,1,-1,102,105,110,115};
    profiles.save(id,pose);air.save_preset(id,0,stance_of(pose));
    check(profiles.load(id)==pose && air.load(id).presets[0].saved,"PV profile/preset round trip failed");
    for(auto other:{reloaded.identity(),VehicleIdentity{car.model,"TEST 01"}}){
        check(!profiles.load(other) && !air.load(other).presets[0].saved,"Unrelated car shared a profile");
    }
    const std::array<std::filesystem::path,1> dirs{profiles.directory()};
    check(read_saved_vehicle_index(dirs).keys.contains(profile_key(id)),"PV not discovered");
    profiles.erase(id);air.erase(id);
    if(temp.parent_path()==std::filesystem::temp_directory_path() && temp.filename().string().starts_with("vi-personal-test-"))
        std::filesystem::remove_all(temp);
    std::cout<<"PASS: personal Penumbra identity, restart, ownership, isolation, Airfit and discovery\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
