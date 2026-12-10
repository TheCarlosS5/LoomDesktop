#pragma once

#include "ii_bar.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/m3e/widgets/text_field.h"
#include "loom/sys/audio.h"
#include "loom/sys/bluetooth.h"
#include "loom/sys/brightness.h"
#include "loom/sys/image_decode.h"
#include "loom/sys/network.h"
#include "loom/sys/notifications.h"
#include "loom/sys/radios.h"
#include "loom/sys/wifi.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace loom::shell {

/// ii's right sidebar: system buttons (+ power actions), compact sliders (brightness, volume
/// with the per-app mixer folded under it, Pixel style; mic), quick tiles the user arranges
/// with the pencil (Android's edit mode), a notifications group and a bottom group (calendar,
/// to-do). Wi-Fi and Bluetooth tiles open their own lists in place (right click or chevron). Heights are measured, never assumed: when the screen is short the
/// bottom group shrinks, then folds into one row, then the whole column scrolls, so
/// sections never overlap.
class SidebarRight final : public m3e::DCompWindow {
public:
    /// sticker.gif was replaced (Loom settings' gallery).
    void ReloadSticker() { LoadSticker(); }
    SidebarRight(Services& services, IiBar& bar);
    ~SidebarRight() override;

    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    /// Opens on the to-do list, expanded even on a short screen (launcher's "/todo").
    void OpenTodo();
    void Dismiss();
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; if (IsVisible()) RequestFrame(); }
    /// Panel width in % of ii's 460 DIP (Loom settings).
    void SetWidthPercent(int percent);
    /// Reposition if open when the pinned dock's reserved band or width changes.
    void OnDockLayoutChanged();
    void SetAudio(const sys::AudioState& audio);
    void SetNetwork(const sys::NetworkState& network);
    void SetNotifications(const std::vector<sys::NotificationItem>& history);
    /// ii: scrolling over the bar's left side changes brightness.
    void StepBrightness(float delta) { brightness_.Step(delta); }
    /// Brightness for the edge sliders (one BrightnessService for the whole shell).
    [[nodiscard]] bool BrightnessAvailable() const { return bright_.available; }
    [[nodiscard]] float BrightnessValue() const { return bright_.value; }
    void SetBrightness(float value) {
        brightness_.Set(value);
        bright_.value = value;
    }
    void RefreshBrightness() { brightness_.Refresh(); }
    /// The gear button (ii opens its own settings app): Loom's settings panel.
    std::function<void()> on_loom_settings;
    /// The "Color picker" tile.
    std::function<void()> on_color_picker;
    /// Each brightness reading (for the OSD).
    std::function<void(float)> on_brightness;
    /// Wi-Fi / Bluetooth radio state changes (for the OSD).
    std::function<void(const sys::RadioState&)> on_radio;
    /// Game mode quick tile toggled.
    void SetGameMode(bool on) { game_mode_ = on; if (IsVisible()) RequestFrame(); }
    std::function<void(bool)> on_game_mode;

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
    void OnTimer(UINT_PTR id) override;
    void OnSystemStateDirty() override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId {
        None, Settings, Lock, Power, PowerAction, Slider, Tile, CenterTab, MixerMute, MixerSlider,
        BottomTab, Collapse, CalPrev, CalNext, CalToday, TodoCheck, TodoDelete, TodoAdd, TodoField, Column,
        Edit, TileMore, TileRemove, TileAdd, MixerExpand,
        StickerPick, StickerClear, NotifClear, NotifCard, NotifDismiss, SlidersToggle, TilePage,
        DetailBack, DetailSwitch, DetailRescan, DetailRow, DetailAction, DetailAction2, DetailFooter, PwField, PwConnect,
    };
    enum class Detail { None, Wifi, Bluetooth };
    struct QsTile {
        std::string id;
        bool wide = false;
    };
    struct TileView {
        const wchar_t* icon = L"";
        std::wstring title;
        std::wstring status;
        bool on = false;
        bool enabled = true;
        bool detail = false;  // has a list (chevron on the wide tile, right click)
    };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int a = 0;
    };
    struct Todo {
        std::wstring text;
        bool done = false;
    };
    enum class SliderKind { Brightness = 0, Volume = 1, Mic = 2 };
    static constexpr UINT_PTR kShotTimer = 3;  // the snip starts after the panel slid away
    static constexpr UINT_PTR kPickTimer = 5;  // likewise the color picker
    static constexpr UINT_PTR kClipTimer = 6;  // and Windows' clipboard history (Win+V)
    static constexpr UINT_PTR kStickerTimer = 4;

    void Reposition();
    float width_ = 460.0f;
    ID2D1Bitmap1* MixerIcon(ID2D1DeviceContext5* ctx, const sys::MixerApp& app);
    void LoadTodos();
    void SaveTodos() const;
    void AddTodo();
    void ApplySlider(int kind, float value);
    void ApplyMixerSlider(int index, float value);
    float SliderValueAt(const D2D1_RECT_F& track, float x) const;
    void RunPowerAction(int index);
    const Hot* HitTest(float x, float y) const;
    [[nodiscard]] bool IsHover(HotId id, int a = 0) const { return hover_.id == id && hover_.a == a; }
    void PushHotClip(D2D1_RECT_F r);
    void PopHotClip();
    void AddHot(D2D1_RECT_F r, HotId id, int a = 0);

    // drawing (each returns nothing; the layout pass decided their rects)
    void DrawSystemRow(m3e::Painter& p, D2D1_RECT_F r);
    void DrawPowerRow(m3e::Painter& p, D2D1_RECT_F r);
    void DrawSliders(m3e::Painter& p, D2D1_RECT_F r);
    void DrawSlider(m3e::Painter& p, D2D1_RECT_F track, float value, const wchar_t* icon, HotId id, int index);
    void DrawToggles(m3e::Painter& p, D2D1_RECT_F r);
    void DrawCenter(m3e::Painter& p, D2D1_RECT_F r);
    void DrawBottom(m3e::Painter& p, D2D1_RECT_F r, bool collapsed);
    void DrawCalendar(m3e::Painter& p, D2D1_RECT_F r);
    void DrawTodo(m3e::Painter& p, D2D1_RECT_F r);
    [[nodiscard]] float SlidersHeight() const;
    [[nodiscard]] int SliderRows() const;
    // notifications (Pixel: swipe a card sideways to dismiss it)
    void DismissNotification(int64_t id, float direction);
    void LoadHiddenNotifications();
    void SaveHiddenNotifications() const;
    void SetTilePage(int page);
    [[nodiscard]] float MixerHeight() const;

    // quick tiles (sidebar_right_quick.cpp)
    void LoadTiles();
    void SaveTiles() const;
    [[nodiscard]] TileView ViewOf(const std::string& id) const;
    /// Flow layout, 4 units a row (wide tiles take 2). Returns one rect per tile.
    std::vector<D2D1_RECT_F> LayoutTiles(const std::vector<QsTile>& tiles, float left, float top, float width, float* height) const;
    [[nodiscard]] std::vector<std::string> SpareTiles() const;
    [[nodiscard]] float TogglesHeight(float width) const;
    void ActivateTile(const std::string& id, bool right_click);
    void SetEditMode(bool on);
    void TileDragMove(float x, float y);
    void OpenDetail(Detail detail);
    void CloseDetail();
    void ClickDetail(HotId id, int a, bool right_click);
    void DrawDetail(m3e::Painter& p, D2D1_RECT_F r);
    void DrawWifiList(m3e::Painter& p, D2D1_RECT_F body, float& y);
    void DrawBluetoothList(m3e::Painter& p, D2D1_RECT_F body, float& y);
    void DrawSwitch(m3e::Painter& p, D2D1_RECT_F r, bool on, bool hover);
    void DrawTile(m3e::Painter& p, D2D1_RECT_F tr, const QsTile& tile, int index, bool editing);
    void ToggleNightLight();
    void RestoreNightLight();
    // the panel's sticker: an animated GIF the user picks (sticker.gif in Loom's data folder)
    void LoadSticker();
    void PickSticker();
    void StartSticker();
    void DrawSticker(m3e::Painter& p, D2D1_RECT_F box);

    Services& services_;
    IiBar& bar_;
    sys::BrightnessService brightness_;
    sys::RadioService radios_;
    sys::WifiService wifi_;
    sys::BluetoothService bluetooth_;
    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;

    sys::AudioState audio_{};
    sys::NetworkState network_{};
    sys::BrightnessState bright_{};
    sys::RadioState radio_{};
    sys::MixerState mixer_{};
    sys::WifiListState wifi_list_{};
    sys::BluetoothListState bt_list_{};
    struct MixerBitmap {
        std::shared_ptr<const sys::IconPixels> source;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
    };
    std::map<std::wstring, MixerBitmap> mixer_bitmaps_;
    bool keep_awake_ = false;
    bool game_mode_ = false;
    bool night_light_ = false;
    bool has_orig_gamma_ = false;
    WORD orig_gamma_[3][256]{};

    bool open_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMove, 0.002f};
    m3e::SpringValue power_open_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue column_scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    m3e::SpringValue list_scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    m3e::SpringValue todo_scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    float todo_overflow_ = 0.0f;
    D2D1_RECT_F todo_rect_{};
    float column_overflow_ = 0.0f;
    float list_overflow_ = 0.0f;
    D2D1_RECT_F list_rect_{};
    D2D1_RECT_F panel_inner_{};  // hits outside it (scrolled-away rows) are ignored

    bool mixer_open_ = false;  // the per-app mixer unfolded under the volume slider
    m3e::SpringValue mixer_reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};

    std::vector<QsTile> tiles_;
    bool edit_mode_ = false;
    int tile_drag_ = -1;          // tile pressed in edit mode
    bool tile_dragging_ = false;
    D2D1_POINT_2F tile_press_{}, tile_pointer_{}, tile_grab_{};
    std::vector<D2D1_RECT_F> tile_rects_;  // last layout, for drag targets
    // Android QS pages: two rows of tiles a page, swiped sideways (edit mode shows them all).
    int tile_page_ = 0;
    int tile_pages_ = 1;
    m3e::SpringValue tile_page_pos_{0.0f, m3e::springs::kDefaultSpatial, 0.001f};
    D2D1_RECT_F tiles_view_{};
    bool tile_swipe_armed_ = false;
    bool tile_swiping_ = false;
    float tile_swipe_x0_ = 0.0f;
    // The three sliders fold into one (the "hamburger" button), Pixel style.
    bool sliders_collapsed_ = false;
    m3e::SpringValue sliders_reveal_{1.0f, m3e::ii::motion::kElementMoveFast, 0.002f};

    Detail detail_ = Detail::None;
    m3e::SpringValue detail_scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    float detail_overflow_ = 0.0f;
    D2D1_RECT_F detail_body_{};
    std::wstring wifi_open_row_;  // SSID whose row shows its actions / password field
    m3e::TextField pw_field_;
    D2D1_RECT_F pw_rect_{};
    bool pw_focused_ = false;
    std::shared_ptr<sys::Animation> sticker_;
    std::vector<Microsoft::WRL::ComPtr<ID2D1Bitmap1>> sticker_bitmaps_;
    uint64_t sticker_generation_ = 0;
    size_t sticker_frame_ = 0;
    bool picking_ = false;        // a file dialog is up: losing focus to it doesn't close the panel
    std::wstring bt_busy_;        // device being (dis)connected, and since when
    ULONGLONG bt_busy_at_ = 0;
    int bottom_tab_ = 0;   // 0 calendar, 1 to-do
    bool user_collapsed_ = false;
    bool force_expand_ = false;   // expanded by hand on a short screen: the column scrolls
    bool shown_collapsed_ = false;
    int month_offset_ = 0;

    // Slider drag state (local value shown while dragging, services catch up).
    int drag_kind_ = -1;          // SliderKind or 100 + mixer index
    float drag_value_ = 0.0f;
    D2D1_RECT_F drag_track_{};

    std::vector<Todo> todos_;
    std::vector<sys::NotificationItem> notifications_;
    int64_t cleared_notif_id_ = 0;
    std::set<int64_t> hidden_notifs_;  // dismissed one by one (Windows keeps them; Loom hides them)
    struct NotifAnim {
        m3e::SpringValue dx{0.0f, m3e::SpringSpec{520.0f, 0.82f}, 0.3f};
        m3e::SpringValue height{1.0f, m3e::SpringSpec{420.0f, 0.95f}, 0.002f};
        bool leaving = false;
    };
    std::map<int64_t, NotifAnim> notif_anim_;
    int64_t notif_drag_id_ = 0;
    bool notif_dragging_ = false;
    float notif_drag_x0_ = 0.0f;
    float notif_card_w_ = 300.0f;
    m3e::SpringValue notif_scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    float notif_overflow_ = 0.0f;
    D2D1_RECT_F notif_list_{};
    m3e::TextField todo_field_;
    D2D1_RECT_F todo_field_rect_{};
    bool todo_focused_ = false;

    std::vector<Hot> hots_;
    std::vector<D2D1_RECT_F> hot_clips_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
