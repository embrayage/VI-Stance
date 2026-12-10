#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vi_stance/controls_abi.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
vise_tick_fn tick{};
bool attached{};
void check(bool v,const char* why){if(!v) throw std::runtime_error(why);}
void VISE_CALL logger(void*,vise_log_level_t,vise_str_view_t text) {
    if(std::string(text.data,text.len).find("VI-Stance menu attached")!=std::string::npos) attached=true;
}
vise_status_t VISE_CALL capability(void*,vise_str_view_t text,int32_t* yes) {
    *yes=std::string(text.data,text.len)=="script_tick";return VISE_OK;
}
vise_status_t VISE_CALL register_tick(void*,vise_tick_fn fn,void*,vise_handle_t* h){tick=fn;*h={1,1};return VISE_OK;}
vise_status_t VISE_CALL unregister_tick(void*,vise_handle_t){return VISE_OK;}
}
int wmain(int argc,wchar_t** argv) {
    try {
        check(argc==3,"Expected actual companion and plugin paths");
        const auto menu=LoadLibraryW(argv[1]);check(menu!=nullptr,"Load real VISE companion");
        const auto getter=reinterpret_cast<GetControlsApi>(GetProcAddress(menu,"vise_menu_get_controls_v1"));
        check(getter && getter()->version==1,"Real companion lacks inline-control ABI");
        const auto base=reinterpret_cast<GetMenuApi>(GetProcAddress(menu,"vise_menu_get_ext_v1"));
        check(base!=nullptr,"Companion broke existing VISE menu ABI");
        const auto plugin=LoadLibraryW(argv[2]);check(plugin!=nullptr,"Load VI-Stance");
        const auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(plugin,"vise_plugin_init"));
        const auto shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(plugin,"vise_plugin_shutdown"));
        check(init && shutdown,"Plugin exports missing");
        vise_host_api_v1 host{};host.size=sizeof(host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;
        host.log=logger;host.query_capability=capability;host.register_tick=register_tick;host.unregister_tick=unregister_tick;
        vise_plugin_info_v1 info{};check(init(&host,&info)==VISE_OK,"Plugin init with real menu failed");
        tick(nullptr,1.0);check(attached,"Plugin failed to attach real rows");
        shutdown(&host);
        MenuHandle handle{};
        check(base()->register_submenu("vi_stance","After shutdown","Lifecycle test",&handle)==VISE_OK,"Shutdown leaked real menu registrations");
        check(base()->unregister_submenu(handle)==VISE_OK,"Cleanup test page");
        FreeLibrary(plugin);FreeLibrary(menu);
        std::cout<<"PASS: actual compiled VISE companion + plugin exports, attach/detach; no game/overlay started\n";
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
