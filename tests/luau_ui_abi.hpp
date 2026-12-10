#pragma once
// Prefix of the official VISE v0.3.2 vise_luau_ui_bridge_v1 C ABI, used only
// by the headless test host. MIT, letilav0/VISE (vendor/VISE/LICENSE).
#include <vise.h>
struct LuauUiBridge {
    uint32_t size;void* ctx;
    int (VISE_CALL* begin_window)(void*,const char*,float,float,float,float,uint32_t);
    void (VISE_CALL* end_window)(void*);
    void (VISE_CALL* text)(void*,const char*);
    int (VISE_CALL* button)(void*,const char*);
    int (VISE_CALL* checkbox)(void*,const char*,int*);
    int (VISE_CALL* slider_float)(void*,const char*,float*,float,float);
    int (VISE_CALL* slider_int)(void*,const char*,int*,int,int);
    void (VISE_CALL* separator)(void*);
    void (VISE_CALL* same_line)(void*);
    void (VISE_CALL* push_color)(void*,uint32_t,float,float,float,float);
    void (VISE_CALL* pop_color)(void*,int);
    void (VISE_CALL* draw_rect)(void*,float,float,float,float,float,float,float,float,float);
    void (VISE_CALL* draw_text)(void*,float,float,const char*,float,float,float,float);
    void (VISE_CALL* draw_line)(void*,float,float,float,float,float,float,float,float,float);
    int (VISE_CALL* draw_image)(void*,const char*,float,float,float,float,float,float,float,float);
};
using WatchDirectory = vise_status_t(VISE_CALL*)(vise_str_view_t);
using SetUiBridge = vise_status_t(VISE_CALL*)(const LuauUiBridge*);
using DispatchUi = vise_status_t(VISE_CALL*)(int);
