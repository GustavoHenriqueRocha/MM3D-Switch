// TriAevum: o gancho do construtor de frustum (oot3d_native_a32_frustum_hook.h), com
// registradores sintéticos. O frustum de teste é o do MM3D (objeto 0x006B35D4 do
// upstream: janela 0.08 x 0.048 em near 80, far 1000), em 5:3 como a tela de cima.
#include "oot3d_native_a32_frustum_hook.h"

#include <cmath>
#include <iostream>
#include <string_view>

namespace {

using Oot3dA32Window::ApplyPerspectiveFrustumHook;
namespace a32 = oot3d::recomp::a32;

int failures = 0;
void Check(bool condition, std::string_view what) {
    if (!condition) {
        std::cerr << "FAIL " << what << '\n';
        ++failures;
    }
}

a32::GuestState Frustum(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
    a32::GuestState state{};
    const float values[] = {left, right, bottom, top, nearPlane, farPlane};
    for (int i = 0; i < 6; ++i) state.vfp[i] = std::bit_cast<std::uint32_t>(values[i]);
    state.vfp[6] = 0xDEADBEEFU;
    return state;
}
float S(const a32::GuestState& state, int index) { return std::bit_cast<float>(state.vfp[index]); }

void TestWidensToSixteenByNine() {
    auto state = Frustum(-0.04F, 0.04F, -0.024F, 0.024F, 80.0F, 1000.0F);
    const auto result =
        ApplyPerspectiveFrustumHook(state, Fast::Oot3d::ResolveScenePresentationPolicy(1280U, 720U), 1.0F);
    const float widen = (16.0F / 9.0F) / (5.0F / 3.0F);
    Check(result.Valid && result.Changed, "16:9 reescreve o frustum");
    Check(std::fabs(S(state, 1) - 0.04F * widen) < 1.0e-6F && std::fabs(S(state, 0) + 0.04F * widen) < 1.0e-6F,
          "left/right alargados por (16/9)/(5/3)");
    Check(S(state, 2) == -0.024F && S(state, 3) == 0.024F, "bottom/top iguais");
    Check(S(state, 4) == 80.0F && S(state, 5) == 1000.0F && state.vfp[6] == 0xDEADBEEFU,
          "near, far e os outros registradores intocados");
    Check(result.Native[1] == 0.04F && result.Resolved.Right == S(state, 1), "relata o nativo e o resolvido");
}

void TestNativeAspectLeavesTheFrustum() {
    auto state = Frustum(-0.04F, 0.04F, -0.024F, 0.024F, 80.0F, 1000.0F);
    const auto before = state;
    const auto result =
        ApplyPerspectiveFrustumHook(state, Fast::Oot3d::ResolveScenePresentationPolicy(400U, 240U), 1.0F);
    Check(result.Valid && !result.Changed && state.vfp == before.vfp, "5:3 sem FOV extra: nada muda");
}

void TestInvalidInputIsIgnored() {
    auto state = Frustum(0.04F, 0.04F, -0.024F, 0.024F, 80.0F, 1000.0F);
    const auto before = state;
    const auto result =
        ApplyPerspectiveFrustumHook(state, Fast::Oot3d::ResolveScenePresentationPolicy(1280U, 720U), 1.0F);
    Check(!result.Valid && !result.Changed && state.vfp == before.vfp, "left == right: ignorado");
    state.vfp[0] = 0x7FC00000U; // NaN
    Check(!ApplyPerspectiveFrustumHook(state, Fast::Oot3d::ResolveScenePresentationPolicy(1280U, 720U), 1.0F).Valid,
          "NaN: ignorado");
}

} // namespace

int main() {
    TestWidensToSixteenByNine();
    TestNativeAspectLeavesTheFrustum();
    TestInvalidInputIsIgnored();
    if (failures != 0) {
        std::cerr << failures << " falha(s)\n";
        return 1;
    }
    std::cout << "PASS gancho do frustum\n";
    return 0;
}
