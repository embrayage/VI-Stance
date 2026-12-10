#include "inline_controls.hpp"
#include <iostream>
#include <stdexcept>
int action=99;
void VISE_CALL command(void*,int direction) {action=direction;}
void check(bool value) {if(!value) throw std::runtime_error("Inline controls registry regression");}
int main() {
    try {
        auto* api=vise_menu::controls_api();
        MenuHandle page{},row{};
        check(vise_menu::global_plugin_menu_registry().register_submenu("stance_test","Test","Test",&page)==VISE_OK);
        check(api->register_row("stance_test","Front camber","0.1 degree steps",command,nullptr,&row)==VISE_OK);
        vise_menu::inline_controls().invoke(row,-1);check(action==99); // Disabled without selection.
        check(api->set_row(row,"-1.2 deg",1)==VISE_OK);
        for(int direction:{-1,0,1}) {vise_menu::inline_controls().invoke(row,direction);check(action==direction);}
        check(vise_menu::inline_controls().get(row)->value=="-1.2 deg");
        check(api->unregister_row(row)==VISE_OK);
        action=99;vise_menu::inline_controls().invoke(row,1);check(action==99);
        check(!vise_menu::inline_controls().get(row));
        check(vise_menu::global_plugin_menu_registry().unregister_submenu(page)==VISE_OK);
        std::cout<<"PASS: row state, reset/down/up dispatch, disabled state, removal; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
