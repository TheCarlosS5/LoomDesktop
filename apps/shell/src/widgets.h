#pragma once

#include "ii_bar.h"
#include "lyrics.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/m3e/widgets/text_field.h"
#include "loom/sys/foreground.h"
#include "loom/sys/image_decode.h"
#include "loom/sys/media.h"
#include "loom/sys/system_info.h"
#include "loom/sys/wallpaper_depth.h"

#include <wrl/client.h>

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::shell {

class DesktopWidgets;

enum class WidgetType { Clock = 0, Photo = 1, Resources = 2, Music = 3, Weather = 4, Calendar = 5, Profile = 6, Timer = 7 };
constexpr int kWidgetTypes = 8;

/// Open-Meteo's forecast for one place (keyless; only the place's coordinates are sent).
struct WeatherState {
    bool ok = false;
    bool failed = false;
    double temp = 0, feels = 0, humidity = 0, wind = 0;
    int code = 0;          // WMO weather code
    bool day = true;
    double sunrise_h = 6, sunset_h = 18;  // local hours
    struct Day {
        std::wstring name;  // "lun."
        int code = 0;
        double hi = 0, lo = 0;
    };
    std::vector<Day> days;
};

struct WidgetConfig {
    WidgetType type = WidgetType::Clock;
    int x = 0, y = 0;     // top-left of the content, physical pixels on the primary monitor
    int style = 0;
    std::wstring path;    // photo file; weather: "lat;lon;Place"; timer: "work;break;auto;sync" (minutes, 0/1)
    float scale = 1.0f;   // resized in the editor (corner handle), 0.6 .. 2
};

/// One widget on the desktop: its own small window kept just above the desktop icons layer
/// (under every app), topmost only while the user arranges them.
class WidgetWindow final : public m3e::DCompWindow {
public:
    WidgetWindow(DesktopWidgets& owner, WidgetConfig config);
    static constexpr float kMargin = 22.0f;  // shadow + edit chrome around the content (DIP)

    bool Init(UINT dpi);
    void Place();
    void SetEditing(bool editing);
    void Redraw() { RequestFrame(); }
    /// Re-reads the photo (after the path changed).
    void ReloadPhoto();
    /// The wallpaper's scene or the depth settings changed: rebuild the layer drawn over the clock.
    void InvalidateDepth() {
        depth_key_ = 0;
        RequestFrame();
    }
    /// Cached outline of a clock's digits (HyperOS styles).
    struct Glyphs {
        std::wstring text;
        int font = -1;
        float em = 0.0f;
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
        D2D1_RECT_F bounds{};
    };
    /// Clock styles the scene may cover: bare digits, no card behind them.
    [[nodiscard]] bool DepthStyle() const noexcept {
        return config.type == WidgetType::Clock && (config.style <= 1 || config.style >= 10);
    }
    /// Content size in physical pixels (without the margin), for placing it.
    [[nodiscard]] SIZE ContentPixels() const;
    void UpdateTimer();
    WidgetConfig config;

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
    enum class Hot {
        None, Body, Remove, Style, Photo, Resize, Prev, Play, Next,
        TimerStart, TimerReset, TimerMinus, TimerPlus, TimerAuto, TimerSync, CalPrev, CalNext, CalToday
    };
    struct HotRect {
        D2D1_RECT_F rect;
        Hot id;
    };
    [[nodiscard]] D2D1_SIZE_F ContentSize() const;
    /// Content is drawn at `config.scale` around the content's corner; hot rects are kept in
    /// window coordinates so hit testing needs no transform.
    void AddHot(D2D1_RECT_F r, Hot id) {
        if (hot_scaled_) {
            const float s = config.scale;
            r = D2D1::RectF(kMargin + (r.left - kMargin) * s, kMargin + (r.top - kMargin) * s, kMargin + (r.right - kMargin) * s,
                            kMargin + (r.bottom - kMargin) * s);
        }
        hots_.push_back({r, id});
    }
    [[nodiscard]] Hot HitTest(float x, float y) const;

    void DrawClock(m3e::Painter& p, D2D1_RECT_F r);
    void DrawPhoto(m3e::Painter& p, D2D1_RECT_F r);
    void DrawResources(m3e::Painter& p, D2D1_RECT_F r);
    void DrawMusic(m3e::Painter& p, D2D1_RECT_F r);
    void DrawWeather(m3e::Painter& p, D2D1_RECT_F r);
    void DrawWeatherSky(m3e::Painter& p, D2D1_RECT_F r, const WeatherState& w);
    void DrawMusicRound(m3e::Painter& p, D2D1_RECT_F r, ID2D1Bitmap1* cover, const sys::ImagePixels* art);
    void DrawCalendar(m3e::Painter& p, D2D1_RECT_F r);
    void DrawProfile(m3e::Painter& p, D2D1_RECT_F r);
    void DrawTimer(m3e::Painter& p, D2D1_RECT_F r);
    // Pomodoro
    struct TimerConfig {
        int work_min = 25, break_min = 5;
        bool auto_next = false, sync_media = false;
    };
    [[nodiscard]] TimerConfig ReadTimerConfig() const;
    void WriteTimerConfig(const TimerConfig& t);
    void TimerPress(Hot id);
    void TimerFinished();
    [[nodiscard]] int TimerRemainingMs() const;
    void DrawEditChrome(m3e::Painter& p, D2D1_RECT_F r);
    /// HyperOS-style clocks: giant condensed digits from glyph outlines.
    /// `labels`: the date and weekday, drawn after the depth layer so the scene never hides them.
    void DrawBigClock(m3e::Painter& p, D2D1_RECT_F r, int style, bool labels);
    /// Depth effect: the parts of the wallpaper in front of the clock, drawn over it.
    void DrawDepthLayer(ID2D1DeviceContext5* ctx);
    Glyphs glyphs_[3];
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> depth_bitmap_;
    RECT depth_area_{};  // window pixels covered by depth_bitmap_
    uint64_t depth_key_ = 0;
    uint64_t depth_generation_ = 0;
    ID2D1Bitmap1* Bitmap(ID2D1DeviceContext5* ctx, Microsoft::WRL::ComPtr<ID2D1Bitmap1>& slot, const void* key, const void*& slot_key,
                         uint64_t& slot_gen, int w, int h, const uint8_t* pixels);

    DesktopWidgets& owner_;
    bool editing_ = false;
    m3e::SpringValue edit_reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    std::vector<HotRect> hots_;
    Hot hover_ = Hot::None;
    Hot pressed_ = Hot::None;
    bool dragging_ = false;
    bool resizing_ = false;
    bool hot_scaled_ = false;
    float resize_scale_ = 1.0f;
    int resize_width_px_ = 1;
    POINT drag_start_{};
    POINT origin_{};

    // timer (Pomodoro): runs while `timer_running_`, until `timer_end_` (GetTickCount64)
    bool timer_running_ = false;
    bool timer_work_ = true;
    int timer_left_ms_ = -1;   // paused: what was left; -1: the phase's full length
    int timer_extra_ms_ = 0;   // +1m / -1m on the current phase
    ULONGLONG timer_end_ = 0;
    int timer_rounds_ = 0;
    // calendar: months away from today's
    int cal_offset_ = 0;
    // profile: the account picture and the wallpaper banner
    std::shared_ptr<sys::Animation> avatar_, wallpaper_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> avatar_bitmap_, wallpaper_bitmap_;
    const void* avatar_key_ = nullptr;
    const void* wallpaper_key_ = nullptr;
    uint64_t avatar_generation_ = 0, wallpaper_generation_ = 0;
    std::wstring user_name_, user_login_;
    bool avatar_custom_ = false;
    std::wstring avatar_path_, wallpaper_path_;
    /// Reads the account picture and the wallpaper again when either file changed (every minute).
    void LoadProfile();

    // photo
    std::shared_ptr<sys::Animation> photo_;
    size_t photo_frame_ = 0;
    std::vector<Microsoft::WRL::ComPtr<ID2D1Bitmap1>> photo_bitmaps_;
    uint64_t photo_generation_ = 0;
    // music
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> art_bitmap_, banner_bitmap_;
    const void* art_key_ = nullptr;
    const void* banner_key_ = nullptr;
    uint64_t art_generation_ = 0, banner_generation_ = 0;
    std::vector<uint8_t> banner_pixels_;  // the cover shrunk to a few pixels: drawn large, it is a soft blur
};

/// The desktop widgets: clock (several styles), photo, CPU/RAM, music (cover, blurred-cover
/// banner, lyrics). Arranged in the editor ("Personalizar Loom" in the desktop's right-click
/// menu, or Loom's settings); saved to widgets.json.
class DesktopWidgets {
public:
    explicit DesktopWidgets(Services& services);
    ~DesktopWidgets();

    bool Init(const m3e::ii::Colors& colors, bool dark);
    void SetColors(const m3e::ii::Colors& colors, bool dark);
    void SetMedia(const sys::MediaState& media);
    void SetResources(const sys::ResourceState& resources);
    void SetLyricsEnabled(bool enabled);
    void SetChristmas(bool on);
    [[nodiscard]] bool Christmas() const { return christmas_; }
    void SetMacOsMode(bool on) {
        if (macos_mode_ == on) return;
        macos_mode_ = on;
        RedrawAll();
    }
    [[nodiscard]] bool MacOs() const { return macos_mode_; }
    void SetClock24h(bool on) {
        clock_24h_ = on;
        RedrawAll();
    }
    void SetWidgetShadow(int level);
    [[nodiscard]] int WidgetShadow() const noexcept { return widget_shadow_; }
    void SetWidgetGrid(bool on);
    /// HyperOS clocks: colors (0 two tones, 1 white, 2 accent) and digits (0 condensed, 1 light, 2 round).
    void SetClockLook(int tone, int font);
    [[nodiscard]] int ClockTone() const noexcept { return clock_tone_; }
    [[nodiscard]] int ClockFont() const noexcept { return clock_font_; }
    [[nodiscard]] bool WidgetGrid() const noexcept { return widget_grid_; }
    /// Fired when the user toggles the grid or shadow right inside the Widget Editor toolbar.
    std::function<void(int shadow, bool grid)> on_prefs_changed;
    void RedrawAll();
    [[nodiscard]] bool Clock24h() const { return clock_24h_; }
    void OnForeground(const sys::ActiveWindowInfo& info);
    void OpenEditor();
    void CloseEditor();
    [[nodiscard]] bool Editing() const noexcept { return editing_; }

    /// The editor window's title: a second `loom-shell --customize` finds it by this.
    static constexpr const wchar_t* kEditorTitle = L"LoomDesktop Widget Editor";
    /// "Personalizar Loom" in the desktop's right-click menu (removed again on exit).
    static void RegisterDesktopMenu();
    static void UnregisterDesktopMenu();

    // for the widget windows
    void Add(WidgetType type, std::wstring path = {});
    void Remove(WidgetWindow* widget);
    void Save() const;
    /// widgets.json as Save() writes it (profiles export this).
    [[nodiscard]] std::string FileText() const;
    /// Every widget replaced by the ones in `widgets_json` (widgets.json format), e.g. a profile's.
    void ReplaceAll(const std::string& widgets_json);
    void PinToDesktop(HWND hwnd) const;
    /// Re-pins every widget immediately above Progman/WorkerW (plus a short follow-up) so
    /// Show Desktop (Win+D / ToggleDesktop) can never bury widgets behind the wallpaper.
    void EnsureAboveDesktop();
    void ReassertDesktopZOrder() const;
    [[nodiscard]] bool IsOwnWidget(HWND hwnd) const;
    bool PickPhoto(HWND owner, std::wstring& path);
    [[nodiscard]] const m3e::ii::Colors& Colors() const { return colors_; }
    [[nodiscard]] bool Dark() const { return dark_; }
    [[nodiscard]] const sys::MediaState& Media() const { return media_; }
    [[nodiscard]] const sys::ResourceState& Resources() const { return resources_; }
    [[nodiscard]] const Lyrics* CurrentLyrics() const { return lyrics_.get(); }
    [[nodiscard]] bool LyricsEnabled() const { return lyrics_enabled_; }
    [[nodiscard]] const WeatherState* Weather(const std::wstring& place) const;
    /// Looks a city up (Open-Meteo geocoding) and adds a weather widget for it.
    void AddWeatherFor(const std::wstring& city, std::function<void(const std::wstring& error)> done);
    void RefreshWeather();
    Services& services() { return services_; }

    // Depth effect (HyperOS): the clock sits in the wallpaper's scene, behind what is near.
    void SetDepth(bool on, int cover_percent);
    [[nodiscard]] bool DepthOn() const noexcept { return depth_on_; }
    /// Parallax (HyperOS 3D wallpapers): depth clocks drift a few DIP against the pointer while the
    /// desktop is in front; the scene in front of them stays still.
    void SetParallax(bool on);
    [[nodiscard]] D2D1_POINT_2F ParallaxOffset() const noexcept { return parallax_; }
    [[nodiscard]] float DepthCover() const noexcept { return depth_cover_ / 100.0f; }
    [[nodiscard]] std::shared_ptr<const sys::depth::Scene> DepthScene() const { return depth_scene_; }
    /// Rebuilds the scene in the background if the wallpaper (or `force`) changed.
    void RefreshDepth(bool force);
    /// Downloads the depth model (~27 MB, once) and rebuilds the scene with it.
    void DownloadDepthModel();
    /// Moves a clock (`only`, or the biggest that the scene can cover) to the sky of the wallpaper,
    /// partly behind the scene. False if it does not fit anywhere.
    bool PlaceClocksInSky(WidgetWindow* only = nullptr);
    /// Adds a giant HyperOS clock and places it in the sky as soon as the scene is ready.
    void AddDepthClock();
    /// A HyperOS clock (styles 10-12) is already on the desktop.
    [[nodiscard]] bool HasBigClock() const;
    /// One line for the settings window: what the depth effect is doing.
    [[nodiscard]] std::wstring DepthStatus() const;
    std::function<void()> on_depth_status;

private:
    friend class WidgetEditor;
    void Load();
    void RequestLyrics();

    Services& services_;
    m3e::ii::Colors colors_{};
    bool dark_ = true;
    sys::MediaState media_{};
    sys::ResourceState resources_{};
    LyricsService lyrics_service_;
    std::shared_ptr<const Lyrics> lyrics_;
    std::wstring lyrics_song_;
    bool lyrics_enabled_ = false;
    bool christmas_ = false;
    bool macos_mode_ = false;
    bool clock_24h_ = true;
    int widget_shadow_ = 2;
    bool widget_grid_ = true;
    std::map<std::wstring, WeatherState> weather_;
    std::vector<std::shared_ptr<sys::HttpCall>> weather_calls_;
    bool editing_ = false;
    UINT dpi_ = 96;
    std::vector<std::unique_ptr<WidgetWindow>> widgets_;
    std::vector<std::unique_ptr<WidgetWindow>> graveyard_;  // removed from inside their own handlers
    std::unique_ptr<class WidgetGridOverlay> grid_;
    std::unique_ptr<class WidgetEditor> editor_;
    HWINEVENTHOOK reorder_hook_ = nullptr;

    // depth effect
    [[nodiscard]] bool HasClock() const;
    void EnsureDepthSink();
    static LRESULT CALLBACK DepthSinkProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    bool depth_on_ = false;
    int clock_tone_ = 0, clock_font_ = 0;
    bool parallax_on_ = false;
    bool parallax_fast_ = false;      // the 33 ms timer runs (the pointer is moving)
    D2D1_POINT_2F parallax_{};
    POINT parallax_cursor_{INT_MIN, INT_MIN};
    void TickParallax();
    void ParallaxTimer(bool fast);
    std::optional<std::string> replacement_;  // ReplaceAll(): widgets.json to load once the work area settles
    void LoadReplacement();
    int depth_cover_ = 30;
    std::shared_ptr<const sys::depth::Scene> depth_scene_;
    std::shared_ptr<const sys::depth::Scene> depth_result_;  // handed over by the worker
    std::mutex depth_mu_;
    std::thread depth_thread_, model_thread_;
    std::atomic<bool> depth_cancel_{false};
    bool depth_building_ = false, depth_again_ = false, model_downloading_ = false;
    WidgetWindow* place_pending_ = nullptr;
    uint64_t depth_stamp_ = 0;
    uint64_t model_done_ = 0;
    std::wstring depth_error_;
    HWND depth_sink_ = nullptr;
};

/// Click-through translucent alignment grid displayed across the desktop while editing widgets.
class WidgetGridOverlay final : public m3e::DCompWindow {
public:
    explicit WidgetGridOverlay(DesktopWidgets& owner) : owner_(owner) {}
    bool Init(UINT dpi);
    void ShowGrid();
    void HideGrid();

protected:
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;

private:
    DesktopWidgets& owner_;
};

/// The widget picker: a card at the bottom of the screen with "add" buttons and Done.
class WidgetEditor final : public m3e::DCompWindow {
public:
    explicit WidgetEditor(DesktopWidgets& owner) : owner_(owner) {}
    bool Init(UINT dpi);
    void Open();
    void Close();
    [[nodiscard]] bool IsOpen() const { return open_; }
    /// The weather tile asks for a city first.
    void AskCity();

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    void OnChar(wchar_t ch) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    void SubmitCity();
    DesktopWidgets& owner_;
    bool city_mode_ = false;
    bool city_busy_ = false;
    std::wstring city_error_;
    m3e::TextField city_;
    bool open_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMove, 0.002f};
    std::vector<std::pair<D2D1_RECT_F, int>> hots_;  // -1 Done, -3 search, -4 cancel, 0.. add type
    int hover_ = -2;
};

} // namespace loom::shell
