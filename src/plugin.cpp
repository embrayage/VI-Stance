#include "vi_stance/profile.hpp"
#include "vi_stance/vehicle.hpp"
#include "vi_stance/menu_abi.hpp"
#include "vi_stance/controls_abi.hpp"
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
    FrontHeightReset, FrontCamberReset, FrontWidthReset, RearHeightReset, RearCamberReset, RearWidthReset,
    Save, Load, Reset, Erase, Capture, Status, Count };
struct RetainedVehicle {
    GeometryBinding geometry;
    Profile pending,applied;
    bool geometry_applied{};
    bool warned{};
    VehicleObservation observation;
    bool profile_loaded=true;
};
struct State {
    const vise_host_api_v1* host{};
    vise_handle_t tick{};
    std::filesystem::path home;
    std::unique_ptr<ProfileStore> store;
    const MenuApi* menu{};
    MenuHandle page{};
    std::vector<MenuHandle> items;
    const ControlsApi* controls{};
    std::array<MenuHandle,6> rows{};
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
    bool profile_loaded{};
    vise::NativeHandle player{};
    double elapsed{}, menu_retry{};
    std::uint64_t capture_id{};
} g;
constexpr wchar_t module_anchor = L'V';
constexpr const char* page_id = "vi_stance";
constexpr std::array<Command,static_cast<std::size_t>(Command::Count)> commands = {
    Command::FrontHeightUp,Command::FrontHeightDown,Command::RearHeightUp,Command::RearHeightDown,
    Command::FrontWidthUp,Command::FrontWidthDown,Command::RearWidthUp,Command::RearWidthDown,
    Command::FrontCamberUp,Command::FrontCamberDown,Command::RearCamberUp,Command::RearCamberDown,
    Command::FrontHeightReset,Command::FrontCamberReset,Command::FrontWidthReset,
    Command::RearHeightReset,Command::RearCamberReset,Command::RearWidthReset,
    Command::Save,Command::Load,Command::Reset,Command::Erase,Command::Capture,Command::Status
};
struct Setting {
    const char* label;
    Command reset,down,up;
    int Profile::* field;
    bool camber;
};
constexpr std::array<Setting,6> settings={{
    {"Front ride height",Command::FrontHeightReset,Command::FrontHeightDown,Command::FrontHeightUp,&Profile::front_height_mm,false},
    {"Front camber",Command::FrontCamberReset,Command::FrontCamberDown,Command::FrontCamberUp,&Profile::front_camber_tenths,true},
    {"Front width",Command::FrontWidthReset,Command::FrontWidthDown,Command::FrontWidthUp,&Profile::front_track_width_mm,false},
    {"Rear ride height",Command::RearHeightReset,Command::RearHeightDown,Command::RearHeightUp,&Profile::rear_height_mm,false},
    {"Rear camber",Command::RearCamberReset,Command::RearCamberDown,Command::RearCamberUp,&Profile::rear_camber_tenths,true},
    {"Rear width",Command::RearWidthReset,Command::RearWidthDown,Command::RearWidthUp,&Profile::rear_track_width_mm,false}
}};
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
void VISE_CALL on_control(void* user,int direction) {
    const auto& row=*static_cast<const Setting*>(user);
    const Command& cmd=direction==0?row.reset:direction<0?row.down:row.up;
    on_action(const_cast<Command*>(&cmd));
}
void publish_controls() {
    if(!g.controls) return;
    for(unsigned i=0;i<settings.size();++i) if(g.rows[i]) {
        std::ostringstream value;
        if(!g.identity) value<<"--";
        else if(settings[i].camber) value<<std::fixed<<std::setprecision(1)<<(g.pending.*(settings[i].field))/10.0<<" deg";
        else value<<(g.pending.*(settings[i].field))<<" mm";
        (void)g.controls->set_row(g.rows[i],value.str().c_str(),g.identity && g.profile_loaded);
    }
}
void detach_menu() noexcept {
    if(g.controls) for(auto row:g.rows) if(row) (void)g.controls->unregister_row(row);
    g.controls=nullptr;g.rows={};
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
    const auto get_controls=reinterpret_cast<GetControlsApi>(GetProcAddress(mod,"vise_menu_get_controls_v1"));
    if(get_controls) {
        const auto controls=get_controls();
        if(controls && controls->size>=sizeof(ControlsApi) && controls->version==1 &&
           controls->register_row && controls->set_row && controls->unregister_row) g.controls=controls;
    }
    const auto add=[&](const std::string& label,const char* desc,const Command& cmd) {
        MenuHandle item{};
        if(api->register_action(page_id,label.c_str(),desc,on_action,const_cast<Command*>(&cmd),&item)!=VISE_OK) return false;
        g.items.push_back(item);
        return true;
    };
    for(unsigned i=0;i<settings.size();++i) {
        const auto& row=settings[i];
        const char* desc=row.camber?"0.1-degree steps. Negative: tire tops inward. RESET affects this setting only.":
            "5 mm steps. Width is the TOTAL axle change. RESET affects this setting only.";
        if(g.controls) {
            if(g.controls->register_row(page_id,row.label,desc,on_control,const_cast<Setting*>(&row),&g.rows[i])!=VISE_OK) {detach_menu();return;}
        }else {
            if(!add(std::string(row.label)+": RESET",desc,row.reset) ||
               !add(std::string(row.label)+(row.camber?": -0.1 deg":": -5 mm"),desc,row.down) ||
               !add(std::string(row.label)+(row.camber?": +0.1 deg":": +5 mm"),desc,row.up)) {detach_menu();return;}
        }
    }
    constexpr std::array<const char*,6> labels={"Save this vehicle's profile","Reload profile","Reset all six adjustments","Delete profile",
        "Capture wheel diagnostics","Show current values in vise.log"};
    for(unsigned i=0;i<labels.size();++i) if(!add(labels[i],"Edits the selected car only. Saved profiles are keyed by model + plate.",commands[commands.size()-6+i])) {detach_menu();return;}
    publish_controls();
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
    publish_controls();
    if(g.menu && !g.items.empty() && !g.controls) {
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
    if(!g.profile_loaded) throw std::runtime_error("Profile read pending; retrying automatically");
    std::string error;
    bool recovered=false;
    if(!g.geometry.bound && !bind_geometry(g.observation,g.geometry,error)) {
        g.geometry_applied=false;
        throw std::runtime_error("Vehicle geometry not ready: "+error);
    }
    g.geometry_applied=apply_geometry(g.geometry,g.pending,error);
    if(!g.geometry_applied && recover_geometry(g.geometry,g.observation,error)) {
        recovered=true;
        g.geometry_applied=apply_geometry(g.geometry,g.pending,error);
    }
    if(!g.geometry_applied) throw std::runtime_error("Geometry adjustment refused: "+error);
    if(g.applied!=g.pending || recovered) {
        const vise::game::NativeInvoker inv(g.host);
        (void)inv.invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,g.observation.handle);
    }
    if(recovered) log(VISE_LOG_INFO,"VI-Stance geometry recovered for plate "+g.identity->plate);
    g.applied=g.pending;
}
void invalidate_selection() noexcept {
    // Selection lifetime is independent of geometry lifetime. In particular,
    // leaving a car cancels queued UI actions, not that car's adjustments.
    if(g.identity) {
        try {g.retained.push_back({std::move(g.geometry),g.pending,g.applied,g.geometry_applied,false,
                                  g.observation,g.profile_loaded});}
        catch(...) {
            // Allocation failure must not restore vanilla values or unwind
            // through the engine callback.
            log(VISE_LOG_ERROR,"VI-Stance could not retain tracking; existing geometry left untouched");
        }
    }
    g.geometry={};g.geometry_applied=false;g.applied={};
    if (g.identity) g.selection.advance();
    g.identity.reset(); g.observation={}; g.pending={};
    g.profile_loaded=false;
    publish_controls();
}
bool same_instance(const VehicleObservation& a,const VehicleObservation& b) noexcept {
    return a.handle.lo==b.handle.lo && a.handle.hi==b.handle.hi && a.address==b.address &&
        a.model==b.model && a.plate==b.plate;
}
void maintain_retained() {
    for(auto it=g.retained.begin();it!=g.retained.end();) {
        VehicleObservation now;
        if(!observe_vehicle(it->observation.handle,now)) {
            // An unreadable plate/rig is not proof of despawn. Preserve the
            // baseline across transient observation/native failures.
            const auto exists=vise::game::NativeInvoker(g.host).try_call<bool>(
                vise::natives::ENTITY::DOES_ENTITY_EXIST,it->observation.handle);
            if(exists && !*exists) it=g.retained.erase(it);
            else ++it;
            continue;
        }
        if(!same_instance(now,it->observation)) {
            // Despawn/recycled handle: discard without touching old pointers.
            it=g.retained.erase(it);continue;
        }
        std::string error;
        it->observation=now;
        if(!it->profile_loaded) {
            try {
                if(const auto saved=g.store->load({now.model,now.plate})) it->pending=*saved;
                it->profile_loaded=true;
            }catch(const std::exception& e){error=e.what();}
        }
        if(!it->profile_loaded) {++it;continue;}
        if(!it->geometry.bound && !bind_geometry(now,it->geometry,error)) {
            if(!it->warned) log(VISE_LOG_WARN,"VI-Stance parked plate "+now.plate+" awaiting geometry: "+error);
            it->warned=true;++it;continue;
        }
        it->geometry_applied=apply_geometry(it->geometry,it->pending,error);
        bool recovered=false;
        if(!it->geometry_applied && recover_geometry(it->geometry,now,error)) {
            recovered=true;
            it->geometry_applied=apply_geometry(it->geometry,it->pending,error);
        }
        if(it->geometry_applied) it->applied=it->pending;
        if(recovered && it->geometry_applied) {
            const vise::game::NativeInvoker inv(g.host);
            (void)inv.invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,now.handle);
            log(VISE_LOG_INFO,"VI-Stance parked geometry recovered for plate "+now.plate);
        }
        if(!it->geometry_applied && !it->warned) log(VISE_LOG_WARN,"VI-Stance parked plate "+now.plate+" temporarily unavailable: "+error);
        it->warned=!it->geometry_applied;
        ++it;
    }
}
bool refresh_vehicle() {
    const vise::game::NativeInvoker inv(g.host);
    if (!inv.ready()) { invalidate_selection(); return false; }
    // Resolve the ACTIVE protagonist, rather than assuming player slot 0's
    // previous ped is authoritative throughout a character transition.
    auto ped=inv.call<vise::NativeHandle>(vise::natives::PLAYER::PLAYER_PED_ID);
    if(!ped.valid()) ped=vise::game::Player::local(inv).ped_handle();
    if(!vise::game::handles_equal(ped,g.player)) {invalidate_selection();g.player=ped;g.selection.advance();}
    const auto vehicle=ped.valid()?inv.call<vise::NativeHandle>(vise::natives::PED::GET_VEHICLE_PED_IS_USING,ped,false):vise::NativeHandle{};
    VehicleObservation now;
    if (!vehicle.valid() || !observe_vehicle(vehicle,now) || now.wheel_count!=4) {
        invalidate_selection(); return false;
    }
    const auto identity=normalize_identity({now.model,now.plate});
    const bool changed=!g.identity || identity.model!=g.identity->model || identity.plate!=g.identity->plate ||
        !same_instance(now,g.observation);
    if (changed) {
        invalidate_selection();
        g.observation=now;
        g.identity=identity;
        g.selection.advance();
        const auto retained=std::find_if(g.retained.begin(),g.retained.end(),[&](const auto& entry) {
            return same_instance(entry.observation,g.observation);
        });
        if(retained!=g.retained.end()) {
            g.geometry=std::move(retained->geometry);
            g.pending=retained->pending;g.applied=retained->applied;
            g.geometry_applied=retained->geometry_applied;
            g.profile_loaded=retained->profile_loaded;
            g.retained.erase(retained);
        } else {
            try { if (const auto saved=g.store->load(identity)) g.pending=*saved;g.profile_loaded=true; }
            catch (const std::exception& e) { log(VISE_LOG_ERROR,std::string("VI-Stance profile not loaded: ")+e.what()); }
            std::string error;
            if(!bind_geometry(g.observation,g.geometry,error)) log(VISE_LOG_WARN,"VI-Stance geometry unavailable: "+error);
        }
        try {apply_pending();}catch(const std::exception& e){log(VISE_LOG_WARN,e.what());}
        status();
    }
    g.observation=std::move(now);
    if(!g.profile_loaded) {
        try {if(const auto saved=g.store->load(identity)) g.pending=*saved;g.profile_loaded=true;}
        catch(const std::exception&) {} // Retry without discarding prepared edits.
    }
    return true;
}
void discover_last_vehicle() {
    const vise::game::NativeInvoker inv(g.host);
    const auto last=inv.try_call<vise::NativeHandle>(vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE);
    VehicleObservation now;
    if(!last || !last->valid() || !observe_vehicle(*last,now) || now.wheel_count!=4 ||
       (g.identity && same_instance(now,g.observation))) return;
    for(const auto& entry:g.retained) if(same_instance(now,entry.observation)) return;
    // No model-wide fallback and no unsolicited tuning of unsaved NPC cars.
    try {
        if(const auto saved=g.store->load({now.model,now.plate})) {
            RetainedVehicle entry{};entry.observation=now;entry.pending=*saved;
            g.retained.push_back(std::move(entry));
        }
    }catch(const std::exception&) {} // Transitions/I/O failure: retry next poll.
}
void execute(Command cmd) {
    if (!g.identity) return;
    switch(cmd) {
    case Command::FrontHeightReset: g.pending.front_height_mm=0; break;
    case Command::FrontCamberReset: g.pending.front_camber_tenths=0; break;
    case Command::FrontWidthReset: g.pending.front_track_width_mm=0; break;
    case Command::RearHeightReset: g.pending.rear_height_mm=0; break;
    case Command::RearCamberReset: g.pending.rear_camber_tenths=0; break;
    case Command::RearWidthReset: g.pending.rear_track_width_mm=0; break;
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
        const auto switching=vise::game::NativeInvoker(g.host).try_call<bool>(vise::natives::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS);
        if(switching && *switching) {invalidate_selection();return;}
        discover_last_vehicle();
        maintain_retained(); // Also runs while the player is on foot.
        if (!refresh_vehicle()) return;
        {
            const bool was_applied=g.geometry_applied;
            try {apply_pending();}
            catch(const std::exception& e) {if(was_applied) log(VISE_LOG_WARN,e.what());}
        }
        publish_controls();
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
        if (const auto rc=vise::fill_info(info,"vi-stance","0.5.0-lab","TeamX");rc!=VISE_OK) return rc;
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
    g.profile_loaded=false;g.player={};
    g.elapsed=0;g.menu_retry=0;g.store.reset(); g.host=nullptr;
    std::lock_guard lock(g.mutex); g.queue.clear();
}
