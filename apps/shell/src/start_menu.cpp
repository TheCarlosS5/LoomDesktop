#include "start_menu.h"
#include "seasonal.h"
#include "shell_layout.h"
#include "loom/core/activity.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/power.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"
#include "loom/sys/taskbar.h"

#define SECURITY_WIN32
#include <security.h>
#include <shellscalingapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <sstream>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kPanelW = 640.0f;
constexpr float kPad = 22.0f;
constexpr float kRadius = 28.0f;
constexpr float kSearchH = 46.0f;
constexpr float kHeaderH = 40.0f;
constexpr int kCols = 6;
constexpr int kGridRows = 4;
constexpr size_t kMaxPins = kCols * kGridRows;
constexpr float kCellH = 96.0f;
constexpr float kBodyH = kCellH * kGridRows;  // tallest body (all apps, or 4 rows of pins)
constexpr float kFooterH = 68.0f;
constexpr float kPanelH = kPad + kSearchH + 18.0f + kHeaderH + 6.0f + kBodyH + 14.0f + kFooterH;
constexpr float kDockSpace = 76.0f;  // room left for the dock under the menu
constexpr float kGridIcon = 35.0f;
constexpr float kListIcon = 28.0f;
constexpr float kRowH = 44.0f;
constexpr float kLetterH = 32.0f;
constexpr float kMenuItemH = 40.0f;
constexpr float kMenuW = 280.0f;

constexpr int kActPin = 100, kActAdmin = 101, kActPower = 200;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
std::wstring T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float CenterY(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float CenterX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

std::wstring UserDisplayName() {
    wchar_t buf[256]{};
    ULONG n = 256;
    if (GetUserNameExW(NameDisplay, buf, &n) && buf[0]) return buf;
    DWORD m = 256;
    if (GetUserNameW(buf, &m)) return buf;
    return L"";
}

bool IsPackaged(const std::wstring& id) { return id.find(L'!') != std::wstring::npos; }

} // namespace

StartMenu::StartMenu(Launcher& launcher) : launcher_(launcher) {}

bool StartMenu::Init(const iis::Colors& colors) {
    colors_ = colors;
    user_name_ = UserDisplayName();
    field_.SetFont(Font(iis::font_size::kSmall));
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    WindowOptions opts;
    opts.no_activate = false;
    return Create(L"LoomDesktop Start", 0, 0, 1, 1, dpi, opts);
}

void StartMenu::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void StartMenu::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((kPanelW + kElev * 2) * s));
    const int h = static_cast<int>(std::ceil((kPanelH + kElev * 2) * s));
    const int bottom = std::min<int>(mi.rcWork.bottom, mi.rcMonitor.bottom - static_cast<int>(std::lround(kDockSpace * s)));
    const int x = (mi.rcMonitor.left + mi.rcMonitor.right - w) / 2;
    if (g_flipped) {
        // Dock at the top: the menu opens under it.
        const int top = std::max<int>(mi.rcWork.top, mi.rcMonitor.top + static_cast<int>(std::lround(kDockSpace * s)));
        SetBounds(x, top - static_cast<int>(std::lround(kElev * s)), w, h);
        return;
    }
    SetBounds(x, bottom - h + static_cast<int>(std::lround(kElev * s)), w, h);
}

void StartMenu::Toggle() {
    open_ ? Dismiss() : Open();
}

void StartMenu::Open() {
    if (open_) return;
    open_ = true;
    explicit_close_ = 0;
    page_ = StartPage::Pinned;
    field_.SetText({});
    rows_.clear();
    recent_.clear();
    view_.Snap(0.0f);
    scroll_.Snap(0.0f);
    selected_ = -1;
    popup_open_ = false;
    hover_ = pressed_ = Hot{};
    Reposition();
    reveal_.SetTarget(1.0f);
    if (!loading_recent_) {
        loading_recent_ = true;
        launcher_.WithRecent([this](std::vector<sys::RecentDocument> docs) {
            loading_recent_ = false;
            if (!open_) return;
            recent_ = std::move(docs);
            if (page_ == StartPage::Files || page_ == StartPage::Search) RebuildRows();
        });
    }
    launcher_.WithApps([this](const std::vector<sys::CatalogApp>& apps) {
        SetApps(apps);
        if (!pins_loaded_) LoadPins();
        UpdateBodyHeight(!IsVisible() || reveal_.value < 0.05f);
        if (IsVisible()) RequestFrame();
    });
    UpdateBodyHeight(true);
    ShowActivated();
    RequestFrame();
    if (on_open_changed) on_open_changed(true);
}

void StartMenu::Dismiss() {
    if (!open_) return;
    open_ = false;
    explicit_close_ = GetTickCount64();
    popup_open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
    if (on_open_changed) on_open_changed(false);
}

void StartMenu::Recover() {
    // Avoid a global Escape (it could reach the user's next app). When
    // Windows resurfaces while closing, move focus off the overlay only.
    if (!open_ && explicit_close_ && GetTickCount64() - explicit_close_ < 400) {
        if (HWND desktop = GetShellWindow()) SetForegroundWindow(desktop);
    } else if (open_) {
        SetForegroundWindow(Hwnd());
        SetFocus(Hwnd());
    } else {
        Open();
    }
}

bool StartMenu::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &view_, &scroll_, &body_h_}) active |= s->Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        for (auto& [id, slot] : icons_) slot.bitmap.Reset();
        return false;
    }
    return active;
}

bool StartMenu::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    switch (msg) {
        case WM_CLOSE:
            Dismiss();  // Alt+F4 closes the menu; destroying the window would lose it for good
            result = 0;
            return true;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && open_) {
                Dismiss();
                explicit_close_ = 0;  // focus theft is not an intentional close
            }
            return false;
        default:
            return false;
    }
}

// --------------------------------------------------------------------------------------
// data

void StartMenu::SetApps(const std::vector<sys::CatalogApp>& apps) {
    apps_ = apps;
    std::sort(apps_.begin(), apps_.end(), [](const sys::CatalogApp& a, const sys::CatalogApp& b) { return a.folded < b.folded; });
    names_.clear();
    for (const auto& app : apps_) names_[app.id] = app.name;
    if (page_ == StartPage::Apps || page_ == StartPage::Search) RebuildRows();
}

std::wstring StartMenu::NameOf(const std::wstring& id) const {
    auto it = names_.find(id);
    return it == names_.end() ? std::wstring() : it->second;
}

void StartMenu::LoadPins() {
    if (apps_.empty()) return;
    pins_loaded_ = true;
    const std::wstring path = sys::LoomDataPath(L"start-pins.tsv");
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wistringstream in(sys::ReadTextFile(path));
        std::wstring line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            if (!line.empty()) pins_.push_back(line);
        }
        return;
    }
    // First run: what the Windows taskbar had pinned, the apps opened most from the search,
    // then a few of Windows' own (when installed).
    const auto add = [this](const std::wstring& id) {
        if (!id.empty() && names_.count(id) && !IsPinned(id) && pins_.size() < kMaxPins) pins_.push_back(id);
    };
    for (const sys::PinnedApp& pin : sys::ReadTaskbarPins()) {
        if (names_.count(pin.id)) {
            add(pin.id);
            continue;
        }
        const std::wstring folded = sys::FoldForSearch(pin.name);
        for (const sys::CatalogApp& app : apps_) {
            if (!folded.empty() && app.folded == folded) {
                add(app.id);
                break;
            }
        }
    }
    std::vector<std::pair<int, std::wstring>> used;
    for (const auto& [id, count] : launcher_.Usage()) used.emplace_back(count, id);
    std::sort(used.begin(), used.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [count, id] : used) {
        if (pins_.size() >= 12) break;
        add(id);
    }
    add(L"Microsoft.Windows.Explorer");
    for (const sys::CatalogApp& app : apps_) {
        if (app.id.find(L"immersivecontrolpanel") != std::wstring::npos) add(app.id);
    }
    for (const wchar_t* id : {L"Microsoft.WindowsStore_8wekyb3d8bbwe!App", L"Microsoft.WindowsTerminal_8wekyb3d8bbwe!App",
                              L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App", L"Microsoft.Windows.Photos_8wekyb3d8bbwe!App",
                              L"Microsoft.ScreenSketch_8wekyb3d8bbwe!App", L"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App"}) {
        add(id);
    }
    SavePins();
}

void StartMenu::SavePins() const {
    std::wstring out;
    for (const std::wstring& id : pins_) out += id + L"\n";
    sys::WriteTextFile(sys::LoomDataPath(L"start-pins.tsv"), out);
}

bool StartMenu::IsPinned(const std::wstring& id) const {
    return std::find(pins_.begin(), pins_.end(), id) != pins_.end();
}

void StartMenu::TogglePin(const std::wstring& id) {
    if (auto it = std::find(pins_.begin(), pins_.end(), id); it != pins_.end()) {
        pins_.erase(it);
    } else {
        pins_.push_back(id);
    }
    SavePins();
    selected_ = -1;
    UpdateBodyHeight(false);
    RequestFrame();
}

void StartMenu::UpdateBodyHeight(bool snap) {
    // The grid shows as many rows as the pins need (2 to 4); "All apps" uses the full height.
    const size_t n = VisiblePins().size();
    const int rows = std::clamp(static_cast<int>((n + kCols - 1) / kCols), 2, kGridRows);
    const float target = page_ != StartPage::Pinned ? kBodyH : kCellH * static_cast<float>(rows);
    if (snap) body_h_.Snap(target);
    else body_h_.SetTarget(target);
}

std::vector<std::wstring> StartMenu::VisiblePins() const {
    std::vector<std::wstring> out;
    for (const std::wstring& id : pins_) {
        if (out.size() >= kMaxPins) break;
        if (names_.count(id)) out.push_back(id);
    }
    return out;
}

void StartMenu::Launch(const std::wstring& id, bool admin) {
    if (id.empty()) return;
    Dismiss();
    launcher_.RecordUse(id);
    const std::wstring target = L"shell:AppsFolder\\" + id;
    if (admin) {
        SHELLEXECUTEINFOW sei{sizeof(sei)};
        sei.lpVerb = L"runas";
        sei.lpFile = target.c_str();
        sei.nShow = SW_SHOWNORMAL;
        loom::core::NoteLaunch();
        if (!ShellExecuteExW(&sei)) loom::core::LogWarn(L"Start: could not run as administrator: " + id);
        return;
    }
    sys::LaunchShell(target.c_str());
}

void StartMenu::RunFooter(int index) {
    switch (index) {
        case 0:
            Dismiss();
            if (on_loom_settings) on_loom_settings();
            break;
        case 1:
            Dismiss();
            sys::LaunchShell(L"explorer.exe");
            break;
        case 2:
            Dismiss();
            sys::LaunchShell(L"ms-settings:");
            break;
        case 3: {
            if (on_power_overlay) {
                Dismiss();
                on_power_overlay();
                break;
            }
            if (popup_open_ && popup_app_.empty()) {
                popup_open_ = false;
                break;
            }
            popup_items_ = {
                {L"lock", T(L"Lock", L"Bloquear"), kActPower + static_cast<int>(sys::PowerAction::Lock)},
                {L"bedtime", T(L"Sleep", L"Suspender"), kActPower + static_cast<int>(sys::PowerAction::Sleep)},
                {L"restart_alt", T(L"Restart", L"Reiniciar"), kActPower + static_cast<int>(sys::PowerAction::Restart)},
                {L"power_settings_new", T(L"Shut down", L"Apagar"), kActPower + static_cast<int>(sys::PowerAction::Shutdown)},
                {L"logout", T(L"Sign out", L"Cerrar sesión"), kActPower + static_cast<int>(sys::PowerAction::SignOut)},
            };
            popup_app_.clear();
            popup_open_ = true;
            break;
        }
        default:
            break;
    }
    RequestFrame();
}

void StartMenu::OpenContextMenu(const std::wstring& id, float x, float y) {
    if (id.empty()) return;
    popup_items_.clear();
    popup_items_.push_back({IsPinned(id) ? L"keep_off" : L"keep", IsPinned(id) ? T(L"Unpin from Start", L"Desanclar del Inicio")
                                                                             : T(L"Pin to Start", L"Anclar al Inicio"),
                            kActPin});
    if (!IsPackaged(id)) {
        popup_items_.push_back({L"admin_panel_settings", T(L"Run as administrator", L"Ejecutar como administrador"), kActAdmin});
    }
    popup_app_ = id;
    popup_anchor_ = D2D1::Point2F(x, y);
    popup_above_ = false;
    popup_open_ = true;
    RequestFrame();
}

void StartMenu::RunMenuItem(int action) {
    popup_open_ = false;
    if (action == kActPin) {
        TogglePin(popup_app_);
    } else if (action == kActAdmin) {
        Launch(popup_app_, true);
    } else if (action >= kActPower) {
        Dismiss();
        sys::RunPowerAction(static_cast<sys::PowerAction>(action - kActPower));
    }
    RequestFrame();
}

void StartMenu::RebuildRows() {
    // Keep a selection stable when the asynchronous catalog arrives between
    // key-down and Enter. Invalidate any pending mouse click on the old rows.
    auto rows = StartRows(page_, Spanish(), field_.Text(), apps_, recent_);
    int next = -1;
    if (selected_ >= 0 && static_cast<size_t>(selected_) < rows_.size()) {
        const auto& old = rows_[selected_];
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].kind == old.kind && rows[i].id == old.id) next = static_cast<int>(i);
        }
    }
    rows_ = std::move(rows);
    selected_ = next;
    if (page_ == StartPage::Search && selected_ < 0 && !rows_.empty()) selected_ = 0;
    hover_ = pressed_ = Hot{};
    scroll_.Snap(std::min(scroll_.target, std::max(0.0f, ListContentHeight() - kBodyH)));
    ScrollToSelection();
    RequestFrame();
}

void StartMenu::ShowPage(StartPage page) {
    page_ = page;
    if (page != StartPage::Search) field_.SetText({});
    view_.SetTarget(page == StartPage::Pinned ? 0.0f : 1.0f);
    UpdateBodyHeight(false);
    scroll_.Snap(0.0f);
    selected_ = -1;
    popup_open_ = false;
    if (page != StartPage::Pinned) RebuildRows();
    RequestFrame();
}

void StartMenu::ActivateRow(size_t index) {
    if (index >= rows_.size()) return;
    const auto row = rows_[index];
    switch (row.kind) {
        case StartKind::Heading: return;
        case StartKind::App: Launch(row.id); return;
        case StartKind::Loom: RunFooter(0); return;
        case StartKind::More:
            Dismiss();
            if (on_search) on_search(row.id);
            return;
        default:
            Dismiss();
            sys::LaunchShell(row.id.c_str());
    }
}

void StartMenu::SearchChanged() {
    auto text = field_.Text();
    if (text.size() > 256 || text.find_first_of(L"\r\n\t") != std::wstring::npos) {
        text = text.substr(0, std::min<size_t>(256, text.find_first_of(L"\r\n\t")));
        field_.SetText(text);
    }
    if (!text.empty() && std::wstring_view(L"=?$/>").find(text[0]) != std::wstring_view::npos) {
        Dismiss();
        if (on_search) on_search(text);
        return;
    }
    ShowPage(text.empty() ? StartPage::Pinned : StartPage::Search);
}

// --------------------------------------------------------------------------------------
// icons (pixels come from the launcher's catalog; bitmaps are this window's)

void StartMenu::EnsureIcon(const std::wstring& id) {
    IconSlot& slot = icons_[id];
    if (slot.requested) return;
    slot.requested = true;
    launcher_.LoadAppIcon(id, [this, id](std::shared_ptr<const sys::IconPixels> icon) {
        IconSlot& s = icons_[id];
        s.pixels = std::move(icon);
        s.bitmap.Reset();
        if (IsVisible()) RequestFrame();
    });
}

ID2D1Bitmap1* StartMenu::IconBitmap(ID2D1DeviceContext5* ctx, const std::wstring& id) {
    EnsureIcon(id);
    IconSlot& slot = icons_[id];
    if (!slot.pixels || slot.pixels->width <= 0) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (!slot.bitmap || slot.generation != gen) {
        slot.bitmap.Reset();
        slot.generation = gen;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(slot.pixels->width), static_cast<UINT32>(slot.pixels->height));
        ctx->CreateBitmap(size, slot.pixels->color.data(), size.width * 4, props, &slot.bitmap);
    }
    return slot.bitmap.Get();
}

// --------------------------------------------------------------------------------------
// input

const StartMenu::Hot* StartMenu::HitTest(float x, float y) const {
    // Last drawn wins (the popup sits on top).
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void StartMenu::OnPointerMove(float x, float y) {
    if (pressed_.id == HotId::Search && page_ == StartPage::Search) {
        field_.OnPointerDrag(x, y);
        RequestFrame();
    }
    const Hot* h = HitTest(x, y);
    const Hot next = h ? *h : Hot{};
    if (next.id != hover_.id || next.index != hover_.index) {
        hover_ = next;
        RequestFrame();
    }
}

void StartMenu::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void StartMenu::OnPointerDown(PointerButton button, float x, float y) {
    const Hot* h = HitTest(x, y);
    pressed_ = h ? *h : Hot{};
    if (button == PointerButton::Left && h && h->id == HotId::Search && !popup_open_) {
        if (page_ == StartPage::Search) field_.OnPointerDown(x, y);
        else ShowPage(StartPage::Search);
    }
    if (button == PointerButton::Right && h) {
        const std::vector<std::wstring> pins = VisiblePins();
        if (h->id == HotId::Pinned && static_cast<size_t>(h->index) < pins.size()) {
            OpenContextMenu(pins[static_cast<size_t>(h->index)], x, y);
        } else if (h->id == HotId::AppRow && static_cast<size_t>(h->index) < rows_.size() &&
                   rows_[h->index].kind == StartKind::App) {
            OpenContextMenu(rows_[static_cast<size_t>(h->index)].id, x, y);
        }
        pressed_ = Hot{};
    }
    RequestFrame();
}

void StartMenu::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const Hot* h = HitTest(x, y);
    const Hot hit = h ? *h : Hot{};
    const bool same = hit.id == pressed_.id && hit.index == pressed_.index;
    pressed_ = Hot{};
    RequestFrame();
    if (hit.id == HotId::None) {
        Dismiss();  // the transparent margin around the panel
        return;
    }
    if (!same) return;
    if (popup_open_ && hit.id != HotId::MenuItem && !(hit.id == HotId::Footer && hit.index == 3)) {
        popup_open_ = false;  // a click elsewhere only closes the popup
        return;
    }
    switch (hit.id) {
        case HotId::Page:
            ShowPage(static_cast<StartPage>(hit.index));
            break;
        case HotId::Pinned: {
            const std::vector<std::wstring> pins = VisiblePins();
            if (static_cast<size_t>(hit.index) < pins.size()) Launch(pins[static_cast<size_t>(hit.index)]);
            break;
        }
        case HotId::AppRow:
            ActivateRow(static_cast<size_t>(hit.index));
            break;
        case HotId::Footer:
            RunFooter(hit.index);
            break;
        case HotId::MenuItem:
            if (static_cast<size_t>(hit.index) < popup_items_.size()) RunMenuItem(popup_items_[static_cast<size_t>(hit.index)].action);
            break;
        default:
            break;
    }
}

float StartMenu::ListContentHeight() const {
    float h = 6.0f;
    for (const StartRow& r : rows_) h += r.Heading() ? kLetterH : kRowH;
    return h + 6.0f;
}

void StartMenu::OnWheel(float delta, float x, float y) {
    if (page_ == StartPage::Pinned || !Contains(body_, x, y)) return;
    const float max_scroll = std::max(0.0f, ListContentHeight() - kBodyH);
    scroll_.SetTarget(std::clamp(scroll_.target - delta * 90.0f, 0.0f, max_scroll));
    RequestFrame();
}

void StartMenu::MoveSelection(int dx, int dy) {
    if (page_ == StartPage::Pinned) {
        const int n = static_cast<int>(VisiblePins().size());
        if (n == 0) return;
        if (selected_ < 0) {
            selected_ = 0;
        } else {
            selected_ = std::clamp(selected_ + dx + dy * kCols, 0, n - 1);
        }
    } else {
        const int n = static_cast<int>(rows_.size());
        if (n == 0 || dy == 0) return;
        int i = selected_ < 0 ? -1 : selected_;
        do {
            i += dy > 0 ? 1 : -1;
        } while (i >= 0 && i < n && rows_[static_cast<size_t>(i)].Heading());
        if (i >= 0 && i < n) selected_ = i;
        else if (selected_ < 0 && dy > 0) selected_ = std::min(1, n - 1);
        ScrollToSelection();
    }
    RequestFrame();
}

void StartMenu::ScrollToSelection() {
    if (page_ == StartPage::Pinned || selected_ < 0) return;
    float y = 6.0f;
    for (int i = 0; i < selected_ && static_cast<size_t>(i) < rows_.size(); ++i) y += rows_[static_cast<size_t>(i)].Heading() ? kLetterH : kRowH;
    const float max_scroll = std::max(0.0f, ListContentHeight() - kBodyH);
    float target = scroll_.target;
    if (y - kLetterH < target) target = y - kLetterH;
    if (y + kRowH > target + kBodyH) target = y + kRowH - kBodyH;
    scroll_.SetTarget(std::clamp(target, 0.0f, max_scroll));
}

void StartMenu::OnKeyDown(UINT vk) {
    if (!open_) return;
    if (popup_open_ && vk != VK_ESCAPE) return;
    if (page_ != StartPage::Search && vk == 'V' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
        if (field_.OnKeyDown(vk) == TextField::Action::Changed) SearchChanged();
        RequestFrame();
        return;
    }
    if (page_ == StartPage::Search && vk != VK_UP && vk != VK_DOWN && vk != VK_RETURN && vk != VK_ESCAPE && vk != VK_TAB) {
        if (field_.OnKeyDown(vk) == TextField::Action::Changed) SearchChanged();
        RequestFrame();
        return;
    }
    switch (vk) {
        case VK_ESCAPE:
            if (popup_open_) popup_open_ = false;
            else if (page_ != StartPage::Pinned) ShowPage(StartPage::Pinned);
            else Dismiss();
            break;
        case VK_TAB: {
            if (popup_open_) break;
            const int step = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
            if (page_ == StartPage::Search) ShowPage(StartPage::Pinned);
            else ShowPage(static_cast<StartPage>((static_cast<int>(page_) + step + 4) % 4));
            break;
        }
        case VK_LEFT: MoveSelection(-1, 0); break;
        case VK_RIGHT: MoveSelection(1, 0); break;
        case VK_UP: MoveSelection(0, -1); break;
        case VK_DOWN: MoveSelection(0, 1); break;
        case VK_RETURN:
            if (selected_ >= 0) {
                if (page_ == StartPage::Pinned) {
                    const std::vector<std::wstring> pins = VisiblePins();
                    if (static_cast<size_t>(selected_) < pins.size()) Launch(pins[static_cast<size_t>(selected_)]);
                } else if (static_cast<size_t>(selected_) < rows_.size()) {
                    ActivateRow(static_cast<size_t>(selected_));
                }
            }
            break;
        default:
            break;
    }
    RequestFrame();
}

void StartMenu::OnChar(wchar_t ch) {
    if (!open_ || popup_open_ || ch == L'\r' || ch == L'\n' || ch == L'\t' || ch == 27) return;
    if (field_.OnChar(ch) == TextField::Action::Changed) SearchChanged();
    RequestFrame();
}

// --------------------------------------------------------------------------------------
// drawing

void StartMenu::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float dy = 28.0f * (1.0f - v);
    // Anchored at the bottom (above the dock); the top follows the body's height.
    const float body_h = std::max(kCellH, body_h_.value);
    const float panel_h = kPanelH - kBodyH + body_h;
    // With the dock on top (Windows Glass) it hangs from the top and slides down instead.
    panel_ = g_flipped ? D2D1::RectF(kElev, kElev - dy, w - kElev, kElev + panel_h - dy)
                       : D2D1::RectF(kElev, h - kElev - panel_h + dy, w - kElev, h - kElev + dy);

    p.PushOpacity(std::min(1.0f, v * 1.4f));
    const float rad = macos_mode_ ? 24.0f : kRadius;
    if (macos_mode_) {
        p.GlassPanel(panel_, rad, colors_.layer0, dark_, 0.91f, true);
    } else {
        p.Shadow(panel_, rad, ColorRgba{0, 0, 0, 0.45f});
        p.FillRoundRect(panel_, rad, SurfaceFill(colors_.layer0));
    }
    hots_.push_back({panel_, HotId::Panel, 0});

    // ---- Search pill: typing anywhere searches too.
    const D2D1_RECT_F search = D2D1::RectF(panel_.left + kPad, panel_.top + kPad, panel_.right - kPad, panel_.top + kPad + kSearchH);
    const bool search_hover = hover_.id == HotId::Search;
    if (macos_mode_) {
        p.FillRoundRect(search, 14.0f, ColorRgba{1.0f, 1.0f, 1.0f, search_hover ? (dark_ ? 0.14f : 0.65f) : (dark_ ? 0.08f : 0.48f)});
        p.StrokeRoundRect(search, 14.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.16f : 0.65f}, 1.0f);
    } else {
        p.FillRoundRect(search, kSearchH * 0.5f, SurfaceFill(search_hover ? colors_.layer1_hover : colors_.layer1));
    }
    p.Icon(L"search", search.left + 26.0f, CenterY(search), 24.0f, colors_.on_layer1);
    const float sy = CenterY(search);
    field_.Render(p, D2D1::RectF(search.left + 50.0f, sy - 11.0f, search.right - 20.0f, sy + 11.0f),
                  colors_.on_layer1, colors_.subtext, colors_.primary.WithAlpha(0.35f), colors_.primary,
                  T(L"Search apps, recent files and settings", L"Buscar aplicaciones, archivos recientes y ajustes"),
                  page_ == StartPage::Search);
    hots_.push_back({search, HotId::Search, 0});

    const float hy = search.bottom + 18.0f;
    const D2D1_RECT_F header = D2D1::RectF(panel_.left + kPad, hy, panel_.right - kPad, hy + kHeaderH);
    const auto title = [](StartPage page) {
        switch (page) {
            case StartPage::Apps: return T(L"All apps", L"Todas las apps");
            case StartPage::Files: return T(L"Files", L"Archivos");
            case StartPage::System: return T(L"System", L"Sistema");
            case StartPage::Search: return T(L"Results", L"Resultados");
            default: return T(L"Pinned", L"Anclados");
        }
    };
    float right = header.right;
    const auto button = [&](StartPage target, const wchar_t* icon) {
        const auto label = target == StartPage::Pinned ? T(L"Back", L"Atrás") : title(target);
        const FontSpec f = Font(iis::font_size::kSmall, 500.0f);
        const float bw = std::min(146.0f, Painter::TextWidth(label, f) * 1.05f + 46.0f);
        const D2D1_RECT_F b = D2D1::RectF(right - bw, CenterY(header) - 17.0f, right, CenterY(header) + 17.0f);
        const bool hover = hover_.id == HotId::Page && hover_.index == static_cast<int>(target);
        p.FillRoundRect(b, 17.0f, hover ? colors_.layer2_hover : colors_.layer2);
        p.Icon(icon, b.left + 18.0f, CenterY(b), 19.0f, colors_.on_layer2);
        p.Text(label, D2D1::RectF(b.left + 32.0f, b.top, b.right - 8.0f, b.bottom), colors_.on_layer2, f);
        hots_.push_back({b, HotId::Page, static_cast<int>(target)});
        right = b.left - 7.0f;
    };
    if (page_ == StartPage::Pinned) {
        button(StartPage::Apps, L"apps");
        button(StartPage::System, L"tune");
        button(StartPage::Files, L"folder");
    } else {
        button(StartPage::Pinned, L"chevron_left");
    }
    p.Text(title(page_), D2D1::RectF(header.left + 6.0f, header.top, right, header.bottom),
           colors_.on_layer0, Font(iis::font_size::kLarger, 600.0f));

    // ---- Body: pinned grid and the alphabetical list slide past each other.
    body_ = D2D1::RectF(panel_.left + kPad - 6.0f, header.bottom + 6.0f, panel_.right - kPad + 6.0f, header.bottom + 6.0f + body_h);
    p.PushRoundMask(body_, 0.0f);
    DrawGrid(p, ctx);
    DrawList(p, ctx);
    p.PopLayer();

    DrawFooter(p);
    if (popup_open_) DrawPopup(p);
    if (!macos_mode_) p.StrokeRoundRect(panel_, rad, colors_.layer0_border, 1.0f);
    p.PopLayer();
}

void StartMenu::DrawGrid(Painter& p, ID2D1DeviceContext5* ctx) {
    const float t = std::clamp(view_.value, 0.0f, 1.0f);
    if (t >= 0.999f) return;
    const float off = -60.0f * t;
    p.PushOpacity(1.0f - t);
    const std::vector<std::wstring> pins = VisiblePins();
    if (pins.empty()) {
        const std::wstring msg = apps_.empty() ? T(L"Loading apps...", L"Cargando apps...")
                                               : T(L"Right-click an app in \"All apps\" to pin it here",
                                                   L"Haz clic derecho en una app de «Todas las apps» para anclarla aquí");
        p.Text(msg, D2D1::RectF(body_.left + off, body_.top, body_.right + off, body_.top + 120.0f), colors_.subtext,
               Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    const float cell_w = (body_.right - body_.left) / static_cast<float>(kCols);
    for (size_t i = 0; i < pins.size(); ++i) {
        const int col = static_cast<int>(i) % kCols, row = static_cast<int>(i) / kCols;
        const D2D1_RECT_F cell = Inset(D2D1::RectF(body_.left + off + cell_w * col, body_.top + kCellH * row,
                                                   body_.left + off + cell_w * (col + 1), body_.top + kCellH * (row + 1)),
                                       3.0f, 3.0f);
        const bool hover = hover_.id == HotId::Pinned && hover_.index == static_cast<int>(i);
        const bool pressed = pressed_.id == HotId::Pinned && pressed_.index == static_cast<int>(i);
        const bool selected = selected_ == static_cast<int>(i);
        if (selected) p.FillRoundRect(cell, iis::rounding::kNormal, colors_.primary_container);
        else if (pressed) p.FillRoundRect(cell, iis::rounding::kNormal, colors_.layer2);
        else if (hover) p.FillRoundRect(cell, iis::rounding::kNormal, colors_.layer1_hover);
        const float cx = CenterX(cell);
        const float icon_top = cell.top + 14.0f;
        if (ID2D1Bitmap1* bmp = IconBitmap(ctx, pins[i])) {
            p.DrawBitmap(bmp, D2D1::RectF(cx - kGridIcon * 0.5f, icon_top, cx + kGridIcon * 0.5f, icon_top + kGridIcon));
        } else {
            p.Icon(L"apps", cx, icon_top + kGridIcon * 0.5f, 28.0f, colors_.subtext);
        }
        p.Text(NameOf(pins[i]), D2D1::RectF(cell.left + 4.0f, icon_top + kGridIcon + 6.0f, cell.right - 4.0f, cell.bottom - 6.0f),
               selected ? colors_.on_primary_container : colors_.on_layer0, Font(iis::font_size::kSmaller), DWRITE_TEXT_ALIGNMENT_CENTER);
        if (t < 0.5f) hots_.push_back({cell, HotId::Pinned, static_cast<int>(i)});
    }
    p.PopLayer();
}

void StartMenu::DrawList(Painter& p, ID2D1DeviceContext5* ctx) {
    const float t = std::clamp(view_.value, 0.0f, 1.0f);
    if (t <= 0.001f) return;
    const float off = 60.0f * (1.0f - t);
    p.PushOpacity(t);
    float y = body_.top + 6.0f - scroll_.value;
    for (size_t i = 0; i < rows_.size(); ++i) {
        const StartRow& r = rows_[i];
        const float h = r.Heading() ? kLetterH : kRowH;
        if (y + h < body_.top || y > body_.bottom) {
            y += h;
            continue;
        }
        const D2D1_RECT_F row = D2D1::RectF(body_.left + 6.0f + off, y, body_.right - 14.0f + off, y + h);
        if (r.Heading()) {
            p.Text(r.text, D2D1::RectF(row.left + 12.0f, row.top + 4.0f, row.right, row.bottom), colors_.primary,
                   Font(iis::font_size::kSmall, 700.0f));
        } else {
            const bool hover = hover_.id == HotId::AppRow && hover_.index == static_cast<int>(i);
            const bool pressed = pressed_.id == HotId::AppRow && pressed_.index == static_cast<int>(i);
            const bool selected = selected_ == static_cast<int>(i);
            if (selected) p.FillRoundRect(row, iis::rounding::kNormal, colors_.primary_container);
            else if (pressed) p.FillRoundRect(row, iis::rounding::kNormal, colors_.layer2);
            else if (hover) p.FillRoundRect(row, iis::rounding::kNormal, colors_.layer1_hover);
            const float cy = CenterY(row);
            if (ID2D1Bitmap1* bmp = r.kind == StartKind::App ? IconBitmap(ctx, r.id) : nullptr) {
                p.DrawBitmap(bmp, D2D1::RectF(row.left + 12.0f, cy - kListIcon * 0.5f, row.left + 12.0f + kListIcon, cy + kListIcon * 0.5f));
            } else {
                p.Icon(r.icon, row.left + 12.0f + kListIcon * 0.5f, cy, 24.0f, colors_.subtext);
            }
            const bool detail = page_ == StartPage::Search && r.kind != StartKind::More;
            if (detail) {
                const auto label = r.kind == StartKind::App ? T(L"App", L"Aplicación")
                                 : r.kind == StartKind::Folder ? T(L"Folder", L"Carpeta")
                                 : r.kind == StartKind::Document ? T(L"Recent", L"Reciente") : T(L"Settings", L"Ajustes");
                p.Text(label, D2D1::RectF(row.right - 108.0f, row.top, row.right - 12.0f, row.bottom),
                       selected ? colors_.on_primary_container : colors_.subtext, Font(iis::font_size::kSmaller),
                       DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
            p.Text(r.text, D2D1::RectF(row.left + 54.0f, row.top, row.right - (detail ? 118.0f : 10.0f), row.bottom),
                   selected ? colors_.on_primary_container : colors_.on_layer0, Font(iis::font_size::kSmall));
            if (t > 0.5f) {
                const D2D1_RECT_F hit = D2D1::RectF(row.left, std::max(row.top, body_.top), row.right, std::min(row.bottom, body_.bottom));
                if (hit.bottom > hit.top) hots_.push_back({hit, HotId::AppRow, static_cast<int>(i)});
            }
        }
        y += h;
    }
    // Scroll indicator
    const float content = ListContentHeight();
    if (content > kBodyH) {
        const float track = kBodyH - 16.0f;
        const float thumb = std::max(30.0f, track * kBodyH / content);
        const float pos = (track - thumb) * std::clamp(scroll_.value / (content - kBodyH), 0.0f, 1.0f);
        const D2D1_RECT_F bar = D2D1::RectF(body_.right - 7.0f, body_.top + 8.0f + pos, body_.right - 3.0f, body_.top + 8.0f + pos + thumb);
        p.FillRoundRect(bar, 2.0f, colors_.subtext.WithAlpha(0.5f));
    }
    p.PopLayer();
}

void StartMenu::DrawFooter(Painter& p) {
    const D2D1_RECT_F foot = D2D1::RectF(panel_.left, panel_.bottom - kFooterH, panel_.right, panel_.bottom);
    p.FillRect(D2D1::RectF(foot.left + kPad, foot.top, foot.right - kPad, foot.top + 1.0f), colors_.outline_variant);
    const float cy = CenterY(foot);

    // The user: initial in a circle (ii's avatar placeholder) and the display name.
    const float ax = foot.left + kPad + 20.0f;
    p.FillCircle(ax, cy, 20.0f, colors_.primary_container);
    const std::wstring initial = user_name_.empty() ? L"" : std::wstring(1, static_cast<wchar_t>(std::towupper(user_name_[0])));
    if (initial.empty()) p.Icon(L"person", ax, cy, 24.0f, colors_.on_primary_container);
    else p.Text(initial, D2D1::RectF(ax - 20.0f, cy - 20.0f, ax + 20.0f, cy + 20.0f), colors_.on_primary_container,
                Font(iis::font_size::kLarge, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    if (christmas_) DrawSantaHat(p, ax - 4.0f, cy - 12.0f, 26.0f, -18.0f);
    p.Text(user_name_, D2D1::RectF(ax + 32.0f, foot.top, foot.right - 230.0f, foot.bottom), colors_.on_layer0,
           Font(iis::font_size::kSmall, 500.0f));

    // Loom settings, File Explorer, Windows settings, power.
    const wchar_t* icons[] = {L"palette", L"folder", L"settings", L"power_settings_new"};
    float x = foot.right - kPad - 20.0f - 3 * 48.0f;
    for (int i = 0; i < 4; ++i, x += 48.0f) {
        const D2D1_RECT_F b = D2D1::RectF(x - 20.0f, cy - 20.0f, x + 20.0f, cy + 20.0f);
        const bool active = i == 3 && popup_open_ && popup_app_.empty();
        if (active) p.FillCircle(x, cy, 20.0f, colors_.primary_container);
        else if (hover_.id == HotId::Footer && hover_.index == i) p.FillCircle(x, cy, 20.0f, colors_.layer1_hover);
        p.Icon(icons[i], x, cy, 22.0f, active ? colors_.on_primary_container : colors_.on_layer0);
        hots_.push_back({b, HotId::Footer, i});
        if (i == 3) popup_anchor_ = popup_app_.empty() ? D2D1::Point2F(b.right, b.top) : popup_anchor_;
    }
    if (popup_app_.empty()) popup_above_ = true;
}

void StartMenu::DrawPopup(Painter& p) {
    const float h = 8.0f + kMenuItemH * static_cast<float>(popup_items_.size()) + 8.0f;
    float left = popup_above_ ? popup_anchor_.x - kMenuW : popup_anchor_.x;
    float top = popup_above_ ? popup_anchor_.y - 8.0f - h : popup_anchor_.y;
    left = std::clamp(left, panel_.left + 8.0f, panel_.right - 8.0f - kMenuW);
    top = std::clamp(top, panel_.top + 8.0f, panel_.bottom - 8.0f - h);
    const D2D1_RECT_F card = D2D1::RectF(left, top, left + kMenuW, top + h);
    p.Shadow(card, iis::rounding::kNormal, ColorRgba{0, 0, 0, 0.35f});
    p.FillRoundRect(card, iis::rounding::kNormal, colors_.layer2);
    hots_.push_back({card, HotId::Panel, 0});  // swallow clicks between items
    for (size_t i = 0; i < popup_items_.size(); ++i) {
        const D2D1_RECT_F item = D2D1::RectF(card.left + 6.0f, card.top + 8.0f + kMenuItemH * i, card.right - 6.0f,
                                             card.top + 8.0f + kMenuItemH * (i + 1));
        if (hover_.id == HotId::MenuItem && hover_.index == static_cast<int>(i)) {
            p.FillRoundRect(item, iis::rounding::kSmall, colors_.layer2_hover);
        }
        p.Icon(popup_items_[i].icon, item.left + 20.0f, CenterY(item), 20.0f, colors_.on_layer2);
        p.Text(popup_items_[i].label, D2D1::RectF(item.left + 42.0f, item.top, item.right - 8.0f, item.bottom), colors_.on_layer2,
               Font(iis::font_size::kSmall));
        hots_.push_back({item, HotId::MenuItem, static_cast<int>(i)});
    }
}

} // namespace loom::shell
