#pragma once

#include "launcher.h"
#include "start_content.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/app_catalog.h"

#include <d2d1_3.h>
#include <wrl/client.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Loom's own Start, shown instead of Windows' while Loom runs (the Win key and Ctrl+Esc,
/// see sys::StartBlocker). Search, files and system links share the pinned
/// panel. The app catalog and advanced search are shared with Launcher.
class StartMenu final : public m3e::DCompWindow {
public:
    explicit StartMenu(Launcher& launcher);

    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }
    void Recover();
    void SetColors(const m3e::ii::Colors& colors);
    void SetChristmas(bool on) { christmas_ = on; }
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; if (IsVisible()) RequestFrame(); }

    /// Advanced search and launcher prefixes.
    std::function<void(const std::wstring&)> on_search;
    std::function<void()> on_loom_settings;
    /// Power button in Start footer: opens the centered PowerOverlay instead of the mini popup.
    std::function<void()> on_power_overlay;
    /// Opened or started closing (the dock shows itself under Start).
    std::function<void(bool open)> on_open_changed;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    void OnChar(wchar_t ch) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId { None, Search, Page, Pinned, AppRow, Footer, PowerItem, MenuItem, Panel };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int index = 0;
    };
    struct IconSlot {
        std::shared_ptr<const sys::IconPixels> pixels;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
        bool requested = false;
    };
    struct MenuItem {
        const wchar_t* icon;
        std::wstring label;
        int action;
    };

    void Reposition();
    void SetApps(const std::vector<sys::CatalogApp>& apps);
    void LoadPins();
    void SavePins() const;
    void TogglePin(const std::wstring& id);
    [[nodiscard]] bool IsPinned(const std::wstring& id) const;
    [[nodiscard]] std::vector<std::wstring> VisiblePins() const;
    void Launch(const std::wstring& id, bool admin = false);
    void RunFooter(int index);
    void OpenContextMenu(const std::wstring& id, float x, float y);
    void RunMenuItem(int action);
    void ShowPage(StartPage page);
    void RebuildRows();
    void ActivateRow(size_t index);
    void SearchChanged();
    void UpdateBodyHeight(bool snap);
    void MoveSelection(int dx, int dy);
    void ScrollToSelection();
    [[nodiscard]] float ListContentHeight() const;
    [[nodiscard]] const Hot* HitTest(float x, float y) const;
    [[nodiscard]] std::wstring NameOf(const std::wstring& id) const;

    void EnsureIcon(const std::wstring& id);
    ID2D1Bitmap1* IconBitmap(ID2D1DeviceContext5* ctx, const std::wstring& id);

    void DrawGrid(m3e::Painter& p, ID2D1DeviceContext5* ctx);
    void DrawList(m3e::Painter& p, ID2D1DeviceContext5* ctx);
    void DrawFooter(m3e::Painter& p);
    void DrawPopup(m3e::Painter& p);

    Launcher& launcher_;
    m3e::ii::Colors colors_{};
    std::wstring user_name_;
    bool christmas_ = false;
    bool macos_mode_ = false;
    bool dark_ = true;

    std::vector<sys::CatalogApp> apps_;           // alphabetical
    std::map<std::wstring, std::wstring> names_;  // id -> name
    std::vector<std::wstring> pins_;
    bool pins_loaded_ = false;
    std::vector<StartRow> rows_;
    std::vector<sys::RecentDocument> recent_;
    m3e::TextField field_;
    StartPage page_ = StartPage::Pinned;
    bool loading_recent_ = false;
    std::map<std::wstring, IconSlot> icons_;

    bool open_ = false;
    ULONGLONG explicit_close_ = 0;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue view_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};  // 0 pinned, 1 all apps
    m3e::SpringValue scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    m3e::SpringValue body_h_{192.0f, m3e::ii::motion::kElementMove, 0.3f};  // grid rows fit the pins

    // Keyboard selection (shown after the first arrow key): pinned index or list row.
    int selected_ = -1;

    // Popup: power menu (anchored to the power button) or an app's context menu.
    bool popup_open_ = false;
    D2D1_POINT_2F popup_anchor_{};
    bool popup_above_ = true;
    std::vector<MenuItem> popup_items_;
    std::wstring popup_app_;

    // Layout of the last frame (DIPs)
    D2D1_RECT_F panel_{};
    D2D1_RECT_F body_{};
    std::vector<Hot> hots_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
