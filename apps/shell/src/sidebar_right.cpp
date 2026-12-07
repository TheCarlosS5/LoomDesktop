#include "sidebar_right.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"

#include <powrprof.h>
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
constexpr float kWidth = 460.0f;
constexpr float kGaps = 5.0f;
constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kPanelRadius = iis::rounding::kScreen - kGaps + 1.0f;
constexpr float kPad = 10.0f;
constexpr float kSpacing = 10.0f;
constexpr float kSystemRowH = 40.0f;
constexpr float kPowerRowH = 52.0f;
constexpr float kSliderRowH = 44.0f;
constexpr float kSliderPadV = 6.0f;
constexpr float kTileH = 56.0f;
constexpr float kTileGap = 6.0f;
constexpr float kBottomMax = 350.0f;
constexpr float kBottomMin = 240.0f;
constexpr float kBottomCollapsedH = 50.0f;
constexpr float kCenterMin = 170.0f;
constexpr float kCenterFloor = 110.0f;
constexpr float kMixerRowH = 56.0f;
constexpr float kTodoRowH = 40.0f;
constexpr UINT_PTR kMixerTimer = 1;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }
ColorRgba Over(const ColorRgba& c, float amount) { return c.WithAlpha(c.a * std::clamp(amount, 0.0f, 1.0f)); }

std::wstring Uptime() {
    const ULONGLONG minutes = GetTickCount64() / 60000ULL;
    const ULONGLONG days = minutes / 1440, hours = (minutes / 60) % 24, mins = minutes % 60;
    std::wstring out = T(L"Up ", L"Encendido ");
    if (days) out += std::to_wstring(days) + (Spanish() ? L" d " : L"d ");
    if (days || hours) out += std::to_wstring(hours) + (Spanish() ? L" h " : L"h ");
    out += std::to_wstring(mins) + (Spanish() ? L" min" : L"m");
    return out;
}

bool EnableShutdownPrivilege() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return false;
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    const bool ok = LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid) &&
                    AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(token);
    return ok;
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
    brightness_.Stop();
    if (keep_awake_) SetThreadExecutionState(ES_CONTINUOUS);
}

bool SidebarRight::Init(const iis::Colors& colors) {
    colors_ = colors;
    audio_ = bar_.Audio();
    network_ = bar_.Network();
    todo_field_.SetFont(Font(iis::font_size::kSmall));
    LoadTodos();

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpi_y);
    WindowOptions opts;
    opts.no_activate = false;  // the to-do field takes text
    if (!Create(L"LoomDesktop Right Sidebar", 0, 0, 1, 1, dpi, opts)) return false;
    brightness_.Start(Hwnd());
    radios_.Start(services_.thread, Hwnd());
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
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const int w = static_cast<int>(std::ceil((kWidth + kElev) * DpiScale()));
    SetBounds(mi.rcWork.right - w, mi.rcWork.top, w, mi.rcWork.bottom - mi.rcWork.top);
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
    if (center_tab_ == 0) {
        services_.audio.RefreshMixer(Hwnd());
        SetTimer(Hwnd(), kMixerTimer, 2000, nullptr);  // apps start/stop playing: only while open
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
    drag_kind_ = -1;
    power_open_.SetTarget(0.0f);
    KillTimer(Hwnd(), kMixerTimer);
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
    if (id == kMixerTimer && open_ && center_tab_ == 0) services_.audio.RefreshMixer(Hwnd());
}

void SidebarRight::OnSystemStateDirty() {
    if (auto b = brightness_.state.Consume()) {
        bright_ = *b;
        if (on_brightness && bright_.available) on_brightness(bright_.value);
    }
    if (auto r = radios_.state.Consume()) radio_ = *r;
    if (auto m = services_.audio.mixer.Consume()) mixer_ = std::move(*m);
    if (IsVisible()) RequestFrame();
}

bool SidebarRight::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &power_open_, &column_scroll_, &list_scroll_, &todo_scroll_}) active |= s->Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        mixer_bitmaps_.clear();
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
            if (LOWORD(wp) == WA_INACTIVE && open_) Dismiss();
            return false;
        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(Hwnd(), &pt);
            const float s = DpiScale();
            if (bottom_tab_ == 1 && Contains(todo_field_rect_, pt.x / s, pt.y / s)) {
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
    switch (index) {
        case 0:  // sleep
            SetSuspendState(FALSE, FALSE, FALSE);
            break;
        case 1:  // restart
            if (EnableShutdownPrivilege()) ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_FLAG_PLANNED);
            break;
        case 2:  // shut down
            if (EnableShutdownPrivilege()) ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF, SHTDN_REASON_FLAG_PLANNED);
            break;
        case 3:  // sign out
            ExitWindowsEx(EWX_LOGOFF, 0);
            break;
        default:
            break;
    }
}

// ======================================================================================
// input

const SidebarRight::Hot* SidebarRight::HitTest(float x, float y) const {
    if (!Contains(panel_inner_, x, y)) return nullptr;
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void SidebarRight::OnPointerMove(float x, float y) {
    if (drag_kind_ >= 0) {
        drag_value_ = SliderValueAt(drag_track_, x);
        if (drag_kind_ >= 100) ApplyMixerSlider(drag_kind_ - 100, drag_value_);
        else ApplySlider(drag_kind_, drag_value_);
        RequestFrame();
        return;
    }
    if (todo_focused_ && (GetKeyState(VK_LBUTTON) & 0x8000) && pressed_.id == HotId::TodoField) {
        todo_field_.OnPointerDrag(x, y);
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
    if (button == PointerButton::Left && (pressed_.id == HotId::Slider || pressed_.id == HotId::MixerSlider)) {
        drag_kind_ = pressed_.id == HotId::Slider ? pressed_.a : 100 + pressed_.a;
        drag_track_ = pressed_.rect;
        drag_value_ = SliderValueAt(drag_track_, x);
        if (drag_kind_ >= 100) ApplyMixerSlider(drag_kind_ - 100, drag_value_);
        else ApplySlider(drag_kind_, drag_value_);
    }
    if (pressed_.id == HotId::TodoField && button == PointerButton::Left) todo_field_.OnPointerDown(x, y);
    RequestFrame();
}

void SidebarRight::OnPointerUp(PointerButton button, float x, float y) {
    const bool was_dragging = drag_kind_ >= 0;
    drag_kind_ = -1;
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
        case HotId::Tile:
            switch (hot->a) {
                case 0:
                    if (right) { Dismiss(); sys::LaunchShell(L"ms-settings:network-wifi"); }
                    else radios_.ToggleWifi();
                    break;
                case 1:
                    if (right) { Dismiss(); sys::LaunchShell(L"ms-settings:bluetooth"); }
                    else radios_.ToggleBluetooth();
                    break;
                case 2: services_.audio.ToggleMute(); break;
                case 3: services_.audio.ToggleMicMute(); break;
                case 4:
                    keep_awake_ = !keep_awake_;
                    SetThreadExecutionState(keep_awake_ ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
                    break;
                case 5: bar_.ToggleDark(); break;
                default: break;
            }
            break;
        case HotId::CenterTab:
            center_tab_ = hot->a;
            list_scroll_.Snap(0.0f);
            if (center_tab_ == 0) {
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
    if (bottom_tab_ == 1 && Contains(todo_rect_, x, y) && todo_overflow_ > 0.0f) {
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
        Dismiss();
        return;
    }
    if (todo_focused_ && bottom_tab_ == 1) {
        todo_field_.OnKeyDown(vk);
        RequestFrame();
    }
}

void SidebarRight::OnChar(wchar_t ch) {
    if (!open_ || ch == 27) return;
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

float SidebarRight::SlidersHeight() const {
    const int rows = (bright_.available ? 1 : 0) + (audio_.has_output ? 1 : 0) + (audio_.has_input ? 1 : 0);
    return rows ? kSliderPadV * 2 + rows * kSliderRowH + (rows - 1) * 2.0f : 0.0f;
}

void SidebarRight::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();

    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float panel_w = kWidth - kGaps * 2;
    const float dx = (panel_w + kGaps + kElev) * (1.0f - v);
    const D2D1_RECT_F panel = D2D1::RectF(w - kGaps - panel_w + dx, kGaps, w - kGaps + dx, h - kGaps);

    p.PushOpacity(std::min(1.0f, v * 1.5f));
    p.Shadow(panel, kPanelRadius, ColorRgba{0, 0, 0, 0.45f});
    p.FillRoundRect(panel, kPanelRadius, colors_.layer0);
    p.StrokeRoundRect(panel, kPanelRadius, colors_.layer0_border, 1.0f);

    // ---- Layout pass: measured heights, bottom group gives way first, then the column scrolls.
    const D2D1_RECT_F inner = Inset(panel, kPad, kPad);
    panel_inner_ = Inset(panel, 2.0f, 2.0f);
    const float avail = inner.bottom - inner.top;
    const float power_h = kPowerRowH * power_open_.value;
    const float sliders_h = SlidersHeight();
    const float toggles_h = kTileGap * 3 + kTileH * 2;
    float fixed = kSystemRowH + (power_h > 0.5f ? power_h + kSpacing * power_open_.value : 0.0f) + toggles_h + kSpacing;
    if (sliders_h > 0.0f) fixed += sliders_h + kSpacing;

    bool collapsed = user_collapsed_;
    float bottom_h = kBottomMax;
    if (!collapsed) {
        const float room = avail - fixed - kSpacing - kCenterMin;
        if (room >= kBottomMin) bottom_h = std::min(kBottomMax, room);
        else if (force_expand_) bottom_h = kBottomMin;  // overflow: the column scrolls
        else collapsed = true;                          // auto-fold on short screens
    }
    if (collapsed) bottom_h = kBottomCollapsedH;
    shown_collapsed_ = collapsed;
    float center_h = avail - fixed - kSpacing - bottom_h;
    if (center_h < kCenterFloor) center_h = kCenterFloor;
    const float content_h = fixed + center_h + kSpacing + bottom_h;
    column_overflow_ = std::max(0.0f, content_h - avail);
    if (column_scroll_.target > column_overflow_) column_scroll_.SetTarget(column_overflow_);

    // ---- Draw pass
    p.PushRoundMask(Inset(panel, 1.0f, 1.0f), kPanelRadius - 1.0f);
    float y = inner.top - column_scroll_.value;
    DrawSystemRow(p, D2D1::RectF(inner.left, y, inner.right, y + kSystemRowH));
    y += kSystemRowH + kSpacing;
    if (power_h > 0.5f) {
        p.PushRoundMask(D2D1::RectF(inner.left, y, inner.right, y + power_h), iis::rounding::kNormal);
        DrawPowerRow(p, D2D1::RectF(inner.left, y, inner.right, y + kPowerRowH));
        p.PopLayer();
        y += power_h + kSpacing * power_open_.value;
    }
    if (sliders_h > 0.0f) {
        DrawSliders(p, D2D1::RectF(inner.left, y, inner.right, y + sliders_h));
        y += sliders_h + kSpacing;
    }
    DrawToggles(p, D2D1::RectF(inner.left, y, inner.right, y + toggles_h));
    y += toggles_h + kSpacing;
    DrawCenter(p, D2D1::RectF(inner.left, y, inner.right, y + center_h));
    y += center_h + kSpacing;
    DrawBottom(p, D2D1::RectF(inner.left, y, inner.right, y + bottom_h), collapsed);
    p.PopLayer();
    p.PopLayer();
}

void SidebarRight::DrawSystemRow(Painter& p, D2D1_RECT_F r) {
    const FontSpec f = Font(iis::font_size::kNormal);
    const std::wstring up = Uptime();
    const float pill_w = 12.0f + 22.0f + 8.0f + Painter::TextWidth(up, f) + 14.0f;
    const D2D1_RECT_F pill = D2D1::RectF(r.left, r.top, r.left + pill_w, r.bottom);
    p.FillRoundRect(pill, iis::rounding::kFull, colors_.layer1);
    p.Icon(L"desktop_windows", pill.left + 12.0f + 11.0f, Center(pill), 22.0f, colors_.on_layer1);
    p.Text(up, D2D1::RectF(pill.left + 12.0f + 22.0f + 8.0f, pill.top, pill.right - 6.0f, pill.bottom), colors_.on_layer1, f);

    // Button group (ii's ButtonGroup: colLayer1, padding 4)
    const float bsize = r.bottom - r.top - 8.0f;
    const float group_w = 4.0f + 3 * bsize + 2 * 4.0f + 4.0f;
    const D2D1_RECT_F group = D2D1::RectF(r.right - group_w, r.top, r.right, r.bottom);
    p.FillRoundRect(group, iis::rounding::kFull, colors_.layer1);
    struct Btn { const wchar_t* icon; HotId id; bool on; };
    const Btn buttons[] = {{L"settings", HotId::Settings, false}, {L"lock", HotId::Lock, false},
                           {L"power_settings_new", HotId::Power, power_open_.target > 0.5f}};
    float x = group.left + 4.0f;
    for (const Btn& b : buttons) {
        const D2D1_RECT_F br = D2D1::RectF(x, r.top + 4.0f, x + bsize, r.bottom - 4.0f);
        if (b.on) p.FillRoundRect(br, iis::rounding::kFull, colors_.primary);
        else if (IsHover(b.id)) p.FillRoundRect(br, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(b.icon, MidX(br), Center(br), 20.0f, b.on ? colors_.on_primary : colors_.on_layer1, b.on ? 1.0f : 0.0f);
        AddHot(br, b.id);
        x += bsize + 4.0f;
    }
}

void SidebarRight::DrawPowerRow(Painter& p, D2D1_RECT_F r) {
    p.FillRoundRect(r, iis::rounding::kNormal, colors_.layer1);
    struct Act { const wchar_t* icon; const wchar_t* en; const wchar_t* es; };
    const Act acts[] = {{L"bedtime", L"Sleep", L"Suspender"}, {L"restart_alt", L"Restart", L"Reiniciar"},
                        {L"power_settings_new", L"Shut down", L"Apagar"}, {L"logout", L"Sign out", L"Salir"}};
    const float gap = 6.0f;
    const float bw = (r.right - r.left - 12.0f - gap * 3) / 4.0f;
    float x = r.left + 6.0f;
    const FontSpec f = Font(iis::font_size::kSmaller, 500.0f);
    for (int i = 0; i < 4; ++i) {
        const D2D1_RECT_F br = D2D1::RectF(x, r.top + 6.0f, x + bw, r.bottom - 6.0f);
        const bool danger = i == 2;
        p.FillRoundRect(br, iis::rounding::kSmall,
                        IsHover(HotId::PowerAction, i) ? (danger ? colors_.error : colors_.layer2_hover) : colors_.layer2);
        const ColorRgba fg = IsHover(HotId::PowerAction, i) && danger ? colors_.on_error : colors_.on_layer2;
        p.Icon(acts[i].icon, br.left + 18.0f, Center(br), 20.0f, fg);
        p.Text(T(acts[i].en, acts[i].es), D2D1::RectF(br.left + 32.0f, br.top, br.right - 4.0f, br.bottom), fg, f);
        AddHot(br, HotId::PowerAction, i);
        x += bw + gap;
    }
}

void SidebarRight::DrawSlider(Painter& p, D2D1_RECT_F track, float value, const wchar_t* icon, HotId id, int index) {
    value = std::clamp(value, 0.0f, 1.0f);
    // M3 Expressive slider: active and inactive tracks split by a slim handle that stays
    // inside the track at both ends.
    const float w = track.right - track.left;
    const float handle_x = track.left + 2.0f + (w - 4.0f) * value;
    const float gap = 5.0f;
    const float radius = (track.bottom - track.top) * 0.5f;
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
    p.FillRoundRect(r, iis::rounding::kNormal, colors_.layer1);
    float y = r.top + kSliderPadV;
    auto row = [&](SliderKind kind, float value, const wchar_t* icon) {
        const D2D1_RECT_F track = D2D1::RectF(r.left + 12.0f, y + 6.0f, r.right - 12.0f, y + kSliderRowH - 6.0f);
        const int k = static_cast<int>(kind);
        DrawSlider(p, track, drag_kind_ == k ? drag_value_ : value, icon, HotId::Slider, k);
        y += kSliderRowH + 2.0f;
    };
    if (bright_.available) row(SliderKind::Brightness, bright_.value, L"light_mode");
    if (audio_.has_output) row(SliderKind::Volume, audio_.volume, audio_.muted ? L"volume_off" : L"volume_up");
    if (audio_.has_input) row(SliderKind::Mic, audio_.mic_volume, audio_.mic_muted ? L"mic_off" : L"mic");
}

void SidebarRight::DrawToggles(Painter& p, D2D1_RECT_F r) {
    p.FillRoundRect(r, iis::rounding::kNormal, colors_.layer1);
    const float inner_w = r.right - r.left - kTileGap * 2;
    float y = r.top + kTileGap;

    struct Tile { const wchar_t* icon; std::wstring title; std::wstring status; bool on; bool enabled; };
    std::wstring wifi_status = !radio_.wifi_present ? T(L"Unavailable", L"No disponible")
                               : !radio_.wifi_on    ? T(L"Off", L"Desactivado")
                               : network_.wifi && !network_.ssid.empty() ? network_.ssid
                                                                         : T(L"Not connected", L"Sin conexión");
    const Tile wide[] = {
        {radio_.wifi_on ? L"wifi" : L"wifi_off", L"Wi-Fi", wifi_status, radio_.wifi_on, radio_.wifi_present},
        {radio_.bluetooth_on ? L"bluetooth" : L"bluetooth_disabled", L"Bluetooth",
         !radio_.bluetooth_present ? T(L"Unavailable", L"No disponible") : radio_.bluetooth_on ? T(L"On", L"Activado") : T(L"Off", L"Desactivado"),
         radio_.bluetooth_on, radio_.bluetooth_present},
    };
    const float wide_w = (inner_w - kTileGap) / 2.0f;
    for (int i = 0; i < 2; ++i) {
        const Tile& t = wide[i];
        const D2D1_RECT_F tr = D2D1::RectF(r.left + kTileGap + i * (wide_w + kTileGap), y, r.left + kTileGap + i * (wide_w + kTileGap) + wide_w, y + kTileH);
        p.PushOpacity(t.enabled ? 1.0f : 0.45f);
        const ColorRgba bg = t.on ? colors_.primary : colors_.layer2;
        p.FillRoundRect(tr, t.on ? iis::rounding::kNormal : iis::rounding::kFull, IsHover(HotId::Tile, i) ? bg.Mix(t.on ? colors_.on_primary : colors_.on_layer2, 0.9f) : bg);
        const ColorRgba fg = t.on ? colors_.on_primary : colors_.on_layer2;
        p.Icon(t.icon, tr.left + 26.0f, Center(tr), 22.0f, fg, t.on ? 1.0f : 0.0f);
        p.Text(t.title, D2D1::RectF(tr.left + 46.0f, tr.top + 8.0f, tr.right - 10.0f, Center(tr) + 1.0f), fg, Font(iis::font_size::kSmall, 600.0f));
        p.Text(t.status, D2D1::RectF(tr.left + 46.0f, Center(tr) - 1.0f, tr.right - 10.0f, tr.bottom - 8.0f), Over(fg, 0.8f), Font(iis::font_size::kSmaller));
        p.PopLayer();
        if (t.enabled) AddHot(tr, HotId::Tile, i);
    }
    y += kTileH + kTileGap;

    struct Small { const wchar_t* icon; bool on; };
    const Small smalls[] = {
        {audio_.muted ? L"volume_off" : L"volume_up", audio_.muted},
        {audio_.mic_muted ? L"mic_off" : L"mic", audio_.mic_muted},
        {L"coffee", keep_awake_},
        {L"dark_mode", bar_.IsDark()},
    };
    const float small_w = (inner_w - kTileGap * 3) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        const D2D1_RECT_F tr = D2D1::RectF(r.left + kTileGap + i * (small_w + kTileGap), y, r.left + kTileGap + i * (small_w + kTileGap) + small_w, y + kTileH);
        const ColorRgba bg = smalls[i].on ? colors_.primary : colors_.layer2;
        p.FillRoundRect(tr, smalls[i].on ? iis::rounding::kNormal : iis::rounding::kFull,
                        IsHover(HotId::Tile, i + 2) ? bg.Mix(smalls[i].on ? colors_.on_primary : colors_.on_layer2, 0.9f) : bg);
        p.Icon(smalls[i].icon, MidX(tr), Center(tr), 22.0f, smalls[i].on ? colors_.on_primary : colors_.on_layer2, smalls[i].on ? 1.0f : 0.0f);
        AddHot(tr, HotId::Tile, i + 2);
    }
}

void SidebarRight::DrawCenter(Painter& p, D2D1_RECT_F r) {
    p.FillRoundRect(r, iis::rounding::kNormal, colors_.layer1);
    // Segmented tabs
    const wchar_t* tabs[] = {T(L"Volume mixer", L"Mezclador"), T(L"Notifications", L"Notificaciones")};
    const float tab_h = 34.0f;
    const float tw = (r.right - r.left - 12.0f - 4.0f) / 2.0f;
    for (int i = 0; i < 2; ++i) {
        const D2D1_RECT_F tr = D2D1::RectF(r.left + 6.0f + i * (tw + 4.0f), r.top + 6.0f, r.left + 6.0f + i * (tw + 4.0f) + tw, r.top + 6.0f + tab_h);
        const bool cur = center_tab_ == i;
        if (cur) p.FillRoundRect(tr, iis::rounding::kFull, colors_.secondary_container);
        else if (IsHover(HotId::CenterTab, i)) p.FillRoundRect(tr, iis::rounding::kFull, colors_.layer1_hover);
        p.Text(tabs[i], tr, cur ? colors_.on_secondary_container : colors_.on_layer1, Font(iis::font_size::kSmall, 500.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(tr, HotId::CenterTab, i);
    }
    const D2D1_RECT_F body = D2D1::RectF(r.left + 6.0f, r.top + 6.0f + tab_h + 6.0f, r.right - 6.0f, r.bottom - 6.0f);
    list_rect_ = body;
    if (body.bottom - body.top < 20.0f) return;

    p.PushRoundMask(body, iis::rounding::kSmall);
    if (center_tab_ == 0) {
        const float content = mixer_.apps.size() * kMixerRowH;
        list_overflow_ = std::max(0.0f, content - (body.bottom - body.top));
        if (list_scroll_.target > list_overflow_) list_scroll_.SetTarget(list_overflow_);
        float y = body.top - list_scroll_.value;
        for (size_t i = 0; i < mixer_.apps.size(); ++i, y += kMixerRowH) {
            if (y + kMixerRowH < body.top || y > body.bottom) continue;
            const sys::MixerApp& app = mixer_.apps[i];
            D2D1_RECT_F row = D2D1::RectF(body.left, y, body.right, y + kMixerRowH);
            // ii's mixer: the app's icon on the left, name and slider beside it.
            const float icy = Center(row);
            if (ID2D1Bitmap1* bmp = MixerIcon(p.Ctx(), app)) {
                p.DrawBitmap(bmp, D2D1::RectF(row.left + 4.0f, icy - 16.0f, row.left + 36.0f, icy + 16.0f), app.muted ? 0.5f : 1.0f);
            } else {
                p.Icon(app.system ? L"notifications" : L"music_note", row.left + 20.0f, icy, 26.0f, colors_.subtext);
            }
            row.left += 42.0f;
            p.Text(app.name, D2D1::RectF(row.left + 6.0f, row.top + 2.0f, row.right - 6.0f, row.top + 22.0f), colors_.on_layer1,
                   Font(iis::font_size::kSmaller, 500.0f));
            const D2D1_RECT_F mute = D2D1::RectF(row.left + 2.0f, row.top + 24.0f, row.left + 30.0f, row.bottom - 4.0f);
            if (IsHover(HotId::MixerMute, static_cast<int>(i))) p.FillRoundRect(mute, iis::rounding::kFull, colors_.layer1_hover);
            p.Icon(app.muted ? L"volume_off" : L"volume_up", MidX(mute), Center(mute), 18.0f, app.muted ? colors_.error : colors_.subtext);
            AddHot(mute, HotId::MixerMute, static_cast<int>(i));
            const D2D1_RECT_F track = D2D1::RectF(row.left + 36.0f, row.top + 28.0f, row.right - 6.0f, row.bottom - 8.0f);
            const int key = 100 + static_cast<int>(i);
            const float val = drag_kind_ == key ? drag_value_ : app.volume;
            // Compact track: thin rounded bars, same colors as the big sliders.
            const float hx = track.left + (track.right - track.left) * std::clamp(val, 0.0f, 1.0f);
            p.FillRoundRect(D2D1::RectF(track.left, track.top + 4.0f, track.right, track.bottom - 4.0f), 6.0f, colors_.secondary_container);
            p.FillRoundRect(D2D1::RectF(track.left, track.top + 4.0f, std::max(track.left + 8.0f, hx), track.bottom - 4.0f), 6.0f,
                            app.muted ? colors_.subtext : colors_.primary);
            p.FillRoundRect(D2D1::RectF(hx - 2.0f, track.top, hx + 2.0f, track.bottom), 2.0f, app.muted ? colors_.subtext : colors_.primary);
            AddHot(track, HotId::MixerSlider, static_cast<int>(i));
        }
        if (mixer_.apps.empty()) {
            p.Icon(L"volume_off", MidX(body), Center(body) - 14.0f, 36.0f, colors_.subtext);
            p.Text(T(L"No apps are playing audio", L"Ninguna app está reproduciendo audio"),
                   D2D1::RectF(body.left, Center(body) + 10.0f, body.right, Center(body) + 34.0f), colors_.subtext,
                   Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    } else {
        list_overflow_ = 0.0f;
        p.Icon(L"notifications", MidX(body), Center(body) - 24.0f, 40.0f, colors_.subtext);
        auto layout = TypeEngine::Get().WrapLayout(
            T(L"No notifications here yet.\nReading Windows notifications needs Loom installed as a package; coming later.",
              L"Aún no hay notificaciones aquí.\nLeer las de Windows requiere instalar Loom como paquete; llegará después."),
            Font(iis::font_size::kSmaller), body.right - body.left - 30.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
        p.DrawLayout(layout.Get(), body.left + 15.0f, Center(body) + 4.0f, colors_.subtext);
    }
    p.PopLayer();
}

void SidebarRight::DrawBottom(Painter& p, D2D1_RECT_F r, bool collapsed) {
    p.FillRoundRect(r, iis::rounding::kNormal, colors_.layer1);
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
    const float rail_w = 52.0f;
    struct Tab { const wchar_t* icon; };
    const Tab tabs[] = {{L"calendar_month"}, {L"done_outline"}};
    float ty = r.top + 8.0f;
    for (int i = 0; i < 2; ++i) {
        const D2D1_RECT_F b = D2D1::RectF(r.left + 6.0f, ty, r.left + rail_w - 6.0f, ty + 40.0f);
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
    if (bottom_tab_ == 0) DrawCalendar(p, content);
    else DrawTodo(p, content);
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
    const D2D1_RECT_F title = D2D1::RectF(r.left, r.top, r.right - 80.0f, r.top + head_h);
    std::wstring month_name = FormatDate(first, L"MMMM yyyy");
    if (!month_name.empty()) month_name[0] = static_cast<wchar_t>(std::towupper(month_name[0]));
    if (IsHover(HotId::CalToday) && month_offset_ != 0) p.FillRoundRect(title, iis::rounding::kSmall, colors_.layer1_hover);
    p.Text(month_name, Inset(title, 8.0f, 0.0f), colors_.on_layer1, Font(iis::font_size::kLarge, 600.0f));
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
    p.PopLayer();
}

} // namespace loom::shell
