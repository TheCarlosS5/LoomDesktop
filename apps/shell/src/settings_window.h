#pragma once

#include "hotkeys.h"
#include "ii_bar.h"
#include "settings.h"
#include "update_manager.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include "loom/sys/image_decode.h"

#include <wrl/client.h>

#include <functional>
#include <memory>
#include <set>
#include <map>
#include <string>
#include <vector>

namespace loom::shell {

/// Loom's own settings (personalization only; Windows' settings stay in Windows), laid out
/// like ii's settings app: a navigation rail and pages of sections with switches,
/// segmented choices and color swatches. Every change applies live and is saved.
/// Controls flow and wrap to the available width, and the page scrolls, so nothing overlaps.
class SettingsWindow final : public m3e::DCompWindow {
public:
    explicit SettingsWindow(IiBar& bar);

    bool Init(const m3e::ii::Colors& colors, const LoomSettings& settings);
    void Open();
    void Close();
    void Toggle();
    void SetColors(const m3e::ii::Colors& colors);
    /// Changes made elsewhere (bar's dark toggle, dock pin) so the panel shows them.
    void Sync(const LoomSettings& settings);
    void SetWallpaperSeed(uint32_t seed);
    /// The updater whose state the "Updates" page shows and drives.
    void SetUpdater(UpdateManager* updater);
    /// The updater's state changed: redraw if the page is on screen.
    void OnUpdateChanged();
    /// Opens the settings on the "Updates" page.
    void OpenUpdates();

    std::function<void(const LoomSettings&)> on_change;
    /// Whether a shortcut (HotkeyId) is owned by another app or by Windows.
    std::function<bool(int)> shortcut_taken;
    /// sticker.gif changed (the right sidebar reloads it).
    std::function<void()> on_sticker_changed;
    /// "Customize widgets": opens the desktop widgets editor.
    std::function<void()> on_open_widgets;
    /// "Open wallpaper carousel": opens the wallpaper carousel overlay.
    std::function<void()> on_open_wallpapers;
    /// "Edit top bar": closes settings and activates interactive top bar edit mode.
    std::function<void()> on_edit_bar;
    /// "Test notification": triggers a live Pixel-style preview toast.
    std::function<void()> on_test_notification;
    /// Loom's size changed: restart the shell so every window takes the new scale.
    std::function<void()> on_restart;
    /// Depth clock (HyperOS): one line of status, and its actions.
    std::function<std::wstring()> depth_status;
    std::function<bool()> depth_model_ready;
    std::function<void()> on_depth_download;
    std::function<void()> on_depth_place;
    std::function<void()> on_depth_add_clock;
    /// "Open the welcome wizard" (Style page).
    std::function<void()> on_open_welcome;
    /// Profiles (Style page): save the whole look to a .loomprofile file, or load one.
    std::function<void()> on_export_profile;
    std::function<void()> on_import_profile;
    /// The depth status changed (analysis done, download progress): redraw if on screen.
    void OnDepthChanged() {
        if (IsVisible()) RequestFrame();
    }

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId { None, Close, Page, Switch, Choice, Swatch, Link, StartIcon, Sticker, FontTile };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int a = 0;  // page / control key
        int b = 0;  // option index
    };
    struct Option {
        const wchar_t* icon;
        std::wstring label;
    };

    void Change(const std::function<void(LoomSettings&)>& edit);
    void SetPage(int page);
    const Hot* HitTest(float x, float y) const;
    [[nodiscard]] bool IsHover(HotId id, int a = 0, int b = 0) const {
        return hover_.id == id && hover_.a == a && hover_.b == b;
    }

    // Page builders: draw at y (content coordinates) and return the new y.
    float Section(m3e::Painter& p, float y, const wchar_t* icon, const std::wstring& title);
    float SwitchRow(m3e::Painter& p, float y, int key, const std::wstring& label, const std::wstring& sub, bool on,
                    bool enabled = true);
    float Choices(m3e::Painter& p, float y, int key, const std::vector<Option>& options, int selected);
    float Swatches(m3e::Painter& p, float y);
    float FontTiles(m3e::Painter& p, float y);
    float StartIconTiles(m3e::Painter& p, float y);
    float Links(m3e::Painter& p, float y, const std::vector<Option>& links, int key_base);
    float Paragraph(m3e::Painter& p, float y, const std::wstring& text, const m3e::ColorRgba& color, float size);
    float Preview(m3e::Painter& p, float y);
    float ShortcutRow(m3e::Painter& p, float y, const std::wstring& keys, const std::wstring& action, bool taken);

    void DrawStyle(m3e::Painter& p, float& y);
    void DrawBar(m3e::Painter& p, float& y);
    void DrawDock(m3e::Painter& p, float& y);
    void DrawSystem(m3e::Painter& p, float& y);
    void DrawExtras(m3e::Painter& p, float& y);
    void ChooseSticker(int index);
    void ChooseTone(int index);
    void DrawAbout(m3e::Painter& p, float& y);
    void DrawUpdates(m3e::Painter& p, float& y);
    void RunUpdateAction(int action);
    void RunLink(int key);

    IiBar& bar_;
    UpdateManager* updater_ = nullptr;
    std::vector<int> update_actions_;  // Links index -> action on the Updates page
    LoomSettings settings_;
    m3e::ii::Colors colors_{};
    uint32_t wallpaper_seed_ = 0xFF6750A4;

    bool open_ = false;
    int page_ = 0;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue rail_y_{0.0f, m3e::ii::motion::kElementMoveFast, 0.1f};
    m3e::SpringValue scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    std::map<int, m3e::SpringValue> switch_anim_;  // 0 off .. 1 on, per switch key

    // Layout of the last frame (DIPs)
    D2D1_RECT_F panel_{};
    D2D1_RECT_F header_{};
    D2D1_RECT_F page_rect_{};
    D2D1_RECT_F body_{};  // page content column (x range, clipped y range)
    float content_h_ = 0.0f;

    std::vector<Hot> hots_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
