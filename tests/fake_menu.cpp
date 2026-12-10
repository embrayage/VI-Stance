#include "vi_stance/menu_abi.hpp"
#include "vi_stance/controls_abi.hpp"
#include <array>
#include <cstring>
namespace {
struct Item { MenuHandle handle{}; MenuAction fn{}; void* user{}; MenuControl control{}; bool enabled{}; };
std::array<Item,32> items{};
unsigned added{}, removed{}, pages{}, unpages{};
vise_status_t VISE_CALL page(const char*,const char*,const char*,MenuHandle* out) { ++pages;*out=1;return VISE_OK; }
vise_status_t VISE_CALL unpage(MenuHandle) { ++unpages;return VISE_OK; }
vise_status_t VISE_CALL action(const char*,const char*,const char*,MenuAction fn,void* user,MenuHandle* out) {
    if (added>=items.size()) return VISE_ERR_INTERNAL;
    *out=added+10;items[added]={*out,fn,user};++added;return VISE_OK;
}
vise_status_t VISE_CALL untoggle(MenuHandle) { ++removed; return VISE_OK; }
const MenuApi api{sizeof(MenuApi),1,0,page,unpage,action,nullptr,untoggle,nullptr};
#ifdef FAKE_INLINE_CONTROLS
vise_status_t VISE_CALL add_row(const char* page_id,const char* label,const char* desc,MenuControl fn,void* user,MenuHandle* out) {
    const auto rc=action(page_id,label,desc,nullptr,user,out);
    if(rc==VISE_OK) items[added-1].control=fn;
    return rc;
}
vise_status_t VISE_CALL set_row(MenuHandle h,const char*,int32_t enabled) {
    for(auto& row:items) if(row.handle==h) {row.enabled=enabled!=0;return VISE_OK;}
    return VISE_ERR_NOT_FOUND;
}
const ControlsApi controls{sizeof(ControlsApi),1,add_row,set_row,untoggle};
#endif
}
extern "C" __declspec(dllexport) const MenuApi* VISE_CALL vise_menu_get_ext_v1() { return &api; }
extern "C" __declspec(dllexport) unsigned fake_registered() { return added; }
extern "C" __declspec(dllexport) void fake_trigger_all() {
    for(unsigned i=0;i<added;++i) {
        if(items[i].fn) items[i].fn(items[i].user);
        else if(items[i].control && items[i].enabled) for(int direction:{0,-1,1}) items[i].control(items[i].user,direction);
    }
}
extern "C" __declspec(dllexport) bool fake_clean() { return added==removed && pages==unpages; }
#ifdef FAKE_INLINE_CONTROLS
extern "C" __declspec(dllexport) const ControlsApi* VISE_CALL vise_menu_get_controls_v1() {return &controls;}
#endif
