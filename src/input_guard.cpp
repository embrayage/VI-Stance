// The host-only IAT approach is adapted from VISE's MIT HostKeyIatGuard
// (letilav0/VISE, overlay_d3d11.cpp). No VISE component is modified on disk.
#include "vi_stance/input_guard.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <array>
#include <atomic>
#include <cstring>

namespace vi_stance {namespace {
std::atomic<std::uint64_t> deadline{0};
std::atomic<bool> enabled{false};
std::atomic<unsigned> drain_keys{0};
std::array<std::atomic<unsigned>,4> drain_pad{};
std::array<std::atomic<void*>,7> originals{};
bool locked() noexcept {const auto until=deadline.load(std::memory_order_acquire);return enabled.load(std::memory_order_acquire) && until && GetTickCount64()<until;}
unsigned exit_bit(int key) noexcept {return key==VK_ESCAPE?1u:key==VK_RETURN?2u:key==VK_F6?4u:0u;}
SHORT filter_key(int key,SHORT value) noexcept {
    if(key<0 || key>255)return value;
    if(locked())return 0;
    const auto bit=exit_bit(key);
    if(bit && (drain_keys.load(std::memory_order_acquire)&bit)) {
        if(!(value&0x8000))drain_keys.fetch_and(~bit,std::memory_order_acq_rel);
        else return 0;
    }
    return value;
}
SHORT WINAPI keys(int key) {
    using Fn=SHORT(WINAPI*)(int);
    const auto original=reinterpret_cast<Fn>(originals[0].load(std::memory_order_acquire));
    return filter_key(key,original?original(key):0);
}
BOOL WINAPI keyboard(PBYTE state) {
    using Fn=BOOL(WINAPI*)(PBYTE);
    const auto original=reinterpret_cast<Fn>(originals[1].load(std::memory_order_acquire));
    const auto result=original?original(state):FALSE;
    if(result && state) {
        if(locked())std::memset(state,0,256);
        else for(int key:{VK_ESCAPE,VK_RETURN,VK_F6}) if(!filter_key(key,static_cast<SHORT>(state[key]<<8)))state[key]=0;
    }
    return result;
}
SHORT WINAPI key_state(int key) {
    using Fn=SHORT(WINAPI*)(int);
    const auto original=reinterpret_cast<Fn>(originals[2].load(std::memory_order_acquire));
    return filter_key(key,original?original(key):0);
}
UINT WINAPI raw(HRAWINPUT input,UINT command,LPVOID data,PUINT size,UINT header) {
    using Fn=UINT(WINAPI*)(HRAWINPUT,UINT,LPVOID,PUINT,UINT);
    const auto original=reinterpret_cast<Fn>(originals[3].load(std::memory_order_acquire));
    const auto result=original?original(input,command,data,size,header):static_cast<UINT>(-1);
    if(locked() && command==RID_INPUT && data && result!=static_cast<UINT>(-1) && result>=sizeof(RAWINPUTHEADER)) {
        auto* packet=static_cast<RAWINPUT*>(data);
        if(packet->header.dwType==RIM_TYPEMOUSE && result>=offsetof(RAWINPUT,data)+sizeof(RAWMOUSE)) {
            // Do not turn absolute coordinates into a spurious top-left warp.
            if(!(packet->data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE))packet->data.mouse.lLastX=packet->data.mouse.lLastY=0;
            packet->data.mouse.usButtonFlags=packet->data.mouse.usButtonData=0;
        }else if(packet->header.dwType==RIM_TYPEKEYBOARD && result>=offsetof(RAWINPUT,data)+sizeof(RAWKEYBOARD)) {
            packet->data.keyboard={};packet->data.keyboard.Flags=RI_KEY_BREAK;packet->data.keyboard.Message=WM_NULL;
        }
    }
    return result;
}
DWORD WINAPI pad(DWORD index,XINPUT_STATE* state) {
    using Fn=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
    const auto original=reinterpret_cast<Fn>(originals[4].load(std::memory_order_acquire));
    const auto result=original?original(index,state):ERROR_DEVICE_NOT_CONNECTED;
    if(result==ERROR_SUCCESS && state && index<drain_pad.size()) {
        if(locked()) {
            state->Gamepad={};state->dwPacketNumber^=0x80000000u;
        }else {
            // A/B used to close/reset must not leak into gameplay until up.
            const auto held=static_cast<unsigned>(state->Gamepad.wButtons);
            const auto mask=drain_pad[index].fetch_and(held,std::memory_order_acq_rel)&held;
            if(mask){state->Gamepad.wButtons=static_cast<WORD>(held&~mask);state->dwPacketNumber^=0x40000000u;}
        }
    }
    return result;
}
LRESULT dispatch(unsigned index,const MSG* message) {
    // Larp also uses F6 for native mouse capture. Reserve our hotkey before it
    // reaches the runner WndProc, while the Lua UI still polls raw key state.
    // Other messages keep flowing to official VISE/ImGui and the window chain.
    if(enabled.load(std::memory_order_acquire) && message && message->wParam==VK_F6 && (message->message==WM_KEYDOWN || message->message==WM_KEYUP))return 0;
    using Fn=LRESULT(WINAPI*)(const MSG*);
    const auto original=reinterpret_cast<Fn>(originals[index].load(std::memory_order_acquire));
    return original?original(message):0;
}
LRESULT WINAPI dispatch_w(const MSG* message){return dispatch(5,message);}
LRESULT WINAPI dispatch_a(const MSG* message){return dispatch(6,message);}
constexpr std::array<const char*,7> names={"GetAsyncKeyState","GetKeyboardState","GetKeyState","GetRawInputData","XInputGetState","DispatchMessageW","DispatchMessageA"};
const std::array<void*,7> replacements={reinterpret_cast<void*>(&keys),reinterpret_cast<void*>(&keyboard),
    reinterpret_cast<void*>(&key_state),reinterpret_cast<void*>(&raw),reinterpret_cast<void*>(&pad),
    reinterpret_cast<void*>(&dispatch_w),reinterpret_cast<void*>(&dispatch_a)};
void pin_code(void* address) noexcept {
    // Chained import hooks may outlive another plugin's logical shutdown.
    // Keep referenced code mapped rather than leaving an unload-time UAF.
    HMODULE module{};
    (void)GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(address),&module);
}
bool swap(void** slot,void* expected,void* next) noexcept {
    DWORD protection{};if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protection))return false;
    const bool changed=InterlockedCompareExchangePointer(slot,next,expected)==expected;
    DWORD unused{};(void)VirtualProtect(slot,sizeof(void*),protection,&unused);return changed;
}
}
GameInputGuard::~GameInputGuard(){uninstall();}
std::uint32_t GameInputGuard::install(void* image) noexcept {
    if(!patches_.empty())return coverage_;
    try {
        patches_.reserve(8);
        auto* base=static_cast<unsigned char*>(image?image:GetModuleHandleW(nullptr));
        if(!base)return 0;
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0 || dos->e_lfanew>0x100000)return 0;
        const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
        if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return 0;
        const auto length=nt->OptionalHeader.SizeOfImage;
        const auto& directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if(!directory.VirtualAddress || directory.VirtualAddress>=length || directory.Size>length-directory.VirtualAddress)return 0;
        const auto* descriptors=reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base+directory.VirtualAddress);
        for(unsigned d=0;d<directory.Size/sizeof(IMAGE_IMPORT_DESCRIPTOR);++d) {
            const auto& desc=descriptors[d];if(!desc.Name)break;
            if(desc.Name>=length || !desc.OriginalFirstThunk || desc.OriginalFirstThunk>=length || desc.FirstThunk>=length)continue;
            const auto* dll=reinterpret_cast<const char*>(base+desc.Name);
            const bool user=_stricmp(dll,"user32.dll")==0;
            const bool xinput=_strnicmp(dll,"xinput",6)==0;
            if(!user && !xinput)continue;
            for(unsigned t=0;;++t) {
                const auto offset=static_cast<std::uint64_t>(t)*sizeof(IMAGE_THUNK_DATA64);
                if(offset+sizeof(IMAGE_THUNK_DATA64)>length-desc.OriginalFirstThunk || offset+sizeof(IMAGE_THUNK_DATA64)>length-desc.FirstThunk)break;
                const auto* entry=reinterpret_cast<const IMAGE_THUNK_DATA64*>(base+desc.OriginalFirstThunk+offset);
                if(!entry->u1.AddressOfData)break;
                if(IMAGE_SNAP_BY_ORDINAL64(entry->u1.Ordinal) || entry->u1.AddressOfData+sizeof(IMAGE_IMPORT_BY_NAME)>=length)continue;
                const auto* name=reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base+entry->u1.AddressOfData);
                for(unsigned api=0;api<names.size();++api) {
                    if((api==4)!=xinput || std::strcmp(reinterpret_cast<const char*>(name->Name),names[api]))continue;
                    auto** slot=reinterpret_cast<void**>(base+desc.FirstThunk+offset);
                    void* original=*slot;if(!original || original==replacements[api])continue;
                    const auto previous=originals[api].load(std::memory_order_acquire);
                    if(previous && previous!=original)continue; // Do not conflate distinct provider chains.
                    pin_code(original);originals[api].store(original,std::memory_order_release);
                    patches_.push_back({slot,original,replacements[api]});
                    if(swap(slot,original,replacements[api]))coverage_|=1u<<api;else patches_.pop_back();
                }
            }
        }
    }catch(...) {} // Already installed entries remain tracked and removable.
    enabled.store(coverage_!=0,std::memory_order_release);return coverage_;
}
void GameInputGuard::uninstall() noexcept {
    enabled.store(false,std::memory_order_release);
    deadline.store(0,std::memory_order_release);drain_keys.store(0);for(auto& mask:drain_pad)mask.store(0);
    for(const auto& patch:patches_){
        if(!swap(patch.slot,patch.replacement,patch.original) && *patch.slot!=patch.original)
            pin_code(patch.replacement); // A later hook owns the slot; preserve its chain.
    }
    patches_.clear();coverage_=0;
}
void GameInputGuard::renew(std::uint64_t now_ms) noexcept {drain_keys.store(0);for(auto& mask:drain_pad)mask.store(0);deadline.store(now_ms+lease_ms,std::memory_order_release);}
void GameInputGuard::release() noexcept {
    if(deadline.exchange(0,std::memory_order_acq_rel)){drain_keys.store(7);for(auto& mask:drain_pad)mask.store(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B);}
}
bool GameInputGuard::active(std::uint64_t now_ms) const noexcept {const auto until=deadline.load(std::memory_order_acquire);return until && now_ms<until;}
}
