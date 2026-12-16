#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <functional>
#include <string>

namespace loom::shell {

/// Bottom-right floating utility pill matching the Dock aesthetic:
///  - Live Keyboard / Input Language switcher (ESP, ENG, ...)
///  - Windows-style "Show Desktop" corner button (extends flush to the bottom-right pixel)
class CornerPill final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    /// The bar moved to the other edge (Windows Glass layout).
    void ApplyLayout() { Reposition(); }
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);
    void SetEnabled(bool enabled);
    void SetFullscreenHidden(bool hidden);
    void SetForegroundHwnd(HWND hwnd);
    /// Cycles to the next installed Windows keyboard layout and notifies `on_language_changed`.
    void CycleLanguage();
    /// Fired when the user cycles keyboard layout via Win+Space or CornerPill (code = "ESP", name = "Español (Colombia)").
    std::function<void(const std::wstring& code, const std::wstring& full_name)> on_language_changed;
    /// Fired right after clicking "Show Desktop" so desktop widgets stay pinned above Progman/WorkerW.
    std::function<void()> on_toggle_desktop;

    /// Triggers Windows' ToggleDesktop (minimize / restore all windows).
    static void ToggleShowDesktop();

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class Hit { None, Lang, ShowDesktop };

    void Reposition();
    void RefreshLanguage();
    void ApplyVisibility();
    [[nodiscard]] Hit HitTest(float x, float y) const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool enabled_ = true;
    bool fullscreen_hidden_ = false;
    bool borderless_hidden_ = false;
    HWND last_fg_ = nullptr;
    std::wstring lang_code_ = L"ESP";

    Hit hover_ = Hit::None;
    Hit pressed_ = Hit::None;
    D2D1_RECT_F pill_{};
    D2D1_RECT_F lang_r_{};
    D2D1_RECT_F desk_r_{};
    m3e::SpringValue lang_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue desk_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
};

} // namespace loom::shell
