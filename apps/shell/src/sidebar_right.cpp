#include "sidebar_right.h"
#include "shell_layout.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/power.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;
using loom::core::Json;
using loom::core::JsonQuote;

namespace {

// ii: SidebarRightContent.qml, QuickSliders.qml, AndroidQuickPanel.qml, BottomWidgetGroup.qml
constexpr float kGaps = 5.0f;
constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kPanelRadius = iis::rounding::kScreen - kGaps + 1.0f;
constexpr float kPad = 10.0f;
constexpr float kSpacing = 10.0f;
constexpr float kSystemRowH = 40.0f;
constexpr float kPowerRowH = 52.0f;
constexpr float kSliderRowH = 36.0f;   // compact: ii's 44 took too much room
constexpr float kSliderPadV = 5.0f;
constexpr float kTileH = 56.0f;
constexpr float kTileGap = 6.0f;
constexpr float kBottomMax = 350.0f;
constexpr float kBottomMin = 240.0f;
constexpr float kBottomCollapsedH = 50.0f;
constexpr float kCenterMin = 170.0f;
constexpr float kCenterFloor = 110.0f;
constexpr float kMixerRowH = 44.0f;
constexpr float kMixerEmptyH = 34.0f;
constexpr float kDetailMin = 300.0f;
constexpr float kTodoRowH = 40.0f;
constexpr UINT_PTR kMixerTimer = 1;
constexpr UINT_PTR kDetailTimer = 2;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }
ColorRgba Over(const ColorRgba& c, float amount) { return c.WithAlpha(c.a * std::clamp(amount, 0.0f, 1.0f)); }

std::wstring Uptime(bool compact = false) {
    const ULONGLONG minutes = GetTickCount64() / 60000ULL;
    const ULONGLONG days = minutes / 1440, hours = (minutes / 60) % 24, mins = minutes % 60;
    std::wstring out = compact ? L"" : T(L"Up ", L"Encendido ");
    if (days) out += std::to_wstring(days) + (Spanish() ? L"d " : L"d ");
    if (days || hours) out += std::to_wstring(hours) + (compact ? L"h " : (Spanish() ? L" h " : L"h "));
    out += std::to_wstring(mins) + (compact ? L"m" : (Spanish() ? L" min" : L"m"));
    return out;
}

std::wstring FormatDate(const SYSTEMTIME& st, const wchar_t* format) {
    wchar_t buf[96]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, format, buf, 96, nullptr);
    return buf;
}

int DaysInMonth(int year, int month) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) return 29;
    return days[month - 1];
}

/// 0 = Monday ... 6 = Sunday.
int WeekdayMondayFirst(int year, int month, int day) {
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) year -= 1;
    const int sunday_first = (year + year / 4 - year / 100 + year / 400 + t[month - 1] + day) % 7;
    return (sunday_first + 6) % 7;
}

} // namespace

// ======================================================================================

SidebarRight::SidebarRight(Services& services, IiBar& bar) : services_(services), bar_(bar) {}

SidebarRight::~SidebarRight() {
    RestoreNightLight();
    brightness_.Stop();
    if (keep_awake_) SetThreadExecutionState(ES_CONTINUOUS);
}

bool SidebarRight::Init(const iis::Colors& colors) {
    colors_ = colors;
    audio_ = bar_.Audio();
    network_ = bar_.Network();
    todo_field_.SetFont(Font(iis::font_size::kSmall));
    pw_field_.SetFont(Font(iis::font_size::kSmall));
    pw_field_.SetMasked(true);
    LoadTodos();
    LoadTiles();
    LoadHiddenNotifications();
    LoadSticker();

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    WindowOptions opts;
    opts.no_activate = false;  // the to-do field takes text
    if (!Create(L"LoomDesktop Right Sidebar", 0, 0, 1, 1, dpi, opts)) return false;
    brightness_.Start(Hwnd());
    radios_.Start(services_.thread, Hwnd());
    wifi_.Start(services_.thread, Hwnd());
    bluetooth_.Start(services_.thread, Hwnd());
    return true;
}

void SidebarRight::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void SidebarRight::SetAudio(const sys::AudioState& audio) {
    audio_ = audio;
    if (IsVisible()) RequestFrame();
}

void SidebarRight::SetNetwork(const sys::NetworkState& network) {
    network_ = network;
    if (IsVisible()) RequestFrame();
}

void SidebarRight::Reposition() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const int w = static_cast<int>(std::ceil((width_ + kElev) * DpiScale()));
    // Down to the screen's bottom beside a pinned dock, when the dock is not under the panel.
    // Only the card counts (its shadow may run under the dock's).
    const int card = static_cast<int>(std::ceil(width_ * DpiScale()));
    const RECT area = SidePanelArea(mi.rcWork.right - card, mi.rcWork.right);
    SetBounds(area.right - w, area.top, w, area.bottom - area.top);
}

void SidebarRight::SetWidthPercent(int percent) {
    width_ = 460.0f * static_cast<float>(std::clamp(percent, 70, 150)) / 100.0f;
    if (open_) {
        Reposition();
        RequestFrame();
    }
}

void SidebarRight::OnDockLayoutChanged() {
    if (!open_) return;
    Reposition();
    RequestFrame();
}

void SidebarRight::Toggle() {
    open_ ? Dismiss() : Open();
}

void SidebarRight::Open() {
    if (open_) return;
    open_ = true;
    Reposition();
    reveal_.SetTarget(1.0f);
    brightness_.Refresh();
    bluetooth_.Watch(true);  // the tile names the connected device
    StartSticker();
    if (mixer_open_) {
        services_.audio.RefreshMixer(Hwnd());
        SetTimer(Hwnd(), kMixerTimer, 2000, nullptr);  // apps start/stop playing: only while unfolded
    }
    ShowActivated();
    RequestFrame();
}

void SidebarRight::OpenTodo() {
    bottom_tab_ = 1;
    user_collapsed_ = false;
    force_expand_ = true;
    todo_focused_ = true;
    Open();
    column_scroll_.SetTarget(1e6f);
    RequestFrame();
}

void SidebarRight::Dismiss() {
    if (!open_) return;
    open_ = false;
    todo_focused_ = false;
    pw_focused_ = false;
    drag_kind_ = -1;
    tile_drag_ = -1;
    tile_dragging_ = false;
    if (edit_mode_) SetEditMode(false);
    CloseDetail();
    power_open_.SetTarget(0.0f);
    KillTimer(Hwnd(), kMixerTimer);
    KillTimer(Hwnd(), kStickerTimer);
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

ID2D1Bitmap1* SidebarRight::MixerIcon(ID2D1DeviceContext5* ctx, const sys::MixerApp& app) {
    if (!app.icon || app.icon->width <= 0) return nullptr;
    MixerBitmap& slot = mixer_bitmaps_[app.exe];
    const uint64_t gen = GpuContext::Get().Generation();
    if (slot.source != app.icon || slot.generation != gen || !slot.bitmap) {
        slot.source = app.icon;
        slot.generation = gen;
        slot.bitmap.Reset();
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(app.icon->width), static_cast<UINT32>(app.icon->height));
        ctx->CreateBitmap(size, app.icon->color.data(), size.width * 4, props, &slot.bitmap);
    }
    return slot.bitmap.Get();
}

void SidebarRight::OnTimer(UINT_PTR id) {
    if (id == kMixerTimer && open_ && mixer_open_) services_.audio.RefreshMixer(Hwnd());
    if (id == kStickerTimer) {
        if (!open_ || !sticker_ || sticker_->frames.size() < 2) {
            KillTimer(Hwnd(), kStickerTimer);
        } else {
            sticker_frame_ = (sticker_frame_ + 1) % sticker_->frames.size();
            SetTimer(Hwnd(), kStickerTimer, static_cast<UINT>(sticker_->delays_ms[sticker_frame_]), nullptr);
            if (detail_ == Detail::None) RequestFrame();
        }
    }
    if (id == kShotTimer) {
        KillTimer(Hwnd(), kShotTimer);
        sys::LaunchShell(L"ms-screenclip:");
    }
    if (id == kPickTimer) {
        KillTimer(Hwnd(), kPickTimer);
        if (on_color_picker) on_color_picker();
    }
    if (id == kClipTimer) {
        // Windows' clipboard history, over the app that has the focus again.
        KillTimer(Hwnd(), kClipTimer);
        INPUT in[4]{};
        for (auto& i : in) i.type = INPUT_KEYBOARD;
        in[0].ki.wVk = VK_LWIN;
        in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
        in[1].ki.wVk = 'V';
        in[2].ki.wVk = 'V';
        in[2].ki.dwFlags = KEYEVENTF_KEYUP;
        in[3].ki.wVk = VK_LWIN;
        in[3].ki.dwFlags = KEYEVENTF_KEYUP | KEYEVENTF_EXTENDEDKEY;
        SendInput(4, in, sizeof(INPUT));
    }
    if (id == kDetailTimer && open_) {
        static int ticks = 0;
        // Wi-Fi: a fresh scan every 10 s while the list is shown (Windows' flyout does the same).
        if (detail_ == Detail::Wifi && ++ticks % 10 == 0) wifi_.Scan();
        // Bluetooth: a request the driver never answered stops spinning after 10 s.
        if (!bt_busy_.empty() && GetTickCount64() - bt_busy_at_ > 10000) {
            bt_busy_.clear();
            RequestFrame();
        }
    }
}

void SidebarRight::OnSystemStateDirty() {
    if (auto b = brightness_.Consume()) {
        bright_ = *b;
        if (on_brightness && bright_.available) on_brightness(bright_.value);
    }
    if (auto r = radios_.state.Consume()) {
        radio_ = *r;
        if (on_radio) on_radio(radio_);
    }
    if (auto w = wifi_.state.Consume()) wifi_list_ = std::move(*w);
    if (auto b = bluetooth_.state.Consume()) {
        bt_list_ = std::move(*b);
        if (bt_list_.busy != bt_busy_) {
            bt_busy_ = bt_list_.busy;
            bt_busy_at_ = GetTickCount64();
        }
    }
    if (auto m = services_.audio.mixer.Consume()) mixer_ = std::move(*m);
    if (IsVisible()) RequestFrame();
}

bool SidebarRight::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &power_open_, &column_scroll_, &list_scroll_, &todo_scroll_, &mixer_reveal_, &detail_scroll_,
                           &sliders_reveal_, &tile_page_pos_, &notif_scroll_}) {
        active |= s->Step(dt);
    }
    // Dismissed notifications: slide out, then the gap closes; then they are gone.
    for (auto it = notif_anim_.begin(); it != notif_anim_.end();) {
        NotifAnim& an = it->second;
        active |= an.dx.Step(dt);
        active |= an.height.Step(dt);
        if (an.leaving && an.height.target > 0.0f && std::fabs(an.dx.value) > notif_card_w_ * 0.7f) an.height.SetTarget(0.0f);
        const int64_t id = it->first;
        const bool listed = std::any_of(notifications_.begin(), notifications_.end(), [id](const auto& n) { return n.id == id; });
        if (an.leaving && an.height.target == 0.0f && an.height.value < 0.01f) {
            notifications_.erase(std::remove_if(notifications_.begin(), notifications_.end(), [id](const auto& n) { return n.id == id; }),
                                 notifications_.end());
            it = notif_anim_.erase(it);
            active = true;
        } else if (!listed && an.dx.IsSettled() && an.height.IsSettled()) {
            it = notif_anim_.erase(it);
        } else {
            ++it;
        }
    }
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        mixer_bitmaps_.clear();
        sticker_bitmaps_.clear();
        return false;
    }
    return active;
}

bool SidebarRight::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    switch (msg) {
        case WM_CLOSE:
            // Alt+F4 on a panel closes the panel; destroying the window would lose it for good.
            Dismiss();
            result = 0;
            return true;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && open_ && !picking_) Dismiss();
            return false;
        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(Hwnd(), &pt);
            const float s = DpiScale();
            if ((bottom_tab_ == 1 && detail_ == Detail::None && Contains(todo_field_rect_, pt.x / s, pt.y / s)) ||
                (detail_ == Detail::Wifi && !wifi_open_row_.empty() && Contains(pw_rect_, pt.x / s, pt.y / s))) {
                SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
                result = TRUE;
                return true;
            }
            return false;
        }
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            if (open_) Reposition();
            return false;
        default:
            return false;
    }
}

// ======================================================================================
// actions

void SidebarRight::LoadTodos() {
    const Json list = Json::Parse(core::ToUtf8(sys::ReadTextFile(sys::LoomDataPath(L"todo.json"))));
    for (const Json& item : list.items()) todos_.push_back({item["text"].wstr(), item["done"].boolean()});
}

void SidebarRight::SaveTodos() const {
    std::string json = "[";
    for (size_t i = 0; i < todos_.size(); ++i) {
        if (i) json += ',';
        json += "{\"text\":" + JsonQuote(todos_[i].text) + ",\"done\":" + (todos_[i].done ? "true" : "false") + "}";
    }
    json += "]";
    sys::WriteTextFile(sys::LoomDataPath(L"todo.json"), core::FromUtf8(json));
}

void SidebarRight::AddTodo() {
    std::wstring text = todo_field_.Text();
    while (!text.empty() && std::iswspace(text.back())) text.pop_back();
    if (text.empty()) return;
    todos_.push_back({text, false});
    todo_field_.SetText(L"");
    SaveTodos();
    todo_scroll_.SetTarget(1e6f);  // clamped to the end at the next layout
}

void SidebarRight::ApplySlider(int kind, float value) {
    switch (static_cast<SliderKind>(kind)) {
        case SliderKind::Brightness: brightness_.Set(value); bright_.value = value; break;
        case SliderKind::Volume: services_.audio.SetVolume(value); audio_.volume = value; break;
        case SliderKind::Mic: services_.audio.SetMicVolume(value); audio_.mic_volume = value; break;
    }
}

void SidebarRight::ApplyMixerSlider(int index, float value) {
    if (index < 0 || static_cast<size_t>(index) >= mixer_.apps.size()) return;
    mixer_.apps[static_cast<size_t>(index)].volume = value;
    services_.audio.SetAppVolume(mixer_.apps[static_cast<size_t>(index)].id, value);
}

float SidebarRight::SliderValueAt(const D2D1_RECT_F& track, float x) const {
    return std::clamp((x - track.left) / std::max(1.0f, track.right - track.left), 0.0f, 1.0f);
}

void SidebarRight::RunPowerAction(int index) {
    Dismiss();
    constexpr sys::PowerAction kActions[] = {sys::PowerAction::Sleep, sys::PowerAction::Restart, sys::PowerAction::Shutdown,
                                             sys::PowerAction::SignOut};
    if (index >= 0 && index < 4) sys::RunPowerAction(kActions[index]);
}

// ======================================================================================
// input

void SidebarRight::PushHotClip(D2D1_RECT_F r) {
    if (!hot_clips_.empty()) {
        const D2D1_RECT_F& c = hot_clips_.back();
        r.left = std::max(r.left, c.left);
        r.top = std::max(r.top, c.top);
        r.right = std::min(r.right, c.right);
        r.bottom = std::min(r.bottom, c.bottom);
    }
    hot_clips_.push_back(r);
}

void SidebarRight::PopHotClip() {
    if (!hot_clips_.empty()) hot_clips_.pop_back();
}

void SidebarRight::AddHot(D2D1_RECT_F r, HotId id, int a) {
    if (!hot_clips_.empty()) {
        const D2D1_RECT_F& c = hot_clips_.back();
        r.left = std::max(r.left, c.left);
        r.top = std::max(r.top, c.top);
        r.right = std::min(r.right, c.right);
        r.bottom = std::min(r.bottom, c.bottom);
        if (r.right <= r.left || r.bottom <= r.top) return;
    }
    hots_.push_back({r, id, a});
}

const SidebarRight::Hot* SidebarRight::HitTest(float x, float y) const {
    if (!Contains(panel_inner_, x, y)) return nullptr;
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void SidebarRight::OnPointerMove(float x, float y) {
    const bool lbutton = (GetKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (notif_drag_id_ && lbutton) {
        const float dx = x - notif_drag_x0_;
        if (!notif_dragging_ && std::fabs(dx) > 6.0f) notif_dragging_ = true;
        if (notif_dragging_) {
            notif_anim_[notif_drag_id_].dx.Snap(dx);
            RequestFrame();
            return;
        }
    }
    if (tile_swipe_armed_ && lbutton) {
        const float w = std::max(1.0f, tiles_view_.right - tiles_view_.left);
        const float dx = x - tile_swipe_x0_;
        if (!tile_swiping_ && std::fabs(dx) > 8.0f) tile_swiping_ = true;
        if (tile_swiping_) {
            // The page follows the pointer, with some resistance past the first and last.
            float pos = static_cast<float>(tile_page_) - dx / w;
            const float last = static_cast<float>(tile_pages_ - 1);
            if (pos < 0.0f) pos *= 0.3f;
            if (pos > last) pos = last + (pos - last) * 0.3f;
            tile_page_pos_.Snap(pos);
            RequestFrame();
            return;
        }
    }
    if (drag_kind_ >= 0) {
        drag_value_ = SliderValueAt(drag_track_, x);
        if (drag_kind_ >= 100) ApplyMixerSlider(drag_kind_ - 100, drag_value_);
        else ApplySlider(drag_kind_, drag_value_);
        RequestFrame();
        return;
    }
    if (tile_drag_ >= 0 && (GetKeyState(VK_LBUTTON) & 0x8000)) {
        TileDragMove(x, y);
        return;
    }
    if ((GetKeyState(VK_LBUTTON) & 0x8000) && (pressed_.id == HotId::TodoField || pressed_.id == HotId::PwField)) {
        if (pressed_.id == HotId::TodoField && todo_focused_) todo_field_.OnPointerDrag(x, y);
        if (pressed_.id == HotId::PwField && pw_focused_) pw_field_.OnPointerDrag(x, y);
        RequestFrame();
        return;
    }
    const Hot* hot = HitTest(x, y);
    const Hot next = hot ? *hot : Hot{};
    if (next.id != hover_.id || next.a != hover_.a) {
        hover_ = next;
        RequestFrame();
    }
}

void SidebarRight::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void SidebarRight::OnPointerDown(PointerButton button, float x, float y) {
    const Hot* hot = HitTest(x, y);
    pressed_ = hot ? *hot : Hot{};
    todo_focused_ = pressed_.id == HotId::TodoField || pressed_.id == HotId::TodoAdd;
    pw_focused_ = pressed_.id == HotId::PwField || pressed_.id == HotId::PwConnect;
    if (button == PointerButton::Left && (pressed_.id == HotId::Slider || pressed_.id == HotId::MixerSlider)) {
        drag_kind_ = pressed_.id == HotId::Slider ? pressed_.a : 100 + pressed_.a;
        drag_track_ = pressed_.rect;
        drag_value_ = SliderValueAt(drag_track_, x);
        if (drag_kind_ >= 100) ApplyMixerSlider(drag_kind_ - 100, drag_value_);
        else ApplySlider(drag_kind_, drag_value_);
    }
    // Edit mode: a pressed tile follows the pointer once it moves (Android's drag to reorder).
    if (button == PointerButton::Left && edit_mode_ && pressed_.id == HotId::Tile && static_cast<size_t>(pressed_.a) < tiles_.size()) {
        tile_drag_ = pressed_.a;
        tile_dragging_ = false;
        tile_press_ = tile_pointer_ = D2D1::Point2F(x, y);
        tile_grab_ = D2D1::Point2F(x - pressed_.rect.left, y - pressed_.rect.top);
    }
    if (pressed_.id == HotId::TodoField && button == PointerButton::Left) todo_field_.OnPointerDown(x, y);
    if (pressed_.id == HotId::PwField && button == PointerButton::Left) pw_field_.OnPointerDown(x, y);
    // A notification card can be swiped away; the tiles' pages can be swiped sideways.
    if (button == PointerButton::Left && pressed_.id == HotId::NotifCard && static_cast<size_t>(pressed_.a) < notifications_.size()) {
        notif_drag_id_ = notifications_[static_cast<size_t>(pressed_.a)].id;
        notif_drag_x0_ = x;
        notif_dragging_ = false;
    }
    if (button == PointerButton::Left && !edit_mode_ && tile_pages_ > 1 && Contains(tiles_view_, x, y) && drag_kind_ < 0) {
        tile_swipe_armed_ = true;
        tile_swiping_ = false;
        tile_swipe_x0_ = x;
    }
    RequestFrame();
}

void SidebarRight::OnPointerUp(PointerButton button, float x, float y) {
    if (notif_drag_id_) {
        const int64_t id = notif_drag_id_;
        notif_drag_id_ = 0;
        if (notif_dragging_) {
            notif_dragging_ = false;
            const float dx = x - notif_drag_x0_;
            if (std::fabs(dx) > notif_card_w_ * 0.3f) DismissNotification(id, dx);
            else notif_anim_[id].dx.SetTarget(0.0f);
            pressed_ = Hot{};
            RequestFrame();
            return;
        }
    }
    if (tile_swipe_armed_) {
        tile_swipe_armed_ = false;
        if (tile_swiping_) {
            tile_swiping_ = false;
            const float w = std::max(1.0f, tiles_view_.right - tiles_view_.left);
            const float dx = x - tile_swipe_x0_;
            int page = tile_page_;
            if (dx < -w * 0.18f) ++page;
            else if (dx > w * 0.18f) --page;
            SetTilePage(page);
            pressed_ = Hot{};
            return;
        }
    }
    const bool was_dragging = drag_kind_ >= 0;
    drag_kind_ = -1;
    if (tile_drag_ >= 0) {
        const bool moved = tile_dragging_;
        tile_drag_ = -1;
        tile_dragging_ = false;
        if (moved) {
            SaveTiles();
            pressed_ = Hot{};
            RequestFrame();
            return;
        }
    }
    const Hot* hot = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot{};
    RequestFrame();
    if (was_dragging || !hot || hot->id != pressed.id || hot->a != pressed.a) return;

    const bool right = button == PointerButton::Right;
    switch (hot->id) {
        case HotId::Settings:
            Dismiss();
            if (right || !on_loom_settings) sys::LaunchShell(L"ms-settings:");
            else on_loom_settings();
            break;
        case HotId::Lock:
            Dismiss();
            LockWorkStation();
            break;
        case HotId::Power:
            power_open_.SetTarget(power_open_.target > 0.5f ? 0.0f : 1.0f);
            force_expand_ = false;
            break;
        case HotId::PowerAction:
            RunPowerAction(hot->a);
            break;
        case HotId::Edit:
            SetEditMode(!edit_mode_);
            break;
        case HotId::Tile:
            if (static_cast<size_t>(hot->a) >= tiles_.size()) break;
            if (edit_mode_) {
                // Edit mode: a tap switches the tile between wide and small.
                tiles_[static_cast<size_t>(hot->a)].wide = !tiles_[static_cast<size_t>(hot->a)].wide;
                SaveTiles();
            } else {
                ActivateTile(tiles_[static_cast<size_t>(hot->a)].id, right);
            }
            break;
        case HotId::TileMore:
            if (static_cast<size_t>(hot->a) < tiles_.size()) ActivateTile(tiles_[static_cast<size_t>(hot->a)].id, true);
            break;
        case HotId::TileRemove:
            if (static_cast<size_t>(hot->a) < tiles_.size()) {
                tiles_.erase(tiles_.begin() + hot->a);
                SaveTiles();
            }
            break;
        case HotId::TileAdd: {
            const std::vector<std::string> spare = SpareTiles();
            if (static_cast<size_t>(hot->a) < spare.size()) {
                tiles_.push_back({spare[static_cast<size_t>(hot->a)], false});
                SaveTiles();
            }
            break;
        }
        case HotId::MixerExpand:
            mixer_open_ = !mixer_open_;
            mixer_reveal_.SetTarget(mixer_open_ ? 1.0f : 0.0f);
            list_scroll_.Snap(0.0f);
            if (mixer_open_) {
                services_.audio.RefreshMixer(Hwnd());
                SetTimer(Hwnd(), kMixerTimer, 2000, nullptr);
            } else {
                KillTimer(Hwnd(), kMixerTimer);
            }
            break;
        case HotId::MixerMute:
            if (static_cast<size_t>(hot->a) < mixer_.apps.size()) {
                mixer_.apps[static_cast<size_t>(hot->a)].muted = !mixer_.apps[static_cast<size_t>(hot->a)].muted;
                services_.audio.ToggleAppMute(mixer_.apps[static_cast<size_t>(hot->a)].id);
            }
            break;
        case HotId::StickerPick:
            PickSticker();
            break;
        case HotId::StickerClear:
            DeleteFileW(sys::LoomDataPath(L"sticker.gif").c_str());
            LoadSticker();
            break;
        case HotId::NotifClear: {
            // Everything slides away together, then the list empties.
            int64_t newest = cleared_notif_id_;
            for (const auto& n : notifications_) {
                newest = std::max(newest, n.id);
                NotifAnim& an = notif_anim_[n.id];
                an.leaving = true;
                an.dx.SetTarget(notif_card_w_ + 40.0f);
            }
            cleared_notif_id_ = newest;
            hidden_notifs_.clear();
            SaveHiddenNotifications();
            break;
        }
        case HotId::NotifDismiss:
            if (static_cast<size_t>(hot->a) < notifications_.size()) DismissNotification(notifications_[static_cast<size_t>(hot->a)].id, 1.0f);
            break;
        case HotId::SlidersToggle:
            sliders_collapsed_ = !sliders_collapsed_;
            sliders_reveal_.SetTarget(sliders_collapsed_ ? 0.0f : 1.0f);
            SaveTiles();
            break;
        case HotId::TilePage:
            SetTilePage(hot->a);
            break;
        case HotId::DetailBack:
        case HotId::DetailSwitch:
        case HotId::DetailRescan:
        case HotId::DetailRow:
        case HotId::DetailAction:
        case HotId::DetailAction2:
        case HotId::DetailFooter:
        case HotId::PwConnect:
            ClickDetail(hot->id, hot->a, right);
            break;
        case HotId::BottomTab:
            bottom_tab_ = hot->a;
            if (user_collapsed_) user_collapsed_ = false;
            break;
        case HotId::Collapse:
            if (shown_collapsed_) {
                user_collapsed_ = false;
                force_expand_ = true;
                column_scroll_.SetTarget(1e6f);  // bring the opened group into view
            } else {
                user_collapsed_ = true;
                force_expand_ = false;
            }
            break;
        case HotId::CalPrev: --month_offset_; break;
        case HotId::CalNext: ++month_offset_; break;
        case HotId::CalToday: month_offset_ = 0; break;
        case HotId::TodoCheck:
            if (static_cast<size_t>(hot->a) < todos_.size()) {
                todos_[static_cast<size_t>(hot->a)].done = !todos_[static_cast<size_t>(hot->a)].done;
                SaveTodos();
            }
            break;
        case HotId::TodoDelete:
            if (static_cast<size_t>(hot->a) < todos_.size()) {
                todos_.erase(todos_.begin() + hot->a);
                SaveTodos();
            }
            break;
        case HotId::TodoAdd:
            AddTodo();
            break;
        default:
            break;
    }
}

void SidebarRight::OnWheel(float delta, float x, float y) {
    const Hot* hot = HitTest(x, y);
    const float step = -delta;
    if (hot) {
        if (hot->id == HotId::Slider) {
            const float current = hot->a == 0 ? bright_.value : hot->a == 1 ? audio_.volume : audio_.mic_volume;
            ApplySlider(hot->a, std::clamp(current + delta * 0.05f, 0.0f, 1.0f));
            RequestFrame();
            return;
        }
        if (hot->id == HotId::MixerSlider && static_cast<size_t>(hot->a) < mixer_.apps.size()) {
            ApplyMixerSlider(hot->a, std::clamp(mixer_.apps[static_cast<size_t>(hot->a)].volume + delta * 0.05f, 0.0f, 1.0f));
            RequestFrame();
            return;
        }
    }
    if (!edit_mode_ && tile_pages_ > 1 && Contains(tiles_view_, x, y)) {
        // Android QS: the wheel over the tiles turns their pages.
        SetTilePage(tile_page_ + (delta < 0.0f ? 1 : -1));
        return;
    }
    if (detail_ == Detail::None && Contains(notif_list_, x, y) && notif_overflow_ > 0.0f) {
        notif_scroll_.SetTarget(std::clamp(notif_scroll_.target + step * 60.0f, 0.0f, notif_overflow_));
    } else if (detail_ != Detail::None && Contains(detail_body_, x, y) && detail_overflow_ > 0.0f) {
        detail_scroll_.SetTarget(std::clamp(detail_scroll_.target + step * 60.0f, 0.0f, detail_overflow_));
    } else if (detail_ == Detail::None && bottom_tab_ == 1 && Contains(todo_rect_, x, y) && todo_overflow_ > 0.0f) {
        todo_scroll_.SetTarget(std::clamp(todo_scroll_.target + step * 60.0f, 0.0f, todo_overflow_));
    } else if (Contains(list_rect_, x, y) && list_overflow_ > 0.0f) {
        list_scroll_.SetTarget(std::clamp(list_scroll_.target + step * 60.0f, 0.0f, list_overflow_));
    } else if (column_overflow_ > 0.0f) {
        column_scroll_.SetTarget(std::clamp(column_scroll_.target + step * 80.0f, 0.0f, column_overflow_));
    } else if (bottom_tab_ == 0 && hot && (hot->id == HotId::CalPrev || hot->id == HotId::CalNext || hot->id == HotId::CalToday)) {
        month_offset_ += delta > 0 ? -1 : 1;
    }
    RequestFrame();
}

void SidebarRight::OnKeyDown(UINT vk) {
    if (!open_) return;
    if (vk == VK_ESCAPE) {
        // Back out one level: edit mode, then a list, then the panel.
        if (edit_mode_) SetEditMode(false);
        else if (detail_ != Detail::None) CloseDetail();
        else Dismiss();
        RequestFrame();
        return;
    }
    if (pw_focused_ && detail_ == Detail::Wifi && !wifi_open_row_.empty()) {
        pw_field_.OnKeyDown(vk);
        RequestFrame();
        return;
    }
    if (todo_focused_ && bottom_tab_ == 1 && detail_ == Detail::None) {
        todo_field_.OnKeyDown(vk);
        RequestFrame();
    }
}

void SidebarRight::OnChar(wchar_t ch) {
    if (!open_ || ch == 27) return;
    if (pw_focused_ && detail_ == Detail::Wifi && !wifi_open_row_.empty()) {
        if (pw_field_.OnChar(ch) == TextField::Action::Submit) ClickDetail(HotId::PwConnect, 0, false);
        RequestFrame();
        return;
    }
    if (detail_ != Detail::None) return;
    if (!(todo_focused_ && bottom_tab_ == 1)) {
        // Typing anywhere goes to the to-do field when its tab is shown.
        if (bottom_tab_ != 1 || ch < 0x20) return;
        todo_focused_ = true;
    }
    const auto action = todo_field_.OnChar(ch);
    if (action == TextField::Action::Submit) AddTodo();
    RequestFrame();
}

// ======================================================================================
// drawing

float SidebarRight::MixerHeight() const {
    const float full = mixer_.apps.empty() ? kMixerEmptyH : std::min<float>(static_cast<float>(mixer_.apps.size()), 4.5f) * kMixerRowH;
    return (full + 6.0f) * std::clamp(mixer_reveal_.value, 0.0f, 1.0f);
}

int SidebarRight::SliderRows() const {
    return (bright_.available ? 1 : 0) + (audio_.has_output ? 1 : 0) + (audio_.has_input ? 1 : 0);
}

float SidebarRight::SlidersHeight() const {
    const int rows = SliderRows();
    if (!rows) return 0.0f;
    // Folded (the "hamburger"): only the first slider stays; the others slide out under it.
    const float extra = static_cast<float>(rows - 1) * (kSliderRowH + 2.0f) * std::clamp(sliders_reveal_.value, 0.0f, 1.0f);
    return kSliderPadV * 2 + kSliderRowH + extra + (audio_.has_output ? MixerHeight() : 0.0f);
}

void SidebarRight::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    hot_clips_.clear();
    pw_rect_ = {};
    list_rect_ = {};
    detail_body_ = {};

    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float panel_w = width_ - kGaps * 2;
    const float dx = (panel_w + kGaps + kElev) * (1.0f - v);
    const D2D1_RECT_F panel = D2D1::RectF(w - kGaps - panel_w + dx, kGaps, w - kGaps + dx, h - kGaps);

    p.PushOpacity(std::min(1.0f, v * 1.5f));
    const float rad = macos_mode_ ? 22.0f : kPanelRadius;
    if (macos_mode_) {
        p.GlassPanel(panel, rad, colors_.layer0, dark_, 0.89f, true);
    } else {
        p.Shadow(panel, rad, ColorRgba{0, 0, 0, 0.45f});
        p.FillRoundRect(panel, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(panel, rad, colors_.layer0_border, 1.0f);
    }

    // ---- Layout pass: measured heights, bottom group gives way first, then the column scrolls.
    const D2D1_RECT_F inner = Inset(panel, kPad, kPad);
    panel_inner_ = Inset(panel, 2.0f, 2.0f);
    const float avail = inner.bottom - inner.top;
    const float power_h = kPowerRowH * power_open_.value;
    const float sliders_h = SlidersHeight();
    const float toggles_h = TogglesHeight(inner.right - inner.left);
    float fixed = kSystemRowH + (power_h > 0.5f ? power_h + kSpacing * power_open_.value : 0.0f) + toggles_h + kSpacing;
    if (sliders_h > 0.0f) fixed += sliders_h + kSpacing;

    bool collapsed = user_collapsed_;
    float bottom_h = kBottomMax;
    float center_h = 0.0f;
    float content_h = 0.0f;
    if (detail_ != Detail::None) {
        // A Wi-Fi/Bluetooth list takes the place of notifications and calendar.
        center_h = std::max(kDetailMin, avail - fixed);
        content_h = fixed + center_h;
    } else {
        if (!collapsed) {
            const float room = avail - fixed - kSpacing - kCenterMin;
            if (room >= kBottomMin) bottom_h = std::min(kBottomMax, room);
            else if (force_expand_) bottom_h = kBottomMin;  // overflow: the column scrolls
            else collapsed = true;                          // auto-fold on short screens
        }
        if (collapsed) bottom_h = kBottomCollapsedH;
        shown_collapsed_ = collapsed;
        center_h = avail - fixed - kSpacing - bottom_h;
        if (center_h < kCenterFloor) center_h = kCenterFloor;
        content_h = fixed + center_h + kSpacing + bottom_h;
    }
    column_overflow_ = std::max(0.0f, content_h - avail);
    if (column_scroll_.target > column_overflow_) column_scroll_.SetTarget(column_overflow_);

    // ---- Draw pass
    p.PushRoundMask(Inset(panel, 1.0f, 1.0f), kPanelRadius - 1.0f);
    PushHotClip(panel_inner_);
    float y = inner.top - column_scroll_.value;
    DrawSystemRow(p, D2D1::RectF(inner.left, y, inner.right, y + kSystemRowH));
    y += kSystemRowH + kSpacing;
    if (power_h > 0.5f) {
        const D2D1_RECT_F power_clip = D2D1::RectF(inner.left, y, inner.right, y + power_h);
        p.PushRoundMask(power_clip, iis::rounding::kNormal);
        PushHotClip(power_clip);
        DrawPowerRow(p, D2D1::RectF(inner.left, y, inner.right, y + kPowerRowH));
        PopHotClip();
        p.PopLayer();
        y += power_h + kSpacing * power_open_.value;
    }
    if (sliders_h > 0.0f) {
        DrawSliders(p, D2D1::RectF(inner.left, y, inner.right, y + sliders_h));
        y += sliders_h + kSpacing;
    }
    DrawToggles(p, D2D1::RectF(inner.left, y, inner.right, y + toggles_h));
    y += toggles_h + kSpacing;
    if (detail_ != Detail::None) {
        DrawDetail(p, D2D1::RectF(inner.left, y, inner.right, y + center_h));
    } else {
        DrawCenter(p, D2D1::RectF(inner.left, y, inner.right, y + center_h));
        y += center_h + kSpacing;
        DrawBottom(p, D2D1::RectF(inner.left, y, inner.right, y + bottom_h), collapsed);
    }
    PopHotClip();
    p.PopLayer();
    // The dragged tile floats above everything, under the pointer.
    if (tile_dragging_ && static_cast<size_t>(tile_drag_) < tiles_.size() && static_cast<size_t>(tile_drag_) < tile_rects_.size()) {
        const D2D1_RECT_F slot = tile_rects_[static_cast<size_t>(tile_drag_)];
        const float tw = slot.right - slot.left, th = slot.bottom - slot.top;
        const D2D1_RECT_F ghost = D2D1::RectF(tile_pointer_.x - tile_grab_.x, tile_pointer_.y - tile_grab_.y,
                                              tile_pointer_.x - tile_grab_.x + tw, tile_pointer_.y - tile_grab_.y + th);
        p.Shadow(ghost, iis::rounding::kNormal, ColorRgba{0, 0, 0, 0.4f});
        DrawTile(p, ghost, tiles_[static_cast<size_t>(tile_drag_)], -1, true);
    }
    p.PopLayer();
}

void SidebarRight::DrawSystemRow(Painter& p, D2D1_RECT_F r) {
    // Button group first so the uptime pill can never collide with it at 70%-90% widths.
    const float row_w = r.right - r.left;
    const bool narrow = row_w < 380.0f;
    const float bgap = narrow ? 2.0f : 4.0f;
    const float bsize = std::min(r.bottom - r.top - 8.0f, narrow ? 30.0f : 32.0f);
    const float group_w = 4.0f + 4.0f * bsize + 3.0f * bgap + 4.0f;
    const D2D1_RECT_F group = D2D1::RectF(r.right - group_w, r.top, r.right, r.bottom);

    const float max_pill_w = std::max(56.0f, group.left - 8.0f - r.left);
    const FontSpec f = Font(narrow ? iis::font_size::kSmall : iis::font_size::kNormal);
    std::wstring label = Uptime(false);
    const auto& bat = bar_.Battery();
    if (bat.present) {
        const std::wstring with_bat = Uptime(true) + L" · " + std::to_wstring(bat.percent) + L"%";
        if (12.0f + 22.0f + 6.0f + Painter::TextWidth(with_bat, f) + 12.0f <= max_pill_w) {
            label = with_bat;
        } else {
            label = std::to_wstring(bat.percent) + L"% · " + Uptime(true);
        }
    }
    if (12.0f + 22.0f + 6.0f + Painter::TextWidth(label, f) + 12.0f > max_pill_w) {
        label = Uptime(true);
    }
    const float desired_w = 10.0f + 22.0f + 6.0f + Painter::TextWidth(label, f) + 12.0f;
    const float pill_w = std::min(desired_w, max_pill_w);
    const D2D1_RECT_F pill = D2D1::RectF(r.left, r.top, r.left + pill_w, r.bottom);
    p.FillRoundRect(pill, iis::rounding::kFull, SurfaceFill(colors_.layer1));
    p.Icon(bat.present ? (bat.charging ? L"battery_charging_full" : L"battery_full") : L"desktop_windows",
           pill.left + 10.0f + 10.0f, Center(pill), narrow ? 19.0f : 21.0f, colors_.on_layer1);
    p.Text(label, D2D1::RectF(pill.left + 34.0f, pill.top, pill.right - 8.0f, pill.bottom), colors_.on_layer1, f);

    p.FillRoundRect(group, iis::rounding::kFull, SurfaceFill(colors_.layer1));
    struct Btn { const wchar_t* icon; HotId id; bool on; };
    // Android's pencil (edit the quick tiles) sits with the system buttons.
    const Btn buttons[] = {{L"edit", HotId::Edit, edit_mode_}, {L"settings", HotId::Settings, false}, {L"lock", HotId::Lock, false},
                           {L"power_settings_new", HotId::Power, power_open_.target > 0.5f}};
    float x = group.left + 4.0f;
    const float by = Center(group) - bsize * 0.5f;
    for (const Btn& b : buttons) {
        const D2D1_RECT_F br = D2D1::RectF(x, by, x + bsize, by + bsize);
        if (b.on) p.FillRoundRect(br, iis::rounding::kFull, colors_.primary);
        else if (IsHover(b.id)) p.FillRoundRect(br, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(b.icon, MidX(br), Center(br), narrow ? 18.0f : 20.0f, b.on ? colors_.on_primary : colors_.on_layer1, b.on ? 1.0f : 0.0f);
        AddHot(br, b.id);
        x += bsize + bgap;
    }
}

void SidebarRight::DrawPowerRow(Painter& p, D2D1_RECT_F r) {
    p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    struct Act { const wchar_t* icon; const wchar_t* en; const wchar_t* es; };
    const Act acts[] = {{L"bedtime", L"Sleep", L"Suspender"}, {L"restart_alt", L"Restart", L"Reiniciar"},
                        {L"power_settings_new", L"Shut down", L"Apagar"}, {L"logout", L"Sign out", L"Salir"}};
    const float gap = 6.0f;
    const float bw = (r.right - r.left - 12.0f - gap * 3) / 4.0f;
    const bool stacked = bw < 98.0f;
    float x = r.left + 6.0f;
    const FontSpec f = Font(stacked ? 10.0f : iis::font_size::kSmaller, 500.0f);
    for (int i = 0; i < 4; ++i) {
        const D2D1_RECT_F br = D2D1::RectF(x, r.top + 5.0f, x + bw, r.bottom - 5.0f);
        const bool danger = i == 2;
        p.FillRoundRect(br, iis::rounding::kSmall,
                        IsHover(HotId::PowerAction, i) ? (danger ? colors_.error : colors_.layer2_hover) : colors_.layer2);
        const ColorRgba fg = IsHover(HotId::PowerAction, i) && danger ? colors_.on_error : colors_.on_layer2;
        if (stacked) {
            p.Icon(acts[i].icon, MidX(br), br.top + 13.0f, 17.0f, fg);
            p.Text(T(acts[i].en, acts[i].es), D2D1::RectF(br.left + 2.0f, br.top + 22.0f, br.right - 2.0f, br.bottom - 2.0f),
                   fg, f, DWRITE_TEXT_ALIGNMENT_CENTER);
        } else {
            p.Icon(acts[i].icon, br.left + 18.0f, Center(br), 20.0f, fg);
            p.Text(T(acts[i].en, acts[i].es), D2D1::RectF(br.left + 32.0f, br.top, br.right - 4.0f, br.bottom), fg, f);
        }
        AddHot(br, HotId::PowerAction, i);
        x += bw + gap;
    }
}

void SidebarRight::DrawSlider(Painter& p, D2D1_RECT_F track, float value, const wchar_t* icon, HotId id, int index) {
    value = std::clamp(value, 0.0f, 1.0f);
    const float w = track.right - track.left;
    const float radius = (track.bottom - track.top) * 0.5f;
    if (macos_mode_) {
        // Authentic macOS Control Center pill slider: recessed translucent track + bright white fill + subtle thumb.
        const ColorRgba bg = dark_ ? ColorRgba{1.0f, 1.0f, 1.0f, 0.14f} : ColorRgba{0.0f, 0.0f, 0.0f, 0.10f};
        p.FillRoundRect(track, radius, bg);
        p.StrokeRoundRect(track, radius, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.14f : 0.45f}, 0.8f);
        const float fill_w = std::max(radius * 2.0f, w * value);
        const D2D1_RECT_F fill = D2D1::RectF(track.left, track.top, track.left + fill_w, track.bottom);
        p.FillRoundRect(fill, radius, ColorRgba{0.97f, 0.98f, 1.0f, 0.94f});
        p.FillCircle(fill.right - radius, Center(track), radius - 2.0f, ColorRgba{1.0f, 1.0f, 1.0f, 1.0f});
        p.Icon(icon, track.left + 16.0f, Center(track), 18.0f, ColorRgba{0.12f, 0.14f, 0.18f, 0.88f}, 1.0f);
        AddHot(D2D1::RectF(track.left, track.top - 4.0f, track.right, track.bottom + 4.0f), id, index);
        return;
    }
    // M3 Expressive slider: active and inactive tracks split by a slim handle that stays
    // inside the track at both ends.
    const float handle_x = track.left + 2.0f + (w - 4.0f) * value;
    const float gap = 5.0f;
    const float active_r = handle_x - gap;
    const float inactive_l = handle_x + gap;
    if (track.right - inactive_l > 2.0f) {
        p.FillRoundRect(D2D1::RectF(inactive_l, track.top, track.right, track.bottom),
                        std::min(radius, (track.right - inactive_l) * 0.5f), colors_.secondary_container);
    }
    if (active_r - track.left > 2.0f) {
        p.FillRoundRect(D2D1::RectF(track.left, track.top, active_r, track.bottom), std::min(radius, (active_r - track.left) * 0.5f),
                        colors_.primary);
    }
    p.FillRoundRect(D2D1::RectF(handle_x - 2.0f, track.top - 4.0f, handle_x + 2.0f, track.bottom + 4.0f), 2.0f, colors_.primary);
    const D2D1_RECT_F active = D2D1::RectF(track.left, track.top, active_r, track.bottom);
    const bool covered = active.right > track.left + 34.0f;
    p.Icon(icon, track.left + 18.0f, Center(track), 20.0f, covered ? colors_.on_primary : colors_.on_secondary_container, 1.0f);
    AddHot(D2D1::RectF(track.left, track.top - 4.0f, track.right, track.bottom + 4.0f), id, index);
}

void SidebarRight::DrawSliders(Painter& p, D2D1_RECT_F r) {
    const float card_r = macos_mode_ ? 16.0f : iis::rounding::kNormal;
    if (macos_mode_) {
        p.FillRoundRect(r, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.07f : 0.48f});
        p.StrokeRoundRect(r, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.12f : 0.65f}, 1.0f);
    } else {
        p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    }
    // Rows hidden by the fold are clipped away (drawing and clicks alike).
    p.PushRoundMask(r, card_r);
    PushHotClip(r);
    const bool can_fold = SliderRows() > 1;
    float y = r.top + kSliderPadV;
    bool first = true;
    auto row = [&](SliderKind kind, float value, const wchar_t* icon, float right_room) {
        // Rows under the first fade with the fold and are skipped (no clicks) once it is shut.
        const float a = first ? 1.0f : std::clamp(sliders_reveal_.value, 0.0f, 1.0f);
        if (a > 0.02f) {
            const D2D1_RECT_F track = D2D1::RectF(r.left + 10.0f, y + 5.0f, r.right - 10.0f - right_room, y + kSliderRowH - 5.0f);
            const int k = static_cast<int>(kind);
            if (a < 1.0f) p.PushOpacity(a);
            DrawSlider(p, track, drag_kind_ == k ? drag_value_ : value, icon, HotId::Slider, k);
            if (a < 1.0f) p.PopLayer();
        }
        y += kSliderRowH + 2.0f;
    };
    // The fold button sits at the right end of the first row.
    auto fold_button = [&](float row_top) {
        const D2D1_RECT_F b = D2D1::RectF(r.right - 44.0f, row_top + 3.0f, r.right - 10.0f, row_top + kSliderRowH - 3.0f);
        const bool open = !sliders_collapsed_;
        const ColorRgba bg = open ? colors_.secondary_container : IsHover(HotId::SlidersToggle) ? colors_.layer1_hover : colors_.layer2;
        p.FillRoundRect(b, iis::rounding::kFull, bg);
        p.Icon(open ? L"menu_open" : L"menu", MidX(b), Center(b), 19.0f, open ? colors_.on_secondary_container : colors_.on_layer2);
        AddHot(b, HotId::SlidersToggle);
    };
    const float fold_room = can_fold ? 38.0f : 0.0f;
    if (audio_.has_output) {
        // Pixel: volume first, with the per-app mixer folding out from its chevron.
        const float row_top = y;
        row(SliderKind::Volume, audio_.volume, audio_.muted ? L"volume_off" : L"volume_up", 38.0f + fold_room);
        const D2D1_RECT_F more =
            D2D1::RectF(r.right - 44.0f - fold_room, row_top + 3.0f, r.right - 10.0f - fold_room, row_top + kSliderRowH - 3.0f);
        const ColorRgba bg = mixer_open_ ? colors_.secondary_container : IsHover(HotId::MixerExpand) ? colors_.layer1_hover : colors_.layer2;
        p.FillRoundRect(more, iis::rounding::kFull, bg);
        p.Icon(mixer_open_ ? L"expand_less" : L"expand_more", MidX(more), Center(more), 20.0f,
               mixer_open_ ? colors_.on_secondary_container : colors_.on_layer2);
        AddHot(more, HotId::MixerExpand);
        if (can_fold) fold_button(row_top);
        first = false;
        const float mh = MixerHeight();
        if (mh > 0.5f) {
            const D2D1_RECT_F body = D2D1::RectF(r.left + 8.0f, y, r.right - 8.0f, y + mh - 6.0f);
            list_rect_ = body;
            p.PushRoundMask(D2D1::RectF(body.left, body.top, body.right, body.bottom + 2.0f), iis::rounding::kSmall);
            PushHotClip(body);
            p.FillRoundRect(D2D1::RectF(body.left, body.top, body.right, body.top + (mixer_.apps.empty() ? kMixerEmptyH : 4.5f * kMixerRowH)),
                            iis::rounding::kSmall, colors_.layer2.WithAlpha(0.5f));
            const float content = mixer_.apps.size() * kMixerRowH;
            list_overflow_ = std::max(0.0f, content - (body.bottom - body.top));
            if (list_scroll_.target > list_overflow_) list_scroll_.SetTarget(list_overflow_);
            float my = body.top - list_scroll_.value;
            for (size_t i = 0; i < mixer_.apps.size(); ++i, my += kMixerRowH) {
                if (my + kMixerRowH < body.top || my > body.bottom) continue;
                const sys::MixerApp& app = mixer_.apps[i];
                D2D1_RECT_F mrow = D2D1::RectF(body.left, my, body.right, my + kMixerRowH);
                const float icy = Center(mrow);
                if (ID2D1Bitmap1* bmp = MixerIcon(p.Ctx(), app)) {
                    p.DrawBitmap(bmp, D2D1::RectF(mrow.left + 8.0f, icy - 12.0f, mrow.left + 32.0f, icy + 12.0f), app.muted ? 0.5f : 1.0f);
                } else {
                    p.Icon(app.system ? L"notifications" : L"music_note", mrow.left + 20.0f, icy, 22.0f, colors_.subtext);
                }
                p.Text(app.name, D2D1::RectF(mrow.left + 40.0f, mrow.top + 3.0f, mrow.right - 8.0f, mrow.top + 20.0f), colors_.on_layer1,
                       Font(iis::font_size::kSmaller, 500.0f));
                const D2D1_RECT_F mute = D2D1::RectF(mrow.left + 38.0f, mrow.top + 20.0f, mrow.left + 62.0f, mrow.bottom - 2.0f);
                if (IsHover(HotId::MixerMute, static_cast<int>(i))) p.FillRoundRect(mute, iis::rounding::kFull, colors_.layer1_hover);
                p.Icon(app.muted ? L"volume_off" : L"volume_up", MidX(mute), Center(mute), 16.0f, app.muted ? colors_.error : colors_.subtext);
                AddHot(mute, HotId::MixerMute, static_cast<int>(i));
                const D2D1_RECT_F track = D2D1::RectF(mrow.left + 68.0f, mrow.top + 22.0f, mrow.right - 10.0f, mrow.bottom - 4.0f);
                const int key = 100 + static_cast<int>(i);
                const float val = drag_kind_ == key ? drag_value_ : app.volume;
                const float hx = track.left + (track.right - track.left) * std::clamp(val, 0.0f, 1.0f);
                p.FillRoundRect(D2D1::RectF(track.left, track.top + 5.0f, track.right, track.bottom - 5.0f), 4.0f, colors_.secondary_container);
                p.FillRoundRect(D2D1::RectF(track.left, track.top + 5.0f, std::max(track.left + 6.0f, hx), track.bottom - 5.0f), 4.0f,
                                app.muted ? colors_.subtext : colors_.primary);
                p.FillRoundRect(D2D1::RectF(hx - 2.0f, track.top + 1.0f, hx + 2.0f, track.bottom - 1.0f), 2.0f, app.muted ? colors_.subtext : colors_.primary);
                AddHot(track, HotId::MixerSlider, static_cast<int>(i));
            }
            if (mixer_.apps.empty()) {
                p.Text(T(L"No apps are playing audio", L"Ninguna app está reproduciendo audio"),
                       D2D1::RectF(body.left, body.top, body.right, body.top + kMixerEmptyH), colors_.subtext, Font(iis::font_size::kSmaller),
                       DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            PopHotClip();
            p.PopLayer();
            y += mh;
        }
    }
    if (bright_.available) {
        const float row_top = y;
        row(SliderKind::Brightness, bright_.value, L"light_mode", first ? fold_room : 0.0f);
        if (first && can_fold) fold_button(row_top);
        first = false;
    }
    if (audio_.has_input) {
        const float row_top = y;
        row(SliderKind::Mic, audio_.mic_volume, audio_.mic_muted ? L"mic_off" : L"mic", first ? fold_room : 0.0f);
        if (first && can_fold) fold_button(row_top);
        first = false;
    }
    PopHotClip();
    p.PopLayer();
}

void SidebarRight::LoadHiddenNotifications() {
    // First line: everything up to this id was cleared; then one dismissed id a line.
    const std::wstring text = sys::ReadTextFile(sys::LoomDataPath(L"notifications-hidden.txt"));
    size_t pos = 0;
    bool first = true;
    while (pos < text.size()) {
        size_t end = text.find(wchar_t{0x0A}, pos);
        if (end == std::wstring::npos) end = text.size();
        const long long v = _wtoi64(text.substr(pos, end - pos).c_str());
        pos = end + 1;
        if (first) cleared_notif_id_ = v;
        else if (v > cleared_notif_id_) hidden_notifs_.insert(v);
        first = false;
    }
}

void SidebarRight::SaveHiddenNotifications() const {
    std::wstring out = std::to_wstring(cleared_notif_id_);
    out += wchar_t{0x0A};
    size_t skip = hidden_notifs_.size() > 300 ? hidden_notifs_.size() - 300 : 0;  // the newest 300 are plenty
    for (const int64_t id : hidden_notifs_) {
        if (skip) {
            --skip;
            continue;
        }
        out += std::to_wstring(id);
        out += wchar_t{0x0A};
    }
    sys::WriteTextFile(sys::LoomDataPath(L"notifications-hidden.txt"), out);
}

void SidebarRight::SetNotifications(const std::vector<sys::NotificationItem>& history) {
    // Cards still sliding away stay until their animation ends.
    std::vector<sys::NotificationItem> next;
    for (const auto& it : history) {
        const auto anim = notif_anim_.find(it.id);
        const bool leaving = anim != notif_anim_.end() && anim->second.leaving;
        if (it.id > cleared_notif_id_ && (!hidden_notifs_.count(it.id) || leaving)) next.push_back(it);
    }
    notifications_ = std::move(next);
    if (IsVisible()) RequestFrame();
}

void SidebarRight::DismissNotification(int64_t id, float direction) {
    hidden_notifs_.insert(id);
    SaveHiddenNotifications();
    NotifAnim& an = notif_anim_[id];
    an.leaving = true;
    an.dx.SetTarget((direction < 0.0f ? -1.0f : 1.0f) * (notif_card_w_ + 40.0f));
    RequestFrame();
}

void SidebarRight::DrawCenter(Painter& p, D2D1_RECT_F r) {
    p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    const D2D1_RECT_F body = Inset(r, 8.0f, 8.0f);
    notif_list_ = {};
    if (body.bottom - body.top < 20.0f) return;
    p.Text(T(L"Notifications", L"Notificaciones"), D2D1::RectF(body.left + 6.0f, body.top, body.right - 74.0f, body.top + 28.0f), colors_.on_layer1,
           Font(iis::font_size::kNormal, 600.0f));
    if (!notifications_.empty()) {
        const D2D1_RECT_F clr = D2D1::RectF(body.right - 68.0f, body.top + 2.0f, body.right, body.top + 26.0f);
        p.FillRoundRect(clr, iis::rounding::kFull, IsHover(HotId::NotifClear) ? colors_.layer2_hover : colors_.layer2);
        p.Text(T(L"Clear", L"Limpiar"), clr, colors_.subtext, Font(11.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(clr, HotId::NotifClear);

        const D2D1_RECT_F list = D2D1::RectF(body.left, body.top + 32.0f, body.right, body.bottom);
        notif_list_ = list;
        notif_card_w_ = list.right - list.left;
        p.PushRoundMask(list, 10.0f);
        PushHotClip(list);
        float y = list.top - notif_scroll_.value;
        float content = 0.0f;
        for (size_t i = 0; i < notifications_.size(); ++i) {
            const auto& n = notifications_[i];
            NotifAnim& an = notif_anim_[n.id];
            // Body: up to 3 whole lines, the rest ends in "…" (#51).
            const float text_w = std::max(40.0f, notif_card_w_ - 20.0f);
            float body_h = 0.0f;
            Microsoft::WRL::ComPtr<IDWriteTextLayout> body_lay;
            if (!n.body.empty()) body_lay = TypeEngine::Get().ClampedLayout(n.body, Font(11.2f), text_w, 3, &body_h);
            const float full_h = n.body.empty() ? 46.0f : 42.0f + body_h;
            const float hf = std::clamp(an.height.value, 0.0f, 1.0f);
            const float slot = (full_h + 6.0f) * hf;
            if (y + slot >= list.top && y <= list.bottom && hf > 0.01f) {
                const float dx = an.dx.value;
                // Pixel: the card follows the finger and fades as it leaves.
                const float alpha = std::clamp(1.0f - std::fabs(dx) / (notif_card_w_ * 0.95f), 0.0f, 1.0f);
                const D2D1_RECT_F card = D2D1::RectF(list.left + dx, y, list.right + dx, y + full_h);
                const D2D1_RECT_F visible = D2D1::RectF(card.left, card.top, card.right, card.top + full_h * hf);
                const bool hovered = !notif_dragging_ && !an.leaving &&
                                     ((hover_.id == HotId::NotifCard || hover_.id == HotId::NotifDismiss) && hover_.a == static_cast<int>(i));
                p.PushOpacity(alpha);
                p.PushRoundMask(visible, 12.0f);
                p.FillRoundRect(card, 12.0f, SurfaceFill(hovered ? colors_.layer2_hover : colors_.layer2));
                const float text_right = card.right - (hovered ? 36.0f : 10.0f);
                p.Text(n.app_name, D2D1::RectF(card.left + 10.0f, card.top + 5.0f, text_right, card.top + 19.0f), colors_.primary,
                       Font(10.5f, 700.0f));
                p.Text(n.title, D2D1::RectF(card.left + 10.0f, card.top + 20.0f, text_right, card.top + 38.0f), colors_.on_layer2,
                       Font(12.2f, 600.0f));
                if (body_lay) p.DrawLayout(body_lay.Get(), card.left + 10.0f, card.top + 37.0f, colors_.subtext);
                if (!an.leaving) AddHot(visible, HotId::NotifCard, static_cast<int>(i));
                if (hovered) {
                    const D2D1_RECT_F x = D2D1::RectF(card.right - 32.0f, card.top + 6.0f, card.right - 8.0f, card.top + 30.0f);
                    p.FillCircle(MidX(x), Center(x), 12.0f, IsHover(HotId::NotifDismiss, static_cast<int>(i)) ? colors_.layer1_hover : colors_.layer1);
                    p.Icon(L"close", MidX(x), Center(x), 15.0f, colors_.on_layer1);
                    AddHot(x, HotId::NotifDismiss, static_cast<int>(i));
                }
                p.PopLayer();
                p.PopLayer();
            }
            y += slot;
            content += slot;
        }
        notif_overflow_ = std::max(0.0f, content - (list.bottom - list.top));
        if (notif_scroll_.target > notif_overflow_) notif_scroll_.SetTarget(notif_overflow_);
        PopHotClip();
        p.PopLayer();
        // A slim scroll thumb when the list is longer than the card.
        if (notif_overflow_ > 0.5f) {
            const float track_h = list.bottom - list.top;
            const float thumb_h = std::max(24.0f, track_h * track_h / (track_h + notif_overflow_));
            const float ty = list.top + (track_h - thumb_h) * (notif_scroll_.value / notif_overflow_);
            p.FillRoundRect(D2D1::RectF(list.right + 2.0f, ty, list.right + 5.0f, ty + thumb_h), 1.5f, colors_.outline_variant);
        }
        return;
    }
    const D2D1_RECT_F empty = D2D1::RectF(body.left, body.top + 28.0f, body.right, body.bottom);
    if (sticker_ && empty.bottom - empty.top > 80.0f) {
        const float size = std::min(150.0f, empty.bottom - empty.top - 28.0f);
        const float cy = empty.top + size * 0.5f + std::max(0.0f, (empty.bottom - empty.top - size - 28.0f) * 0.5f);
        DrawSticker(p, D2D1::RectF(MidX(empty) - size * 0.5f, cy - size * 0.5f, MidX(empty) + size * 0.5f, cy + size * 0.5f));
        p.Text(T(L"No notifications", L"Sin notificaciones"), D2D1::RectF(empty.left, cy + size * 0.5f + 6.0f, empty.right, cy + size * 0.5f + 28.0f),
               colors_.subtext, Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    p.Icon(L"notifications_none", MidX(empty), Center(empty) - 14.0f, 34.0f, colors_.subtext);
    p.Text(T(L"All caught up · No notifications", L"Todo al día · Sin notificaciones"),
           D2D1::RectF(empty.left + 10.0f, Center(empty) + 8.0f, empty.right - 10.0f, Center(empty) + 32.0f),
           colors_.subtext, Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
}

void SidebarRight::DrawBottom(Painter& p, D2D1_RECT_F r, bool collapsed) {
    p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const size_t pending = static_cast<size_t>(std::count_if(todos_.begin(), todos_.end(), [](const Todo& t) { return !t.done; }));

    if (collapsed) {
        // ii's collapsed row: "date   •   N tasks" + expand button.
        p.Icon(L"calendar_month", r.left + 24.0f, Center(r), iis::font_size::kLarger, colors_.on_layer1);
        const std::wstring text = FormatDate(now, Spanish() ? L"ddd, d 'de' MMM" : L"ddd, MMM d") + L"   •   " +
                                  std::to_wstring(pending) + (Spanish() ? L" tareas" : L" tasks");
        p.Text(text, D2D1::RectF(r.left + 46.0f, r.top, r.right - 50.0f, r.bottom), colors_.on_layer1, Font(iis::font_size::kSmall));
        const D2D1_RECT_F b = D2D1::RectF(r.right - 44.0f, Center(r) - 18.0f, r.right - 8.0f, Center(r) + 18.0f);
        if (IsHover(HotId::Collapse)) p.FillRoundRect(b, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(L"keyboard_arrow_up", MidX(b), Center(b), 22.0f, colors_.on_layer1);
        AddHot(b, HotId::Collapse);
        return;
    }

    // Navigation rail (tabs + collapse), content on the right.
    const float rail_w = (r.right - r.left < 370.0f) ? 42.0f : 52.0f;
    struct Tab { const wchar_t* icon; };
    const Tab tabs[] = {{L"calendar_month"}, {L"done_outline"}};
    float ty = r.top + 8.0f;
    for (int i = 0; i < 2; ++i) {
        const D2D1_RECT_F b = D2D1::RectF(r.left + 5.0f, ty, r.left + rail_w - 5.0f, ty + 38.0f);
        const bool cur = bottom_tab_ == i;
        if (cur) p.FillRoundRect(b, iis::rounding::kFull, colors_.secondary_container);
        else if (IsHover(HotId::BottomTab, i)) p.FillRoundRect(b, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(tabs[i].icon, MidX(b), Center(b), iis::font_size::kLarger, cur ? colors_.on_secondary_container : colors_.on_layer1,
               cur ? 1.0f : 0.0f);
        AddHot(b, HotId::BottomTab, i);
        ty += 46.0f;
    }
    const D2D1_RECT_F cb = D2D1::RectF(r.left + 6.0f, r.bottom - 46.0f, r.left + rail_w - 6.0f, r.bottom - 6.0f);
    if (IsHover(HotId::Collapse)) p.FillRoundRect(cb, iis::rounding::kFull, colors_.layer1_hover);
    p.Icon(L"keyboard_arrow_down", MidX(cb), Center(cb), 22.0f, colors_.on_layer1);
    AddHot(cb, HotId::Collapse);

    const D2D1_RECT_F content = D2D1::RectF(r.left + rail_w, r.top + 8.0f, r.right - 10.0f, r.bottom - 8.0f);
    p.PushRoundMask(content, iis::rounding::kSmall);
    PushHotClip(content);
    if (bottom_tab_ == 0) DrawCalendar(p, content);
    else DrawTodo(p, content);
    PopHotClip();
    p.PopLayer();
}

void SidebarRight::DrawCalendar(Painter& p, D2D1_RECT_F r) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    int year = now.wYear, month = now.wMonth + month_offset_;
    while (month < 1) { month += 12; --year; }
    while (month > 12) { month -= 12; ++year; }
    SYSTEMTIME first{};
    first.wYear = static_cast<WORD>(year);
    first.wMonth = static_cast<WORD>(month);
    first.wDay = 1;

    // Header: "December 2026" (click returns to today) + prev/next.
    const float head_h = 36.0f;
    const D2D1_RECT_F title = D2D1::RectF(r.left, r.top, r.right - 78.0f, r.top + head_h);
    std::wstring month_name = FormatDate(first, L"MMMM yyyy");
    if (!month_name.empty()) month_name[0] = static_cast<wchar_t>(std::towupper(month_name[0]));
    if (IsHover(HotId::CalToday) && month_offset_ != 0) p.FillRoundRect(title, iis::rounding::kSmall, colors_.layer1_hover);
    const bool tight_cal = (title.right - title.left) < 170.0f;
    p.Text(month_name, Inset(title, 6.0f, 0.0f), colors_.on_layer1, Font(tight_cal ? 14.0f : iis::font_size::kLarge, 600.0f));
    AddHot(title, HotId::CalToday);
    const D2D1_RECT_F prev = D2D1::RectF(r.right - 76.0f, r.top + 2.0f, r.right - 42.0f, r.top + head_h - 2.0f);
    const D2D1_RECT_F next = D2D1::RectF(r.right - 36.0f, r.top + 2.0f, r.right - 2.0f, r.top + head_h - 2.0f);
    for (auto [b, id, icon] : {std::tuple{prev, HotId::CalPrev, L"chevron_left"}, std::tuple{next, HotId::CalNext, L"chevron_right"}}) {
        if (IsHover(id)) p.FillRoundRect(b, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(icon, MidX(b), Center(b), 22.0f, colors_.on_layer1);
        AddHot(b, id);
    }

    // Weekday labels and a 6-week grid (Monday first).
    static const wchar_t* es_days[] = {L"Lu", L"Ma", L"Mi", L"Ju", L"Vi", L"Sá", L"Do"};
    static const wchar_t* en_days[] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};
    const float cw = (r.right - r.left) / 7.0f;
    const float grid_top = r.top + head_h + 4.0f;
    const float ch = std::max(20.0f, (r.bottom - grid_top) / 7.0f);
    for (int d = 0; d < 7; ++d) {
        p.Text(Spanish() ? es_days[d] : en_days[d], D2D1::RectF(r.left + d * cw, grid_top, r.left + (d + 1) * cw, grid_top + ch),
               colors_.subtext, Font(iis::font_size::kSmaller, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    const int lead = WeekdayMondayFirst(year, month, 1);
    const int days = DaysInMonth(year, month);
    int prev_month = month - 1, prev_year = year;
    if (prev_month < 1) { prev_month = 12; --prev_year; }
    const int prev_days = DaysInMonth(prev_year, prev_month);
    for (int cell = 0; cell < 42; ++cell) {
        const int row = cell / 7, col = cell % 7;
        int day = cell - lead + 1;
        bool other = false;
        if (day < 1) { day += prev_days; other = true; }
        else if (day > days) { day -= days; other = true; }
        const D2D1_RECT_F c = D2D1::RectF(r.left + col * cw, grid_top + (row + 1) * ch, r.left + (col + 1) * cw, grid_top + (row + 2) * ch);
        const bool today = !other && month_offset_ == 0 && day == now.wDay;
        if (today) {
            const float rad = std::min(cw, ch) * 0.5f - 1.0f;
            p.FillRoundRect(D2D1::RectF(MidX(c) - rad, Center(c) - rad, MidX(c) + rad, Center(c) + rad), iis::rounding::kFull, colors_.primary);
        }
        p.Text(std::to_wstring(day), c, today ? colors_.on_primary : other ? Over(colors_.subtext, 0.6f) : colors_.on_layer1,
               Font(iis::font_size::kSmall, today ? 700.0f : 400.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void SidebarRight::DrawTodo(Painter& p, D2D1_RECT_F r) {
    // Input at the bottom, scrolling list above (unfinished first).
    const float input_h = 40.0f;
    const D2D1_RECT_F box = D2D1::RectF(r.left, r.bottom - input_h, r.right, r.bottom);
    p.FillRoundRect(box, iis::rounding::kSmall, colors_.layer2);
    todo_field_rect_ = D2D1::RectF(box.left + 10.0f, box.top + 10.0f, box.right - 44.0f, box.bottom - 10.0f);
    AddHot(Inset(todo_field_rect_, -6.0f, -6.0f), HotId::TodoField);
    todo_field_.Render(p, todo_field_rect_, colors_.on_layer2, colors_.subtext, colors_.primary.WithAlpha(0.35f), colors_.primary,
                       T(L"Add a task", L"Añadir tarea"), todo_focused_);
    const D2D1_RECT_F add = D2D1::RectF(box.right - 38.0f, box.top + 4.0f, box.right - 4.0f, box.bottom - 4.0f);
    p.FillRoundRect(add, iis::rounding::kSmall, IsHover(HotId::TodoAdd) ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary);
    p.Icon(L"add", MidX(add), Center(add), 20.0f, colors_.on_primary);
    AddHot(add, HotId::TodoAdd);

    const D2D1_RECT_F list = D2D1::RectF(r.left, r.top, r.right, box.top - 6.0f);
    std::vector<size_t> order;
    for (size_t i = 0; i < todos_.size(); ++i) if (!todos_[i].done) order.push_back(i);
    for (size_t i = 0; i < todos_.size(); ++i) if (todos_[i].done) order.push_back(i);
    const float content = order.size() * kTodoRowH;
    todo_rect_ = list;
    todo_overflow_ = std::max(0.0f, content - (list.bottom - list.top));
    if (todo_scroll_.target > todo_overflow_) todo_scroll_.SetTarget(todo_overflow_);
    p.PushRoundMask(list, iis::rounding::kSmall);
    PushHotClip(list);
    float y = list.top - todo_scroll_.value;
    for (size_t k = 0; k < order.size(); ++k, y += kTodoRowH) {
        if (y + kTodoRowH < list.top || y > list.bottom) continue;
        const size_t i = order[k];
        const Todo& t = todos_[i];
        const D2D1_RECT_F row = D2D1::RectF(list.left, y, list.right, y + kTodoRowH);
        const D2D1_RECT_F check = D2D1::RectF(row.left, row.top + 4.0f, row.left + 32.0f, row.bottom - 4.0f);
        if (IsHover(HotId::TodoCheck, static_cast<int>(i))) p.FillRoundRect(check, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(t.done ? L"check_box" : L"check_box_outline_blank", MidX(check), Center(check), 20.0f,
               t.done ? colors_.primary : colors_.on_layer1, t.done ? 1.0f : 0.0f);
        AddHot(check, HotId::TodoCheck, static_cast<int>(i));
        p.Text(t.text, D2D1::RectF(row.left + 38.0f, row.top, row.right - 36.0f, row.bottom),
               t.done ? colors_.subtext : colors_.on_layer1, Font(iis::font_size::kSmall));
        const D2D1_RECT_F del = D2D1::RectF(row.right - 32.0f, row.top + 4.0f, row.right, row.bottom - 4.0f);
        if (IsHover(HotId::TodoDelete, static_cast<int>(i))) {
            p.FillRoundRect(del, iis::rounding::kFull, colors_.layer1_hover);
            p.Icon(L"delete", MidX(del), Center(del), 18.0f, colors_.error);
        } else {
            p.Icon(L"delete", MidX(del), Center(del), 18.0f, Over(colors_.subtext, 0.6f));
        }
        AddHot(del, HotId::TodoDelete, static_cast<int>(i));
    }
    if (todos_.empty()) {
        p.Text(T(L"Nothing here. Add a task below.", L"Nada pendiente. Añade una tarea abajo."), list, colors_.subtext,
               Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    PopHotClip();
    p.PopLayer();
}

} // namespace loom::shell
