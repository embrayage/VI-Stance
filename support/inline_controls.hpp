#pragma once
// VI-Stance's optional VISE menu companion, MIT. Built with the pinned VISE
// source; does not change its original extension ABI or core/runtime.
#include "plugin_menu_registry.hpp"
#include <vi_stance/controls_abi.hpp>
#include <optional>
namespace vise_menu {
struct InlineControl {
    MenuControl callback{};
    void* user{};
    std::string value="--";
    bool enabled{};
};
class InlineControls {
    std::mutex mutex_;
    std::unordered_map<MenuHandle,InlineControl> rows_;
public:
    vise_status_t add(const char* page,const char* label,const char* description,MenuControl fn,void* user,MenuHandle* out) {
        if(!page || !label || !description || !fn || !out) return VISE_ERR_INVALID_ARG;
        std::lock_guard lock(mutex_);
        const auto rc=global_plugin_menu_registry().register_action(page,label,description,[](){},out);
        if(rc!=VISE_OK) return rc;
        rows_.emplace(*out,InlineControl{fn,user});return VISE_OK;
    }
    vise_status_t set(MenuHandle handle,const char* value,bool enabled) {
        if(!value) return VISE_ERR_INVALID_ARG;
        std::lock_guard lock(mutex_);
        auto it=rows_.find(handle);if(it==rows_.end()) return VISE_ERR_NOT_FOUND;
        it->second.value=plugin_menu_detail::sanitize_ext_text(value,24);
        it->second.enabled=enabled;return VISE_OK;
    }
    vise_status_t remove(MenuHandle handle) {
        std::lock_guard lock(mutex_);
        if(!rows_.erase(handle)) return VISE_ERR_NOT_FOUND;
        return global_plugin_menu_registry().unregister_item(handle);
    }
    std::optional<InlineControl> get(MenuHandle handle) {
        std::lock_guard lock(mutex_);
        const auto it=rows_.find(handle);
        return it==rows_.end()?std::nullopt:std::optional<InlineControl>(it->second);
    }
    void invoke(MenuHandle handle,int direction) {
        const auto row=get(handle);
        if(row && row->enabled) row->callback(row->user,direction);
    }
};
inline InlineControls& inline_controls() {static InlineControls controls;return controls;}
inline vise_status_t VISE_CALL inline_add(const char* page,const char* label,const char* description,MenuControl fn,void* user,MenuHandle* out) {
    try {return inline_controls().add(page,label,description,fn,user,out);}catch(...){return VISE_ERR_INTERNAL;}
}
inline vise_status_t VISE_CALL inline_set(MenuHandle h,const char* value,int32_t enabled) {
    try {return inline_controls().set(h,value,enabled!=0);}catch(...){return VISE_ERR_INTERNAL;}
}
inline vise_status_t VISE_CALL inline_remove(MenuHandle h) {
    try {return inline_controls().remove(h);}catch(...){return VISE_ERR_INTERNAL;}
}
inline const ControlsApi* controls_api() {
    static const ControlsApi api{sizeof(ControlsApi),1,inline_add,inline_set,inline_remove};return &api;
}
}
