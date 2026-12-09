#pragma once
namespace vi_stance {
constexpr float height_target(float original, int millimetres) noexcept {
    return original + static_cast<float>(millimetres)/1000.0f;
}
constexpr float track_shift(bool left,int total_track_mm) noexcept {
    return (left?-1.0f:1.0f)*static_cast<float>(total_track_mm)/2000.0f;
}
constexpr float track_target(float current,float previous_shift,float next_shift) noexcept {
    return current + next_shift - previous_shift;
}
}
