#pragma once

#include "ii_bar.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/m3e/widgets/text_field.h"
#include "loom/sys/audio.h"
#include "loom/sys/brightness.h"
#include "loom/sys/network.h"
#include "loom/sys/radios.h"

#include <map>
#include <string>
#include <vector>

namespace loom::shell {

/// ii's right sidebar: system buttons (+ power actions), quick sliders (brightness, volume,
/// mic), quick toggles, a center group (volume mixer, notifications) and a bottom group
/// (calendar, to-do). Heights are measured, never assumed: when the screen is short the
/// bottom group shrinks, then folds into one row, then the whole column scrolls, so
/// sections never overlap.
class SidebarRight final : public m3e::DCompWindow {
public:
    SidebarRight(Services& services, IiBar& bar);
    ~SidebarRight() override;

    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    /// Opens on the to-do list, expanded even on a short screen (launcher's "/todo").
    void OpenTodo();
    void Dismiss();
    void SetColors(const m3e::ii::Colors& colors);
    void SetAudio(const sys::AudioState& audio);
    void SetNetwork(const sys::NetworkState& network);
    /// ii: scrolling over the bar's left side changes brightness.
    void StepBrightness(float delta) { brightness_.Step(delta); }
    /// The gear button (ii opens its own settings app): Loom's settings panel.
    std::function<void()> on_loom_settings;
    /// Each brightness reading (for the OSD).
    std::function<void(float)> on_brightness;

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

    void Reposition();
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
    void AddHot(D2D1_RECT_F r, HotId id, int a = 0) { hots_.push_back({r, id, a}); }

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

    Services& services_;
    IiBar& bar_;
    sys::BrightnessService brightness_;
    sys::RadioService radios_;
    m3e::ii::Colors colors_{};

    sys::AudioState audio_{};
    sys::NetworkState network_{};
    sys::BrightnessState bright_{};
    sys::RadioState radio_{};
    sys::MixerState mixer_{};
    struct MixerBitmap {
        std::shared_ptr<const sys::IconPixels> source;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
    };
    std::map<std::wstring, MixerBitmap> mixer_bitmaps_;
    bool keep_awake_ = false;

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

    int center_tab_ = 0;   // 0 mixer, 1 notifications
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
    m3e::TextField todo_field_;
    D2D1_RECT_F todo_field_rect_{};
    bool todo_focused_ = false;

    std::vector<Hot> hots_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
