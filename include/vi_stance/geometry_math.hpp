#pragma once
#include <array>
#include <cmath>
namespace vi_stance {
using WheelBasis = std::array<float,12>; // Three padded basis vectors; no translation.
inline WheelBasis camber_target(const WheelBasis& original, bool left, int tenths) noexcept {
    if (!tenths) return original;
    const float radians=static_cast<float>(tenths)*(left?-1.0f:1.0f)*3.14159265358979323846f/1800.0f;
    const float c=std::cos(radians),s=std::sin(radians);
    auto result=original;
    // Rotate about the vehicle-local longitudinal Y axis, preserving scale,
    // padding and the cached bind's authored orientation. Not a steering matrix.
    for (unsigned row=0;row<3;++row) {
        const auto i=row*4;
        result[i]=c*original[i]+s*original[i+2];
        result[i+2]=-s*original[i]+c*original[i+2];
    }
    return result;
}
inline WheelBasis wheel_basis_target(const WheelBasis& original,bool left,int camber_tenths,
                                     int diameter_percent,int width_percent) noexcept {
    auto scaled=original;
    const float radial=static_cast<float>(diameter_percent)/100.0f;
    const float lateral=static_cast<float>(width_percent)/100.0f;
    // The local axle is X. Equal Y/Z scale changes the entire rim+tire
    // diameter, preserving circular shape through spin; X changes wheel
    // thickness, not the position/track. Preserve each vector's padding.
    for(unsigned row=0;row<3;++row)for(unsigned j=0;j<3;++j)
        scaled[row*4+j]*=row==0?lateral:radial;
    return camber_target(scaled,left,camber_tenths);
}
constexpr float height_target(float original, int millimetres) noexcept {
    return original + static_cast<float>(millimetres)/1000.0f;
}
constexpr float track_shift(bool left,int total_track_mm) noexcept {
    return (left?-1.0f:1.0f)*static_cast<float>(total_track_mm)/2000.0f;
}
constexpr float track_target(float current,float previous_shift,float next_shift) noexcept {
    return current + next_shift - previous_shift;
}
inline float persistent_track_target(float current,float original,float previous_shift,float next_shift) noexcept {
    // A native reset removed our previous shift. Otherwise retain any engine
    // translation that happened alongside the applied offset.
    return track_target(current,std::abs(current-original)<0.000001f?0.0f:previous_shift,next_shift);
}
}
