#pragma once

// TriAevum: o gancho de entrada do construtor de frustum perspectivo, neutro de
// título. O OoT3D (0x002FDE9C) e o MM3D (0x00122FE8) recebem o frustum do
// mesmo jeito (hard-float, s0..s5 = left, right, bottom, top, near, far): a
// política de apresentação alarga o eixo da saída e aplica o FOV da cena, e
// só left/right/bottom/top voltam aos registradores.

#include "fast/oot3d/perspective_fov_policy.h"
#include "recomp/a32_runtime.h"

#include <array>
#include <bit>
#include <cmath>

namespace Oot3dA32Window {

struct PerspectiveFrustumHookResult {
    // false: left/right não finitos ou iguais; nada foi lido além deles nem escrito.
    bool Valid = false;
    // true: s0..s3 foram reescritos.
    bool Changed = false;
    // O frustum que o jogo passou e o que ele vai usar.
    std::array<float, 6> Native{};
    Fast::Oot3d::PerspectiveFrustum Resolved{};
};

inline PerspectiveFrustumHookResult ApplyPerspectiveFrustumHook(
    oot3d::recomp::a32::GuestState& state,
    const Fast::Oot3d::ScenePresentationPolicy& presentation,
    float fovMultiplier) noexcept {
    PerspectiveFrustumHookResult result;
    const float left = std::bit_cast<float>(state.vfp[0]);
    const float right = std::bit_cast<float>(state.vfp[1]);
    if (!std::isfinite(left) || !std::isfinite(right) || left == right) return result;
    result.Valid = true;
    const float bottom = std::bit_cast<float>(state.vfp[2]);
    const float top = std::bit_cast<float>(state.vfp[3]);
    const float nearPlane = std::bit_cast<float>(state.vfp[4]);
    const float farPlane = std::bit_cast<float>(state.vfp[5]);
    result.Native = {left, right, bottom, top, nearPlane, farPlane};
    const auto resolved = Fast::Oot3d::ResolvePerspectiveFov({
        {left, right, bottom, top, nearPlane, farPlane},
        fovMultiplier,
        presentation,
        true,
    });
    result.Resolved = resolved.Frustum;
    if (resolved.Frustum.Left != left || resolved.Frustum.Right != right ||
        resolved.Frustum.Bottom != bottom || resolved.Frustum.Top != top) {
        state.vfp[0] = std::bit_cast<std::uint32_t>(resolved.Frustum.Left);
        state.vfp[1] = std::bit_cast<std::uint32_t>(resolved.Frustum.Right);
        state.vfp[2] = std::bit_cast<std::uint32_t>(resolved.Frustum.Bottom);
        state.vfp[3] = std::bit_cast<std::uint32_t>(resolved.Frustum.Top);
        result.Changed = true;
    }
    return result;
}

} // namespace Oot3dA32Window
