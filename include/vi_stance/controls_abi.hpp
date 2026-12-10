#pragma once
#include "vi_stance/menu_abi.hpp"
// Optional, independently versioned extension supplied by the MIT VISE menu
// companion. The stock VISE v1.0 table and all existing extensions stay intact.
using MenuControl = void (VISE_CALL *)(void*,std::int32_t); // 0 reset, -1 down, +1 up
struct ControlsApi {
    std::uint32_t size;
    std::uint32_t version;
    vise_status_t (VISE_CALL *register_row)(const char*,const char*,const char*,MenuControl,void*,MenuHandle*);
    vise_status_t (VISE_CALL *set_row)(MenuHandle,const char*,std::int32_t);
    vise_status_t (VISE_CALL *unregister_row)(MenuHandle);
};
using GetControlsApi = const ControlsApi* (VISE_CALL *)();
