#include "top_hub.h"
#include "shell_layout.h"

#include "loom/m3e/render/gpu.h"
#include "loom/sys/power.h"
#include "loom/sys/secrets.h"

#define SECURITY_WIN32
#include <security.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kCardW = 744.0f;
constexpr float kCardH = 356.0f;
constexpr float kRadius = iis::rounding::kLarge;
constexpr float kHeaderH = 48.0f;
constexpr float kPad = 14.0f;
constexpr float kGap = 10.0f;
constexpr float kPi = 3.14159265358979f;
constexpr UINT_PTR kTickTimer = 1;
constexpr UINT_PTR kArtTimer = 2;
constexpr size_t kHistoryMax = 60;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

std::wstring TwoDigits(int v) {
    wchar_t buf[8];
    swprintf_s(buf, L"%02d", v);
    return buf;
}

std::wstring Duration(double s) {
    const int total = static_cast<int>(std::max(0.0, s));
    wchar_t buf[16];
    swprintf_s(buf, L"%d:%02d", total / 60, total % 60);
    return buf;
}

std::wstring Greeting() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    if (now.wHour >= 5 && now.wHour < 12) return T(L"Good morning", L"Buenos días");
    if (now.wHour >= 12 && now.wHour < 19) return T(L"Good afternoon", L"Buenas tardes");
    return T(L"Good evening", L"Buenas noches");
}

std::wstring Uptime() {
    const ULONGLONG min = GetTickCount64() / 60000ULL;
    wchar_t buf[64];
    if (min >= 1440) swprintf_s(buf, L"%llu d %llu h", min / 1440, (min / 60) % 24);
    else if (min >= 60) swprintf_s(buf, L"%llu h %llu m", min / 60, min % 60);
    else swprintf_s(buf, L"%llu m", min);
    return std::wstring(T(L"Up ", L"Activo ")) + buf;
}

std::wstring FindAccountPicture() {
    wchar_t sub[256]{};
    DWORD idx = 0;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AccountPicture\\Users", 0, KEY_READ, &root) ==
        ERROR_SUCCESS) {
        std::wstring best;
        int best_size = 0;
        DWORD name_len = 256;
        while (RegEnumKeyExW(root, idx++, sub, &name_len, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            name_len = 256;
            HKEY user = nullptr;
            if (RegOpenKeyExW(root, sub, 0, KEY_READ, &user) != ERROR_SUCCESS) continue;
            for (const auto& [val, sz] : {std::pair{L"Image240", 240}, std::pair{L"Image448", 448}, std::pair{L"Image192", 192},
                                          std::pair{L"Image96", 96}}) {
                wchar_t path[MAX_PATH * 2]{};
                DWORD bytes = sizeof(path);
                if (RegGetValueW(user, nullptr, val, RRF_RT_REG_SZ, nullptr, path, &bytes) == ERROR_SUCCESS &&
                    GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES && sz > best_size) {
                    best_size = sz;
                    best = path;
                }
            }
            RegCloseKey(user);
        }
        RegCloseKey(root);
        if (!best.empty()) return best;
    }
    return {};
}

void DrawPolyline(ID2D1DeviceContext5* ctx, const std::vector<D2D1_POINT_2F>& pts, const ColorRgba& c, float width) {
    if (pts.size() < 2) return;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;
    sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLines(pts.data() + 1, static_cast<UINT32>(pts.size() - 1));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> style;
    factory->CreateStrokeStyle(
        D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0,
        &style);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(ctx->CreateSolidColorBrush(c.ToD2D(), &brush))) return;
    ctx->DrawGeometry(geo.Get(), brush.Get(), width, style.Get());
}

void DrawFilledArea(ID2D1DeviceContext5* ctx, const std::vector<D2D1_POINT_2F>& pts, float base_y, const ColorRgba& top_c,
                    const ColorRgba& bot_c) {
    if (pts.size() < 2) return;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;
    sink->BeginFigure(D2D1::Point2F(pts.front().x, base_y), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(pts.data(), static_cast<UINT32>(pts.size()));
    sink->AddLine(D2D1::Point2F(pts.back().x, base_y));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close())) return;
    float min_y = base_y;
    for (const auto& pt : pts) min_y = std::min(min_y, pt.y);
    const D2D1_GRADIENT_STOP stops[2] = {{0.0f, top_c.ToD2D()}, {1.0f, bot_c.ToD2D()}};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(ctx->CreateGradientStopCollection(stops, 2, &coll))) return;
    if (FAILED(ctx->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, min_y), D2D1::Point2F(0, base_y)), coll.Get(), &brush))) {
        return;
    }
    ctx->FillGeometry(geo.Get(), brush.Get());
}

} // namespace

// ======================================================================================

TopHub::TopHub(Services& services) : services_(services) {}

bool TopHub::Init(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    LoadUserProfile();
    LoadArt();
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    const UINT dpi = loom::m3e::LoomDpiForMonitor(monitor);
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = true;
    return Create(L"LoomDesktop Hub", 0, 0, 1, 1, dpi, opts);
}

void TopHub::LoadUserProfile() {
    wchar_t name[256]{};
    ULONG sz = static_cast<ULONG>(std::size(name));
    if (GetUserNameExW(NameDisplay, name, &sz) && name[0]) {
        user_name_ = name;
    } else {
        DWORD n = static_cast<DWORD>(std::size(name));
        if (GetUserNameW(name, &n)) user_name_ = name;
    }
    wchar_t login[128]{}, host[128]{};
    DWORD ln = static_cast<DWORD>(std::size(login)), hn = static_cast<DWORD>(std::size(host));
    if (GetUserNameW(login, &ln) && GetComputerNameW(host, &hn)) {
        user_login_ = std::wstring(login) + L"@" + host;
    }
    const std::wstring pic = FindAccountPicture();
    if (!pic.empty()) avatar_ = sys::DecodeAnimation(pic, 140, 140, 1);
}

void TopHub::SetColors(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void TopHub::SetMacOsMode(bool on) {
    if (macos_mode_ == on) return;
    macos_mode_ = on;
    if (IsVisible()) RequestFrame();
}

void TopHub::SetClock24h(bool on) {
    clock_24h_ = on;
    if (IsVisible()) RequestFrame();
}

void TopHub::SetMedia(const sys::MediaState& media) {
    const bool song_changed = media.title != media_.title || media.artist != media_.artist;
    media_ = media;
    if (song_changed) {
        lyrics_manual_until_ = 0;
        if (open_ && tab_ == Tab::Media) RequestLyrics();
    }
    if (IsVisible()) RequestFrame();
}

void TopHub::RequestLyrics() {
    if (!lyrics_enabled_ || !Hwnd()) return;
    if (!media_.has_session || media_.title.empty()) {
        lyrics_song_.clear();
        lyrics_.reset();
        lyrics_loading_ = false;
        return;
    }
    const std::wstring key = media_.title + L"|" + media_.artist;
    if (key == lyrics_song_) return;
    lyrics_song_ = key;
    lyrics_scroll_.Snap(0.0f);
    lyric_hl_y_.Snap(0.0f);
    lyric_hl_alpha_.Snap(0.0f);
    lyric_focus_.clear();
    last_lyric_active_ = -1;
    lyrics_manual_until_ = 0;
    if (auto cached = lyrics_service_.Cached(media_.title, media_.artist)) {
        lyrics_ = std::move(cached);
        lyrics_loading_ = false;
        return;
    }
    lyrics_.reset();
    lyrics_loading_ = true;
    lyrics_service_.Request(Hwnd(), media_.title, media_.artist, media_.album, media_.duration_s,
                            [this, key](std::shared_ptr<const Lyrics> res) {
                                if (key != lyrics_song_) return;
                                lyrics_ = std::move(res);
                                lyrics_loading_ = false;
                                if (IsVisible()) RequestFrame();
                            });
}

void TopHub::SetResources(const sys::ResourceState& res) {
    resources_ = res;
    cpu_hist_.push_back(std::clamp(res.cpu, 0.0f, 1.0f));
    ram_hist_.push_back(std::clamp(res.memory, 0.0f, 1.0f));
    while (cpu_hist_.size() > kHistoryMax) cpu_hist_.pop_front();
    while (ram_hist_.size() > kHistoryMax) ram_hist_.pop_front();
    if (IsVisible()) RequestFrame();
}

void TopHub::SetAudio(const sys::AudioState& audio) {
    audio_ = audio;
    if (IsVisible()) RequestFrame();
}

void TopHub::ReloadArt() {
    LoadArt();
    if (IsVisible()) RequestFrame();
}

void TopHub::LoadArt() {
    art_.reset();
    art_bitmaps_.clear();
    art_frame_ = 0;
    art_custom_ = false;
    const std::wstring custom = sys::LoomDataPath(L"hub-art.gif");
    if (GetFileAttributesW(custom.c_str()) != INVALID_FILE_ATTRIBUTES) {
        art_ = sys::DecodeAnimation(custom, 360, 360, 120);
        if (art_ && !art_->frames.empty()) art_custom_ = true;
    }
    if (!art_) {
        const std::wstring fallback = sys::LoomDataPath(L"sticker.gif");
        if (GetFileAttributesW(fallback.c_str()) != INVALID_FILE_ATTRIBUTES) {
            art_ = sys::DecodeAnimation(fallback, 360, 360, 120);
        }
    }
    StartArtTimer();
}

void TopHub::StartArtTimer() {
    if (!Hwnd()) return;
    if (open_ && tab_ == Tab::Dashboard && art_ && art_->frames.size() > 1) {
        const size_t i = std::min(art_frame_, art_->delays_ms.size() - 1);
        SetTimer(Hwnd(), kArtTimer, static_cast<UINT>(std::max(20, art_->delays_ms[i])), nullptr);
    } else {
        KillTimer(Hwnd(), kArtTimer);
    }
}

void TopHub::PickArt() {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
    const COMDLG_FILTERSPEC types[] = {{T(L"Transparent GIF or image", L"GIF transparente o imagen"), L"*.gif;*.png;*.webp;*.jpg;*.jpeg"}};
    dialog->SetFileTypes(1, types);
    dialog->SetTitle(T(L"Choose a GIF or image for the Hub", L"Elige un GIF o imagen para el Hub"));
    picking_ = true;
    const HRESULT hr = dialog->Show(Hwnd());
    picking_ = false;
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
        if (sys::DecodeAnimation(path, 64, 64, 1)) {
            CopyFileW(path, sys::LoomDataPath(L"hub-art.gif").c_str(), FALSE);
            LoadArt();
        }
        CoTaskMemFree(path);
    }
    SetForegroundWindow(Hwnd());
    RequestFrame();
}

void TopHub::ClearArt() {
    DeleteFileW(sys::LoomDataPath(L"hub-art.gif").c_str());
    LoadArt();
    RequestFrame();
}

void TopHub::DrawArt(Painter& p, D2D1_RECT_F box) {
    if (!art_ || art_->frames.empty() || art_->width <= 0 || art_->height <= 0) return;
    const uint64_t gen = GpuContext::Get().Generation();
    if (art_gen_ != gen || art_bitmaps_.size() != art_->frames.size()) {
        art_bitmaps_.assign(art_->frames.size(), nullptr);
        art_gen_ = gen;
    }
    const size_t i = std::min(art_frame_, art_->frames.size() - 1);
    if (!art_bitmaps_[i]) {
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        p.Ctx()->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(art_->width), static_cast<UINT32>(art_->height)),
                              art_->frames[i].data(), static_cast<UINT32>(art_->width) * 4, props, &art_bitmaps_[i]);
    }
    if (!art_bitmaps_[i]) return;
    const float s = std::min((box.right - box.left) / static_cast<float>(art_->width),
                             (box.bottom - box.top) / static_cast<float>(art_->height));
    const float dw = static_cast<float>(art_->width) * s;
    const float dh = static_cast<float>(art_->height) * s;
    const D2D1_RECT_F dst = D2D1::RectF(MidX(box) - dw * 0.5f, Center(box) - dh * 0.5f, MidX(box) + dw * 0.5f, Center(box) + dh * 0.5f);
    p.Ctx()->DrawBitmap(art_bitmaps_[i].Get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
}

void TopHub::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int w = std::min(static_cast<int>(std::ceil((kCardW + kElev * 2) * s)), static_cast<int>(mi.rcWork.right - mi.rcWork.left));
    const int h = std::min(static_cast<int>(std::ceil((kCardH + kElev * 2) * s)), static_cast<int>(mi.rcWork.bottom - mi.rcWork.top));
    const int cx = (mi.rcMonitor.left + mi.rcMonitor.right) / 2;
    const int x = std::clamp(cx - w / 2, static_cast<int>(mi.rcWork.left), static_cast<int>(mi.rcWork.right) - w);
    // Next to the bar: under it, or over it when the bar is at the bottom (Windows Glass).
    const int y = g_flipped ? mi.rcWork.bottom - h - static_cast<int>(std::lround(4.0f * s)) + static_cast<int>(std::lround(kElev * s))
                            : mi.rcWork.top + static_cast<int>(std::lround(4.0f * s)) - static_cast<int>(std::lround(kElev * s));
    SetBounds(x, y, w, h);
}

void TopHub::Toggle(Tab tab) {
    if (open_ && tab_ == tab) {
        Dismiss();
    } else if (open_) {
        SetTab(tab);
    } else {
        Open(tab);
    }
}

void TopHub::Open(Tab tab) {
    tab_ = tab;
    tab_pos_.Snap(static_cast<float>(tab));
    open_ = true;
    Reposition();
    reveal_.SetTarget(1.0f);
    SetTimer(Hwnd(), kTickTimer, 160, nullptr);
    StartArtTimer();
    if (tab_ == Tab::Media) RequestLyrics();
    ShowActivated();
    RequestFrame();
}

void TopHub::Dismiss() {
    if (!open_) return;
    open_ = false;
    KillTimer(Hwnd(), kTickTimer);
    KillTimer(Hwnd(), kArtTimer);
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

void TopHub::SetTab(Tab tab) {
    tab_ = tab;
    tab_pos_.SetTarget(static_cast<float>(tab));
    StartArtTimer();
    if (tab_ == Tab::Media) RequestLyrics();
    RequestFrame();
}

bool TopHub::OnTick(float dt) {
    bool active = false;
    active |= reveal_.Step(dt);
    active |= tab_pos_.Step(dt);

    if (open_ && tab_ == Tab::Media) {
        const bool has = media_.has_session && !media_.title.empty();
        if (has && media_.playing && !m3e::IsReducedMotion()) {
            media_phase_ += dt * 3.0f;
            if (media_phase_ > 628.318f) media_phase_ -= 628.318f;
            active = true;
        }
        if (has && lyrics_enabled_ && lyrics_ && !lyrics_->lines.empty()) {
            const size_t n = lyrics_->lines.size();
            if (lyric_focus_.size() != n) {
                lyric_focus_.assign(n, 0.0f);
                last_lyric_active_ = -1;
            }
            const double pos = media_.PositionNow();
            int cur = -1;
            if (lyrics_->synced) {
                cur = lyrics_->LineAt(pos + 0.25);
            } else if (media_.duration_s > 0.0) {
                cur = static_cast<int>(std::clamp(pos / media_.duration_s, 0.0, 0.9999) * static_cast<double>(n));
            }
            constexpr float kLineH = 34.0f;
            const float box_h = std::max(80.0f, lyrics_box_.bottom - lyrics_box_.top);
            const float content_h = static_cast<float>(n) * kLineH + box_h * 0.45f;
            lyrics_max_scroll_ = std::max(0.0f, content_h - box_h);
            if (cur >= 0) {
                const float hl_target = static_cast<float>(cur) * kLineH;
                if (last_lyric_active_ < 0) lyric_hl_y_.Snap(hl_target);
                else lyric_hl_y_.SetTarget(hl_target);
                lyric_hl_alpha_.SetTarget(1.0f);
                if (GetTickCount64() >= lyrics_manual_until_) {
                    const float target = std::clamp(hl_target - box_h * 0.34f, 0.0f, lyrics_max_scroll_);
                    if (last_lyric_active_ < 0) lyrics_scroll_.Snap(target);
                    else lyrics_scroll_.SetTarget(target);
                }
            } else {
                lyric_hl_alpha_.SetTarget(0.0f);
            }
            last_lyric_active_ = cur;
            const float rate = m3e::IsReducedMotion() ? 1.0f : (1.0f - std::exp(-11.0f * std::min(dt, 0.05f)));
            for (size_t i = 0; i < n; ++i) {
                const float tgt = (static_cast<int>(i) == cur) ? 1.0f : 0.0f;
                const float diff = tgt - lyric_focus_[i];
                if (std::fabs(diff) > 0.002f) {
                    lyric_focus_[i] += diff * rate;
                    active = true;
                } else {
                    lyric_focus_[i] = tgt;
                }
            }
        }
    }

    active |= lyrics_scroll_.Step(dt);
    active |= lyric_hl_y_.Step(dt);
    active |= lyric_hl_alpha_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        cover_bmp_.Reset();
        banner_bmp_.Reset();
        avatar_bmp_.Reset();
        art_bitmaps_.clear();
        return false;
    }
    return active;
}

void TopHub::OnTimer(UINT_PTR id) {
    if (id == kTickTimer && open_ && IsVisible()) RequestFrame();
    if (id == kArtTimer) {
        if (!open_ || tab_ != Tab::Dashboard || !art_ || art_->frames.size() < 2) {
            KillTimer(Hwnd(), kArtTimer);
        } else {
            art_frame_ = (art_frame_ + 1) % art_->frames.size();
            SetTimer(Hwnd(), kArtTimer, static_cast<UINT>(std::max(20, art_->delays_ms[art_frame_])), nullptr);
            if (IsVisible()) RequestFrame();
        }
    }
}

bool TopHub::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    switch (msg) {
        case WM_CLOSE:
            Dismiss();
            result = 0;
            return true;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && open_ && !picking_) Dismiss();
            return false;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            if (open_) Reposition();
            return false;
        default:
            return false;
    }
}

// ======================================================================================
// input

const TopHub::Hot* TopHub::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void TopHub::OnPointerMove(float x, float y) {
    const Hot* h = HitTest(x, y);
    const Hot next = h ? *h : Hot{};
    if (next.id != hover_.id || next.a != hover_.a) {
        hover_ = next;
        RequestFrame();
    }
}

void TopHub::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void TopHub::OnPointerDown(PointerButton, float x, float y) {
    const Hot* h = HitTest(x, y);
    pressed_ = h ? *h : Hot{};
    RequestFrame();
}

void TopHub::OnPointerUp(PointerButton button, float x, float y) {
    const Hot* h = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot{};
    RequestFrame();
    if (button != PointerButton::Left || !h || h->id != pressed.id || h->a != pressed.a) return;

    switch (h->id) {
        case HotId::Tab:
            SetTab(static_cast<Tab>(h->a));
            break;
        case HotId::Wallpapers:
            Dismiss();
            if (on_open_wallpapers) on_open_wallpapers();
            break;
        case HotId::Settings:
            Dismiss();
            if (on_open_settings) on_open_settings();
            break;
        case HotId::Prev:
            services_.media.Previous();
            break;
        case HotId::Play:
            services_.media.TogglePlayPause();
            break;
        case HotId::Next:
            services_.media.Next();
            break;
        case HotId::Mute:
            services_.audio.ToggleMute();
            break;
        case HotId::LyricsToggle:
            lyrics_enabled_ = !lyrics_enabled_;
            if (lyrics_enabled_) {
                lyrics_song_.clear();
                RequestLyrics();
            } else {
                lyrics_.reset();
                lyrics_song_.clear();
                lyrics_loading_ = false;
            }
            RequestFrame();
            break;
        case HotId::CalPrev:
            --cal_offset_;
            RequestFrame();
            break;
        case HotId::CalNext:
            ++cal_offset_;
            RequestFrame();
            break;
        case HotId::CalToday:
            cal_offset_ = 0;
            RequestFrame();
            break;
        case HotId::GoPerf:
            SetTab(Tab::Performance);
            break;
        case HotId::GoMedia:
            SetTab(Tab::Media);
            break;
        case HotId::ArtPick:
            PickArt();
            break;
        case HotId::ArtClear:
            ClearArt();
            break;
        case HotId::None:
            break;
    }
}

void TopHub::OnWheel(float delta, float x, float y) {
    if (!open_ || tab_ != Tab::Media) return;
    if (Contains(vol_box_, x, y)) {
        services_.audio.StepVolume(delta > 0.0f ? 0.04f : -0.04f);
        return;
    }
    if (Contains(lyrics_box_, x, y) && lyrics_ && !lyrics_->lines.empty()) {
        lyrics_manual_until_ = GetTickCount64() + 5000;
        const float next = std::clamp(lyrics_scroll_.target - delta * 46.0f, 0.0f, lyrics_max_scroll_);
        lyrics_scroll_.SetTarget(next);
        RequestFrame();
    }
}

void TopHub::OnKeyDown(UINT vk) {
    if (!open_) return;
    if (vk == VK_ESCAPE) {
        Dismiss();
    } else if (vk == VK_LEFT || vk == VK_PRIOR) {
        SetTab(static_cast<Tab>((static_cast<int>(tab_) + 2) % 3));
    } else if (vk == VK_RIGHT || vk == VK_NEXT || vk == VK_TAB) {
        SetTab(static_cast<Tab>((static_cast<int>(tab_) + 1) % 3));
    } else if (vk == VK_SPACE && tab_ == Tab::Media) {
        services_.media.TogglePlayPause();
    }
}

// ======================================================================================
// bitmaps

ID2D1Bitmap1* TopHub::CoverBitmap(ID2D1DeviceContext5* ctx) {
    const sys::ImagePixels* art = media_.has_session && !media_.title.empty() && media_.art ? media_.art.get() : nullptr;
    if (!art || art->width <= 0 || art->height <= 0) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (cover_key_ != art || cover_gen_ != gen || !cover_bmp_) {
        cover_bmp_.Reset();
        banner_bmp_.Reset();
        cover_key_ = art;
        cover_gen_ = gen;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(art->width), static_cast<UINT32>(art->height)), art->pbgra.data(),
                          static_cast<UINT32>(art->width) * 4, props, &cover_bmp_);
        // 10x10 downsampled copy drawn with cubic filter produces a zero-cost soft ambient blur.
        constexpr int n = 10;
        banner_pixels_.assign(n * n * 4, 0);
        for (int by = 0; by < n; ++by) {
            for (int bx = 0; bx < n; ++bx) {
                unsigned sum[4] = {0, 0, 0, 0}, count = 0;
                for (int y = by * art->height / n; y < (by + 1) * art->height / n; ++y) {
                    for (int x = bx * art->width / n; x < (bx + 1) * art->width / n; ++x) {
                        const uint8_t* px = &art->pbgra[(static_cast<size_t>(y) * art->width + x) * 4];
                        for (int k = 0; k < 4; ++k) sum[k] += px[k];
                        ++count;
                    }
                }
                for (int k = 0; k < 4; ++k) banner_pixels_[(by * n + bx) * 4 + k] = static_cast<uint8_t>(count ? sum[k] / count : 0);
            }
        }
        ctx->CreateBitmap(D2D1::SizeU(n, n), banner_pixels_.data(), n * 4, props, &banner_bmp_);
    }
    return cover_bmp_.Get();
}

ID2D1Bitmap1* TopHub::BannerBitmap(ID2D1DeviceContext5* ctx) {
    CoverBitmap(ctx);
    return banner_bmp_.Get();
}

ID2D1Bitmap1* TopHub::AvatarBitmap(ID2D1DeviceContext5* ctx) {
    if (!avatar_ || avatar_->frames.empty()) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (!avatar_bmp_ || avatar_gen_ != gen) {
        avatar_bmp_.Reset();
        avatar_gen_ = gen;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(avatar_->width), static_cast<UINT32>(avatar_->height)),
                          avatar_->frames[0].data(), static_cast<UINT32>(avatar_->width) * 4, props, &avatar_bmp_);
    }
    return avatar_bmp_.Get();
}

// ======================================================================================
// drawing

void TopHub::DrawWavyProgress(Painter& p, D2D1_RECT_F track, float fraction, float phase, const ColorRgba& played, const ColorRgba& rest) {
    const float w = track.right - track.left;
    const float cy = Center(track);
    const float split = track.left + w * std::clamp(fraction, 0.0f, 1.0f);
    if (split + 6.0f < track.right) {
        p.FillRoundRect(D2D1::RectF(split + 4.0f, cy - 1.75f, track.right, cy + 1.75f), 1.75f, rest);
    }
    if (split - track.left >= 4.0f) {
        std::vector<D2D1_POINT_2F> pts;
        const float amp = 2.6f;
        for (float x = track.left; x <= split; x += 2.5f) {
            const float y = cy + amp * std::sin((x - track.left) * 0.24f - phase);
            pts.push_back(D2D1::Point2F(x, y));
        }
        pts.push_back(D2D1::Point2F(split, cy + amp * std::sin((split - track.left) * 0.24f - phase)));
        DrawPolyline(p.Ctx(), pts, played, 3.2f);
        p.FillRoundRect(D2D1::RectF(split - 2.0f, cy - 6.5f, split + 2.0f, cy + 6.5f), 2.0f, played);
    }
}

void TopHub::DrawHeader(Painter& p, D2D1_RECT_F r) {
    // Centered M3E segmented pill switcher with gliding primary_container indicator.
    const float seg_w = 132.0f;
    const float pill_w = seg_w * 3.0f + 8.0f;
    const D2D1_RECT_F track = D2D1::RectF(MidX(r) - pill_w * 0.5f, r.top + 6.0f, MidX(r) + pill_w * 0.5f, r.bottom - 6.0f);
    p.FillRoundRect(track, iis::rounding::kFull, colors_.layer1);

    const float ind_x = track.left + 4.0f + std::clamp(tab_pos_.value, 0.0f, 2.0f) * seg_w;
    const D2D1_RECT_F ind = D2D1::RectF(ind_x, track.top + 3.0f, ind_x + seg_w, track.bottom - 3.0f);
    p.FillRoundRect(ind, iis::rounding::kFull, colors_.primary_container);

    struct TabDef {
        const wchar_t* icon;
        const wchar_t* en;
        const wchar_t* es;
    };
    static constexpr TabDef kTabs[] = {
        {L"space_dashboard", L"Overview", L"Resumen"},
        {L"music_note", L"Media", L"Música"},
        {L"monitoring", L"System", L"Rendimiento"},
    };
    for (int i = 0; i < 3; ++i) {
        const D2D1_RECT_F cell = D2D1::RectF(track.left + 4.0f + i * seg_w, track.top + 3.0f, track.left + 4.0f + (i + 1) * seg_w,
                                             track.bottom - 3.0f);
        const bool cur = static_cast<int>(tab_) == i;
        if (!cur && IsHover(HotId::Tab, i)) p.FillRoundRect(cell, iis::rounding::kFull, colors_.layer1_hover);
        const ColorRgba fg = cur ? colors_.on_primary_container : colors_.on_layer1;
        const std::wstring label = T(kTabs[i].en, kTabs[i].es);
        const FontSpec f = Font(13.0f, cur ? 600.0f : 500.0f);
        const float tw = Painter::TextWidth(label, f);
        const float total = 20.0f + tw;
        const float x0 = MidX(cell) - total * 0.5f;
        p.Icon(kTabs[i].icon, x0 + 8.0f, Center(cell), 17.0f, fg, cur ? 1.0f : 0.0f);
        p.Text(label, D2D1::RectF(x0 + 21.0f, cell.top, cell.right - 4.0f, cell.bottom), fg, f);
        AddHot(cell, HotId::Tab, i);
    }

    // Quick utility pills on the right: wallpaper carousel + settings.
    const float by = Center(r);
    const D2D1_RECT_F set_r = D2D1::RectF(r.right - 34.0f, by - 16.0f, r.right - 2.0f, by + 16.0f);
    const D2D1_RECT_F wall_r = D2D1::RectF(set_r.left - 38.0f, by - 16.0f, set_r.left - 6.0f, by + 16.0f);
    p.FillRoundRect(wall_r, iis::rounding::kFull, IsHover(HotId::Wallpapers) ? colors_.layer1_hover : colors_.layer1);
    p.Icon(L"wallpaper", MidX(wall_r), by, 18.0f, colors_.on_layer1);
    AddHot(wall_r, HotId::Wallpapers);
    p.FillRoundRect(set_r, iis::rounding::kFull, IsHover(HotId::Settings) ? colors_.layer1_hover : colors_.layer1);
    p.Icon(L"settings", MidX(set_r), by, 18.0f, colors_.on_layer1);
    AddHot(set_r, HotId::Settings);
}

void TopHub::DrawDashboard(Painter& p, D2D1_RECT_F r) {
    const float col_w = (r.right - r.left - kGap * 2.0f) / 3.0f;
    const D2D1_RECT_F c0 = D2D1::RectF(r.left, r.top, r.left + col_w, r.bottom);
    const D2D1_RECT_F c1 = D2D1::RectF(c0.right + kGap, r.top, c0.right + kGap + col_w, r.bottom);
    const D2D1_RECT_F c2 = D2D1::RectF(c1.right + kGap, r.top, r.right, r.bottom);

    // ---- Left column: Profile & Live Clock card + Quick Telemetry strip ----
    const D2D1_RECT_F hero = D2D1::RectF(c0.left, c0.top, c0.right, c0.bottom - 76.0f);
    const D2D1_RECT_F strip = D2D1::RectF(c0.left, hero.bottom + kGap, c0.right, c0.bottom);
    p.FillRoundRect(hero, iis::rounding::kNormal, SurfaceFill(colors_.layer1));

    // User avatar + greeting
    const float av_cx = hero.left + 32.0f, av_cy = hero.top + 32.0f, av_r = 18.0f;
    p.FillCircle(av_cx, av_cy, av_r + 2.5f, colors_.primary);
    if (ID2D1Bitmap1* av = AvatarBitmap(p.Ctx())) {
        const D2D1_RECT_F dst = D2D1::RectF(av_cx - av_r, av_cy - av_r, av_cx + av_r, av_cy + av_r);
        p.PushRoundMask(dst, av_r);
        p.DrawBitmap(av, dst);
        p.PopLayer();
    } else {
        p.FillCircle(av_cx, av_cy, av_r, colors_.primary_container);
        const std::wstring init = user_name_.empty() ? L"L" : std::wstring(1, static_cast<wchar_t>(std::towupper(user_name_[0])));
        p.Text(init, D2D1::RectF(av_cx - av_r, av_cy - av_r, av_cx + av_r, av_cy + av_r), colors_.on_primary_container, Font(16.0f, 700.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    p.Text(Greeting(), D2D1::RectF(hero.left + 60.0f, hero.top + 14.0f, hero.right - 12.0f, hero.top + 31.0f), colors_.primary,
           Font(11.5f, 600.0f));
    p.Text(user_name_.empty() ? L"Windows 11" : user_name_, D2D1::RectF(hero.left + 60.0f, hero.top + 30.0f, hero.right - 12.0f, hero.top + 50.0f),
           colors_.on_layer1, Font(14.0f, 700.0f));

    // Big expressive live time + seconds chip + date (auto-fits wide monospace/display fonts).
    SYSTEMTIME now{};
    GetLocalTime(&now);
    int hour = now.wHour;
    if (!clock_24h_) hour = hour % 12 == 0 ? 12 : hour % 12;
    const std::wstring hhmm = (clock_24h_ ? TwoDigits(hour) : std::to_wstring(hour)) + L":" + TwoDigits(now.wMinute);
    const D2D1_RECT_F sec_pill = D2D1::RectF(hero.right - 48.0f, hero.top + 86.0f, hero.right - 14.0f, hero.top + 112.0f);
    const float clock_l = hero.left + 14.0f;
    const float clock_r = sec_pill.left - 6.0f;
    const float clock_avail = std::max(40.0f, clock_r - clock_l);
    float clock_sz = 46.0f;
    const float measured = Painter::TextWidth(hhmm, Font(clock_sz, 700.0f));
    if (measured > clock_avail) clock_sz = std::max(28.0f, clock_sz * (clock_avail / measured));
    p.Text(hhmm, D2D1::RectF(clock_l, hero.top + 66.0f, clock_r, hero.top + 128.0f), colors_.on_layer0,
           Font(clock_sz, 700.0f));
    p.FillRoundRect(sec_pill, 10.0f, colors_.primary_container);
    p.Text(TwoDigits(now.wSecond), sec_pill, colors_.on_primary_container, Font(13.5f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);

    wchar_t date_buf[96]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, Spanish() ? L"dddd, d 'de' MMM" : L"dddd, MMM d", date_buf, 96, nullptr);
    std::wstring date_s = date_buf;
    if (!date_s.empty()) date_s[0] = static_cast<wchar_t>(std::towupper(date_s[0]));
    p.Text(date_s, D2D1::RectF(hero.left + 16.0f, hero.top + 132.0f, hero.right - 16.0f, hero.top + 154.0f), colors_.on_layer1,
           Font(13.0f, 600.0f));
    p.Text(Uptime(), D2D1::RectF(hero.left + 16.0f, hero.bottom - 28.0f, hero.right - 16.0f, hero.bottom - 10.0f), colors_.subtext,
           Font(11.5f, 500.0f));

    // Quick Telemetry Strip (CPU, RAM, Vol) -> click opens Performance tab
    p.FillRoundRect(strip, iis::rounding::kNormal, SurfaceFill(IsHover(HotId::GoPerf) ? colors_.layer1_hover : colors_.layer1));
    AddHot(strip, HotId::GoPerf);
    struct MiniMeter {
        const wchar_t* label;
        float value;
    };
    const MiniMeter meters[] = {{L"CPU", resources_.cpu}, {L"RAM", resources_.memory}, {L"VOL", audio_.muted ? 0.0f : audio_.volume}};
    const float mw = (strip.right - strip.left - 24.0f - 12.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const float mx = strip.left + 12.0f + i * (mw + 6.0f);
        p.Text(meters[i].label, D2D1::RectF(mx, strip.top + 10.0f, mx + mw, strip.top + 26.0f), colors_.subtext, Font(10.5f, 600.0f));
        p.Text(std::to_wstring(std::lround(meters[i].value * 100.0f)) + L"%", D2D1::RectF(mx, strip.top + 24.0f, mx + mw, strip.top + 44.0f),
               colors_.on_layer1, Font(15.0f, 700.0f));
        const D2D1_RECT_F bar = D2D1::RectF(mx, strip.bottom - 16.0f, mx + mw, strip.bottom - 10.0f);
        p.FillRoundRect(bar, 3.0f, colors_.secondary_container);
        const float fv = std::clamp(meters[i].value, 0.0f, 1.0f);
        if (fv > 0.01f) {
            p.FillRoundRect(D2D1::RectF(bar.left, bar.top, bar.left + std::max(6.0f, (bar.right - bar.left) * fv), bar.bottom), 3.0f,
                            fv > 0.9f && i < 2 ? colors_.error : colors_.primary);
        }
    }

    // ---- Center column: Compact M3E Calendar card ----
    p.FillRoundRect(c1, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    int year = now.wYear, month = now.wMonth + cal_offset_;
    while (month < 1) { month += 12; --year; }
    while (month > 12) { month -= 12; ++year; }
    SYSTEMTIME first{};
    first.wYear = static_cast<WORD>(year);
    first.wMonth = static_cast<WORD>(month);
    first.wDay = 1;
    FILETIME ft{};
    SystemTimeToFileTime(&first, &ft);
    FileTimeToSystemTime(&ft, &first);
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    auto days_in = [](int y, int mo) {
        const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        return mo == 2 && leap ? 29 : kDays[mo - 1];
    };
    const int lead = (first.wDayOfWeek + 6) % 7;
    const int prev_days = days_in(month == 1 ? year - 1 : year, month == 1 ? 12 : month - 1);
    const int count = days_in(year, month);

    wchar_t mon_title[64]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &first, L"MMM yyyy", mon_title, 64, nullptr);
    std::wstring mtitle = mon_title;
    if (!mtitle.empty()) mtitle[0] = static_cast<wchar_t>(std::towupper(mtitle[0]));
    const D2D1_RECT_F mpill = D2D1::RectF(c1.left + 12.0f, c1.top + 12.0f, c1.right - 74.0f, c1.top + 40.0f);
    p.FillRoundRect(mpill, iis::rounding::kFull, IsHover(HotId::CalToday) ? colors_.layer2_hover : colors_.layer2);
    p.Text(mtitle, mpill, colors_.on_layer2, Font(13.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    AddHot(mpill, HotId::CalToday);
    for (const auto& [id, icon, x] : {std::tuple{HotId::CalPrev, L"chevron_left", c1.right - 56.0f},
                                      std::tuple{HotId::CalNext, L"chevron_right", c1.right - 26.0f}}) {
        p.FillCircle(x, Center(mpill), 13.0f, IsHover(id) ? colors_.layer2_hover : colors_.layer2);
        p.Icon(icon, x, Center(mpill), 18.0f, colors_.on_layer2);
        AddHot(D2D1::RectF(x - 13.0f, mpill.top, x + 13.0f, mpill.bottom), id);
    }

    const float gx = c1.left + 10.0f, gw = (c1.right - c1.left - 20.0f) / 7.0f;
    float cy = mpill.bottom + 10.0f;
    SYSTEMTIME mon_day{};
    mon_day.wYear = 2024;
    mon_day.wMonth = 1;
    for (int i = 0; i < 7; ++i) {
        mon_day.wDay = static_cast<WORD>(1 + i);
        wchar_t dn[16]{};
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &mon_day, L"ddd", dn, 16, nullptr);
        std::wstring s = dn;
        while (!s.empty() && s.back() == L'.') s.pop_back();
        if (s.size() > 2) s.resize(2);
        if (!s.empty()) s[0] = static_cast<wchar_t>(std::towupper(s[0]));
        p.Text(s, D2D1::RectF(gx + gw * i, cy, gx + gw * (i + 1), cy + 16.0f), colors_.subtext, Font(11.0f, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    cy += 20.0f;
    const float rh = (c1.bottom - 10.0f - cy) / 6.0f;
    const int today_cell = cal_offset_ == 0 ? lead + now.wDay - 1 : -1;
    if (today_cell >= 0) {
        const float ry = cy + rh * static_cast<float>(today_cell / 7);
        p.FillRoundRect(D2D1::RectF(gx, ry + 2.0f, c1.right - 10.0f, ry + rh - 2.0f), (rh - 4.0f) * 0.5f, colors_.layer2);
    }
    for (int cell = 0; cell < 42; ++cell) {
        int day = cell - lead + 1;
        bool other = false;
        if (day < 1) { day += prev_days; other = true; }
        else if (day > count) { day -= count; other = true; }
        const float x0 = gx + gw * static_cast<float>(cell % 7);
        const float y0 = cy + rh * static_cast<float>(cell / 7);
        const D2D1_RECT_F box = D2D1::RectF(x0, y0, x0 + gw, y0 + rh);
        const bool is_today = cell == today_cell;
        if (is_today) p.FillCircle(MidX(box), Center(box), std::min(gw, rh) * 0.5f - 1.5f, colors_.primary);
        p.Text(std::to_wstring(day), box, is_today ? colors_.on_primary : other ? colors_.subtext.WithAlpha(0.45f) : colors_.on_layer1,
               Font(12.0f, is_today ? 700.0f : 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // ---- Right column: Customizable Transparent GIF / Image Stage + Compact Media Link ----
    const D2D1_RECT_F art_card = D2D1::RectF(c2.left, c2.top, c2.right, c2.bottom - 58.0f - kGap);
    const D2D1_RECT_F media_link = D2D1::RectF(c2.left, art_card.bottom + kGap, c2.right, c2.bottom);

    p.PushRoundMask(art_card, iis::rounding::kNormal);
    p.FillRect(art_card, colors_.layer1);
    // Soft expressive M3E ambient backdrop so transparent GIFs/stickers pop cleanly.
    const float glow_r = std::min(art_card.right - art_card.left, art_card.bottom - art_card.top) * 0.42f;
    p.FillCircle(MidX(art_card) - 18.0f, Center(art_card) + 8.0f, glow_r, colors_.primary_container.WithAlpha(dark_ ? 0.24f : 0.36f));
    p.FillCircle(MidX(art_card) + 26.0f, Center(art_card) - 14.0f, glow_r * 0.72f,
                 colors_.secondary_container.WithAlpha(dark_ ? 0.22f : 0.34f));
    if (art_ && !art_->frames.empty()) {
        DrawArt(p, Inset(art_card, 14.0f, 14.0f));
    } else {
        const float cx = MidX(art_card), cy = Center(art_card) - 14.0f;
        p.FillCircle(cx, cy, 30.0f, colors_.primary_container);
        p.Icon(L"add_photo_alternate", cx, cy, 28.0f, colors_.on_primary_container);
        p.Text(T(L"Your GIF or image", L"Tu GIF o imagen"),
               D2D1::RectF(art_card.left + 12.0f, cy + 36.0f, art_card.right - 12.0f, cy + 56.0f), colors_.on_layer1, Font(13.0f, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Text(T(L"Click to customize", L"Toca para personalizar"),
               D2D1::RectF(art_card.left + 12.0f, cy + 56.0f, art_card.right - 12.0f, cy + 74.0f), colors_.subtext, Font(11.5f, 500.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(art_card, HotId::ArtPick);
    }
    p.PopLayer();

    // Subtle floating customize button(s) on the top-right of the GIF card.
    const D2D1_RECT_F pick_r = D2D1::RectF(art_card.right - 38.0f, art_card.top + 10.0f, art_card.right - 10.0f, art_card.top + 38.0f);
    p.FillRoundRect(pick_r, iis::rounding::kFull,
                    IsHover(HotId::ArtPick) ? colors_.primary_container : colors_.layer0.WithAlpha(0.76f));
    p.Icon(L"add_photo_alternate", MidX(pick_r), Center(pick_r), 16.0f,
           IsHover(HotId::ArtPick) ? colors_.on_primary_container : colors_.on_layer0);
    AddHot(pick_r, HotId::ArtPick);
    if (art_custom_) {
        const D2D1_RECT_F clr_r = D2D1::RectF(pick_r.left - 34.0f, art_card.top + 10.0f, pick_r.left - 6.0f, art_card.top + 38.0f);
        p.FillRoundRect(clr_r, iis::rounding::kFull,
                        IsHover(HotId::ArtClear) ? colors_.error.WithAlpha(0.22f) : colors_.layer0.WithAlpha(0.76f));
        p.Icon(L"restart_alt", MidX(clr_r), Center(clr_r), 16.0f, IsHover(HotId::ArtClear) ? colors_.error : colors_.on_layer0);
        AddHot(clr_r, HotId::ArtClear);
    }

    // Compact Now-Playing link pill (opens the single Media tab; no duplicate playback controls).
    const bool has = media_.has_session && !media_.title.empty();
    p.FillRoundRect(media_link, iis::rounding::kNormal, SurfaceFill(IsHover(HotId::GoMedia) ? colors_.layer1_hover : colors_.layer1));
    AddHot(media_link, HotId::GoMedia);
    const D2D1_RECT_F mini_art = D2D1::RectF(media_link.left + 10.0f, Center(media_link) - 19.0f, media_link.left + 48.0f, Center(media_link) + 19.0f);
    if (ID2D1Bitmap1* cov = CoverBitmap(p.Ctx())) {
        const auto* art = media_.art.get();
        const float iw = static_cast<float>(art->width), ih = static_cast<float>(art->height), side = std::min(iw, ih);
        const D2D1_RECT_F src = D2D1::RectF((iw - side) * 0.5f, (ih - side) * 0.5f, (iw + side) * 0.5f, (ih + side) * 0.5f);
        p.PushRoundMask(mini_art, 10.0f);
        p.Ctx()->DrawBitmap(cov, &mini_art, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
        p.PopLayer();
    } else {
        p.FillRoundRect(mini_art, 10.0f, has ? colors_.primary_container : colors_.layer2);
        p.Icon(L"music_note", MidX(mini_art), Center(mini_art), 20.0f, has ? colors_.on_primary_container : colors_.subtext);
    }
    const float tx0 = mini_art.right + 10.0f;
    const float tx1 = media_link.right - (has && media_.playing ? 36.0f : 28.0f);
    p.Text(has ? media_.title : std::wstring(T(L"Media player", L"Reproductor")),
           D2D1::RectF(tx0, media_link.top + 10.0f, tx1, Center(media_link) + 1.0f), colors_.on_layer0, Font(12.5f, 700.0f));
    p.Text(has ? (media_.artist.empty() ? std::wstring(T(L"Open player", L"Abrir reproductor")) : media_.artist)
               : std::wstring(T(L"Open Media tab", L"Abrir pestaña Música")),
           D2D1::RectF(tx0, Center(media_link) + 1.0f, tx1, media_link.bottom - 9.0f), colors_.subtext, Font(11.0f, 500.0f));
    if (has && media_.playing) {
        p.FillCircle(media_link.right - 29.0f, Center(media_link), 3.5f, colors_.primary);
    }
    p.Icon(L"chevron_right", media_link.right - 16.0f, Center(media_link), 18.0f, colors_.subtext);
}

void TopHub::DrawMediaTab(Painter& p, D2D1_RECT_F r) {
    const bool has = media_.has_session && !media_.title.empty();
    const float left_w = std::round((r.right - r.left - kGap) * 0.45f);
    const D2D1_RECT_F player_r = D2D1::RectF(r.left, r.top, r.left + left_w, r.bottom);
    const D2D1_RECT_F lyrics_r = D2D1::RectF(player_r.right + kGap, r.top, r.right, r.bottom);

    // ---- Left card: Compact Expressive Media Player ----
    p.PushRoundMask(player_r, iis::rounding::kNormal);
    if (ID2D1Bitmap1* ban = BannerBitmap(p.Ctx())) {
        const float side = std::max(player_r.right - player_r.left, player_r.bottom - player_r.top) * 1.2f;
        const D2D1_RECT_F dst = D2D1::RectF(MidX(player_r) - side * 0.5f, Center(player_r) - side * 0.5f,
                                            MidX(player_r) + side * 0.5f, Center(player_r) + side * 0.5f);
        p.Ctx()->DrawBitmap(ban, &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
        p.FillRect(player_r, colors_.layer0.WithAlpha(dark_ ? 0.64f : 0.52f));
    } else {
        p.FillRect(player_r, colors_.layer1);
    }
    p.PopLayer();

    const float pad = 16.0f;
    const float art_s = 88.0f;
    const D2D1_RECT_F art_r = D2D1::RectF(player_r.left + pad, player_r.top + pad, player_r.left + pad + art_s, player_r.top + pad + art_s);
    if (ID2D1Bitmap1* cov = CoverBitmap(p.Ctx())) {
        const auto* art = media_.art.get();
        const float iw = static_cast<float>(art->width), ih = static_cast<float>(art->height), side = std::min(iw, ih);
        const D2D1_RECT_F src = D2D1::RectF((iw - side) * 0.5f, (ih - side) * 0.5f, (iw + side) * 0.5f, (ih + side) * 0.5f);
        p.Shadow(art_r, 16.0f, ColorRgba{0, 0, 0, 0.35f}, 8.0f, 3.0f);
        p.PushRoundMask(art_r, 16.0f);
        p.Ctx()->DrawBitmap(cov, &art_r, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
        p.PopLayer();
    } else {
        p.FillRoundRect(art_r, 16.0f, colors_.layer2);
        p.Icon(L"album", MidX(art_r), Center(art_r), 38.0f, colors_.subtext);
    }

    const ColorRgba fg = colors_.on_layer0;
    const float tx = art_r.right + 14.0f;
    const float tr = player_r.right - pad;
    p.Text(has ? media_.title : std::wstring(T(L"Nothing playing", L"Nada sonando")),
           D2D1::RectF(tx, art_r.top + 6.0f, tr, art_r.top + 32.0f), fg, Font(15.5f, 700.0f));
    p.Text(has ? media_.artist : std::wstring(T(L"Open Spotify or YouTube", L"Abre Spotify o YouTube")),
           D2D1::RectF(tx, art_r.top + 34.0f, tr, art_r.top + 56.0f), fg.WithAlpha(0.82f), Font(13.0f, 500.0f));
    if (has && !media_.album.empty()) {
        p.Text(media_.album, D2D1::RectF(tx, art_r.top + 58.0f, tr, art_r.top + 76.0f), fg.WithAlpha(0.60f), Font(11.5f, 500.0f));
    }

    const double pos = media_.PositionNow();
    const float frac = (has && media_.duration_s > 0.0) ? static_cast<float>(std::clamp(pos / media_.duration_s, 0.0, 1.0)) : 0.0f;
    const float prog_y = art_r.bottom + 26.0f;
    DrawWavyProgress(p, D2D1::RectF(player_r.left + pad, prog_y, tr, prog_y + 16.0f), frac,
                     m3e::IsReducedMotion() ? 0.0f : media_phase_, colors_.primary, fg.WithAlpha(0.24f));
    if (has && media_.duration_s > 0.0) {
        p.Text(Duration(pos), D2D1::RectF(player_r.left + pad, prog_y + 17.0f, player_r.left + pad + 56.0f, prog_y + 32.0f),
               fg.WithAlpha(0.72f), Font(11.5f, 500.0f));
        p.Text(Duration(media_.duration_s), D2D1::RectF(tr - 56.0f, prog_y + 17.0f, tr, prog_y + 32.0f),
               fg.WithAlpha(0.72f), Font(11.5f, 500.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    // Transport controls + compact volume chip
    const float by = player_r.bottom - 34.0f;
    const float bx = player_r.left + pad + 92.0f;
    p.PushOpacity(has ? 1.0f : 0.45f);
    const D2D1_RECT_F play_r = D2D1::RectF(bx - 28.0f, by - 21.0f, bx + 28.0f, by + 21.0f);
    p.FillRoundRect(play_r, media_.playing ? 14.0f : 21.0f,
                    IsHover(HotId::Play) ? colors_.primary.Mix(colors_.on_primary, 0.88f) : colors_.primary);
    p.Icon(media_.playing ? L"pause" : L"play_arrow", bx, by, 26.0f, colors_.on_primary, 1.0f);
    if (has) AddHot(play_r, HotId::Play);
    for (const auto& [id, icon, x] : {std::tuple{HotId::Prev, L"skip_previous", bx - 54.0f},
                                      std::tuple{HotId::Next, L"skip_next", bx + 54.0f}}) {
        p.FillCircle(x, by, 18.0f, IsHover(id) ? fg.WithAlpha(0.18f) : fg.WithAlpha(0.08f));
        p.Icon(icon, x, by, 22.0f, fg, 1.0f);
        if (has) AddHot(D2D1::RectF(x - 18.0f, by - 18.0f, x + 18.0f, by + 18.0f), id);
    }
    p.PopLayer();

    vol_box_ = D2D1::RectF(tr - 74.0f, by - 17.0f, tr, by + 17.0f);
    p.FillRoundRect(vol_box_, iis::rounding::kFull, IsHover(HotId::Mute) ? fg.WithAlpha(0.16f) : fg.WithAlpha(0.09f));
    p.Icon(audio_.muted ? L"volume_off" : audio_.volume < 0.45f ? L"volume_down" : L"volume_up",
           vol_box_.left + 17.0f, by, 17.0f, audio_.muted ? colors_.error : fg);
    p.Text(audio_.muted ? L"0%" : (std::to_wstring(static_cast<int>(std::lround(audio_.volume * 100.0f))) + L"%"),
           D2D1::RectF(vol_box_.left + 28.0f, vol_box_.top, vol_box_.right - 8.0f, vol_box_.bottom), fg,
           Font(11.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
    AddHot(vol_box_, HotId::Mute);

    // ---- Right card: Live Synchronized Lyrics (LRCLIB) + Visualizer fallback ----
    p.FillRoundRect(lyrics_r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    const D2D1_RECT_F lhead = D2D1::RectF(lyrics_r.left + 14.0f, lyrics_r.top + 10.0f, lyrics_r.right - 12.0f, lyrics_r.top + 38.0f);
    p.Icon(L"lyrics", lhead.left + 10.0f, Center(lhead), 17.0f, colors_.primary, 1.0f);
    const std::wstring ltitle = !lyrics_enabled_ ? T(L"Lyrics paused", L"Letras desactivadas")
                                : (lyrics_ && lyrics_->synced) ? T(L"Synced lyrics", L"Letra sincronizada")
                                                               : T(L"Lyrics", L"Letra");
    p.Text(ltitle, D2D1::RectF(lhead.left + 24.0f, lhead.top, lhead.right - 84.0f, lhead.bottom), colors_.on_layer1, Font(13.0f, 600.0f));
    const D2D1_RECT_F lbtn = D2D1::RectF(lhead.right - 74.0f, lhead.top + 2.0f, lhead.right, lhead.bottom - 2.0f);
    p.FillRoundRect(lbtn, iis::rounding::kFull,
                    lyrics_enabled_ ? (IsHover(HotId::LyricsToggle) ? colors_.primary_container_hover : colors_.primary_container)
                                    : (IsHover(HotId::LyricsToggle) ? colors_.layer2_hover : colors_.layer2));
    p.Text(lyrics_enabled_ ? T(L"Active", L"Activa") : T(L"Off", L"Apagada"), lbtn,
           lyrics_enabled_ ? colors_.on_primary_container : colors_.subtext, Font(11.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    AddHot(lbtn, HotId::LyricsToggle);

    lyrics_box_ = D2D1::RectF(lyrics_r.left + 12.0f, lhead.bottom + 4.0f, lyrics_r.right - 12.0f, lyrics_r.bottom - 12.0f);
    p.PushRoundMask(lyrics_box_, iis::rounding::kSmall);

    if (has && lyrics_enabled_ && lyrics_ && !lyrics_->lines.empty()) {
        const size_t n = lyrics_->lines.size();
        if (lyric_focus_.size() != n) lyric_focus_.assign(n, 0.0f);
        int active = -1;
        if (lyrics_->synced) {
            active = lyrics_->LineAt(pos + 0.25);
        } else if (media_.duration_s > 0.0) {
            active = static_cast<int>(std::clamp(pos / media_.duration_s, 0.0, 0.9999) * static_cast<double>(n));
        }

        const float line_h = 34.0f;
        const float box_h = lyrics_box_.bottom - lyrics_box_.top;
        const float content_h = static_cast<float>(n) * line_h + box_h * 0.45f;
        lyrics_max_scroll_ = std::max(0.0f, content_h - box_h);
        if (GetTickCount64() >= lyrics_manual_until_ && active >= 0) {
            const float target = std::clamp(static_cast<float>(active) * line_h - box_h * 0.34f, 0.0f, lyrics_max_scroll_);
            lyrics_scroll_.SetTarget(target);
        }

        const float y0 = lyrics_box_.top + 10.0f - lyrics_scroll_.value;
        // Gliding highlight pill smoothly tracks the active lyric line.
        const float hl_a = std::clamp(lyric_hl_alpha_.value, 0.0f, 1.0f);
        if (hl_a > 0.01f) {
            const float hy = y0 + lyric_hl_y_.value;
            const D2D1_RECT_F hl = D2D1::RectF(lyrics_box_.left + 4.0f, hy + 1.0f, lyrics_box_.right - 4.0f, hy + line_h - 1.0f);
            p.FillRoundRect(hl, 11.0f, colors_.primary_container.WithAlpha((dark_ ? 0.48f : 0.64f) * hl_a));
        }

        for (size_t i = 0; i < n; ++i) {
            const float ly = y0 + static_cast<float>(i) * line_h;
            if (ly + line_h < lyrics_box_.top - 8.0f || ly > lyrics_box_.bottom + 8.0f) continue;
            const float f = std::clamp(lyric_focus_[i], 0.0f, 1.0f);
            const bool is_next = static_cast<int>(i) == active + 1;
            const ColorRgba base_col = is_next ? colors_.on_layer1.WithAlpha(0.84f)
                                               : colors_.subtext.WithAlpha(static_cast<int>(i) < active ? 0.42f : 0.62f);
            const ColorRgba tc = ColorRgba::Lerp(base_col, colors_.on_primary_container, f);
            const float slide_x = 5.0f * f;
            const float font_sz = 13.0f + 2.4f * f;
            const D2D1_RECT_F row = D2D1::RectF(lyrics_box_.left + 12.0f + slide_x, ly, lyrics_box_.right - 10.0f, ly + line_h);
            p.Text(lyrics_->lines[i].text, row, tc, Font(font_sz, f > 0.45f ? 700.0f : 500.0f));
        }

        // Soft top & bottom gradient fade masks so scrolling lyrics melt cleanly into the edges.
        auto draw_fade = [&](float y_a, float y_b, const ColorRgba& c_a, const ColorRgba& c_b) {
            const D2D1_GRADIENT_STOP stops[2] = {{0.0f, c_a.ToD2D()}, {1.0f, c_b.ToD2D()}};
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
            if (SUCCEEDED(p.Ctx()->CreateGradientStopCollection(stops, 2, &coll)) &&
                SUCCEEDED(p.Ctx()->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, y_a), D2D1::Point2F(0, y_b)), coll.Get(), &brush))) {
                p.Ctx()->FillRectangle(D2D1::RectF(lyrics_box_.left, std::min(y_a, y_b), lyrics_box_.right, std::max(y_a, y_b)),
                                       brush.Get());
            }
        };
        draw_fade(lyrics_box_.top, lyrics_box_.top + 20.0f, colors_.layer1, colors_.layer1.WithAlpha(0.0f));
        draw_fade(lyrics_box_.bottom - 22.0f, lyrics_box_.bottom, colors_.layer1.WithAlpha(0.0f), colors_.layer1);
    } else if (has && lyrics_enabled_ && lyrics_loading_) {
        const float cx = MidX(lyrics_box_), cy = Center(lyrics_box_);
        p.FillCircle(cx, cy - 16.0f, 24.0f, colors_.primary_container.WithAlpha(0.6f));
        p.Icon(L"graphic_eq", cx, cy - 16.0f, 24.0f, colors_.on_primary_container);
        p.Text(T(L"Fetching synced lyrics…", L"Buscando letra sincronizada…"),
               D2D1::RectF(lyrics_box_.left + 12.0f, cy + 16.0f, lyrics_box_.right - 12.0f, cy + 36.0f), colors_.subtext,
               Font(12.5f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    } else if (has) {
        // Expressive M3E ambient equalizer when a track has no lyrics (or lyrics toggled off).
        const float cx = MidX(lyrics_box_), cy = Center(lyrics_box_) - 12.0f;
        constexpr int kBars = 15;
        const float bar_w = 8.0f, bar_gap = 6.0f;
        const float total_w = kBars * bar_w + (kBars - 1) * bar_gap;
        const float x0 = cx - total_w * 0.5f;
        const float t = m3e::IsReducedMotion() ? 0.0f : media_phase_ * 1.4f;
        for (int i = 0; i < kBars; ++i) {
            const float dist = std::fabs(static_cast<float>(i) - (kBars - 1) * 0.5f) / ((kBars - 1) * 0.5f);
            const float env = 1.0f - 0.55f * dist * dist;
            const float wave = (media_.playing && !m3e::IsReducedMotion())
                ? (0.32f + 0.68f * (0.5f + 0.5f * std::sin(t * (1.3f + (i % 4) * 0.35f) + static_cast<float>(i) * 0.85f)))
                : 0.22f;
            const float bh = std::max(10.0f, 68.0f * env * wave);
            const D2D1_RECT_F bar = D2D1::RectF(x0 + i * (bar_w + bar_gap), cy - bh * 0.5f, x0 + i * (bar_w + bar_gap) + bar_w, cy + bh * 0.5f);
            p.FillRoundRect(bar, 4.0f, i % 2 == 0 ? colors_.primary.WithAlpha(media_.playing ? 0.85f : 0.35f)
                                                  : colors_.primary_container);
        }
        p.Text(lyrics_enabled_ ? T(L"No lyrics found for this track", L"Sin letra disponible para esta pista")
                               : T(L"Lyrics are turned off", L"Letras desactivadas"),
               D2D1::RectF(lyrics_box_.left + 12.0f, cy + 48.0f, lyrics_box_.right - 12.0f, cy + 68.0f), colors_.subtext,
               Font(12.0f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        const float cx = MidX(lyrics_box_), cy = Center(lyrics_box_) - 14.0f;
        p.FillCircle(cx, cy, 28.0f, colors_.layer2);
        p.Icon(L"queue_music", cx, cy, 28.0f, colors_.subtext);
        p.Text(T(L"Live lyrics appear here", L"La letra en vivo aparecerá aquí"),
               D2D1::RectF(lyrics_box_.left + 16.0f, cy + 36.0f, lyrics_box_.right - 16.0f, cy + 56.0f), colors_.on_layer1,
               Font(13.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Text(T(L"Play music in Spotify, YouTube or any app", L"Abre Spotify, YouTube o tu reproductor"),
               D2D1::RectF(lyrics_box_.left + 14.0f, cy + 56.0f, lyrics_box_.right - 14.0f, cy + 74.0f), colors_.subtext,
               Font(11.5f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    p.PopLayer();
}

void TopHub::DrawPerformanceTab(Painter& p, D2D1_RECT_F r) {
    const float top_h = 114.0f;
    const float col_w = (r.right - r.left - kGap * 2.0f) / 3.0f;
    struct Gauge {
        const wchar_t* icon;
        const wchar_t* title;
        float val;
    };
    const Gauge gauges[] = {
        {L"memory", L"CPU", resources_.cpu},
        {L"memory_alt", L"RAM", resources_.memory},
        {L"swap_horiz", L"Swap", resources_.swap},
    };
    for (int i = 0; i < 3; ++i) {
        const D2D1_RECT_F card = D2D1::RectF(r.left + i * (col_w + kGap), r.top, r.left + i * (col_w + kGap) + col_w, r.top + top_h);
        p.FillRoundRect(card, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
        const float cx = card.left + 52.0f, cy = Center(card), rad = 32.0f;
        p.StrokeRoundRect(D2D1::RectF(cx - rad, cy - rad, cx + rad, cy + rad), rad, colors_.secondary_container, 8.0f);
        const float v = std::clamp(gauges[i].val, 0.0f, 0.999f);
        if (v > 0.005f) p.Arc(cx, cy, rad, v, v > 0.9f ? colors_.error : colors_.primary, 8.0f);
        p.Text(std::to_wstring(std::lround(gauges[i].val * 100.0f)) + L"%", D2D1::RectF(cx - rad, cy - 12.0f, cx + rad, cy + 12.0f),
               colors_.on_layer0, Font(15.5f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Icon(gauges[i].icon, card.left + 106.0f, cy - 12.0f, 18.0f, colors_.primary);
        p.Text(gauges[i].title, D2D1::RectF(card.left + 120.0f, cy - 24.0f, card.right - 12.0f, cy), colors_.on_layer0, Font(16.0f, 700.0f));
        const std::wstring status = v > 0.85f ? T(L"High load", L"Carga alta") : v > 0.5f ? T(L"Active", L"Activo") : T(L"Calm", L"Normal");
        p.Text(status, D2D1::RectF(card.left + 98.0f, cy + 4.0f, card.right - 12.0f, cy + 24.0f), colors_.subtext, Font(12.0f, 500.0f));
    }

    // Bottom live sparkline chart card
    const D2D1_RECT_F chart_card = D2D1::RectF(r.left, r.top + top_h + kGap, r.right, r.bottom);
    p.FillRoundRect(chart_card, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    p.Text(T(L"Live activity (CPU · RAM)", L"Actividad en vivo (CPU · RAM)"),
           D2D1::RectF(chart_card.left + 16.0f, chart_card.top + 10.0f, chart_card.right - 160.0f, chart_card.top + 30.0f),
           colors_.on_layer1, Font(13.0f, 600.0f));
    p.Text(Uptime(), D2D1::RectF(chart_card.right - 160.0f, chart_card.top + 10.0f, chart_card.right - 16.0f, chart_card.top + 30.0f),
           colors_.subtext, Font(12.0f, 500.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);

    const D2D1_RECT_F plot = D2D1::RectF(chart_card.left + 16.0f, chart_card.top + 36.0f, chart_card.right - 16.0f, chart_card.bottom - 14.0f);
    for (int g = 0; g <= 2; ++g) {
        const float gy = plot.top + (plot.bottom - plot.top) * (static_cast<float>(g) * 0.5f);
        p.FillRect(D2D1::RectF(plot.left, gy, plot.right, gy + 1.0f), colors_.outline_variant.WithAlpha(0.35f));
    }
    auto build_pts = [&](const std::deque<float>& hist) {
        std::vector<D2D1_POINT_2F> pts;
        if (hist.size() < 2) return pts;
        const float dx = (plot.right - plot.left) / static_cast<float>(kHistoryMax - 1);
        const size_t offset = kHistoryMax - hist.size();
        for (size_t i = 0; i < hist.size(); ++i) {
            const float x = plot.left + dx * static_cast<float>(offset + i);
            const float y = plot.bottom - (plot.bottom - plot.top) * std::clamp(hist[i], 0.02f, 0.98f);
            pts.push_back(D2D1::Point2F(x, y));
        }
        return pts;
    };
    const auto ram_pts = build_pts(ram_hist_);
    const auto cpu_pts = build_pts(cpu_hist_);
    if (ram_pts.size() >= 2) {
        DrawFilledArea(p.Ctx(), ram_pts, plot.bottom, colors_.secondary_container.WithAlpha(0.45f), colors_.secondary_container.WithAlpha(0.02f));
        DrawPolyline(p.Ctx(), ram_pts, colors_.on_secondary_container.WithAlpha(0.7f), 2.0f);
    }
    if (cpu_pts.size() >= 2) {
        DrawFilledArea(p.Ctx(), cpu_pts, plot.bottom, colors_.primary.WithAlpha(0.38f), colors_.primary.WithAlpha(0.02f));
        DrawPolyline(p.Ctx(), cpu_pts, colors_.primary, 2.5f);
    }
}

void TopHub::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();

    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float dy = -22.0f * (1.0f - v);
    const float sc = 0.97f + 0.03f * v;
    const D2D1_RECT_F card = D2D1::RectF(kElev, kElev + dy, w - kElev, h - kElev + dy);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(MidX(card), card.top)));
    p.PushOpacity(std::min(1.0f, v * 1.35f));

    if (macos_mode_) {
        p.GlassPanel(card, 22.0f, colors_.layer0, dark_, 0.90f, true);
    } else {
        p.Shadow(card, kRadius, ColorRgba{0, 0, 0, 0.48f}, 12.0f, 4.0f);
        p.FillRoundRect(card, kRadius, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(card, kRadius, colors_.layer0_border, 1.0f);
    }

    const D2D1_RECT_F head = D2D1::RectF(card.left + kPad, card.top + 6.0f, card.right - kPad, card.top + 6.0f + kHeaderH);
    DrawHeader(p, head);
    const D2D1_RECT_F body = D2D1::RectF(card.left + kPad, head.bottom + 8.0f, card.right - kPad, card.bottom - kPad);
    switch (tab_) {
        case Tab::Dashboard: DrawDashboard(p, body); break;
        case Tab::Media: DrawMediaTab(p, body); break;
        case Tab::Performance: DrawPerformanceTab(p, body); break;
    }

    p.PopLayer();
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}

} // namespace loom::shell
