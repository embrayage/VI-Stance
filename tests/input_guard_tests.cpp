#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <vi_stance/input_guard.hpp>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
SHORT key_value=static_cast<SHORT>(0x8001);
bool prior_menu{},keyboard_failure{},raw_failure{};
DWORD pad_result=ERROR_SUCCESS;
RAWINPUT raw_value{};
XINPUT_STATE pad_value{};
SHORT WINAPI unfiltered_keys(int key){return key<0?0x1234:key_value;}
SHORT WINAPI prior_keys(int key){return prior_menu && key==VK_RETURN?0:unfiltered_keys(key);}
BOOL WINAPI original_keyboard(PBYTE state){if(keyboard_failure)return FALSE;std::memset(state,0x80,256);return TRUE;}
SHORT WINAPI original_key(int){return key_value;}
UINT WINAPI original_raw(HRAWINPUT,UINT,void* data,UINT* size,UINT){
    if(raw_failure)return static_cast<UINT>(-1);
    if(!data){*size=sizeof(raw_value);return 0;}
    std::memcpy(data,&raw_value,sizeof(raw_value));return sizeof(raw_value);
}
DWORD WINAPI original_pad(DWORD,XINPUT_STATE* out){if(pad_result==ERROR_SUCCESS)*out=pad_value;return pad_result;}
unsigned dispatched{};
LRESULT WINAPI original_dispatch(const MSG*){++dispatched;return 123;}
using KeyFn=SHORT(WINAPI*)(int);
KeyFn later_next{};
SHORT WINAPI later_hook(int key){return later_next(key);}
using DispatchFn=LRESULT(WINAPI*)(const MSG*);
DispatchFn later_dispatch_next{};
LRESULT WINAPI later_dispatch(const MSG* message){return later_dispatch_next(message);}
struct Fixture {
    unsigned char* base=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    std::array<void**,7> slots{};
    std::array<void*,7> original={reinterpret_cast<void*>(&prior_keys),reinterpret_cast<void*>(&original_keyboard),
        reinterpret_cast<void*>(&original_key),reinterpret_cast<void*>(&original_raw),reinterpret_cast<void*>(&original_pad),
        reinterpret_cast<void*>(&original_dispatch),reinterpret_cast<void*>(&original_dispatch)};
    Fixture(){
        check(base!=nullptr,"Allocate import fixture");
        auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);dos->e_magic=IMAGE_DOS_SIGNATURE;dos->e_lfanew=0x100;
        auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+0x100);nt->Signature=IMAGE_NT_SIGNATURE;
        nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;nt->OptionalHeader.SizeOfImage=0x10000;
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]={0x400,3*sizeof(IMAGE_IMPORT_DESCRIPTOR)};
        auto* desc=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base+0x400);
        desc[0].Name=0x600;desc[0].OriginalFirstThunk=0x1000;desc[0].FirstThunk=0x2000;
        desc[1].Name=0x700;desc[1].OriginalFirstThunk=0x1100;desc[1].FirstThunk=0x2100;
        std::memcpy(base+0x600,"USER32.dll",sizeof("USER32.dll"));
        std::memcpy(base+0x700,"xinput1_4.dll",sizeof("xinput1_4.dll"));
        constexpr std::array<const char*,7> names={"GetAsyncKeyState","GetKeyboardState","GetKeyState","GetRawInputData","XInputGetState","DispatchMessageW","DispatchMessageA"};
        for(unsigned api=0;api<names.size();++api){
            const auto group=api==4?1u:0u;const auto index=api==4?0u:api>4?api-1:api;
            auto* lookup=reinterpret_cast<IMAGE_THUNK_DATA64*>(base+desc[group].OriginalFirstThunk);
            auto* iat=reinterpret_cast<IMAGE_THUNK_DATA64*>(base+desc[group].FirstThunk);
            lookup[index].u1.AddressOfData=0x3000+api*0x100;
            auto* name=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+lookup[index].u1.AddressOfData);
            std::memcpy(name->Name,names[api],std::strlen(names[api])+1);
            slots[api]=reinterpret_cast<void**>(&iat[index].u1.Function);*slots[api]=original[api];
        }
        DWORD old{};check(VirtualProtect(base+0x2000,0x1000,PAGE_READONLY,&old)!=0,"Protect fixture import slots");
    }
    ~Fixture(){VirtualFree(base,0,MEM_RELEASE);}
    void put(unsigned api,void* value){DWORD old{};VirtualProtect(slots[api],8,PAGE_READWRITE,&old);*slots[api]=value;DWORD unused{};VirtualProtect(slots[api],8,old,&unused);}
};
}
int main(){
    try {
        Fixture fixture;vi_stance::GameInputGuard guard;
        check(guard.install(fixture.base)==127 && guard.installed(),"Install seven host-only import filters");
        const auto key=[&](int vk){return reinterpret_cast<SHORT(WINAPI*)(int)>(*fixture.slots[0])(vk);};
        const auto keyboard=[&](PBYTE out){return reinterpret_cast<BOOL(WINAPI*)(PBYTE)>(*fixture.slots[1])(out);};
        const auto raw=[&](RAWINPUT* out){UINT size=sizeof(RAWINPUT);return reinterpret_cast<UINT(WINAPI*)(HRAWINPUT,UINT,void*,UINT*,UINT)>(*fixture.slots[3])(nullptr,RID_INPUT,out,&size,sizeof(RAWINPUTHEADER));};
        const auto pad=[&](XINPUT_STATE* out){return reinterpret_cast<DWORD(WINAPI*)(DWORD,XINPUT_STATE*)>(*fixture.slots[4])(0,out);};
        check(key('W')==key_value,"Closed panel changed keyboard input");
        for(unsigned api:{5u,6u}){
            const auto dispatch=reinterpret_cast<LRESULT(WINAPI*)(const MSG*)>(*fixture.slots[api]);
            MSG message{};message.message=WM_KEYDOWN;message.wParam=VK_F6;
            check(dispatch(&message)==0 && dispatched==0,"F6 changed runner mouse capture");
            message.wParam=VK_F4;check(dispatch(&message)==123,"Stock VISE hotkey message was swallowed");
            dispatched=0;
        }
        prior_menu=true;check(key(VK_RETURN)==0,"Existing VISE-like filter was bypassed");prior_menu=false;
        guard.renew(GetTickCount64());check(guard.active(GetTickCount64()),"Visibility lease inactive");
        for(int vk:std::array<int,8>{'W','A','S','D',VK_RETURN,VK_LEFT,VK_LBUTTON,VK_RBUTTON})check(key(vk)==0,"Gameplay key/mouse button leaked");
        check(key(-1)==0x1234,"Invalid-key API semantics changed");
        check(unfiltered_keys('W')==key_value,"UI's separate unfiltered provider was changed");
        std::array<BYTE,256> state{};check(keyboard(state.data())!=0,"Keyboard query status changed");
        for(BYTE value:state)check(value==0,"Keyboard-state path leaked");
        check(reinterpret_cast<SHORT(WINAPI*)(int)>(*fixture.slots[2])('W')==0,"GetKeyState path leaked");
        keyboard_failure=true;state.fill(0xAA);check(!keyboard(state.data()) && state[0]==0xAA,"Failed keyboard read was rewritten");keyboard_failure=false;
        raw_value.header.dwType=RIM_TYPEMOUSE;raw_value.data.mouse.lLastX=80;raw_value.data.mouse.lLastY=-40;
        raw_value.data.mouse.usButtonFlags=RI_MOUSE_LEFT_BUTTON_DOWN|RI_MOUSE_WHEEL;raw_value.data.mouse.usButtonData=120;
        RAWINPUT mouse{};check(raw(&mouse)==sizeof(RAWINPUT),"Raw mouse return changed");
        check(mouse.data.mouse.lLastX==0 && mouse.data.mouse.lLastY==0 && !mouse.data.mouse.usButtonFlags && !mouse.data.mouse.usButtonData,"Camera/buttons/wheel leaked");
        raw_value.data.mouse.usFlags=MOUSE_MOVE_ABSOLUTE;raw(&mouse);check(mouse.data.mouse.lLastX==80,"Absolute mouse coordinates warped");
        raw_failure=true;check(raw(&mouse)==static_cast<UINT>(-1),"Raw input error changed");raw_failure=false;
        pad_value.dwPacketNumber=7;pad_value.Gamepad.wButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_DPAD_RIGHT;
        pad_value.Gamepad.bLeftTrigger=255;pad_value.Gamepad.bRightTrigger=200;pad_value.Gamepad.sThumbLX=17000;pad_value.Gamepad.sThumbRY=-12000;
        XINPUT_STATE output{};check(pad(&output)==ERROR_SUCCESS,"Connected-pad return changed");
        const XINPUT_GAMEPAD neutral{};
        check(!std::memcmp(&output.Gamepad,&neutral,sizeof(neutral)) && output.dwPacketNumber!=pad_value.dwPacketNumber,"Pad state/cache transition leaked");
        pad_result=ERROR_DEVICE_NOT_CONNECTED;check(pad(&output)==ERROR_DEVICE_NOT_CONNECTED,"Disconnected controller fabricated");pad_result=ERROR_SUCCESS;
        guard.release();check(!guard.active(GetTickCount64()) && key('W')==key_value,"Close failed to restore movement");
        raw_value.data.mouse.usFlags=0;raw(&mouse);
        check(mouse.data.mouse.lLastX==80 && mouse.data.mouse.lLastY==-40 && mouse.data.mouse.usButtonFlags==raw_value.data.mouse.usButtonFlags,"Close did not restore mouse movement/buttons");
        check(key(VK_ESCAPE)==0,"Close key leaked into game");key_value=0;key(VK_ESCAPE);key_value=static_cast<SHORT>(0x8001);
        check(key(VK_ESCAPE)==key_value,"Exit key stayed blocked after release");
        pad(&output);check(!(output.Gamepad.wButtons&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)) && output.Gamepad.sThumbLX==17000,"Exit button leaked or analog input stayed blocked");
        pad_value.Gamepad.wButtons=0;pad(&output);pad_value.Gamepad.wButtons=XINPUT_GAMEPAD_A;pad(&output);
        check(output.Gamepad.wButtons==XINPUT_GAMEPAD_A,"New A press stayed blocked");
        const auto pad_at=reinterpret_cast<DWORD(WINAPI*)(DWORD,XINPUT_STATE*)>(*fixture.slots[4]);
        pad_at(1,&output);check(!output.Gamepad.wButtons,"Another controller's release cleared this controller's close barrier");
        pad_value.Gamepad.wButtons=0;pad_at(1,&output);pad_value.Gamepad.wButtons=XINPUT_GAMEPAD_A;pad_at(1,&output);
        check(output.Gamepad.wButtons==XINPUT_GAMEPAD_A,"Second controller remained blocked after release");
        guard.renew(GetTickCount64()-vi_stance::GameInputGuard::lease_ms-1);
        check(!guard.active(GetTickCount64()) && key('W')==key_value,"Stalled UI did not fail open without ticks");
        guard.uninstall();for(unsigned i=0;i<fixture.slots.size();++i)check(*fixture.slots[i]==fixture.original[i],"Uninstall did not restore original import");
        check(guard.install(fixture.base)==127,"Reinstall failed");guard.renew(GetTickCount64());
        later_next=reinterpret_cast<KeyFn>(*fixture.slots[0]);fixture.put(0,reinterpret_cast<void*>(&later_hook));
        later_dispatch_next=reinterpret_cast<DispatchFn>(*fixture.slots[5]);fixture.put(5,reinterpret_cast<void*>(&later_dispatch));
        check(key('W')==0,"Later hook lost our active lock");
        guard.uninstall();check(*fixture.slots[0]==reinterpret_cast<void*>(&later_hook),"Uninstall overwrote another menu's hook");
        check(key('W')==key_value,"Chained hook retained lock after unload");
        MSG f6{};f6.message=WM_KEYDOWN;f6.wParam=VK_F6;
        check(reinterpret_cast<DispatchFn>(*fixture.slots[5])(&f6)==123,"Chained dispatch kept F6 reserved after unload");
        prior_menu=true;check(key(VK_RETURN)==0,"Uninstall disabled the prior VISE-like menu lock");
        fixture.put(0,fixture.original[0]);
        fixture.put(5,fixture.original[5]);
        std::cout<<"PASS: host-only keyboard/mouse/XInput lock, neutral packets, UI raw provider, close/unload/expiry, error returns and hook chaining; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
