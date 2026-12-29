#pragma once
#include <vise.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <filesystem>
#include "vi_stance/profile.hpp"
#include "vi_stance/geometry_math.hpp"
#include "vi_stance/visual_scale.hpp"
#include "vi_stance/airfit.hpp"

namespace vi_stance {
struct WheelObservation {
    std::uint32_t hierarchy{};
    std::uintptr_t address{};
    std::array<std::byte, 0x13e0> bytes{};
    bool readable{};
};
struct VehicleObservation {
    vise::NativeHandle handle{};
    std::uintptr_t address{};
    std::uintptr_t component{};
    std::uint64_t model{};
    std::string plate;
    std::uint32_t wheel_count{};
    std::array<WheelObservation, 4> wheels{};
    std::uint64_t personal_key{};
    VehicleIdentity identity() const {
        return {model,personal_key?std::string{}:plate,personal_key};
    }
    bool same_identity(const VehicleObservation& other) const noexcept {
        return model==other.model && personal_key==other.personal_key && (personal_key || plate==other.plate);
    }
};
// Four-wheel cars (30,31,32,33) and motorbikes (front 30, rear 32).
constexpr bool supported_wheel_count(std::uint32_t count) noexcept { return count==4 || count==2; }
constexpr unsigned axle_for_wheel(unsigned count,unsigned index) noexcept {
    return index < count / 2 ? 0u : 1u;
}
bool observe_vehicle(vise::NativeHandle handle, VehicleObservation& out, bool capture_wheels = false) noexcept;
// Probe once per script tick, never once per wheel or tracked vehicle.
enum class GeometryBackend { Searching, Classic, Native, Unsupported };
GeometryBackend geometry_backend() noexcept;
void write_observation(const std::filesystem::path& directory, const VehicleObservation& observation);
struct WheelBinding {
    std::uintptr_t wheel{}, runtime{}, info{}, root_x{};
    float original_height{}, applied_height{}, applied_width_shift{};
    float original_x{};
    float applied_x{};
    WheelBasis original_basis{}, applied_basis{};
    WheelDimensionState dimensions{};
    bool left{};
    bool travel_locked{};
};
struct GeometryBinding {
    VehicleObservation vehicle{};
    std::array<WheelBinding,4> wheels{};
    bool bound{};
    bool refresh_height{}; // one guarded replay after the delivery handoff
    bool rigid{};
};
// Private per-wheel suspension caches only. The shared handling data is read-only.
using ResetTravel = void(*)(std::uintptr_t,bool);
bool sync_static_travel(GeometryBinding&,ResetTravel,std::string& error) noexcept;
bool suspension_targets(const GeometryBinding&,const Stance&,const std::array<int,2>* reference,
                        std::array<float,4>& current,std::array<float,4>& target,std::string& error) noexcept;
bool bind_geometry(const VehicleObservation&, GeometryBinding&, std::string& error) noexcept;
using SuspensionSample=std::array<std::array<float,4>,4>;
bool read_suspension_sample(const GeometryBinding&,SuspensionSample&,std::array<float,4>& centers) noexcept;
bool apply_geometry(GeometryBinding&, Profile adjustment, std::string& error) noexcept;
bool apply_airfit_geometry(GeometryBinding&,Profile,const Stance&,std::string& error) noexcept;
bool capture_airfit_reference(const GeometryBinding&,std::array<int,2>&,std::string& error) noexcept;
bool apply_controlled_airfit_geometry(GeometryBinding&,Profile,const Stance&,const std::array<int,2>&,bool maintain_dimensions,std::string& error) noexcept;
bool recover_geometry(GeometryBinding&, const VehicleObservation&, std::string& error) noexcept;
// Reconcile only verified replacement storage; never capture our own offset
// as a new baseline. Also used by CPU-only lifetime regression tests.
bool reconcile_wheel(const WheelBinding& previous, WheelBinding& replacement) noexcept;
bool restore_geometry(GeometryBinding&, std::string& error) noexcept;
}
