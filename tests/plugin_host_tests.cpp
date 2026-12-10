#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vise.h>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
vise_tick_fn tick{}; void* tick_user{};
unsigned registered{}, unregistered{}, native_calls{};
std::vector<std::string> logs;
void check(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
void VISE_CALL logger(void*,vise_log_level_t,vise_str_view_t text) { logs.emplace_back(text.data,text.len); }
vise_status_t VISE_CALL reg(void*,vise_tick_fn fn,void* user,vise_handle_t* out) {
    tick=fn;tick_user=user;*out={1,1};++registered;return VISE_OK;
}
vise_status_t VISE_CALL unreg(void*,vise_handle_t h) { check(h.id==1,"tick handle"); ++unregistered;return VISE_OK; }
vise_status_t VISE_CALL cap(void*,vise_str_view_t name,int32_t* yes) {
    *yes=(std::string(name.data,name.len)=="script_tick");return VISE_OK;
}
vise_status_t VISE_CALL native(void*,uint64_t,vise_native_ctx_v1*) { ++native_calls;return VISE_ERR_UNAVAILABLE; }
}
int wmain(int argc,wchar_t** argv) {
    try {
        check(argc==3,"Expected plugin and fake-menu paths");
        const auto menu=LoadLibraryW(argv[2]);check(menu!=nullptr,"Load fake menu (no graphics)");
        const auto module=LoadLibraryW(argv[1]);check(module!=nullptr,"Load stance plugin");
        const auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(module,"vise_plugin_init"));
        const auto shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(module,"vise_plugin_shutdown"));
        check(init && shutdown,"Public plugin exports");
        vise_host_api_v1 host{};host.size=sizeof(host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;
        host.log=logger;host.register_tick=reg;host.unregister_tick=unreg;host.query_capability=cap;host.invoke_native=native;
        vise_plugin_info_v1 info{};
        auto bad=host;bad.abi_major=99;
        check(init(&bad,&info)==VISE_ERR_ABI_MISMATCH,"Reject wrong ABI without registrations");
        check(registered==0,"Invalid host changed state");
        check(init(&host,&info)==VISE_OK,"Initialize observer");
        check(info.name.data && std::string(info.name.data,info.name.len)=="vi-stance","Plugin identity");
        check(registered==1 && tick,"Register script tick once");
        check(init(&host,&info)==VISE_ERR_ALREADY_REGISTERED,"Reject duplicate init");
        tick(tick_user,1.1);
        const auto count=reinterpret_cast<unsigned(*)()>(GetProcAddress(menu,"fake_registered"));
        const auto trigger=reinterpret_cast<void(*)()>(GetProcAddress(menu,"fake_trigger_all"));
        const auto clean=reinterpret_cast<bool(*)()>(GetProcAddress(menu,"fake_clean"));
        const bool inline_rows=GetProcAddress(menu,"vise_menu_get_controls_v1")!=nullptr;
        check(count && trigger && clean && count()==(inline_rows?12u:24u),"Expected six inline rows or eighteen fallback actions, plus six profile/diagnostic actions");
        trigger();tick(tick_user,0.01); // No current vehicle: refuse every staged action.
        tick(tick_user,std::numeric_limits<double>::quiet_NaN());
        for(unsigned i=0;i<50;++i)tick(tick_user,1.0/60.0);
        check(native_calls==0,"Observer invoked natives without capability");
        bool guarded=false;
        for(const auto& l:logs)if(l.find("shared handling untouched")!=std::string::npos)guarded=true;
        check(guarded,"Missing geometry scope status");
        shutdown(&bad);check(unregistered==0,"Wrong owner unregistered tick");
        shutdown(&host);check(unregistered==1 && clean(),"Plugin shutdown leaked callbacks");
        FreeLibrary(module);FreeLibrary(menu);
        std::cout<<"Plugin ABI/lifecycle/menu/absent-vehicle checks passed; no game or GPU.\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
