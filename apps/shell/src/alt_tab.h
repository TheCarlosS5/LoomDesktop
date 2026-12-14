#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <dwmapi.h>

#include <cstdint>
#include <string>
#include <vector>

namespace loom::shell {

/// Native Loom Alt+Tab window switcher with live DWM thumbnails and deterministic MRU ordering.
/// Driven by ordered, session-tagged messages from StartBlocker (Open / Step / Commit / Cancel),
/// while WM_HOTKEY (0x9A) grants foreground activation rights without double-stepping.
class AltTabSwitcher final : public m3e::DCompWindow {
public:
    ~AltTabSwitcher() override;

    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);

    /// Called by foreground watcher so MRU order stays exact even during rapid double Alt+Tab.
    void NoteForeground(HWND hwnd);
    /// Called from WM_HOTKEY (0x9A) to apply kernel foreground rights cleanly.
    void GrantForeground();

    void OpenSession(uint32_t seq, bool reverse);
    void StepSession(uint32_t seq, bool reverse);
    void CommitSession(uint32_t seq);
    void CancelSession(uint32_t seq);
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

protected:
    bool OnTick(float dt) override;
    void OnTimer(UINT_PTR id) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    friend struct AltTabStress;
    struct Entry {
        HWND hwnd = nullptr;
        std::wstring title;
        size_t rank = 0;
        HTHUMBNAIL thumb = nullptr;
        SIZE source{};
        D2D1_RECT_F card{};
        D2D1_RECT_F preview{};
    };

    void CollectWindows();
    void ShowPage();
    void CloseSession();
    void PushThumbnails();
    void ReleaseThumbnails();
    void ActivateTarget(HWND target);
    int HitCard(float x, float y) const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool open_ = false;
    uint32_t active_seq_ = 0;
    int selected_ = 0;
    int hover_ = -1;
    int first_ = 0;
    int end_ = 0;
    ULONGLONG last_step_at_ = 0;
    HWND pending_origin_ = nullptr;
    HWND pending_activate_ = nullptr;
    ULONGLONG pending_activate_at_ = 0;
    D2D1_RECT_F panel_{};
    std::vector<Entry> entries_;
    std::vector<HWND> mru_;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
};

} // namespace loom::shell
