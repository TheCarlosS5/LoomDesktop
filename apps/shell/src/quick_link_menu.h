#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::shell {

/// Loom's Quick Link menu (Win+X), in place of Windows' own: the same admin shortcuts
/// (installed apps, power, Event Viewer, Device Manager, terminals, Task Manager...) plus
/// Loom's search, run box, power screen and settings. M3E or macOS Glass, like the dock's menu.
/// Arrow keys, Enter, Esc and each row's underlined letter work as in Windows.
class QuickLinkMenu final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);

    // Rows that open Loom (main wires them; a row without its callback is left out).
    std::function<void()> on_search;
    std::function<void()> on_run;
    std::function<void()> on_power;
    std::function<void()> on_desktop;
    std::function<void()> on_loom_settings;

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
    struct Row {
        const wchar_t* icon = L"";
        std::wstring label;
        wchar_t key = 0;               // the underlined letter, as in Windows' menu
        std::function<void()> run;
        bool separator_before = false;
        D2D1_RECT_F rect{};
    };

    void BuildRows();
    void Reposition();
    void Activate(int index);
    int HitRow(float x, float y) const;

    bool open_ = false;
    std::vector<Row> rows_;
    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    m3e::SpringValue alpha_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    int hover_ = -1;     // pointer or keyboard selection
    int pressed_ = -1;
    float content_w_ = 308.0f;
    float content_h_ = 0.0f;
};

} // namespace loom::shell
