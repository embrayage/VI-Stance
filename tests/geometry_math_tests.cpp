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
        close(height_target(0.03f,-20),0.01f,"Height must be relative to captured instance baseline");
        close(height_target(0.03f,0),0.03f,"Height reset must restore instance baseline");
        std::cout<<"Geometry units/idempotence/engine-transform-preservation checks passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
