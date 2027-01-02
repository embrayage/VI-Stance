#include <vi_stance/fitment.hpp>
#include <vi_stance/profile.hpp>
#include <vi_stance/airfit.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <chrono>
#include <cassert>
#include <iostream>
using namespace vi_stance;
int main(){
  auto path=std::filesystem::temp_directory_path()/("stance-fitment-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(std::filesystem::create_directory(path));
  Profile p{-15,-25,8,12,-12,-10,101,102,109,112};
  p.front_rim=109;p.rear_rim=114;p.lock_deg=32;p.protect=1;
  auto neutral=rim_only(p);
  assert(neutral.front_rim==109 && neutral.rear_rim==114);
  neutral.front_rim=neutral.rear_rim=100;assert(neutral==Profile{});
  std::array<float,4> d{0.35f,0.25f,0.24f,0.23f};
  assert(scale_rim(d,110) && d[0]==0.35f && std::abs(d[1]-.275f)<1e-6f && d[2]==.24f && d[3]==.23f);
  auto before=d;assert(!scale_rim(d,125) && before==d);
  assert(with_stance(p,stance_of(p))==p);
  for(auto id:{VehicleIdentity{12,"TEST"},VehicleIdentity{44,"",0x100000063ULL}}){
    ProfileStore(path).save(id,p);
    assert(ProfileStore(path).load(id)==p);
    for(auto field:{&Profile::front_rim,&Profile::rear_rim,&Profile::lock_deg,&Profile::protect}){
      auto bad=p;bad.*field=299;
      try{ProfileStore(path).save(id,bad);assert(false);}catch(const std::invalid_argument&){}
      assert(ProfileStore(path).load(id)==p);
    }
    assert(ProfileStore(path).erase(id));
  }
  std::filesystem::remove(path);
  std::cout<<"Fitment persistence OK\n";
}
