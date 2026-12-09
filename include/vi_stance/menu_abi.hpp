#pragma once
// Public extension ABI copied from VISE sdk/examples/custom_menu_plugin.cpp.
// VISE is Copyright letilav0 and contributors, MIT (vendor/VISE/LICENSE).
#include <vise.h>
#include <cstdint>
using MenuHandle = std::uint64_t;
using MenuAction = void (VISE_CALL *)(void*);
using MenuToggle = void (VISE_CALL *)(void*, std::int32_t);
struct MenuApi {
    std::uint32_t size;
    std::uint16_t major, minor;
    vise_status_t (VISE_CALL *register_submenu)(const char*,const char*,const char*,MenuHandle*);
    vise_status_t (VISE_CALL *unregister_submenu)(MenuHandle);
    vise_status_t (VISE_CALL *register_action)(const char*,const char*,const char*,MenuAction,void*,MenuHandle*);
    vise_status_t (VISE_CALL *register_toggle)(const char*,const char*,const char*,std::int32_t,MenuToggle,void*,MenuHandle*);
    vise_status_t (VISE_CALL *unregister_item)(MenuHandle);
    vise_status_t (VISE_CALL *set_toggle_state)(MenuHandle,std::int32_t);
};
using GetMenuApi = const MenuApi* (VISE_CALL *)();
