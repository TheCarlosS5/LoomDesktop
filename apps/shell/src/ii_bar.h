#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "settings.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/appbar.h"
#include "loom/sys/audio.h"
#include "loom/sys/foreground.h"
#include "loom/sys/media.h"
#include "loom/sys/network.h"
#include "loom/sys/notifications.h"
#include "loom/sys/service_thread.h"
#include "loom/sys/system_info.h"
#include "loom/sys/tray_host.h"
#include "loom/sys/vdesk.h"
#include "tray_popup.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Click-through rounded screen corner under the bar (ii's "hug" style).
class ScreenCornerWindow final : public m3e::DCompWindow {
public:
    explicit ScreenCornerWindow(m3e::Corner corner) : corner_(corner) {}
    void SetCorner(m3e::Corner corner) {
        corner_ = corner;
        RequestFrame();
    }
    void SetColor(const m3e::ColorRgba& c);

protected:
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;

private:
    m3e::Corner corner_;
    m3e::ColorRgba color_{0, 0, 0, 1};
};

/// Background services the bar listens to. They post kWmStateDirty to the bar window.
struct Services {
    sys::ServiceThread thread;
    sys::VirtualDesktopService desktops;
    sys::MediaService media;
    sys::AudioService audio;
    sys::NetworkService network;
    sys::NotificationService notifications;
    sys::ResourceService resources;
};

/// The ii top bar, drawn by LoomDesktop's own engine and docked with the AppBar API.
class IiBar final : public m3e::DCompWindow {
public:
    IiBar(Services& services, uint32_t seed_argb);
    ~IiBar() override;

    /// Creates the bar on the primary monitor, reserves its edge and starts the services.
    bool Init();
    /// The screen edge changed (`g_flipped`, Windows Glass layout): move the bar and its corners.
    void ApplyLayout();

    [[nodiscard]] const m3e::ii::Colors& CurrentColors() const noexcept { return colors_; }
    [[nodiscard]] const sys::ActiveWindowInfo& ActiveWindow() const noexcept { return active_; }

    /// Other surfaces (dock) follow the bar's theme, full-screen state and focus.
    std::function<void(const m3e::ii::Colors&)> on_theme;
    [[nodiscard]] const sys::MediaState& Media() const { return media_; }
    std::function<void(bool hidden)> on_fullscreen;
    /// Windows only says when an app enters or leaves full screen (ABN_FULLSCREENAPP). When
    /// Loom starts (or restarts after a crash) during a game or a video, ask once.
    void CheckFullscreenNow();
    std::function<void(const sys::ActiveWindowInfo&)> on_foreground;
    /// ii: clicking the bar's left side toggles the left sidebar.
    std::function<void()> on_left_sidebar;
    /// The right side opens the right sidebar; clicking the clock, media or resources opens
    /// the centered M3E Top Hub (tab: 0 dashboard, 1 media, 2 performance).
    std::function<void()> on_right_sidebar;
    std::function<void()> on_open_settings;
    /// `loom-shell --welcome` from another process: the setup wizard.
    std::function<void()> on_open_welcome;
    std::function<void()> on_open_search;
    std::function<void()> on_open_wallpapers;
    std::function<void()> on_show_desktop;
    std::function<void(int tab)> on_top_hub;
    /// Latest audio/network/battery snapshots (the bar consumes the mailboxes / WM_POWERBROADCAST).
    std::function<void(const sys::AudioState&)> on_audio;
    std::function<void(const sys::NetworkState&)> on_network;
    std::function<void(const sys::BatteryState&)> on_battery;
    /// Each media/resources snapshot (desktop widgets).
    std::function<void(const sys::MediaState&)> on_media;
    std::function<void(const sys::ResourceState&)> on_resources;
    std::function<void(const sys::NotificationUpdate&)> on_notifications;
    std::function<void(float)> on_brightness_step;
    /// The wheel over the right side is about to change the volume (for the OSD).
    std::function<void()> on_volume_wheel;

    [[nodiscard]] bool IsDark() const noexcept { return dark_; }
    /// Flips dark/light and reports it through on_dark_changed (saved with the settings).
    void ToggleDark();
    std::function<void(bool dark)> on_dark_changed;
    /// Style, clock format, screen corners and utility buttons from Loom's settings.
    void ApplySettings(const LoomSettings& s, bool animate);
    /// Interactive bar edit mode: drag modules horizontally to reorder, right-click to hide/show.
    void SetEditMode(bool on);
    /// Loom's Start is open: reveal the top bar even over fullscreen / borderless apps.
    void SetStartOpen(bool open);
    [[nodiscard]] bool IsEditMode() const noexcept { return edit_mode_; }
    /// Fired when the user reorders/hides modules in edit mode (order csv, hidden csv).
    std::function<void(const std::string& order, const std::string& hidden)> on_bar_layout_changed;
    /// Seed color taken from the current wallpaper (shown by the settings panel).
    [[nodiscard]] uint32_t WallpaperSeed() const noexcept { return wallpaper_seed_; }
    std::function<void(uint32_t seed)> on_wallpaper_seed;
    /// Loom's notification area (ii's SysTray, left of the indicators). Null: none shown.
    void SetTrayHost(sys::TrayHost* host);
    /// The tray host reported a change: re-reads its icons.
    void OnTrayChanged();
    [[nodiscard]] const sys::AudioState& Audio() const noexcept { return audio_; }
    [[nodiscard]] const sys::NetworkState& Network() const noexcept { return network_; }
    [[nodiscard]] const sys::BatteryState& Battery() const noexcept { return battery_; }

protected:
    void OnCreated() override;
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnTimer(UINT_PTR id) override;
    void OnSystemStateDirty() override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class Target { None, LeftSide, Resources, Media, Workspaces, Clock, UtilSnip, UtilTheme, RightSide, Tray, TrayMore, EditDone, EditReset };
    enum class BarMod { Left = 0, Media = 1, Workspaces = 2, Clock = 3, Right = 4 };

    struct Layout {
        float width = 0, height = 0;
        int form = 0;  // ii's useShortenedForm: 0 full, 1 shortened, 2 hella shortened
        D2D1_RECT_F bar_frame{};
        std::array<D2D1_RECT_F, 5> mod_rects{};
        std::array<bool, 5> mod_visible{true, true, true, true, true};
        D2D1_RECT_F middle{}, left_group{}, ws_group{}, right_group{};
        D2D1_RECT_F left_button{}, active_window{};
        D2D1_RECT_F media{}, clock{}, battery{};
        std::array<D2D1_RECT_F, 2> util{};
        D2D1_RECT_F indicators{};
        D2D1_RECT_F edit_done{}, edit_reset{};
        std::vector<D2D1_RECT_F> tray;  // icons shown in the bar (the first tray_bar_)
        D2D1_RECT_F tray_more{};        // overflow button (empty: everything fits)
        float tray_dot_x = 0;           // ii's "•" separator (0: none)
        float ws_x0 = 0;
        int ws_slots = 1;
        float resources_left = 0;
    };

    void Reposition();
    void SetTheme(uint32_t seed, bool dark);
    void ParseBarLayout(const std::string& order_csv, const std::string& hidden_csv);
    [[nodiscard]] std::string SerializeBarOrder() const;
    [[nodiscard]] std::string SerializeBarHidden() const;
    [[nodiscard]] int HitModule(float x) const;
    void UpdateCornersVisibility();
    [[nodiscard]] Layout ComputeLayout(float width, float height) const;
    [[nodiscard]] Target HitTest(float x, float y, int* slot) const;
    void ArmClockTimer();
    void UpdateMediaTimer();
    void SetFullscreenHidden(bool hidden);
    void UpdateBarVisibility();

    void DrawLeftSide(m3e::Painter& p, const Layout& l);
    void DrawResourcesAndMedia(m3e::Painter& p, const Layout& l);
    void DrawWorkspaces(m3e::Painter& p, const Layout& l);
    void DrawClockGroup(m3e::Painter& p, const Layout& l);
    void DrawRightSide(m3e::Painter& p, const Layout& l);
    void DrawProgressIcon(m3e::Painter& p, float cx, float cy, float fraction, const wchar_t* icon,
                          const m3e::ColorRgba& fg, const m3e::ColorRgba& bg);
    [[nodiscard]] float IndicatorsContentWidth() const;
    void DrawTray(m3e::Painter& p, const Layout& l);
    void PublishTrayRects();
    void ToggleTrayOverflow();
    void SendTrayClick(const std::wstring& key, sys::TrayHost::Click click);
    void ShowTrayTip(int slot);
    void HideTrayTip();
    void ThemePopups();
    [[nodiscard]] std::vector<sys::TrayItem> OverflowItems() const;
    void LoadTrayPins();
    void SaveTrayPins();
    /// Splits tray_items_ into tray_bar_ / tray_over_ by the user's order, plus the drag preview.
    void ArrangeTray();
    void TrayDragStart(const std::wstring& key, bool from_overflow);
    void TrayDragMove(POINT screen);
    void TrayDragEnd(bool drop);
    void SyncOverflowDrag();

    Services& services_;
    sys::AppBar appbar_;
    sys::ForegroundWatcher foreground_;
    std::unique_ptr<ScreenCornerWindow> corner_left_;
    std::unique_ptr<ScreenCornerWindow> corner_right_;
    RECT monitor_{};
    bool hidden_for_fullscreen_ = false;
    bool fullscreen_guessed_ = false;  // hidden by CheckFullscreenNow: Windows won't say when it ends
    [[nodiscard]] bool ForegroundCoversMonitor() const;
    bool start_open_ = false;

    // Theme
    uint32_t seed_ = 0xFF6750A4;
    uint32_t wallpaper_seed_ = 0xFF6750A4;
    bool dark_ = true;
    bool use_wallpaper_ = true;
    bool christmas_ = false;  // a Santa hat on the left button
    uint32_t accent_ = 0xFF6750A4;
    m3e::SchemeVariant variant_ = m3e::SchemeVariant::TonalSpot;
    double contrast_ = 0.0;
    bool clock_24h_ = true;
    bool show_corners_ = true;
    bool show_util_ = true;
    bool macos_mode_ = false;
    std::string start_icon_ = "apps";  // the Start logo chosen for the dock (Windows Glass shows Windows')
    int bar_style_ = 0;          // 0 continuous, 1 floating, 2 split islands
    int bar_transparency_ = 0;   // 0..80 %
    int bar_center_mode_ = 0;    // 0 quick actions, 1 virtual desktops
    std::array<BarMod, 5> bar_order_{BarMod::Left, BarMod::Media, BarMod::Workspaces, BarMod::Clock, BarMod::Right};
    std::array<bool, 5> bar_hidden_{false, false, false, false, false};
    bool edit_mode_ = false;
    int edit_drag_mod_ = -1;     // BarMod being dragged
    float edit_drag_x_ = 0.0f;
    float edit_drag_start_x_ = 0.0f;
    bool edit_dragging_ = false;
    int edit_hover_mod_ = -1;
    m3e::ii::Colors colors_{}, colors_from_{}, colors_to_{};
    m3e::SpringValue theme_t_{1.0f, m3e::springs::kDefaultEffects, 0.002f};

    // Model
    sys::ActiveWindowInfo active_;
    sys::DesktopsState desktops_;
    sys::MediaState media_;
    sys::AudioState audio_;
    sys::NetworkState network_;
    sys::ResourceState resources_;
    sys::BatteryState battery_;
    std::wstring time_text_, date_text_;

    // System tray
    sys::TrayHost* tray_host_ = nullptr;
    std::vector<sys::TrayItem> tray_items_;  // as the host reports them
    std::vector<sys::TrayItem> tray_bar_;    // arranged: in the bar (the tail may spill)
    std::vector<sys::TrayItem> tray_over_;   // arranged: in the overflow popup
    std::vector<std::wstring> tray_pin_bar_, tray_pin_over_;  // saved order (TrayItem::ident)
    bool tray_pins_loaded_ = false;
    size_t tray_over_base_ = 0;  // overflow icons without the drag preview (keeps the layout still)
    struct TrayDrag {
        enum class To { None, Bar, Overflow };
        bool pending = false, active = false, from_overflow = false;
        float start_x = 0, start_y = 0;
        std::wstring key;
        To to = To::None;
        int index = 0;
        POINT pt{};
    } tray_drag_;
    TrayIconCache tray_icons_;
    bool tray_mono_ = true;
    int tray_hover_ = -1;
    std::wstring tray_last_click_;
    ULONGLONG tray_last_click_at_ = 0;
    std::unique_ptr<TrayTooltip> tray_tip_;
    std::unique_ptr<TrayOverflow> tray_overflow_;
    m3e::SpringValue tray_more_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};

    // Interaction
    Target hover_ = Target::None;
    Target pressed_ = Target::None;
    int hover_slot_ = -1;
    int pressed_slot_ = -1;
    Layout layout_{};

    // Motion
    m3e::SpringValue left_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue right_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    std::array<m3e::SpringValue, 2> util_hover_{m3e::SpringValue{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f},
                                                m3e::SpringValue{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f}};
    m3e::SpringValue media_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue clock_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue ws_lead_{0.0f, m3e::ii::motion::kElementMoveSmall, 0.001f};
    m3e::SpringValue ws_trail_{0.0f, m3e::ii::motion::kTrail, 0.001f};
    m3e::SpringValue hover_lead_{0.0f, m3e::ii::motion::kElementMoveSmall, 0.001f};
    m3e::SpringValue hover_trail_{0.0f, m3e::ii::motion::kTrail, 0.001f};
    m3e::SpringValue hover_alpha_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue swap_shown_{1.0f, m3e::ii::motion::kElementMove, 0.002f};
    m3e::SpringValue cpu_shown_{1.0f, m3e::ii::motion::kElementMove, 0.002f};
    m3e::SpringValue mute_reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue mic_reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
};

} // namespace loom::shell
