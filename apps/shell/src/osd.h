#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <string>

namespace loom::shell {

/// ii's on-screen display (OsdValueIndicator): a pill under the bar with an icon, a name,
/// the value and a progress bar, shown for a second when Loom changes the volume or the
/// brightness (bar wheel). Windows already shows its own flyout for hardware keys, so the
/// OSD only answers changes Loom asked for (Expect*), never doubling Windows'.
class Osd final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);

    /// Loom is about to change it: the next value update within a moment is shown.
    void ExpectVolume();
    void ExpectBrightness();
    void OnVolume(float value, bool muted);
    void OnBrightness(float value);

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnTimer(UINT_PTR id) override;

private:
    void Present(const wchar_t* icon, const std::wstring& name, float value);
    void Reposition();

    m3e::ii::Colors colors_{};
    ULONGLONG expect_volume_until_ = 0;
    ULONGLONG expect_brightness_until_ = 0;
    const wchar_t* icon_ = L"volume_up";
    std::wstring name_;
    m3e::SpringValue value_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    bool shown_ = false;
};

} // namespace loom::shell
