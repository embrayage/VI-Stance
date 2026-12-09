#include "vi_stance/menu_abi.hpp"
#include <array>
#include <cstring>
namespace {
struct Item { MenuHandle handle{}; MenuAction fn{}; void* user{}; };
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
}
extern "C" __declspec(dllexport) const MenuApi* VISE_CALL vise_menu_get_ext_v1() { return &api; }
extern "C" __declspec(dllexport) unsigned fake_registered() { return added; }
extern "C" __declspec(dllexport) void fake_trigger_all() { for(unsigned i=0;i<added;++i) items[i].fn(items[i].user); }
extern "C" __declspec(dllexport) bool fake_clean() { return added==removed && pages==unpages; }
