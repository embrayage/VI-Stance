#include "vi_stance/profile.hpp"
#include "vi_stance/vehicle.hpp"
#include "vi_stance/menu_abi.hpp"
#include "vi_stance/selection.hpp"
#include <vise_game.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <iomanip>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace vi_stance;
enum class Command : std::size_t { FrontHeightUp, FrontHeightDown, RearHeightUp, RearHeightDown,
    FrontWidthUp, FrontWidthDown, RearWidthUp, RearWidthDown,
    FrontCamberUp, FrontCamberDown, RearCamberUp, RearCamberDown,
    Save, Load, Reset, Erase, Capture, Status, Count };
struct RetainedVehicle {
    GeometryBinding geometry;
    Profile pending,applied;
    bool geometry_applied{};
    bool warned{};
};
struct State {
    const vise_host_api_v1* host{};
    vise_handle_t tick{};
    std::filesystem::path home;
    std::unique_ptr<ProfileStore> store;
    const MenuApi* menu{};
    MenuHandle page{};
    std::vector<MenuHandle> items;
    std::mutex mutex;
    SelectionEpoch selection;
    std::deque<SelectedCommand<Command>> queue;
    std::optional<VehicleIdentity> identity;
    VehicleObservation observation;
    GeometryBinding geometry;
    std::vector<RetainedVehicle> retained;
    bool geometry_applied{};
    Profile pending{};
    Profile applied{};
    double elapsed{}, menu_retry{};
    std::uint64_t capture_id{};
} g;
constexpr wchar_t module_anchor = L'V';
constexpr const char* page_id = "vi_stance";
constexpr std::array<Command,static_cast<std::size_t>(Command::Count)> commands = {
    Command::FrontHeightUp,Command::FrontHeightDown,Command::RearHeightUp,Command::RearHeightDown,
    Command::FrontWidthUp,Command::FrontWidthDown,Command::RearWidthUp,Command::RearWidthDown,
    Command::FrontCamberUp,Command::FrontCamberDown,Command::RearCamberUp,Command::RearCamberDown,
    Command::Save,Command::Load,Command::Reset,Command::Erase,Command::Capture,Command::Status
};
void log(vise_log_level_t level, const std::string& message) noexcept {
    if (g.host && g.host->log) g.host->log(g.host->ctx,level,{message.data(),message.size()});
}
std::filesystem::path module_home() {
    HMODULE mod{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           &module_anchor,&mod)) throw std::runtime_error("Cannot locate plugin module");
    std::array<wchar_t,32768> path{};
    const auto length=GetModuleFileNameW(mod,path.data(),static_cast<DWORD>(path.size()));
    if (!length || length==path.size()) throw std::runtime_error("Cannot locate plugin path");
    return std::filesystem::path(std::wstring(path.data(),length)).parent_path()/"vi-stance";
}
void VISE_CALL on_action(void* user) {
    try {
        const auto cmd=*static_cast<const Command*>(user);
        std::lock_guard lock(g.mutex);
        if (g.queue.size()<64) g.queue.push_back(g.selection.stamp(cmd));
    } catch (...) {} // Never unwind into the menu's UI thread.
}
void detach_menu() noexcept {
    if (g.menu) {
        for (auto handle:g.items) g.menu->unregister_item(handle);
        if (g.page) g.menu->unregister_submenu(g.page);
    }
    g.items.clear(); g.page=0; g.menu=nullptr;
}
void attach_menu() {
    if (g.menu) return;
    const auto mod=GetModuleHandleW(L"vise-menu.asi");
    if (!mod) return;
    const auto getter=reinterpret_cast<GetMenuApi>(GetProcAddress(mod,"vise_menu_get_ext_v1"));
    if (!getter) return;
    const auto api=getter();
    if (!api || api->size<sizeof(MenuApi) || api->major!=1 || !api->register_submenu ||
        !api->register_action || !api->unregister_submenu || !api->unregister_item) return;
    MenuHandle page{};
    if (api->register_submenu(page_id,"VI-Stance - prototype",
        "Persistent front/rear ride height, track width and camber. Profiles by model + plate.",&page)!=VISE_OK) return;
    g.menu=api; g.page=page;
    constexpr const char* labels[]={"Front ride height +5 mm","Front ride height -5 mm","Rear ride height +5 mm","Rear ride height -5 mm",
        "Front track width +5 mm","Front track width -5 mm","Rear track width +5 mm","Rear track width -5 mm",
        "Front camber +0.1 deg","Front camber -0.1 deg","Rear camber +0.1 deg","Rear camber -0.1 deg",
        "Save this vehicle's profile","Reload profile","Reset all six adjustments","Delete profile",
        "Capture wheel diagnostics","Show current values in vise.log"};
    for (std::size_t i=0;i<commands.size();++i) {
        MenuHandle item{};
        const char* desc=i<8 ? "Selected axle only, in 5 mm steps. Track width is the TOTAL axle change, not the offset per wheel." :
            i<12 ? "Selected axle only, -15 to +15 degrees. Negative camber leans the tire tops inward; positive leans outward." :
            "Edits the selected car only. Tuned cars keep their settings after you exit.";
        const auto status=api->register_action(page_id,labels[i],desc,on_action,
            const_cast<Command*>(&commands[i]),&item);
        if (status!=VISE_OK) { detach_menu(); return; }
        g.items.push_back(item);
    }
    log(VISE_LOG_INFO,"VI-Stance menu attached; guarded per-instance geometry backend ready");
}
void status() {
    if (!g.identity) { log(VISE_LOG_WARN,"VI-Stance: no four-wheel vehicle with readable model + plate"); return; }
    std::ostringstream s;
    s<<"VI-Stance model="<<std::hex<<g.identity->model<<" plate="<<g.identity->plate<<std::dec
     <<" front_height_mm="<<g.pending.front_height_mm<<" rear_height_mm="<<g.pending.rear_height_mm
     <<" front_track_width_mm="<<g.pending.front_track_width_mm<<" rear_track_width_mm="<<g.pending.rear_track_width_mm
     <<" front_camber_tenths="<<g.pending.front_camber_tenths<<" rear_camber_tenths="<<g.pending.rear_camber_tenths
     <<" geometry_applied="<<g.geometry_applied;
    log(VISE_LOG_INFO,s.str());
    if(g.menu && g.items.size()==commands.size()) {
        std::ostringstream title,description;
        title<<"H F "<<g.pending.front_height_mm<<" R "<<g.pending.rear_height_mm
             <<" | T F "<<g.pending.front_track_width_mm<<" R "<<g.pending.rear_track_width_mm<<" mm"
             <<" | C F "<<std::fixed<<std::setprecision(1)<<g.pending.front_camber_tenths/10.0
             <<" R "<<g.pending.rear_camber_tenths/10.0<<" deg";
        description<<"Plate "<<g.identity->plate<<" - "<<(g.geometry_applied?"adjustments applied":"adjustments not applied")
                   <<". H = ride height, T = track width, C = camber, F = front, R = rear.";
        g.menu->unregister_item(g.items.back());
        MenuHandle summary{};
        if(g.menu->register_action(page_id,title.str().c_str(),description.str().c_str(),on_action,
            const_cast<Command*>(&commands.back()),&summary)==VISE_OK) g.items.back()=summary;
    }
}
void apply_pending() {
    std::string error;
    g.geometry_applied=apply_geometry(g.geometry,g.pending,error);
    if(!g.geometry_applied) throw std::runtime_error("Geometry adjustment refused: "+error);
    if(g.applied!=g.pending) {
        const vise::game::NativeInvoker inv(g.host);
        (void)inv.invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,g.observation.handle);
    }
    g.applied=g.pending;
}
void invalidate_selection() noexcept {
    // Selection lifetime is independent of geometry lifetime. In particular,
    // leaving a car cancels queued UI actions, not that car's adjustments.
    if(g.geometry.bound) {
        try {g.retained.push_back({std::move(g.geometry),g.pending,g.applied,g.geometry_applied});}
        catch(...) {
            // Allocation failure must not restore vanilla values or unwind
            // through the engine callback.
            log(VISE_LOG_ERROR,"VI-Stance could not retain tracking; existing geometry left untouched");
        }
    }
    g.geometry={};g.geometry_applied=false;g.applied={};
    if (g.identity) g.selection.advance();
    g.identity.reset(); g.observation={}; g.pending={};
}
bool same_instance(const VehicleObservation& a,const VehicleObservation& b) noexcept {
    if(a.handle.lo!=b.handle.lo || a.handle.hi!=b.handle.hi || a.address!=b.address ||
       a.component!=b.component || a.model!=b.model || a.plate!=b.plate || a.wheel_count!=b.wheel_count) return false;
    for(unsigned i=0;i<4;++i) if(a.wheels[i].address!=b.wheels[i].address) return false;
    return true;
}
void maintain_retained() {
    for(auto it=g.retained.begin();it!=g.retained.end();) {
        VehicleObservation now;
        if(!observe_vehicle(it->geometry.vehicle.handle,now)) {
            // An unreadable plate/rig is not proof of despawn. Preserve the
            // baseline across transient observation/native failures.
            const auto exists=vise::game::NativeInvoker(g.host).try_call<bool>(
                vise::natives::ENTITY::DOES_ENTITY_EXIST,it->geometry.vehicle.handle);
            if(exists && !*exists) it=g.retained.erase(it);
            else ++it;
            continue;
        }
        if(!same_instance(now,it->geometry.vehicle)) {
            // Despawn/recycled handle: discard without touching old pointers.
            it=g.retained.erase(it);continue;
        }
        std::string error;
        it->geometry_applied=apply_geometry(it->geometry,it->pending,error);
        if(it->geometry_applied) it->applied=it->pending;
        if(!it->geometry_applied && !it->warned) log(VISE_LOG_WARN,"VI-Stance parked vehicle temporarily unavailable: "+error);
        it->warned=!it->geometry_applied;
        ++it;
    }
}
bool refresh_vehicle() {
    const vise::game::NativeInvoker inv(g.host);
    if (!inv.ready()) { invalidate_selection(); return false; }
    const auto vehicle=vise::game::Player::local(inv).current_vehicle();
    VehicleObservation now;
    if (!vehicle.valid() || !observe_vehicle(vehicle.handle(),now) || now.wheel_count!=4) {
        invalidate_selection(); return false;
    }
    const auto identity=normalize_identity({now.model,now.plate});
    const bool changed=!g.identity || identity.model!=g.identity->model || identity.plate!=g.identity->plate ||
        !same_instance(now,g.observation);
    if (changed) {
        invalidate_selection();
        g.observation=std::move(now);
        g.identity=identity;
        g.selection.advance();
        const auto retained=std::find_if(g.retained.begin(),g.retained.end(),[&](const auto& entry) {
            return same_instance(entry.geometry.vehicle,g.observation);
        });
        if(retained!=g.retained.end()) {
            g.geometry=std::move(retained->geometry);
            g.pending=retained->pending;g.applied=retained->applied;
            g.geometry_applied=retained->geometry_applied;
            g.retained.erase(retained);
        } else {
            try { if (const auto saved=g.store->load(identity)) g.pending=*saved; }
            catch (const std::exception& e) { log(VISE_LOG_ERROR,std::string("VI-Stance profile not loaded: ")+e.what()); }
            std::string error;
            if(!bind_geometry(g.observation,g.geometry,error)) log(VISE_LOG_WARN,"VI-Stance geometry unavailable: "+error);
        }
        try {apply_pending();}catch(const std::exception& e){log(VISE_LOG_WARN,e.what());}
        status();
    }
    return true;
}
void execute(Command cmd) {
    if (!g.identity) return;
    switch(cmd) {
    case Command::FrontHeightUp: g.pending.front_height_mm=std::min(100,g.pending.front_height_mm+5); break;
    case Command::FrontHeightDown: g.pending.front_height_mm=std::max(-100,g.pending.front_height_mm-5); break;
    case Command::RearHeightUp: g.pending.rear_height_mm=std::min(100,g.pending.rear_height_mm+5); break;
    case Command::RearHeightDown: g.pending.rear_height_mm=std::max(-100,g.pending.rear_height_mm-5); break;
    case Command::FrontWidthUp: g.pending.front_track_width_mm=std::min(100,g.pending.front_track_width_mm+5); break;
    case Command::FrontWidthDown: g.pending.front_track_width_mm=std::max(-100,g.pending.front_track_width_mm-5); break;
    case Command::RearWidthUp: g.pending.rear_track_width_mm=std::min(100,g.pending.rear_track_width_mm+5); break;
    case Command::RearWidthDown: g.pending.rear_track_width_mm=std::max(-100,g.pending.rear_track_width_mm-5); break;
    case Command::FrontCamberUp: g.pending.front_camber_tenths=std::min(kMaxCamberTenths,g.pending.front_camber_tenths+1); break;
    case Command::FrontCamberDown: g.pending.front_camber_tenths=std::max(kMinCamberTenths,g.pending.front_camber_tenths-1); break;
    case Command::RearCamberUp: g.pending.rear_camber_tenths=std::min(kMaxCamberTenths,g.pending.rear_camber_tenths+1); break;
    case Command::RearCamberDown: g.pending.rear_camber_tenths=std::max(kMinCamberTenths,g.pending.rear_camber_tenths-1); break;
    case Command::Save:
        if(!g.geometry_applied) throw std::runtime_error("Geometry not applied; refusing to save a misleading profile");
        g.store->save(*g.identity,g.pending); log(VISE_LOG_INFO,"VI-Stance applied profile saved"); break;
    case Command::Load: {
        const auto loaded=g.store->load(*g.identity);
        if (!loaded) {
            log(VISE_LOG_WARN,"VI-Stance: no saved profile; prepared values retained");
            return;
        }
        g.pending=*loaded;
        break;
    }
    case Command::Reset: g.pending={}; break;
    case Command::Erase: g.store->erase(*g.identity); g.pending={}; break;
    case Command::Capture: {
        VehicleObservation captured;
        if (!observe_vehicle(g.observation.handle,captured,true)) throw std::runtime_error("Vehicle disappeared before capture");
        const auto key=normalize_identity({captured.model,captured.plate});
        if (key.model!=g.identity->model || key.plate!=g.identity->plate) throw std::runtime_error("Vehicle identity changed during capture");
        const auto name=std::to_string(GetTickCount64())+"-"+std::to_string(++g.capture_id);
        write_observation(g.home/"diagnostics"/name,captured);
        log(VISE_LOG_INFO,"VI-Stance read-only wheel capture written"); break;
    }
    case Command::Status: break;
    default: return;
    }
    if(cmd!=Command::Save && cmd!=Command::Capture && cmd!=Command::Status) {
        apply_pending();
    }
    status();
}
void VISE_CALL on_tick(void*, double dt) {
    try {
        dt=std::isfinite(dt) ? std::clamp(dt,0.0,1.0) : 0.5;
        g.menu_retry+=dt; g.elapsed+=dt;
        if (!g.menu && g.menu_retry>=1) { g.menu_retry=0; attach_menu(); }
        std::deque<SelectedCommand<Command>> batch;
        { std::lock_guard lock(g.mutex); batch.swap(g.queue); }
        if (g.elapsed<0.5 && batch.empty()) return;
        g.elapsed=0;
        maintain_retained(); // Also runs while the player is on foot.
        if (!refresh_vehicle()) return;
        if(!g.geometry.bound) {
            std::string error;
            (void)bind_geometry(g.observation,g.geometry,error);
        }
        if(g.geometry.bound) {
            const bool was_applied=g.geometry_applied;
            try {apply_pending();}
            catch(const std::exception& e) {if(was_applied) log(VISE_LOG_WARN,e.what());}
        }
        for (const auto& command:batch) {
            const auto disposition=execute_selected(g.selection,command,
                [](Command action) { execute(action); },
                [](const char* error) {
                    log(VISE_LOG_ERROR,std::string("VI-Stance command refused; prepared values retained: ")+error);
                });
            if (disposition==CommandDisposition::Stale)
                log(VISE_LOG_WARN,"VI-Stance: ignored action for a previous vehicle selection");
            // Later actions in this batch may depend on the failed one (for
            // example Load followed by Save); do not execute them blindly.
            if (disposition==CommandDisposition::Failed) break;
        }
    } catch (const std::exception& e) {
        invalidate_selection(); // Never keep a previous car on an observation/tick failure.
        log(VISE_LOG_ERROR,std::string("VI-Stance observation/tick refused: ")+e.what());
    } catch (...) { invalidate_selection(); log(VISE_LOG_ERROR,"VI-Stance observation failed"); }
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    try {
        const vise::Host api(host);
        if (const auto rc=api.check();rc!=VISE_OK) return rc;
        if (!api.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
        if (g.host) return VISE_ERR_ALREADY_REGISTERED;
        if (const auto rc=vise::fill_info(info,"vi-stance","0.4.0-lab","TeamX");rc!=VISE_OK) return rc;
        g.home=module_home(); g.store=std::make_unique<ProfileStore>(g.home/"profiles");
        g.host=host;
        if (const auto rc=api.register_tick(on_tick,nullptr,&g.tick);rc!=VISE_OK) { g.host=nullptr; return rc; }
        log(VISE_LOG_INFO,"VI-Stance loaded: persistent model+plate height, total track width and camber; shared handling untouched");
        return VISE_OK;
    } catch (...) { g.host=nullptr; return VISE_ERR_INTERNAL; }
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (g.host!=host) return;
    detach_menu();
    vise::Host(host).unregister_tick(g.tick);
    // Never call game thunks from a non-script shutdown thread. During normal
    // gameplay only explicit Reset/Delete restore a car to its baseline.
    g.geometry={};g.retained.clear();g.identity.reset();g.observation={};
    g.pending={};g.applied={};g.geometry_applied=false;g.selection.advance();
    g.elapsed=0;g.menu_retry=0;g.store.reset(); g.host=nullptr;
    std::lock_guard lock(g.mutex); g.queue.clear();
}
