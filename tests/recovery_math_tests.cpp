#include <vi_stance/vehicle.hpp>
#include <iostream>
#include <stdexcept>
using namespace vi_stance;
void check(bool value) {if(!value) throw std::runtime_error("Recovery baseline regression");}
int main() {
    try {
        WheelBinding old{};old.wheel=1;old.runtime=2;old.info=3;old.root_x=4;
        old.original_height=0.01f;old.applied_height=-0.04f;
        old.original_x=-0.02f;old.applied_x=-0.04f;old.applied_width_shift=-0.02f;
        old.original_basis={1,0,0,0,0,1,0,0,0,0,1,0};
        old.applied_basis=camber_target(old.original_basis,true,-25);
        old.dimensions.original={0.433f,0.2367f,0.325f,0.325f};
        old.dimensions.source={0.433f,0.2367f,0.325f,0.845357f};
        wheel_dimension_target(old.dimensions,120,135,old.dimensions.applied,old.dimensions.applied_source);
        for(bool carry_offsets:{false,true}) {
            WheelBinding fresh{};fresh.wheel=10;fresh.runtime=20;fresh.info=30;fresh.root_x=40;
            fresh.original_height=fresh.applied_height=carry_offsets?old.applied_height:old.original_height;
            fresh.original_x=fresh.applied_x=carry_offsets?old.applied_x:old.original_x;
            fresh.original_basis=fresh.applied_basis=carry_offsets?old.applied_basis:old.original_basis;
            fresh.dimensions.original=fresh.dimensions.applied=carry_offsets?old.dimensions.applied:old.dimensions.original;
            fresh.dimensions.source=fresh.dimensions.applied_source=carry_offsets?old.dimensions.applied_source:old.dimensions.source;
            check(reconcile_wheel(old,fresh));
            check(fresh.original_height==old.original_height && fresh.original_basis==old.original_basis && fresh.original_x==old.original_x);
            check(fresh.dimensions.original==old.dimensions.original && fresh.dimensions.source==old.dimensions.source);
            check(std::abs(height_target(fresh.original_height,-50)-old.applied_height)<0.000001f);
            check(camber_target(fresh.original_basis,true,-25)==old.applied_basis);
            check(std::abs(persistent_track_target(fresh.applied_x,fresh.original_x,fresh.applied_width_shift,-0.02f)-old.applied_x)<0.000001f);
        }
        auto override=old;override.original_height=0.2f;
        check(!reconcile_wheel(old,override)); // Same live storage, unknown override.
        auto authored=old;authored.runtime=200;authored.info=300;authored.original_height=0.2f;
        check(reconcile_wheel(old,authored) && authored.original_height==0.2f);
        std::cout<<"PASS: rebuilt storage with vanilla/carried offsets, no double height/track/camber/diameter/tire width, live override guard\n";
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
