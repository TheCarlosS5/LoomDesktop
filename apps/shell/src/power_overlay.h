#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/power.h"

#include <array>
#include <string>
#include <vector>

namespace loom::shell {

/// Centered GNOME / M3E expressive power dialog triggered from Start's power button
/// or Alt+F4 when the Windows Desktop is foreground.
class PowerOverlay final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark = true);

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId { None, Card, Close, Action };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int index = 0;
    };

    void Reposition();
    void RunAction(int index);
    [[nodiscard]] const Hot* HitTest(float x, float y) const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool open_ = false;
    int selected_ = -1;

    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    std::array<m3e::SpringValue, 5> tile_hover_{
        m3e::SpringValue{0.0f, m3e::springs::kFastSpatial, 0.002f},
        m3e::SpringValue{0.0f, m3e::springs::kFastSpatial, 0.002f},
        m3e::SpringValue{0.0f, m3e::springs::kFastSpatial, 0.002f},
        m3e::SpringValue{0.0f, m3e::springs::kFastSpatial, 0.002f},
        m3e::SpringValue{0.0f, m3e::springs::kFastSpatial, 0.002f},
    };

    std::vector<Hot> hots_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
