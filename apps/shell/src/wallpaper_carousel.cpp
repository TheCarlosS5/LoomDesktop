#include "wallpaper_carousel.h"
#include "booru.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/secrets.h"
#include "loom/sys/wallpaper.h"

#include <knownfolders.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <filesystem>
#include <thread>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;
namespace fs = std::filesystem;

namespace {

constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kCardW = 1040.0f;
constexpr float kCardH = 382.0f;
constexpr float kRadius = iis::rounding::kLarge;
constexpr float kHeaderH = 54.0f;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

bool IsImageExt(const std::wstring& ext) {
    const std::wstring e = Lower(ext);
    return e == L".jpg" || e == L".jpeg" || e == L".png" || e == L".webp" || e == L".bmp";
}

bool HasAnyImage(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && IsImageExt(entry.path().extension().wstring())) return true;
    }
    return false;
}

std::wstring KnownPicturesDir() {
    PWSTR base = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &base)) && base) {
        out = base;
        CoTaskMemFree(base);
    }
    return out;
}

} // namespace

// ======================================================================================

bool WallpaperCarousel::Init(const iis::Colors& colors, const std::wstring& dir) {
    colors_ = colors;
    configured_dir_ = dir;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    const UINT dpi = loom::m3e::LoomDpiForMonitor(monitor);
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = true;
    return Create(L"LoomDesktop Wallpapers", 0, 0, 1, 1, dpi, opts);
}

void WallpaperCarousel::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void WallpaperCarousel::SetDirectory(const std::wstring& dir) {
    if (dir == configured_dir_) return;
    configured_dir_ = dir;
    if (open_) {
        ScanFolder();
        RequestFrame();
    }
}

void WallpaperCarousel::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int work_w = mi.rcWork.right - mi.rcWork.left;
    const int work_h = mi.rcWork.bottom - mi.rcWork.top;
    const int w = std::min(static_cast<int>(std::ceil((kCardW + kElev * 2) * s)), work_w);
    const int h = std::min(static_cast<int>(std::ceil((kCardH + kElev * 2) * s)), work_h);
    SetBounds(mi.rcWork.left + (work_w - w) / 2, mi.rcWork.top + (work_h - h) / 2, w, h);
}

std::wstring WallpaperCarousel::ResolveFolder() const {
    std::error_code ec;
    if (!configured_dir_.empty() && fs::is_directory(configured_dir_, ec)) return configured_dir_;
    const fs::path loom_wall = fs::path(sys::LoomDataPath(L"wallpapers"));
    if (HasAnyImage(loom_wall)) return loom_wall.wstring();
    const std::wstring pics = KnownPicturesDir();
    if (!pics.empty()) {
        const fs::path pics_wall = fs::path(pics) / L"Wallpapers";
        if (HasAnyImage(pics_wall)) return pics_wall.wstring();
        if (HasAnyImage(pics)) return pics;
    }
    // Fall back to Windows' built-in wallpapers folder so a fresh machine always has previews.
    wchar_t win[MAX_PATH]{};
    if (GetWindowsDirectoryW(win, MAX_PATH)) {
        const fs::path win_wall = fs::path(win) / L"Web\\Wallpaper\\Windows";
        if (HasAnyImage(win_wall)) return win_wall.wstring();
    }
    return loom_wall.wstring();
}

void WallpaperCarousel::ScanFolder() {
    ++scan_epoch_;
    decoding_.clear();
    items_.clear();
    selected_ = 0;
    active_dir_ = ResolveFolder();
    current_wallpaper_ = Lower(sys::GetCurrentWallpaperPath());

    std::error_code ec;
    if (fs::is_directory(active_dir_, ec)) {
        for (const auto& entry : fs::directory_iterator(active_dir_, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (!IsImageExt(entry.path().extension().wstring())) continue;
            Entry e;
            e.path = entry.path().wstring();
            e.name = entry.path().stem().wstring();
            items_.push_back(std::move(e));
        }
    }
    std::sort(items_.begin(), items_.end(), [](const Entry& a, const Entry& b) { return Lower(a.name) < Lower(b.name); });

    // Start centered on the current wallpaper if it lives in this folder.
    for (size_t i = 0; i < items_.size(); ++i) {
        if (Lower(items_[i].path) == current_wallpaper_) {
            selected_ = static_cast<int>(i);
            break;
        }
    }
    index_spring_.Snap(static_cast<float>(selected_));
    RequestNearbyThumbs();
}

void WallpaperCarousel::RequestNearbyThumbs() {
    if (items_.empty() || !Hwnd()) return;
    const int n = static_cast<int>(items_.size());
    const int lo = std::max(0, selected_ - 4);
    const int hi = std::min(n - 1, selected_ + 4);
    const uint64_t epoch = scan_epoch_;
    const HWND hwnd = Hwnd();

    for (int i = lo; i <= hi; ++i) {
        const Entry& e = items_[static_cast<size_t>(i)];
        if (e.thumb || e.failed || decoding_.count(e.path)) continue;
        decoding_.insert(e.path);
        const std::wstring path = e.path;
        std::thread([this, hwnd, epoch, path] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            auto anim = sys::DecodeAnimation(path, 520, 300, 1);
            CoUninitialize();
            DCompWindow::PostUiTask(hwnd, [this, epoch, path, anim = std::move(anim)]() mutable {
                if (epoch != scan_epoch_) return;
                decoding_.erase(path);
                for (auto& item : items_) {
                    if (item.path == path) {
                        if (anim && !anim->frames.empty()) item.thumb = std::move(anim);
                        else item.failed = true;
                        break;
                    }
                }
                if (IsVisible()) RequestFrame();
            });
        }).detach();
    }
}

void WallpaperCarousel::Toggle() {
    open_ ? Dismiss() : Open();
}

void WallpaperCarousel::Open() {
    if (open_) {
        ShowActivated();
        return;
    }
    open_ = true;
    if (!random_busy_) status_text_.clear();
    Reposition();
    ScanFolder();
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void WallpaperCarousel::Dismiss() {
    if (!open_) return;
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

void WallpaperCarousel::Select(int index) {
    if (items_.empty()) return;
    const int clamped = std::clamp(index, 0, static_cast<int>(items_.size()) - 1);
    if (clamped == selected_) return;
    selected_ = clamped;
    index_spring_.SetTarget(static_cast<float>(selected_));
    RequestNearbyThumbs();
    RequestFrame();
}

void WallpaperCarousel::ApplySelected() {
    if (items_.empty() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) return;
    const std::wstring& path = items_[static_cast<size_t>(selected_)].path;
    if (SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, const_cast<wchar_t*>(path.c_str()), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
        current_wallpaper_ = Lower(path);
        status_text_.clear();
        loom::core::LogInfo(L"Wallpaper applied from carousel: " + path);
        RequestFrame();
    }
}

void WallpaperCarousel::ApplyRandom(bool anime) {
    if (random_busy_ || !Hwnd()) return;
    random_busy_ = true;
    status_text_ = anime ? T(L"Fetching random anime wallpaper (Konachan)…", L"Buscando fondo aleatorio de anime (Konachan)…")
                         : T(L"Fetching random wallpaper (Wallhaven)…", L"Buscando fondo serio aleatorio (Wallhaven)…");
    RequestFrame();
    BooruClient::FetchRandomWallpaper(Hwnd(), anime, [this, anime](std::wstring saved, std::wstring error) {
        random_busy_ = false;
        if (!saved.empty()) {
            current_wallpaper_ = Lower(saved);
            status_text_ = anime ? T(L"Applied random wallpaper from Konachan", L"Fondo aleatorio aplicado desde Konachan")
                                 : T(L"Applied random wallpaper from Wallhaven", L"Fondo serio aleatorio aplicado desde Wallhaven");
            // Rescan if we're looking at Loom's wallpapers folder (or default folder) so it shows up.
            if (configured_dir_.empty() || Lower(active_dir_) == Lower(sys::LoomDataPath(L"wallpapers"))) {
                ScanFolder();
            }
        } else {
            status_text_ = std::wstring(T(L"Could not fetch random wallpaper: ", L"No se pudo traer fondo aleatorio: ")) + error;
        }
        if (IsVisible()) RequestFrame();
    });
}

void WallpaperCarousel::PickFolder() {
    picking_ = true;
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    std::wstring chosen;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD opts = 0;
        if (SUCCEEDED(dialog->GetOptions(&opts))) dialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
        dialog->SetTitle(T(L"Choose wallpapers folder", L"Elige la carpeta de fondos"));
        Microsoft::WRL::ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED(dialog->Show(Hwnd())) && SUCCEEDED(dialog->GetResult(&item)) &&
            SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
            chosen = path;
            CoTaskMemFree(path);
        }
    }
    picking_ = false;
    if (!chosen.empty()) {
        configured_dir_ = chosen;
        if (on_dir_changed) on_dir_changed(chosen);
        ScanFolder();
    }
    if (open_) {
        ShowActivated();
        RequestFrame();
    }
}

bool WallpaperCarousel::OnTick(float dt) {
    bool active = false;
    active |= reveal_.Step(dt);
    active |= index_spring_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        for (auto& it : items_) it.bitmap.Reset();
        return false;
    }
    return active;
}

bool WallpaperCarousel::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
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

const WallpaperCarousel::Hot* WallpaperCarousel::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void WallpaperCarousel::OnPointerMove(float x, float y) {
    const Hot* h = HitTest(x, y);
    const Hot next = h ? *h : Hot{};
    if (next.id != hover_.id || next.a != hover_.a) {
        hover_ = next;
        RequestFrame();
    }
}

void WallpaperCarousel::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void WallpaperCarousel::OnPointerDown(PointerButton, float x, float y) {
    const Hot* h = HitTest(x, y);
    pressed_ = h ? *h : Hot{};
    RequestFrame();
}

void WallpaperCarousel::OnPointerUp(PointerButton button, float x, float y) {
    const Hot* h = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot{};
    RequestFrame();
    if (button != PointerButton::Left || !h || h->id != pressed.id || h->a != pressed.a) return;

    switch (h->id) {
        case HotId::Close: Dismiss(); break;
        case HotId::PickFolder: PickFolder(); break;
        case HotId::Apply: ApplySelected(); break;
        case HotId::RandomAnime: ApplyRandom(true); break;
        case HotId::RandomSerious: ApplyRandom(false); break;
        case HotId::Prev: Select(selected_ - 1); break;
        case HotId::Next: Select(selected_ + 1); break;
        case HotId::Card:
            if (h->a == selected_) ApplySelected();
            else Select(h->a);
            break;
        case HotId::None: break;
    }
}

void WallpaperCarousel::OnWheel(float delta, float, float) {
    if (delta > 0.0f) Select(selected_ - 1);
    else if (delta < 0.0f) Select(selected_ + 1);
}

void WallpaperCarousel::OnKeyDown(UINT vk) {
    if (!open_) return;
    if (vk == VK_ESCAPE) Dismiss();
    else if (vk == VK_LEFT) Select(selected_ - 1);
    else if (vk == VK_RIGHT) Select(selected_ + 1);
    else if (vk == VK_HOME) Select(0);
    else if (vk == VK_END && !items_.empty()) Select(static_cast<int>(items_.size()) - 1);
    else if (vk == VK_RETURN || vk == VK_SPACE) ApplySelected();
}

// ======================================================================================
// drawing

ID2D1Bitmap1* WallpaperCarousel::BitmapFor(ID2D1DeviceContext5* ctx, Entry& e) {
    if (!e.thumb || e.thumb->frames.empty()) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (!e.bitmap || e.generation != gen) {
        e.bitmap.Reset();
        e.generation = gen;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(e.thumb->width), static_cast<UINT32>(e.thumb->height)),
                          e.thumb->frames[0].data(), static_cast<UINT32>(e.thumb->width) * 4, props, &e.bitmap);
    }
    return e.bitmap.Get();
}

void WallpaperCarousel::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();

    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float sc = 0.96f + 0.04f * v;
    const D2D1_RECT_F card = Inset(D2D1::RectF(0, 0, w, h), kElev, kElev);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(MidX(card), Center(card))));
    p.PushOpacity(std::min(1.0f, v * 1.35f));

    if (macos_mode_) {
        p.GlassPanel(card, 22.0f, colors_.layer0, dark_, 0.80f, true);
    } else {
        p.Shadow(card, kRadius, ColorRgba{0, 0, 0, 0.52f}, 14.0f, 4.0f);
        p.FillRoundRect(card, kRadius, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(card, kRadius, colors_.layer0_border, 1.0f);
    }

    // Header bar
    const D2D1_RECT_F head = D2D1::RectF(card.left + 18.0f, card.top + 8.0f, card.right - 18.0f, card.top + 8.0f + kHeaderH);
    const float hcy = Center(head);
    p.FillCircle(head.left + 18.0f, hcy, 17.0f, colors_.primary_container);
    p.Icon(L"wallpaper", head.left + 18.0f, hcy, 19.0f, colors_.on_primary_container, 1.0f);

    // Action pills on the right (built right-to-left): Close, Apply, Folder, Random Serious, Random Anime.
    float rx = head.right;
    const D2D1_RECT_F close_r = D2D1::RectF(rx - 34.0f, hcy - 17.0f, rx, hcy + 17.0f);
    p.FillRoundRect(close_r, iis::rounding::kFull, IsHover(HotId::Close) ? colors_.layer1_hover : colors_.layer1);
    p.Icon(L"close", MidX(close_r), hcy, 19.0f, colors_.on_layer1);
    hots_.push_back({close_r, HotId::Close, 0});
    rx = close_r.left - 6.0f;

    auto pill_btn = [&](HotId id, const wchar_t* icon, const std::wstring& lbl, bool primary, bool disabled = false) {
        const FontSpec bf = Font(12.5f, primary ? 600.0f : 500.0f);
        const float bw = 42.0f + Painter::TextWidth(lbl, bf);
        const D2D1_RECT_F r = D2D1::RectF(rx - bw, hcy - 17.0f, rx, hcy + 17.0f);
        const bool hov = !disabled && IsHover(id);
        const ColorRgba bg = primary ? (hov ? colors_.primary.Mix(colors_.on_primary, 0.88f) : colors_.primary)
                                     : (hov ? colors_.secondary_container_hover : colors_.secondary_container);
        const ColorRgba fg = primary ? colors_.on_primary : colors_.on_secondary_container;
        p.PushOpacity(disabled ? 0.5f : 1.0f);
        p.FillRoundRect(r, iis::rounding::kFull, bg);
        p.Icon(icon, r.left + 17.0f, hcy, 17.0f, fg, primary ? 1.0f : 0.0f);
        p.Text(lbl, D2D1::RectF(r.left + 30.0f, r.top, r.right - 10.0f, r.bottom), fg, bf);
        p.PopLayer();
        if (!disabled) hots_.push_back({r, id, 0});
        rx = r.left - 6.0f;
    };

    if (!items_.empty()) pill_btn(HotId::Apply, L"check", T(L"Apply", L"Aplicar"), true);
    pill_btn(HotId::PickFolder, L"folder_open", T(L"Folder…", L"Carpeta…"), false);
    pill_btn(HotId::RandomSerious, L"landscape", T(L"Random", L"Aleatorio serio"), false, random_busy_);
    pill_btn(HotId::RandomAnime, L"auto_awesome", T(L"Konachan", L"Konachan"), false, random_busy_);

    std::wstring folder_name = fs::path(active_dir_).filename().wstring();
    if (folder_name.empty()) folder_name = active_dir_;
    const std::wstring title = std::wstring(T(L"Wallpapers · ", L"Fondos · ")) + folder_name;
    const float title_right = std::max(head.left + 160.0f, rx - 8.0f);
    p.Text(title, D2D1::RectF(head.left + 44.0f, head.top + 6.0f, title_right, head.top + 28.0f), colors_.on_layer0,
           Font(15.0f, 700.0f));
    const std::wstring sub = !status_text_.empty()
                                 ? status_text_
                                 : items_.empty()
                                       ? std::wstring(T(L"No images found in this folder", L"No hay imágenes en esta carpeta"))
                                       : std::to_wstring(selected_ + 1) + L" / " + std::to_wstring(items_.size()) +
                                             T(L" · ← → or wheel · Enter", L" · ← → o rueda · Enter");
    p.Text(sub, D2D1::RectF(head.left + 44.0f, head.top + 28.0f, title_right, head.bottom - 4.0f),
           !status_text_.empty() ? colors_.primary : colors_.subtext, Font(11.5f, 500.0f));

    // Stage
    const D2D1_RECT_F stage = D2D1::RectF(card.left + 14.0f, head.bottom + 8.0f, card.right - 14.0f, card.bottom - 14.0f);
    if (macos_mode_) {
        p.FillRoundRect(stage, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, (dark_ ? 0.05f : 0.40f) * SurfaceOpacity()});
        p.StrokeRoundRect(stage, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.10f : 0.58f}, 1.0f);
    } else {
        p.FillRoundRect(stage, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    }

    if (items_.empty()) {
        p.Icon(L"photo_library", MidX(stage), Center(stage) - 22.0f, 48.0f, colors_.subtext);
        p.Text(T(L"Choose a folder with wallpapers (.jpg, .png, .webp)", L"Elige una carpeta con tus fondos (.jpg, .png, .webp)"),
               D2D1::RectF(stage.left + 20.0f, Center(stage) + 12.0f, stage.right - 20.0f, Center(stage) + 38.0f), colors_.on_layer1,
               Font(14.5f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.PopLayer();
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
        return;
    }

    p.PushRoundMask(stage, iis::rounding::kNormal);
    const float scx = MidX(stage);
    const float scy = Center(stage) - 14.0f;
    const float base_w = 356.0f, base_h = 200.0f;
    const float cur = index_spring_.value;
    const int center_i = static_cast<int>(std::lround(cur));
    const int n = static_cast<int>(items_.size());

    // Draw back-to-front so the focused center card overlaps flanking cards cleanly.
    std::vector<int> order;
    for (int off : {-3, 3, -2, 2, -1, 1, 0}) {
        const int idx = center_i + off;
        if (idx >= 0 && idx < n) order.push_back(idx);
    }

    for (int idx : order) {
        Entry& e = items_[static_cast<size_t>(idx)];
        const float d = static_cast<float>(idx) - cur;
        const float ad = std::fabs(d);
        const float scale = std::max(0.52f, 1.0f - 0.21f * ad);
        const float alpha = std::clamp(1.0f - 0.28f * ad, 0.22f, 1.0f);
        const float cw = base_w * scale;
        const float ch = base_h * scale;
        const float x_shift = d * 244.0f - d * std::min(ad, 2.0f) * 26.0f;
        const float cx = scx + x_shift;
        const D2D1_RECT_F r = D2D1::RectF(cx - cw * 0.5f, scy - ch * 0.5f, cx + cw * 0.5f, scy + ch * 0.5f);
        const float rad = 18.0f * scale;

        p.PushOpacity(alpha);
        p.Shadow(r, rad, ColorRgba{0, 0, 0, ad < 0.5f ? 0.48f : 0.28f}, ad < 0.5f ? 12.0f : 6.0f, 3.0f);
        if (ID2D1Bitmap1* bmp = BitmapFor(ctx, e)) {
            const float iw = static_cast<float>(e.thumb->width), ih = static_cast<float>(e.thumb->height);
            const float cover = std::max(cw / iw, ch / ih);
            const float sw = cw / cover, sh = ch / cover;
            const D2D1_RECT_F src = D2D1::RectF((iw - sw) * 0.5f, (ih - sh) * 0.5f, (iw + sw) * 0.5f, (ih + sh) * 0.5f);
            p.PushRoundMask(r, rad);
            ctx->DrawBitmap(bmp, &r, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
            p.PopLayer();
        } else {
            p.FillRoundRect(r, rad, colors_.layer2);
            p.Icon(e.failed ? L"broken_image" : L"image", cx, scy, 32.0f * scale, colors_.subtext);
        }

        const bool is_sel = idx == selected_;
        const bool is_active = Lower(e.path) == current_wallpaper_;
        if (is_sel) {
            p.StrokeRoundRect(r, rad, colors_.primary, 2.8f);
        } else if (IsHover(HotId::Card, idx)) {
            p.StrokeRoundRect(r, rad, colors_.on_layer0.WithAlpha(0.55f), 1.8f);
        } else {
            p.StrokeRoundRect(r, rad, ColorRgba{1, 1, 1, 0.12f}, 1.0f);
        }
        if (is_active) {
            const D2D1_RECT_F badge = D2D1::RectF(r.right - 34.0f * scale, r.top + 10.0f * scale, r.right - 10.0f * scale, r.top + 34.0f * scale);
            p.FillCircle(MidX(badge), Center(badge), 12.0f * scale, colors_.primary);
            p.Icon(L"check", MidX(badge), Center(badge), 15.0f * scale, colors_.on_primary, 1.0f);
        }
        p.PopLayer();
        hots_.push_back({r, HotId::Card, idx});
    }

    // Center caption pill below the focused wallpaper
    if (selected_ >= 0 && selected_ < n) {
        const std::wstring& name = items_[static_cast<size_t>(selected_)].name;
        const FontSpec nf = Font(13.0f, 600.0f);
        const float pw = std::min(380.0f, Painter::TextWidth(name, nf) + 32.0f);
        const D2D1_RECT_F pill = D2D1::RectF(scx - pw * 0.5f, stage.bottom - 38.0f, scx + pw * 0.5f, stage.bottom - 10.0f);
        p.FillRoundRect(pill, iis::rounding::kFull, colors_.layer2);
        p.Text(name, Inset(pill, 12.0f, 0.0f), colors_.on_layer2, nf, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Floating Left/Right navigation arrows
    if (selected_ > 0) {
        const D2D1_RECT_F prev_r = D2D1::RectF(stage.left + 14.0f, scy - 22.0f, stage.left + 58.0f, scy + 22.0f);
        p.FillCircle(MidX(prev_r), scy, 22.0f, IsHover(HotId::Prev) ? colors_.primary_container : colors_.layer0.WithAlpha(0.88f));
        p.Icon(L"chevron_left", MidX(prev_r), scy, 26.0f, IsHover(HotId::Prev) ? colors_.on_primary_container : colors_.on_layer0);
        hots_.push_back({prev_r, HotId::Prev, 0});
    }
    if (selected_ + 1 < n) {
        const D2D1_RECT_F next_r = D2D1::RectF(stage.right - 58.0f, scy - 22.0f, stage.right - 14.0f, scy + 22.0f);
        p.FillCircle(MidX(next_r), scy, 22.0f, IsHover(HotId::Next) ? colors_.primary_container : colors_.layer0.WithAlpha(0.88f));
        p.Icon(L"chevron_right", MidX(next_r), scy, 26.0f, IsHover(HotId::Next) ? colors_.on_primary_container : colors_.on_layer0);
        hots_.push_back({next_r, HotId::Next, 0});
    }

    p.PopLayer();  // stage clip
    p.PopLayer();  // reveal opacity
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}

} // namespace loom::shell
