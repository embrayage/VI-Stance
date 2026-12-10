#pragma once
#include <cstdint>
#include <vector>
namespace vi_stance {
// Host-import filtering follows VISE's menu approach, extended to mouse and
// full XInput state. Only the runner's import slots are changed IN MEMORY;
// the official VISE/Luau modules keep their own unfiltered imports.
class GameInputGuard {
public:
    enum : std::uint32_t { AsyncKeys=1,KeyboardState=2,KeyState=4,RawInput=8,XInput=16,DispatchW=32,DispatchA=64 };
    static constexpr std::uint64_t lease_ms=1250;
    ~GameInputGuard();
    std::uint32_t install(void* module=nullptr) noexcept;
    void uninstall() noexcept;
    void renew(std::uint64_t now_ms) noexcept;
    void release() noexcept;
    bool active(std::uint64_t now_ms) const noexcept;
    std::uint32_t coverage() const noexcept {return coverage_;}
    bool installed() const noexcept {return (coverage_&(AsyncKeys|RawInput|XInput))==(AsyncKeys|RawInput|XInput);}
private:
    struct Patch {void** slot;void* original;void* replacement;};
    std::vector<Patch> patches_;
    std::uint32_t coverage_{};
};
}
