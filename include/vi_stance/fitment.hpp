#pragma once
#include <array>
#include <cmath>
#include "profile.hpp"
namespace vi_stance {
inline bool scale_rim(std::array<float,4>& dims,int percent) noexcept {
    if(percent==100)return true;
    if(percent<85 || percent>125)return false;
    const float radius=dims[1]*(percent/100.f);
    if(!std::isfinite(radius) || radius<=0.025f || !(dims[0]-radius>=0.018f))return false;
    dims[1]=radius;return true;
}
inline Profile rim_only(const Profile& p) noexcept {
    Profile result;
    result.front_rim=p.front_rim;result.rear_rim=p.rear_rim;
    return result;
}
}
