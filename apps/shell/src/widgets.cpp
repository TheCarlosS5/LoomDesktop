#include "widgets.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/secrets.h"

#include <shellscalingapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <shobjidl.h>

#include <algorithm>
#include <climits>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;
using loom::core::Json;
using loom::core::JsonQuote;

namespace {

constexpr float kMargin = 22.0f;  // shadow + edit chrome around the content (DIP)
constexpr UINT_PTR kClockTimer = 1, kMusicTimer = 2, kPhotoTimer = 3;
const UINT kCustomizeMsg = RegisterWindowMessageW(L"LoomDesktop.Customize");

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

const char* TypeName(WidgetType t) {
    switch (t) {
        case WidgetType::Clock: return "clock";
        case WidgetType::Photo: return "photo";
        case WidgetType::Resources: return "resources";
        case WidgetType::Music: return "music";
    }
    return "clock";
}

int StyleCount(WidgetType t) {
    switch (t) {
        case WidgetType::Clock: return 4;
        case WidgetType::Photo: return 3;
        case WidgetType::Resources: return 2;
        case WidgetType::Music: return 2;
    }
    return 1;
}

UINT PrimaryDpi() {
    UINT dpi = 96, dpi_y = 96;
    GetDpiForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), MDT_EFFECTIVE_DPI, &dpi, &dpi_y);
    return dpi;
}

RECT WorkArea() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    return mi.rcWork;
}

/// The top-level window that holds the desktop icons (Progman, or the WorkerW that took them).
HWND DesktopHost() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {
            if (FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr)) {
                *reinterpret_cast<HWND*>(lp) = w;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found ? found : FindWindowW(L"Progman", nullptr);
}

std::wstring ExePath() {
    wchar_t path[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return path;
}

} // namespace

// ======================================================================================
// WidgetWindow

WidgetWindow::WidgetWindow(DesktopWidgets& owner, WidgetConfig cfg) : config(std::move(cfg)), owner_(owner) {}

bool WidgetWindow::Init(UINT dpi) {
    WindowOptions opts;
    opts.topmost = false;
    opts.no_activate = true;
    if (!Create(L"LoomDesktop Widget", 0, 0, 1, 1, dpi, opts)) return false;
    if (config.type == WidgetType::Photo) ReloadPhoto();
    Place();
    Show();
    owner_.PinToDesktop(Hwnd());
    UpdateTimer();
    return true;
}

D2D1_SIZE_F WidgetWindow::ContentSize() const {
    const bool lyrics = owner_.LyricsEnabled();
    switch (config.type) {
        case WidgetType::Clock: {
            static const D2D1_SIZE_F sizes[] = {{400, 190}, {270, 300}, {250, 296}, {236, 280}};
            return sizes[std::clamp(config.style, 0, 3)];
        }
        case WidgetType::Photo:
            return config.style == 2 ? D2D1::SizeF(360, 240) : D2D1::SizeF(240, 240);
        case WidgetType::Resources:
            return config.style == 1 ? D2D1::SizeF(320, 176) : D2D1::SizeF(360, 156);
        case WidgetType::Music:
            return config.style == 1 ? D2D1::SizeF(300, lyrics ? 500 : 440) : D2D1::SizeF(420, lyrics ? 244 : 180);
    }
    return D2D1::SizeF(200, 200);
}

void WidgetWindow::Place() {
    const float s = DpiScale();
    const D2D1_SIZE_F size = ContentSize();
    const int m = static_cast<int>(std::lround(kMargin * s));
    const int w = static_cast<int>(std::ceil(size.width * s)) + m * 2;
    const int h = static_cast<int>(std::ceil(size.height * s)) + m * 2;
    const RECT work = WorkArea();
    if (config.x == INT_MIN) {
        // New: top right of the screen, clear of the desktop icons on the left.
        config.x = work.right - (w - m) - static_cast<int>(60 * s);
        config.y = work.top + static_cast<int>(70 * s);
    }
    // Keep at least part of it on screen (the resolution may have changed).
    // Whole on screen (a wider style, or a smaller resolution, never leaves it hanging off an edge).
    config.x = std::max(static_cast<int>(work.left), std::min(config.x, static_cast<int>(work.right) - (w - 2 * m)));
    config.y = std::max(static_cast<int>(work.top), std::min(config.y, static_cast<int>(work.bottom) - (h - 2 * m)));
    SetBounds(config.x - m, config.y - m, w, h);
}

void WidgetWindow::SetEditing(bool editing) {
    editing_ = editing;
    edit_reveal_.SetTarget(editing ? 1.0f : 0.0f);
    // While arranging they float over the apps; afterwards they go back to the desktop.
    SetWindowPos(Hwnd(), editing ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!editing) owner_.PinToDesktop(Hwnd());
    RequestFrame();
}

void WidgetWindow::ReloadPhoto() {
    photo_.reset();
    photo_bitmaps_.clear();
    photo_frame_ = 0;
    if (!config.path.empty()) photo_ = sys::DecodeAnimation(config.path, 900, 900, 300);
    UpdateTimer();
    RequestFrame();
}

void WidgetWindow::UpdateTimer() {
    switch (config.type) {
        case WidgetType::Clock:
            if (config.style >= 2) {
                SetTimer(Hwnd(), kClockTimer, 1000, nullptr);  // analog: the seconds move
            } else {
                SYSTEMTIME now{};
                GetLocalTime(&now);
                SetTimer(Hwnd(), kClockTimer, (60 - now.wSecond) * 1000 - now.wMilliseconds + 20, nullptr);
            }
            break;
        case WidgetType::Music:
            if (owner_.Media().playing) SetTimer(Hwnd(), kMusicTimer, 250, nullptr);
            else KillTimer(Hwnd(), kMusicTimer);
            break;
        case WidgetType::Photo:
            if (photo_ && photo_->frames.size() > 1) {
                SetTimer(Hwnd(), kPhotoTimer, static_cast<UINT>(photo_->delays_ms[photo_frame_]), nullptr);
            } else {
                KillTimer(Hwnd(), kPhotoTimer);
            }
            break;
        default:
            break;
    }
}

void WidgetWindow::OnTimer(UINT_PTR id) {
    if (id == kPhotoTimer && photo_ && !photo_->frames.empty()) photo_frame_ = (photo_frame_ + 1) % photo_->frames.size();
    if (id == kClockTimer || id == kPhotoTimer) UpdateTimer();
    RequestFrame();
}

bool WidgetWindow::OnTick(float dt) {
    return edit_reveal_.Step(dt);
}

bool WidgetWindow::OnMessage(UINT msg, WPARAM, LPARAM lp, LRESULT&) {
    if (msg == WM_WINDOWPOSCHANGING && !editing_) {
        // Stay on the desktop: whatever raises the window, it goes back just above the icons.
        auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
        if (!(pos->flags & SWP_NOZORDER)) {
            const HWND host = DesktopHost();
            const HWND above = host ? GetWindow(host, GW_HWNDPREV) : nullptr;
            if (above == Hwnd() || !host) pos->flags |= SWP_NOZORDER;
            else pos->hwndInsertAfter = above ? above : HWND_TOP;
        }
    }
    if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) Place();
    return false;
}

WidgetWindow::Hot WidgetWindow::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return it->id;
    }
    return Hot::None;
}

void WidgetWindow::OnPointerMove(float x, float y) {
    if (dragging_) {
        POINT pt;
        GetCursorPos(&pt);
        SetWindowPos(Hwnd(), nullptr, origin_.x + pt.x - drag_start_.x, origin_.y + pt.y - drag_start_.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    const Hot h = HitTest(x, y);
    if (h != hover_) {
        hover_ = h;
        RequestFrame();
    }
}

void WidgetWindow::OnPointerLeave() {
    if (hover_ != Hot::None) {
        hover_ = Hot::None;
        RequestFrame();
    }
}

void WidgetWindow::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    pressed_ = HitTest(x, y);
    if (editing_ && pressed_ == Hot::Body) {
        dragging_ = true;
        GetCursorPos(&drag_start_);
        RECT r;
        GetWindowRect(Hwnd(), &r);
        origin_ = POINT{r.left, r.top};
        SetCapture(Hwnd());
    }
}

void WidgetWindow::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    if (dragging_) {
        dragging_ = false;
        ReleaseCapture();
        RECT r;
        GetWindowRect(Hwnd(), &r);
        const int m = static_cast<int>(std::lround(kMargin * DpiScale()));
        const int grid = std::max(1, static_cast<int>(std::lround(8 * DpiScale())));
        // Snap the content's corner to an 8-DIP grid, so rows of widgets line up easily.
        config.x = static_cast<int>(std::lround(static_cast<double>(r.left + m) / grid)) * grid;
        config.y = static_cast<int>(std::lround(static_cast<double>(r.top + m) / grid)) * grid;
        Place();
        owner_.Save();
        return;
    }
    const Hot h = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot::None;
    if (h != pressed) return;
    switch (h) {
        case Hot::Remove:
            owner_.Remove(this);
            return;
        case Hot::Style:
            config.style = (config.style + 1) % StyleCount(config.type);
            Place();
            UpdateTimer();
            owner_.Save();
            break;
        case Hot::Photo: {
            std::wstring path;
            if (owner_.PickPhoto(Hwnd(), path)) {
                config.path = path;
                ReloadPhoto();
                owner_.Save();
            }
            break;
        }
        case Hot::Prev: owner_.services().media.Previous(); break;
        case Hot::Play: owner_.services().media.TogglePlayPause(); break;
        case Hot::Next: owner_.services().media.Next(); break;
        default: break;
    }
    RequestFrame();
}

ID2D1Bitmap1* WidgetWindow::Bitmap(ID2D1DeviceContext5* ctx, Microsoft::WRL::ComPtr<ID2D1Bitmap1>& slot, const void* key,
                                   const void*& slot_key, uint64_t& slot_gen, int w, int h, const uint8_t* pixels) {
    const uint64_t gen = GpuContext::Get().Generation();
    if (slot && slot_key == key && slot_gen == gen) return slot.Get();
    slot.Reset();
    slot_key = key;
    slot_gen = gen;
    if (!pixels || w <= 0 || h <= 0) return nullptr;
    const auto props =
        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(w), static_cast<UINT32>(h)), pixels, static_cast<UINT32>(w) * 4, props, &slot);
    return slot.Get();
}

void WidgetWindow::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    const D2D1_RECT_F r = D2D1::RectF(kMargin, kMargin, w - kMargin, h - kMargin);
    if (editing_) AddHot(r, Hot::Body);
    switch (config.type) {
        case WidgetType::Clock: DrawClock(p, r); break;
        case WidgetType::Photo: DrawPhoto(p, r); break;
        case WidgetType::Resources: DrawResources(p, r); break;
        case WidgetType::Music: DrawMusic(p, r); break;
    }
    if (edit_reveal_.value > 0.01f) DrawEditChrome(p, r);
}

void WidgetWindow::DrawEditChrome(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    p.PushOpacity(std::clamp(edit_reveal_.value, 0.0f, 1.0f));
    p.StrokeRoundRect(Inset(r, -6.0f, -6.0f), 22.0f, c.primary, 2.0f);
    struct Btn {
        Hot id;
        const wchar_t* icon;
        float cx;
        ColorRgba bg, fg;
    };
    std::vector<Btn> buttons = {{Hot::Remove, L"close", r.right, c.error, c.on_error}, {Hot::Style, L"palette", r.left, c.primary, c.on_primary}};
    if (config.type == WidgetType::Photo) buttons.push_back({Hot::Photo, L"image", r.left + 34.0f, c.primary, c.on_primary});
    for (const Btn& b : buttons) {
        const D2D1_RECT_F br = D2D1::RectF(b.cx - 15.0f, r.top - 15.0f, b.cx + 15.0f, r.top + 15.0f);
        p.Shadow(br, 15.0f, ColorRgba{0, 0, 0, 0.3f}, 4.0f, 1.0f);
        p.FillCircle(b.cx, r.top, 15.0f, hover_ == b.id ? b.bg.Mix(b.fg, 0.85f) : b.bg);
        p.Icon(b.icon, b.cx, r.top, 18.0f, b.fg);
        if (editing_) AddHot(br, b.id);
    }
    p.PopLayer();
}

// ======================================================================================
// DesktopWidgets

DesktopWidgets::DesktopWidgets(Services& services) : services_(services) {}

DesktopWidgets::~DesktopWidgets() {
    widgets_.clear();
    graveyard_.clear();
}

bool DesktopWidgets::Init(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    dpi_ = PrimaryDpi();
    editor_ = std::make_unique<WidgetEditor>(*this);
    if (!editor_->Init(dpi_)) return false;
    Load();
    return true;
}

void DesktopWidgets::Load() {
    const std::wstring path = sys::LoomDataPath(L"widgets.json");
    std::vector<WidgetConfig> configs;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        // First run: ii's background clock, top right.
        WidgetConfig clock;
        clock.type = WidgetType::Clock;
        clock.style = 2;
        clock.x = clock.y = INT_MIN;
        configs.push_back(clock);
    } else {
        const Json list = Json::Parse(core::ToUtf8(sys::ReadTextFile(path)));
        for (const Json& item : list.items()) {
            WidgetConfig c;
            const std::string type = item["type"].str();
            bool known = false;
            for (int t = 0; t < kWidgetTypes; ++t) {
                if (type == TypeName(static_cast<WidgetType>(t))) {
                    c.type = static_cast<WidgetType>(t);
                    known = true;
                }
            }
            if (!known) continue;
            c.x = static_cast<int>(item["x"].num(INT_MIN));
            c.y = static_cast<int>(item["y"].num(INT_MIN));
            c.style = std::clamp(static_cast<int>(item["style"].num(0)), 0, StyleCount(c.type) - 1);
            c.path = item["path"].wstr();
            configs.push_back(std::move(c));
        }
    }
    for (WidgetConfig& c : configs) {
        auto w = std::make_unique<WidgetWindow>(*this, std::move(c));
        if (w->Init(dpi_)) widgets_.push_back(std::move(w));
    }
    Save();
}

void DesktopWidgets::Save() const {
    std::string json = "[";
    for (size_t i = 0; i < widgets_.size(); ++i) {
        const WidgetConfig& c = widgets_[i]->config;
        if (i) json += ",";
        json += "\n  {\"type\":\"" + std::string(TypeName(c.type)) + "\",\"x\":" + std::to_string(c.x) + ",\"y\":" + std::to_string(c.y) +
                ",\"style\":" + std::to_string(c.style) + ",\"path\":" + JsonQuote(c.path) + "}";
    }
    json += "\n]\n";
    sys::WriteTextFile(sys::LoomDataPath(L"widgets.json"), core::FromUtf8(json));
}

void DesktopWidgets::SetColors(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    for (auto& w : widgets_) w->Redraw();
    if (editor_ && editor_->IsVisible()) editor_->RequestFrame();
}

void DesktopWidgets::SetMedia(const sys::MediaState& media) {
    const bool playing_changed = media.playing != media_.playing;
    media_ = media;
    for (auto& w : widgets_) {
        if (w->config.type != WidgetType::Music) continue;
        if (playing_changed) w->UpdateTimer();
        w->Redraw();
    }
    RequestLyrics();
}

void DesktopWidgets::SetResources(const sys::ResourceState& resources) {
    resources_ = resources;
    for (auto& w : widgets_) {
        if (w->config.type == WidgetType::Resources) w->Redraw();
    }
}

void DesktopWidgets::SetLyricsEnabled(bool enabled) {
    if (enabled == lyrics_enabled_) return;
    lyrics_enabled_ = enabled;
    if (!enabled) {
        lyrics_.reset();
        lyrics_song_.clear();
    }
    for (auto& w : widgets_) {
        if (w->config.type == WidgetType::Music) w->Place();
        w->Redraw();
    }
    RequestLyrics();
}

void DesktopWidgets::RequestLyrics() {
    if (!lyrics_enabled_ || !editor_) return;
    const bool any_music = std::any_of(widgets_.begin(), widgets_.end(), [](const auto& w) { return w->config.type == WidgetType::Music; });
    if (!any_music || !media_.has_session || media_.title.empty()) return;
    const std::wstring song = media_.title + L"\x1f" + media_.artist;
    if (song == lyrics_song_) return;
    lyrics_song_ = song;
    lyrics_.reset();
    lyrics_service_.Request(editor_->Hwnd(), media_.title, media_.artist, media_.album, media_.duration_s,
                            [this, song](std::shared_ptr<const Lyrics> l) {
                                if (song != lyrics_song_) return;  // the song changed meanwhile
                                lyrics_ = std::move(l);
                                for (auto& w : widgets_) {
                                    if (w->config.type == WidgetType::Music) w->Redraw();
                                }
                            });
}

void DesktopWidgets::PinToDesktop(HWND hwnd) const {
    const HWND host = DesktopHost();
    if (!host) return;
    const HWND above = GetWindow(host, GW_HWNDPREV);
    if (above == hwnd) return;
    SetWindowPos(hwnd, above ? above : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void DesktopWidgets::OnForeground(const sys::ActiveWindowInfo& info) {
    // "Show desktop" (Win+D) puts the desktop in front: go back above it.
    if (!info.is_desktop || editing_) return;
    for (auto& w : widgets_) PinToDesktop(w->Hwnd());
}

void DesktopWidgets::OpenEditor() {
    if (!editing_) {
        editing_ = true;
        for (auto& w : widgets_) w->SetEditing(true);
    }
    if (editor_) editor_->Open();
}

void DesktopWidgets::CloseEditor() {
    if (!editing_) return;
    editing_ = false;
    for (auto& w : widgets_) w->SetEditing(false);
    if (editor_) editor_->Close();
    Save();
}

void DesktopWidgets::Add(WidgetType type) {
    graveyard_.clear();
    WidgetConfig c;
    c.type = type;
    // In the middle of the screen, a little lower for each one added in a row.
    const RECT work = WorkArea();
    const float s = static_cast<float>(dpi_) / 96.0f;
    const int step = static_cast<int>(28 * s) * static_cast<int>(widgets_.size() % 6);
    c.x = (work.left + work.right) / 2 - static_cast<int>(180 * s) + step;
    c.y = work.top + static_cast<int>(140 * s) + step;
    if (type == WidgetType::Photo) PickPhoto(editor_ ? editor_->Hwnd() : nullptr, c.path);
    auto w = std::make_unique<WidgetWindow>(*this, std::move(c));
    if (!w->Init(dpi_)) return;
    if (editing_) w->SetEditing(true);
    widgets_.push_back(std::move(w));
    Save();
    if (type == WidgetType::Music) RequestLyrics();
}

void DesktopWidgets::Remove(WidgetWindow* widget) {
    const auto it = std::find_if(widgets_.begin(), widgets_.end(), [&](const auto& w) { return w.get() == widget; });
    if (it == widgets_.end()) return;
    (*it)->Hide();
    // Destroyed later: this runs inside the widget's own click handler.
    graveyard_.push_back(std::move(*it));
    widgets_.erase(it);
    Save();
    if (editor_) DCompWindow::PostUiTask(editor_->Hwnd(), [this] { graveyard_.clear(); });
}

bool DesktopWidgets::PickPhoto(HWND owner, std::wstring& path) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return false;
    const COMDLG_FILTERSPEC types[] = {{T(L"Images", L"Imágenes"), L"*.jpg;*.jpeg;*.png;*.gif;*.webp;*.bmp"}};
    dialog->SetFileTypes(1, types);
    dialog->SetTitle(T(L"Choose a photo", L"Elige una foto"));
    Microsoft::WRL::ComPtr<IShellItem> folder;
    if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Pictures, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))) dialog->SetFolder(folder.Get());
    if (FAILED(dialog->Show(owner))) return false;
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR chosen = nullptr;
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen)) || !chosen) return false;
    path = chosen;
    CoTaskMemFree(chosen);
    return true;
}

void DesktopWidgets::RegisterDesktopMenu() {
    const std::wstring exe = ExePath();
    const std::wstring key = L"Software\\Classes\\DesktopBackground\\Shell\\LoomDesktop.Customize";
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    const auto set = [&](HKEY h, const wchar_t* name, const std::wstring& value) {
        RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    };
    set(k, L"MUIVerb", T(L"Customize Loom", L"Personalizar Loom"));
    set(k, L"Icon", L"\"" + exe + L"\",0");
    set(k, L"Position", L"Bottom");
    HKEY cmd = nullptr;
    if (RegCreateKeyExW(k, L"command", 0, nullptr, 0, KEY_WRITE, nullptr, &cmd, nullptr) == ERROR_SUCCESS) {
        set(cmd, nullptr, L"\"" + exe + L"\" --customize");
        RegCloseKey(cmd);
    }
    RegCloseKey(k);
}

void DesktopWidgets::UnregisterDesktopMenu() {
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\DesktopBackground\\Shell\\LoomDesktop.Customize");
}

// ======================================================================================
// WidgetEditor

namespace {
constexpr float kEditorW = 700.0f;
constexpr float kEditorH = 214.0f;
constexpr float kEditorMargin = 20.0f;
}  // namespace

bool WidgetEditor::Init(UINT dpi) {
    WindowOptions opts;
    opts.no_activate = false;  // takes Esc
    return Create(DesktopWidgets::kEditorTitle, 0, 0, 1, 1, dpi, opts);
}

void WidgetEditor::Open() {
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((kEditorW + kEditorMargin * 2) * s));
    const int h = static_cast<int>(std::ceil((kEditorH + kEditorMargin * 2) * s));
    const RECT work = WorkArea();
    SetBounds((work.left + work.right - w) / 2, work.bottom - h - static_cast<int>(70 * s), w, h);
    open_ = true;
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void WidgetEditor::Close() {
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

bool WidgetEditor::OnTick(float dt) {
    const bool active = reveal_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

bool WidgetEditor::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT& result) {
    if (msg == kCustomizeMsg) {
        // A second loom-shell started from the desktop menu ("Personalizar Loom").
        owner_.OpenEditor();
        result = 0;
        return true;
    }
    if (msg == WM_CLOSE) {
        owner_.CloseEditor();
        result = 0;
        return true;
    }
    return false;
}

void WidgetEditor::OnKeyDown(UINT vk) {
    if (vk == VK_ESCAPE || vk == VK_RETURN) owner_.CloseEditor();
}

void WidgetEditor::OnPointerMove(float x, float y) {
    int hot = -2;
    for (const auto& [r, id] : hots_) {
        if (Contains(r, x, y)) hot = id;
    }
    if (hot != hover_) {
        hover_ = hot;
        RequestFrame();
    }
}

void WidgetEditor::OnPointerLeave() {
    hover_ = -2;
    RequestFrame();
}

void WidgetEditor::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    for (const auto& [r, id] : hots_) {
        if (!Contains(r, x, y)) continue;
        if (id == -1) owner_.CloseEditor();
        else owner_.Add(static_cast<WidgetType>(id));
        return;
    }
}

void WidgetEditor::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    const iis::Colors& c = owner_.Colors();
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float dy = (1.0f - v) * 40.0f;
    const D2D1_RECT_F card = D2D1::RectF(kEditorMargin, kEditorMargin + dy, w - kEditorMargin, h - kEditorMargin + dy);
    p.PushOpacity(v);
    p.Shadow(card, 28.0f, ColorRgba{0, 0, 0, 0.45f});
    p.FillRoundRect(card, 28.0f, c.layer0);
    p.StrokeRoundRect(card, 28.0f, c.layer0_border, 1.0f);

    p.Icon(L"widgets", card.left + 34.0f, card.top + 34.0f, 24.0f, c.primary);
    p.Text(T(L"Desktop widgets", L"Widgets del escritorio"), D2D1::RectF(card.left + 56.0f, card.top + 16.0f, card.right - 140.0f, card.top + 52.0f),
           c.on_layer0, Font(iis::font_size::kHuge, 600.0f));
    p.Text(T(L"Drag widgets to move them · the palette changes the style · × removes",
             L"Arrastra los widgets para moverlos · la paleta cambia el estilo · × los quita"),
           D2D1::RectF(card.left + 24.0f, card.top + 52.0f, card.right - 24.0f, card.top + 76.0f), c.subtext, Font(iis::font_size::kSmall));

    const D2D1_RECT_F done = D2D1::RectF(card.right - 124.0f, card.top + 18.0f, card.right - 20.0f, card.top + 52.0f);
    p.FillRoundRect(done, iis::rounding::kFull, hover_ == -1 ? c.primary.Mix(c.on_primary, 0.88f) : c.primary);
    p.Text(T(L"Done", L"Listo"), done, c.on_primary, Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    hots_.push_back({done, -1});

    struct Kind {
        const wchar_t* icon;
        const wchar_t* en;
        const wchar_t* es;
    };
    const Kind kinds[kWidgetTypes] = {{L"schedule", L"Clock", L"Reloj"},
                                      {L"image", L"Photo", L"Foto"},
                                      {L"memory", L"CPU and RAM", L"CPU y RAM"},
                                      {L"music_note", L"Music", L"Música"}};
    const float gap = 12.0f;
    const float tw = (card.right - card.left - 48.0f - gap * (kWidgetTypes - 1)) / kWidgetTypes;
    for (int i = 0; i < kWidgetTypes; ++i) {
        const D2D1_RECT_F t = D2D1::RectF(card.left + 24.0f + i * (tw + gap), card.top + 90.0f, card.left + 24.0f + i * (tw + gap) + tw,
                                          card.bottom - 22.0f);
        p.FillRoundRect(t, 20.0f, hover_ == i ? c.layer1_hover : c.layer1);
        p.FillCircle(MidX(t), t.top + 36.0f, 24.0f, c.secondary_container);
        p.Icon(kinds[i].icon, MidX(t), t.top + 36.0f, 26.0f, c.on_secondary_container);
        p.Text(T(kinds[i].en, kinds[i].es), D2D1::RectF(t.left, t.top + 64.0f, t.right, t.top + 86.0f), c.on_layer1,
               Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.FillCircle(t.right - 16.0f, t.top + 16.0f, 11.0f, c.primary);
        p.Icon(L"add", t.right - 16.0f, t.top + 16.0f, 16.0f, c.on_primary);
        hots_.push_back({t, i});
    }
    p.PopLayer();
}

} // namespace loom::shell
