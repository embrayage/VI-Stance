#include "vi_stance/geometry_math.hpp"
#include "vi_stance/profile.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace vi_stance;
void close(float a,float b,const char* why) {if(std::abs(a-b)>0.000001f)throw std::runtime_error(why);}
int main() {
    try {
        const Profile independent{-20,15,40,-10};
        for(unsigned wheel=0;wheel<4;++wheel) {
            const bool front=wheel<2, left=(wheel==0 || wheel==2);
            close(height_target(0,independent.height_for_wheel(wheel)),front?-0.020f:0.015f,
                  "Height leaked across axles");
            close(track_shift(left,independent.track_for_wheel(wheel)),
                  (left?-1.0f:1.0f)*(front?0.020f:-0.005f),"Track width leaked across axles");
        }
        const Profile front_only{-30,0,60,0};
        for(unsigned wheel=2;wheel<4;++wheel) {
            close(height_target(0.01f,front_only.height_for_wheel(wheel)),0.01f,"Front height changed rear baseline");
            close(track_shift(wheel==2,front_only.track_for_wheel(wheel)),0,"Front track changed rear wheel");
        }
        close(track_shift(false,20)-track_shift(true,20),0.020f,"Track delta must be total, not per-wheel");
        const float base=-0.012608f, shift=track_shift(true,20);
        const float once=track_target(base,0,shift);
        close(track_target(once,shift,shift),once,"Repeated application drifted");
        const float changed=track_target(once+0.002f,shift,track_shift(true,40));
        close(changed,base+0.002f-0.020f,"Lost an engine transform while changing width");
        close(track_target(changed,track_shift(true,40),0),base+0.002f,"Restore clobbered an engine transform");
        close(persistent_track_target(base,base,shift,shift),base+shift,"Native track reset was not reapplied");
        close(persistent_track_target(once,base,shift,shift),once,"Persistent track maintenance accumulated offsets");
        close(persistent_track_target(once+0.002f,base,shift,0),base+0.002f,"Persistent reset lost engine translation");
        close(height_target(0.03f,-20),0.01f,"Height must be relative to captured instance baseline");
        close(height_target(0.03f,0),0.03f,"Height reset must restore instance baseline");
        const WheelBasis identity={1,0,0,0,0,1,0,0,0,0,1,0};
        const Profile cambered{0,0,0,0,-50,20};
        for(unsigned wheel=0;wheel<4;++wheel) {
            const bool left=wheel==0 || wheel==2;
            const auto basis=camber_target(identity,left,cambered.camber_for_wheel(wheel));
            const float expected=cambered.camber_for_wheel(wheel)*(left?-1.0f:1.0f)*3.14159265358979323846f/1800;
            close(std::atan2(basis[8],basis[10]),expected,"Wrong camber sign or axle");
            close(basis[5],1,"Camber changed longitudinal/steering axis");
            close(basis[0]*basis[0]+basis[2]*basis[2],1,"Camber changed wheel scale");
            close(basis[0]*basis[8]+basis[2]*basis[10],0,"Camber introduced shear");
            auto repeated=identity;
            for(unsigned n=0;n<10000;++n) repeated=camber_target(identity,left,cambered.camber_for_wheel(wheel));
            if(repeated!=basis) throw std::runtime_error("Repeated camber application drifted");
        }
        if(camber_target(identity,true,0)!=identity) throw std::runtime_error("Camber reset lost baseline");
        const WheelBasis scaled={2,0,0,0,0,1.5f,0,0,0,0,0.5f,0};
        const auto rotated=camber_target(scaled,false,150);
        close(rotated[0]*rotated[0]+rotated[2]*rotated[2],4,"Camber did not preserve authored scale");
        const auto axis_length=[](const WheelBasis& b,unsigned row){float sum=0;for(unsigned j=0;j<3;++j)sum+=b[row*4+j]*b[row*4+j];return std::sqrt(sum);};
        const Profile dimensions{-20,15,40,-10,-35,20,120,90,110,140};
        for(unsigned wheel=0;wheel<4;++wheel){
            const bool left=wheel==0 || wheel==2;
            const auto b=wheel_basis_target(identity,left,dimensions.camber_for_wheel(wheel),dimensions.diameter_for_wheel(wheel),dimensions.width_for_wheel(wheel));
            close(axis_length(b,0),wheel<2?1.1f:1.4f,"Wheel width leaked to the other axle or radial axes");
            close(axis_length(b,1),wheel<2?1.2f:0.9f,"Diameter did not scale the first radial axis");
            close(axis_length(b,2),axis_length(b,1),"Diameter ovalized the rim/tire instead of scaling both radial axes equally");
            float dot=0;for(unsigned j=0;j<3;++j)dot+=b[j]*b[8+j];close(dot,0,"Camber with unequal wheel sizes introduced shear");
            close(std::atan2(b[8],b[10]),dimensions.camber_for_wheel(wheel)*(left?-1.0f:1.0f)*3.14159265358979323846f/1800,"Dimensions changed camber angle");
            close(track_shift(left,dimensions.track_for_wheel(wheel)),track_shift(left,wheel<2?40:-10),"Wheel width altered track spacing");
            auto repeated=identity;for(unsigned n=0;n<10000;++n)repeated=wheel_basis_target(identity,left,dimensions.camber_for_wheel(wheel),dimensions.diameter_for_wheel(wheel),dimensions.width_for_wheel(wheel));
            if(repeated!=b)throw std::runtime_error("Repeated wheel dimensions drifted");
        }
        if(wheel_basis_target(scaled,false,0,100,100)!=scaled)throw std::runtime_error("Wheel-size RESET lost the captured original scale");
        const auto enlarged=wheel_basis_target(scaled,false,0,150,125);
        close(axis_length(enlarged,0),2.5f,"Width did not preserve the authored baseline");
        close(axis_length(enlarged,1),2.25f,"Diameter did not preserve authored longitudinal scale");
        close(axis_length(enlarged,2),0.75f,"Diameter did not preserve authored up scale");
        std::cout<<"Geometry units/idempotence/engine-transform-preservation checks passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
