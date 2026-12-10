#include "menu_ui.hpp"
#include <iostream>
#include <stdexcept>
int main() {
    try {
        using namespace vise_menu;
        MenuUi ui;
        int front=99,rear=99;
        ui.set_page_builder([&](const std::string&) {
            MenuPage p;p.id="main";
            MenuRow f;f.kind=RowKind::Adjustment;f.label="Front camber";
            f.right_text="-1.2 deg  RESET | - | +";
            f.on_step=[&](int direction){front=direction;};f.on_activate=[&](){front=0;};
            auto r=f;r.label="Rear camber";r.on_step=[&](int direction){rear=direction;};r.on_activate=[&](){rear=0;};
            p.rows={f,r};return p;
        });
        const auto check=[](bool v){if(!v) throw std::runtime_error("Inline row navigation regression");};
        ui.set_open(true);
        ui.nav_left();check(front==-1 && rear==99);
        ui.nav_right();check(front==1 && rear==99);
        ui.nav_select();check(front==0 && rear==99 && ui.current_menu_id()=="main");
        ui.nav_down();ui.nav_left();check(rear==-1 && front==0);
        ui.nav_select();check(rear==0 && front==0);
        ui.mark_page_dirty();ui.nav_right();check(rear==1 && ui.selected_index()==1);
        std::cout<<"PASS: real menu row left/right/reset, front/rear isolation, selection stable after refresh; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
