#pragma once

#include "presets.h"
#include "settings.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace loom::shell {

/// First-run setup: pick a whole-desktop look (Material 3 Expressive, macOS glass, Windows Glass,
/// minimal), the theme and colors, and a few extras. Every choice is applied live behind the
/// wizard; "Skip" puts the original settings back.
class WelcomeWizard final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void Open(const LoomSettings& current);
    void SetColors(const m3e::ii::Colors& colors);
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

    /// A choice changed the settings: apply and save them (Settings' own path).
    std::function<void(const LoomSettings&)> on_apply;
    /// Finished with the HyperOS clock chosen: add it to the desktop.
    std::function<void()> on_add_depth_clock;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId { None, Preset, Dark, Light, WallColor, Swatch, Toggle, Back, Next, Skip };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int index = 0;
    };
    static constexpr int kSteps = 4;

    void Reposition();
    void Apply();
    void Finish(bool keep);
    void Go(int step);
    [[nodiscard]] const Hot* HitTest(float x, float y) const;
    [[nodiscard]] bool IsHover(HotId id, int index = 0) const { return hover_.id == id && hover_.index == index; }

    void DrawStyleStep(m3e::Painter& p, D2D1_RECT_F body);
    void DrawThemeStep(m3e::Painter& p, D2D1_RECT_F body);
    void DrawExtrasStep(m3e::Painter& p, D2D1_RECT_F body);
    void DrawDoneStep(m3e::Painter& p, D2D1_RECT_F body);
    void DrawMock(m3e::Painter& p, D2D1_RECT_F screen, LookPreset preset);
    void Button(m3e::Painter& p, D2D1_RECT_F r, const std::wstring& label, HotId id, bool filled);

    m3e::ii::Colors colors_{};
    LoomSettings original_{};
    LoomSettings draft_{};
    bool open_ = false;
    int step_ = 0;
    bool add_clock_ = true;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue page_{0.0f, m3e::ii::motion::kElementMove, 0.002f};
    std::vector<Hot> hots_;
    Hot hover_{};
};

} // namespace loom::shell
