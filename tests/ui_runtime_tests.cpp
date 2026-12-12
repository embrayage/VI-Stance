// Real official Luau VM + the real C++ plugin tick/commands + simulated car.
// Rendering is a headless C draw bridge; no game, hook or overlay is started.
#include "../src/plugin.cpp"
#include "luau_ui_abi.hpp"
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
vise_tick_fn lua_tick{};void* lua_user{};
vise_handle_t lua_tick_handle{7,1};
std::vector<std::string> messages,labels;
std::string press;
unsigned windows{},buttons{},lines{};
int color_depth{};
std::uint64_t occupied=1;
std::array<Profile,3> car_values{};
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void VISE_CALL logger(void*,vise_log_level_t level,vise_str_view_t s){
    const std::string text(s.data,s.len);messages.push_back(text);
    if(level==VISE_LOG_ERROR)std::cerr<<text<<'\n';
}
vise_status_t VISE_CALL capability(void*,vise_str_view_t,int32_t* yes){*yes=1;return VISE_OK;}
vise_status_t VISE_CALL reg(void*,vise_tick_fn fn,void* user,vise_handle_t* out){lua_tick=fn;lua_user=user;*out=lua_tick_handle;return VISE_OK;}
vise_status_t VISE_CALL unreg(void*,vise_handle_t){return VISE_OK;}
vise_status_t VISE_CALL native(void*,uint64_t hash,vise_native_ctx_v1* ctx){
    ctx->return_count=2;ctx->returns[0]=ctx->returns[1]=0;
    if(hash==vise::natives::PLAYER::PLAYER_PED_ID || hash==vise::natives::PLAYER::GET_PLAYER_PED)ctx->returns[0]=999;
    else if(hash==vise::natives::PED::GET_VEHICLE_PED_IS_USING)ctx->returns[0]=occupied;
    return VISE_OK;
}
int VISE_CALL begin(void*,const char* title,float,float,float,float,uint32_t){check(std::string(title)=="VI-Stance 0.7.1-alpha.1","Wrong window title");++windows;return 1;}
void VISE_CALL end(void*){}
void VISE_CALL text(void*,const char* value){labels.emplace_back(value);}
int VISE_CALL button(void*,const char* label){++buttons;if(press==label){press.clear();return 1;}return 0;}
int VISE_CALL checkbox(void*,const char*,int*){return 0;}
int VISE_CALL sliderf(void*,const char*,float*,float,float){return 0;}
int VISE_CALL slideri(void*,const char*,int*,int,int){return 0;}
void VISE_CALL separator(void*){}
void VISE_CALL same_line(void*){++lines;}
void VISE_CALL color(void*,uint32_t,float,float,float,float){++color_depth;}
void VISE_CALL pop(void*,int count){color_depth-=count;check(color_depth>=0,"Color stack underflow");}
void VISE_CALL rect(void*,float,float,float,float,float,float,float,float,float){}
void VISE_CALL drawtext(void*,float,float,const char*,float,float,float,float){}
void VISE_CALL line(void*,float,float,float,float,float,float,float,float,float){}
int VISE_CALL image(void*,const char*,float,float,float,float,float,float,float,float){return 0;}
struct TemporaryDirectory {
    std::filesystem::path path;
    ~TemporaryDirectory(){
        std::error_code e;
        if(path.filename().string().starts_with("vi-stance-ui-") && path.parent_path()==std::filesystem::temp_directory_path())std::filesystem::remove_all(path,e);
    }
};
}
namespace vi_stance {
bool initialize_geometry_backend(std::string&) noexcept {return false;}
bool observe_vehicle(vise::NativeHandle h,VehicleObservation& out,bool) noexcept {
    if(!h.lo || h.lo>2)return false;
    out={};out.handle=h;out.address=static_cast<std::uintptr_t>(h.lo*4096);out.component=out.address+100;
    out.model=123;out.plate=h.lo==1?"UI CAR A":"UI CAR B";out.wheel_count=4;return true;
}
bool geometry_bindings_verified() noexcept{return true;}
bool bind_geometry(const VehicleObservation& o,GeometryBinding& out,std::string&) noexcept{out={};out.vehicle=o;out.bound=true;return true;}
bool apply_geometry(GeometryBinding& b,Profile p,std::string&) noexcept{if(!b.bound)return false;car_values[b.vehicle.handle.lo]=p;return true;}
bool recover_geometry(GeometryBinding&,const VehicleObservation&,std::string&) noexcept{return false;}
bool restore_geometry(GeometryBinding& b,std::string& e) noexcept{return apply_geometry(b,{},e);}
void write_observation(const std::filesystem::path&,const VehicleObservation&){}
}
int wmain(int argc,wchar_t** argv){
    try {
        check(argc==3,"Expected official vise-luau.asi and UI template paths");
        TemporaryDirectory fixture{std::filesystem::temp_directory_path()/("vi-stance-ui-"+std::to_string(GetCurrentProcessId()))};
        const auto home=fixture.path/"bin/plugins/vi-stance";
        std::filesystem::create_directories(home/"ui");
        std::ifstream input(argv[2],std::ios::binary);
        std::string source{std::istreambuf_iterator<char>(input),{}};
        // Only force the initial panel visibility for headless automation;
        // all render/action/transport code is the actual shipped UI.
        const auto at=source.find("local visible = false");check(at!=source.npos,"UI visibility initializer missing");
        source.replace(at,21,"local visible = true");
        {std::ofstream output(home/"ui/vi_stance.luau");output<<source;}
        g.home=home;g.store=std::make_unique<ProfileStore>(home/"profiles");g.ui.start(home);
        vise_host_api_v1 host{};host.size=sizeof(host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;
        host.log=logger;host.query_capability=capability;host.register_tick=reg;host.unregister_tick=unreg;host.invoke_native=native;
        g.host=&host;on_tick(nullptr,0.5);check(g.identity.has_value(),"Initial C++ car selection");
        g.pending={-20,15,30,-10,-10,5};apply_pending();publish_ui();
        const auto module=LoadLibraryW(argv[1]);check(module!=nullptr,"Load unmodified official Luau module");
        const auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(module,"vise_plugin_init"));
        const auto shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(module,"vise_plugin_shutdown"));
        const auto watch=reinterpret_cast<WatchDirectory>(GetProcAddress(module,"vise_luau_watch_directory"));
        const auto set_bridge=reinterpret_cast<SetUiBridge>(GetProcAddress(module,"vise_luau_set_ui_bridge"));
        const auto dispatch=reinterpret_cast<DispatchUi>(GetProcAddress(module,"vise_luau_dispatch_ui"));
        check(init && shutdown && watch && set_bridge && dispatch,"Official Lua ABI exports missing");
        vise_plugin_info_v1 info{};check(init(&host,&info)==VISE_OK,"Official Lua init failed");
        LuauUiBridge bridge{sizeof(LuauUiBridge),nullptr,begin,end,text,button,checkbox,sliderf,slideri,separator,same_line,color,pop,rect,drawtext,line,image};
        check(set_bridge(&bridge)==VISE_OK,"Bind headless official UI bridge");
        const auto directory=(fixture.path/"bin/scripts").u8string();
        check(watch({reinterpret_cast<const char*>(directory.data()),directory.size()})==VISE_OK,"Watch dedicated UI script");
        for(unsigned attempt=0;attempt<20 && windows==0;++attempt){
            lua_tick(lua_user,0.25);check(dispatch(0)==VISE_OK,"Dispatch dedicated HUD UI");
            if(!windows)Sleep(10);
        }
        if(windows!=1 || buttons!=35){for(const auto& message:messages)std::cerr<<message<<'\n';std::cerr<<"windows="<<windows<<" buttons="<<buttons<<" lines="<<lines<<" colors="<<color_depth<<'\n';}
        check(windows==1 && buttons==35 && lines>=30 && color_depth==0,"UI failed to render ten control rows and profile actions");
        on_tick(nullptr,0.05);check(g.input.active(GetTickCount64()),"Open UI did not acquire the gameplay lease");
        const auto contains=[&](const std::string& needle){for(const auto& l:labels)if(l.find(needle)!=std::string::npos)return true;return false;};
        check(contains("UI CAR A") && contains("-1.0 deg"),"UI did not read the backend snapshot");
        press="+##front_camber";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,-10,-9,5},"Actual UI button did not deliver an isolated 0.1-degree command");
        lua_tick(lua_user,0.05);labels.clear();dispatch(0);check(contains("-0.9 deg"),"Acknowledged value did not return to the UI");
        press="RESET##rear_width";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5},"UI row RESET changed another setting");
        lua_tick(lua_user,0.05);press="+##front_diameter";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5,101,100,100,100},"Front diameter UI step leaked across axles/fields");
        lua_tick(lua_user,0.05);press="-##rear_wheel_width";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5,101,100,100,99},"Rear tire-width UI step changed diameter or track");
        lua_tick(lua_user,0.05);press="RESET##front_diameter";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5,100,100,100,99},"Diameter RESET did not restore 100 percent in isolation");
        lua_tick(lua_user,0.05);labels.clear();dispatch(0);
        check(contains("Front diameter") && contains("Front wheel width") && contains("99%"),"UI dimension labels/percent values are missing");
        press="Save profile##action1";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(g.store->load({123,"UI CAR A"})==car_values[1],"UI Save did not persist wheel dimensions");
        lua_tick(lua_user,0.05);press="+##rear_wheel_width";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1].rear_wheel_width_percent==100,"Wheel-width edit before reload failed");
        lua_tick(lua_user,0.05);press="Reload profile##action2";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1].rear_wheel_width_percent==99,"UI Reload lost the saved wheel width");
        lua_tick(lua_user,0.05);
        press="-##front_height";dispatch(0);lua_tick(lua_user,0.05);occupied=2;on_tick(nullptr,0.5);
        check(car_values[2]==Profile{} && g.feedback.find("ignored")!=std::string::npos,"UI command leaked across a car change");
        lua_tick(lua_user,0.05);
        press="Save profile##action1";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(g.store->load({123,"UI CAR B"})==Profile{},"Dedicated UI Save failed");
        lua_tick(lua_user,0.05);press="Close##stance";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(!g.input.active(GetTickCount64()),"UI Close did not release gameplay");
        // Hot-reload our real script open again, then keep script ticks alive
        // without rendering: a failed UI draw handler must not renew forever.
        const auto prior_windows=windows;
        {std::ofstream f(fixture.path/"bin/scripts/vi_stance.luau");f<<g.ui.render_script(source+"\n-- headless reopen\n");}
        for(unsigned i=0;i<20 && windows==prior_windows;++i){lua_tick(lua_user,0.25);on_tick(nullptr,0.25);dispatch(0);}
        check(windows>prior_windows,"UI hot reload did not reopen the panel");
        for(unsigned i=0;i<6;++i){lua_tick(lua_user,0.25);on_tick(nullptr,0.25);}
        check(!g.input.active(GetTickCount64()),"Missing render callbacks kept gameplay locked");
        // Backend shutdown also releases a lease independently of Lua cleanup.
        g.input.renew(GetTickCount64());
        publish_ui(false);lua_tick(lua_user,0.05);press="+##front_camber";dispatch(0);lua_tick(lua_user,0.05);
        check(g.ui.poll().empty(),"Offline backend accepted a UI command");
        shutdown(&host);FreeLibrary(module);g.input.uninstall();g.host=nullptr;g.store.reset();
        check(!g.input.active(GetTickCount64()),"Shutdown left gameplay input blocked");
        for(const auto& message:messages)check(message.find("Luau load failed")==std::string::npos && message.find("Luau UI failed")==std::string::npos,"Lua script/runtime reported an error");
        std::cout<<"PASS: unmodified VISE Lua + actual UI/backend, ten rows, 1-percent dimensions, 0.1-degree camber, per-setting reset, ack/stale selection/Save/input leases; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
