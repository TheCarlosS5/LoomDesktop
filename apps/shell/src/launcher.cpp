#include "launcher.h"

#include "loom/core/calc.h"
#include "loom/core/log.h"
#include "loom/sys/http.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <sstream>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

// ii: SearchWidget.qml, SearchBar.qml, SearchItem.qml (sizes.searchWidthCollapsed/searchWidth).
constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kFieldCollapsed = 210.0f;
constexpr float kFieldExpanded = 360.0f;
constexpr float kFieldH = 40.0f;
constexpr float kBarH = kFieldH + 8.0f + 8.0f;  // field margins 4 + bar padding 4, top and bottom
constexpr float kRadius = (kFieldH + 8.0f) / 2.0f + 4.0f;
constexpr float kLeftPad = 10.0f;
constexpr float kShape = 40.0f;
constexpr float kGap = 6.0f;
constexpr float kRightPad = 14.0f;
constexpr float kContentMaxW = kLeftPad + kShape + kGap + kFieldExpanded + kRightPad;
constexpr float kListMaxH = 600.0f;
constexpr float kListMargin = 10.0f;
constexpr float kRowH = 50.0f;
constexpr float kRowGap = 2.0f;
constexpr float kRowInset = 10.0f;  // horizontalMargin
constexpr float kRowPad = 10.0f;    // buttonHorizontalPadding
constexpr float kAppIcon = 35.0f;
constexpr size_t kResultLimit = 15;  // typingResultLimit
constexpr ULONGLONG kCatalogMaxAge = 10ULL * 60 * 1000;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }

std::wstring Trim(std::wstring s) {
    while (!s.empty() && std::iswspace(s.back())) s.pop_back();
    size_t start = 0;
    while (start < s.size() && std::iswspace(s[start])) ++start;
    return s.substr(start);
}

/// Higher is better; 0 = no match. Prefix > word start > substring > in-order letters.
int MatchScore(const std::wstring& name, const std::wstring& q) {
    if (q.empty()) return 0;
    if (name == q) return 1000;
    if (name.rfind(q, 0) == 0) return 900 - static_cast<int>(std::min<size_t>(name.size() - q.size(), 100));
    const size_t pos = name.find(q);
    if (pos != std::wstring::npos) {
        const bool word_start = !std::iswalnum(name[pos - 1]);
        return (word_start ? 700 : 500) - static_cast<int>(std::min<size_t>(pos, 100));
    }
    // Initials: each typed letter starts a later word ("vsc" -> "visual studio code").
    if (q.size() < 2) return 0;
    size_t i = 0;
    int skipped = 0;
    for (size_t k = 0; k < name.size() && i < q.size(); ++k) {
        const bool word_start = k == 0 || !std::iswalnum(name[k - 1]);
        if (!word_start) continue;
        if (name[k] == q[i]) ++i;
        else ++skipped;
    }
    if (i < q.size()) return 0;
    return std::max(1, 300 - skipped * 20);
}

struct ActionDef {
    const wchar_t* key;
    const wchar_t* alias;  // Spanish keyword
    const wchar_t* symbol;
    const wchar_t* en;
    const wchar_t* es;
};
constexpr ActionDef kActions[] = {
    {L"dark", L"oscuro", L"dark_mode", L"Switch to dark mode", L"Cambiar a modo oscuro"},
    {L"light", L"claro", L"light_mode", L"Switch to light mode", L"Cambiar a modo claro"},
    {L"wallpaper", L"fondo", L"wallpaper", L"Change wallpaper", L"Cambiar fondo de pantalla"},
    {L"personalize", L"personalizar", L"palette", L"Loom settings (personalization)", L"Configuración de Loom (personalización)"},
    {L"settings", L"ajustes", L"settings", L"Open Windows Settings", L"Abrir Configuración de Windows"},
    {L"todo", L"tareas", L"done_outline", L"Open calendar and to-do", L"Abrir calendario y tareas"},
    {L"lock", L"bloquear", L"lock", L"Lock the PC", L"Bloquear el equipo"},
    {L"snow", L"nieve", L"ac_unit", L"Let it snow (again to stop)", L"Que nieve (otra vez para parar)"},
};

} // namespace

Launcher::Launcher(IiBar& bar) : bar_(bar) {}

Launcher::~Launcher() {
    catalog_.Stop();
}

bool Launcher::Init(const iis::Colors& colors) {
    colors_ = colors;
    field_.SetFont(Font(iis::font_size::kSmall));
    LoadUsage();

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    WindowOptions opts;
    opts.no_activate = false;
    if (!Create(L"LoomDesktop Launcher", 0, 0, 1, 1, dpi, opts)) return false;

    catalog_.Start([hwnd = Hwnd()](std::function<void()> task) { DCompWindow::PostUiTask(hwnd, std::move(task)); });
    WithApps(nullptr);  // pre-warm app list in the background so the first Win tap is instant

    return true;
}

void Launcher::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void Launcher::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((kContentMaxW + kElev * 2) * s));
    const int h = static_cast<int>(std::ceil((kBarH + 1.0f + kListMaxH + kElev * 3) * s));
    const int x = (mi.rcWork.left + mi.rcWork.right - w) / 2;
    SetBounds(x, mi.rcWork.top, w, h);
}

void Launcher::Toggle() {
    open_ ? Dismiss() : Open();
}

void Launcher::Open() {
    if (open_) return;
    open_ = true;
    Reposition();
    field_.SetText(L"");
    query_.clear();
    results_.clear();
    selected_ = 0;
    hover_row_ = pressed_row_ = -1;
    pointer_moved_ = false;
    width_.Snap(kFieldCollapsed);
    height_.Snap(0.0f);
    scroll_.Snap(0.0f);
    reveal_.SetTarget(1.0f);
    WithApps([this](const std::vector<sys::CatalogApp>&) {
        if (open_) UpdateResults();
    });
    ShowActivated();
    RequestFrame();
}

void Launcher::OpenWithText(const std::wstring& text) {
    Open();
    field_.SetText(text);
    query_ = field_.Text();
    UpdateResults();
}

void Launcher::WithApps(std::function<void(const std::vector<sys::CatalogApp>&)> done) {
    // Serve what we have now; when it is stale, serve again once the refresh lands.
    if (!apps_.empty() && done) done(apps_);
    const bool stale = apps_.empty() || GetTickCount64() - catalog_time_ > kCatalogMaxAge;
    if (!stale) return;
    if (done) apps_waiting_.push_back(std::move(done));
    if (catalog_loading_) return;
    catalog_loading_ = true;
    catalog_.Refresh([this](std::vector<sys::CatalogApp> apps) {
        catalog_loading_ = false;
        catalog_time_ = GetTickCount64();
        apps_ = std::move(apps);
        auto waiting = std::move(apps_waiting_);
        apps_waiting_.clear();
        for (auto& cb : waiting) cb(apps_);
    });
}

void Launcher::LoadAppIcon(const std::wstring& id, std::function<void(std::shared_ptr<const sys::IconPixels>)> done) {
    const int px = static_cast<int>(std::lround(kAppIcon * DpiScale()));
    catalog_.LoadIcon(id, px, std::move(done));
}

void Launcher::Dismiss() {
    if (!open_) return;
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

bool Launcher::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &width_, &height_, &scroll_, &highlight_y_}) active |= s->Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        for (auto& [id, slot] : icons_) slot.bitmap.Reset();
        return false;
    }
    return active;
}

bool Launcher::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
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
            if (Contains(field_rect_, pt.x / s, pt.y / s)) {
                SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
                result = TRUE;
                return true;
            }
            return false;
        }
        default:
            return false;
    }
}

// --------------------------------------------------------------------------------------
// search

void Launcher::LoadUsage() {
    std::wistringstream in(sys::ReadTextFile(sys::LoomDataPath(L"launcher-usage.tsv")));
    std::wstring line;
    while (std::getline(in, line)) {
        const size_t tab = line.find(L'\t');
        if (tab == std::wstring::npos) continue;
        usage_[line.substr(0, tab)] = _wtoi(line.c_str() + tab + 1);
    }
}

void Launcher::SaveUsage() const {
    std::wstring out;
    for (const auto& [id, count] : usage_) out += id + L"\t" + std::to_wstring(count) + L"\n";
    sys::WriteTextFile(sys::LoomDataPath(L"launcher-usage.tsv"), out);
}

void Launcher::RecordUse(const std::wstring& id) {
    ++usage_[id];
    SaveUsage();
}

void Launcher::UpdateResults() {
    results_.clear();
    const std::wstring raw = Trim(query_);
    if (!raw.empty()) {
        const wchar_t prefix = raw[0];
        const bool only_apps = prefix == L'>', only_math = prefix == L'=', only_cmd = prefix == L'$',
                   only_web = prefix == L'?', only_actions = prefix == L'/';
        const bool prefixed = only_apps || only_math || only_cmd || only_web || only_actions;
        const std::wstring text = prefixed ? Trim(raw.substr(1)) : raw;
        const std::wstring q = sys::FoldForSearch(text);

        if (only_actions) {
            for (const ActionDef& a : kActions) {
                if (q.empty() || std::wstring(a.key).rfind(q, 0) == 0 || std::wstring(a.alias).rfind(q, 0) == 0) {
                    results_.push_back({Kind::Action, std::wstring(L"/") + a.key, T(a.en, a.es), T(L"Run", L"Ejecutar"), a.symbol, a.key});
                }
            }
        } else if (!text.empty()) {
            if ((only_math || (!prefixed && core::LooksLikeMath(text)))) {
                if (auto v = core::EvaluateExpression(text)) {
                    const std::wstring value = core::FormatNumber(*v);
                    results_.push_back({Kind::Math, value, T(L"Math result", L"Resultado"), T(L"Copy", L"Copiar"), L"calculate", value});
                }
            }
            if (!prefixed || only_apps) {
                struct Scored { int score; const sys::CatalogApp* app; };
                std::vector<Scored> scored;
                for (const auto& app : apps_) {
                    int score = MatchScore(app.folded, q);
                    if (score <= 0) continue;
                    if (auto it = usage_.find(app.id); it != usage_.end()) {
                        score += static_cast<int>(60.0 * std::log2(1.0 + it->second));
                    }
                    scored.push_back({score, &app});
                }
                std::stable_sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) { return a.score > b.score; });
                const size_t room = only_apps ? kResultLimit : kResultLimit - 2 - results_.size();
                for (size_t i = 0; i < scored.size() && i < room; ++i) {
                    results_.push_back({Kind::App, scored[i].app->name, T(L"App", L"Aplicación"), T(L"Open", L"Abrir"), L"", scored[i].app->id});
                }
            }
            if (!prefixed || only_cmd) {
                results_.push_back({Kind::Command, text, T(L"Run command", L"Ejecutar comando"), T(L"Run", L"Ejecutar"), L"terminal", text});
            }
            if (!prefixed || only_web) {
                results_.push_back({Kind::Web, text, T(L"Search the web", L"Buscar en la web"), T(L"Search", L"Buscar"), L"travel_explore", text});
            }
        }
        if (catalog_loading_ && apps_.empty() && !only_actions) {
            results_.insert(results_.begin(), Result{Kind::Action, T(L"Loading apps...", L"Cargando aplicaciones..."), T(L"Apps", L"Aplicaciones"),
                                                     L"", L"hourglass_empty", L""});
        }
    }
    selected_ = 0;
    scroll_.Snap(0.0f);
    highlight_y_.Snap(0.0f);
    hover_row_ = -1;
    width_.SetTarget(raw.empty() ? kFieldCollapsed : kFieldExpanded);
    height_.SetTarget(ListHeight());
    for (const Result& r : results_) {
        if (r.kind == Kind::App) EnsureIcon(r.target);
    }
    RequestFrame();
}

float Launcher::ListHeight() const {
    if (results_.empty()) return 0.0f;
    const float n = static_cast<float>(results_.size());
    return 1.0f + std::min(kListMaxH, kListMargin * 2 + n * kRowH + (n - 1.0f) * kRowGap);
}

void Launcher::EnsureIcon(const std::wstring& id) {
    IconSlot& slot = icons_[id];
    if (slot.requested) return;
    slot.requested = true;
    const int px = static_cast<int>(std::lround(kAppIcon * DpiScale()));
    catalog_.LoadIcon(id, px, [this, id](std::shared_ptr<const sys::IconPixels> icon) {
        IconSlot& s = icons_[id];
        s.pixels = std::move(icon);
        s.bitmap.Reset();
        if (IsVisible()) RequestFrame();
    });
    // Bound memory: forget icons of apps not shown for a while.
    if (icons_.size() > 120) {
        for (auto it = icons_.begin(); it != icons_.end();) {
            const bool shown = std::any_of(results_.begin(), results_.end(), [&](const Result& r) { return r.target == it->first; });
            it = shown ? std::next(it) : icons_.erase(it);
        }
    }
}

ID2D1Bitmap1* Launcher::IconBitmap(ID2D1DeviceContext5* ctx, const std::wstring& id) {
    auto it = icons_.find(id);
    if (it == icons_.end() || !it->second.pixels || it->second.pixels->width <= 0) return nullptr;
    IconSlot& slot = it->second;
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

void Launcher::Activate(size_t index) {
    if (index >= results_.size()) return;
    const Result r = results_[index];
    switch (r.kind) {
        case Kind::App:
            Dismiss();
            RecordUse(r.target);
            sys::LaunchShell((L"shell:AppsFolder\\" + r.target).c_str());
            break;
        case Kind::Math:
            SetClipboardText(r.target, Hwnd());
            Dismiss();
            break;
        case Kind::Command: {
            Dismiss();
            // Like Win+R: first token is the program, the rest its arguments.
            std::wstring cmd = r.target, args;
            if (!cmd.empty() && cmd[0] == L'"') {
                const size_t end = cmd.find(L'"', 1);
                if (end != std::wstring::npos) {
                    args = Trim(cmd.substr(end + 1));
                    cmd = cmd.substr(1, end - 1);
                }
            } else if (const size_t sp = cmd.find(L' '); sp != std::wstring::npos) {
                args = Trim(cmd.substr(sp + 1));
                cmd = cmd.substr(0, sp);
            }
            sys::LaunchShell(cmd.c_str(), args.empty() ? nullptr : args.c_str());
            break;
        }
        case Kind::Web:
            Dismiss();
            sys::LaunchShell((L"https://www.google.com/search?q=" + sys::UrlEncode(r.target)).c_str());
            break;
        case Kind::Action:
            if (r.target.empty()) return;  // "Loading apps..."
            Dismiss();
            if (r.target == L"dark" && !bar_.IsDark()) bar_.ToggleDark();
            else if (r.target == L"light" && bar_.IsDark()) bar_.ToggleDark();
            else if (r.target == L"wallpaper") sys::LaunchShell(L"ms-settings:personalization-background");
            else if (r.target == L"settings") sys::LaunchShell(L"ms-settings:");
            else if (r.target == L"personalize" && on_settings) on_settings();
            else if (r.target == L"todo" && on_right_sidebar) on_right_sidebar();
            else if (r.target == L"lock") LockWorkStation();
            else if (r.target == L"snow" && on_snow) on_snow();
            break;
    }
}

void Launcher::ScrollToSelection() {
    const float row_top = kListMargin + static_cast<float>(selected_) * (kRowH + kRowGap);
    const float visible = std::max(0.0f, height_.target - 1.0f);
    float target = scroll_.target;
    if (row_top - kListMargin < target) target = row_top - kListMargin;
    if (row_top + kRowH + kListMargin > target + visible) target = row_top + kRowH + kListMargin - visible;
    const float n = static_cast<float>(results_.size());
    const float max_scroll = std::max(0.0f, kListMargin * 2 + n * kRowH + (n - 1.0f) * kRowGap - visible);
    scroll_.SetTarget(std::clamp(target, 0.0f, max_scroll));
}

// --------------------------------------------------------------------------------------
// input

int Launcher::RowAt(float x, float y) const {
    if (!Contains(list_rect_, x, y)) return -1;
    const float local = y - list_rect_.top - kListMargin + scroll_.value;
    if (local < 0.0f) return -1;
    const int row = static_cast<int>(local / (kRowH + kRowGap));
    if (row < 0 || static_cast<size_t>(row) >= results_.size()) return -1;
    if (local - row * (kRowH + kRowGap) > kRowH) return -1;
    return row;
}

void Launcher::OnPointerMove(float x, float y) {
    if ((GetKeyState(VK_LBUTTON) & 0x8000) && pressed_row_ < 0 && Contains(field_rect_, x, y)) {
        field_.OnPointerDrag(x, y);
        RequestFrame();
        return;
    }
    pointer_moved_ = true;
    const int row = RowAt(x, y);
    if (row != hover_row_) {
        hover_row_ = row;
        if (row >= 0) selected_ = static_cast<size_t>(row);  // ii: hover selects
        RequestFrame();
    }
}

void Launcher::OnPointerLeave() {
    hover_row_ = -1;
    RequestFrame();
}

void Launcher::OnPointerDown(PointerButton button, float x, float y) {
    if (!Contains(content_, x, y)) {
        Dismiss();  // the transparent margin around the search box
        return;
    }
    pressed_row_ = button == PointerButton::Left ? RowAt(x, y) : -1;
    if (button == PointerButton::Left && Contains(field_rect_, x, y)) field_.OnPointerDown(x, y);
    RequestFrame();
}

void Launcher::OnPointerUp(PointerButton button, float x, float y) {
    const int pressed = pressed_row_;
    pressed_row_ = -1;
    RequestFrame();
    if (button == PointerButton::Left && pressed >= 0 && RowAt(x, y) == pressed) Activate(static_cast<size_t>(pressed));
}

void Launcher::OnWheel(float delta, float x, float y) {
    if (!Contains(list_rect_, x, y)) return;
    const float visible = std::max(0.0f, height_.target - 1.0f);
    const float n = static_cast<float>(results_.size());
    const float max_scroll = std::max(0.0f, kListMargin * 2 + n * kRowH + (n - 1.0f) * kRowGap - visible);
    scroll_.SetTarget(std::clamp(scroll_.target - delta * 60.0f, 0.0f, max_scroll));
    RequestFrame();
}

void Launcher::OnKeyDown(UINT vk) {
    if (!open_) return;
    switch (vk) {
        case VK_ESCAPE:
            Dismiss();
            return;
        case VK_UP:
        case VK_DOWN:
            if (!results_.empty()) {
                if (vk == VK_UP && selected_ > 0) --selected_;
                else if (vk == VK_DOWN && selected_ + 1 < results_.size()) ++selected_;
                ScrollToSelection();
                RequestFrame();
            }
            return;
        case VK_TAB:
            // ii: Tab completes with the first result's name.
            if (!results_.empty() && results_[0].kind == Kind::App) {
                field_.SetText(results_[0].name);
                query_ = results_[0].name;
                UpdateResults();
            }
            return;
        default:
            break;
    }
    if (field_.OnKeyDown(vk) == TextField::Action::Changed) {
        query_ = field_.Text();
        UpdateResults();
    }
    RequestFrame();
}

void Launcher::OnChar(wchar_t ch) {
    if (!open_ || ch == 27 || ch == L'\t') return;
    if (ch == L'\r' || ch == L'\n') {
        Activate(selected_);
        return;
    }
    const auto action = field_.OnChar(ch);
    if (action == TextField::Action::Changed) {
        query_ = field_.Text();
        UpdateResults();
    }
    RequestFrame();
}

// --------------------------------------------------------------------------------------
// drawing

void Launcher::OnRender(ID2D1DeviceContext5* ctx, float w, float) {
    Painter p(ctx);
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float field_w = width_.value;
    const float content_w = kLeftPad + kShape + kGap + field_w + kRightPad;
    const float list_h = std::max(0.0f, height_.value);
    const float x0 = std::round((w - content_w) * 0.5f);
    const float y0 = kElev - 10.0f * (1.0f - v);
    content_ = D2D1::RectF(x0, y0, x0 + content_w, y0 + kBarH + list_h);
    const float rad = macos_mode_ ? 18.0f : kRadius;

    p.PushOpacity(std::min(1.0f, v * 1.4f));
    if (macos_mode_) {
        p.GlassPanel(content_, rad, colors_.layer0, dark_, 0.92f, true);
    } else {
        p.Shadow(content_, rad, ColorRgba{0, 0, 0, 0.45f});
        p.FillRoundRect(content_, rad, SurfaceFill(colors_.layer2));
    }
    p.PushRoundMask(content_, rad);

    // ---- Search bar: macOS Spotlight clean lens, or M3E prefix-dependent shape.
    const std::wstring raw = Trim(query_);
    const wchar_t prefix = raw.empty() ? 0 : raw[0];
    const wchar_t* symbol = prefix == L'/'   ? L"settings_suggest"
                            : prefix == L'>' ? L"apps"
                            : prefix == L'=' ? L"calculate"
                            : prefix == L'$' ? L"terminal"
                            : prefix == L'?' ? L"travel_explore"
                                             : L"search";
    const float bar_cy = y0 + kBarH * 0.5f;
    if (macos_mode_) {
        p.Icon(symbol, x0 + kLeftPad + kShape * 0.5f, bar_cy, 25.0f, colors_.on_layer0.WithAlpha(0.75f));
    } else {
        p.FillCircle(x0 + kLeftPad + kShape * 0.5f, bar_cy, kShape * 0.5f, colors_.secondary_container);
        p.Icon(symbol, x0 + kLeftPad + kShape * 0.5f, bar_cy, iis::font_size::kHuge, colors_.on_secondary_container);
    }

    const float fx = x0 + kLeftPad + kShape + kGap;
    field_rect_ = D2D1::RectF(fx, bar_cy - kFieldH * 0.5f, fx + field_w, bar_cy + kFieldH * 0.5f);
    const D2D1_RECT_F text_box = D2D1::RectF(fx + 4.0f, bar_cy - 11.0f, fx + field_w - 4.0f, bar_cy + 11.0f);
    const ColorRgba mac_blue = dark_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f};
    field_.Render(p, text_box, colors_.on_layer0, colors_.subtext, (macos_mode_ ? mac_blue : colors_.primary).WithAlpha(0.35f),
                  macos_mode_ ? mac_blue : colors_.primary,
                  macos_mode_ ? T(L"Spotlight Search", L"Búsqueda en Spotlight")
                              : T(L"Search, calculate or run", L"Buscar, calcular o ejecutar"),
                  true);

    // ---- Results
    list_rect_ = D2D1::RectF(x0, y0 + kBarH + 1.0f, x0 + content_w, content_.bottom);
    if (list_h > 0.5f) {
        const ColorRgba div = macos_mode_ ? (dark_ ? ColorRgba{1, 1, 1, 0.12f} : ColorRgba{0, 0, 0, 0.10f}) : colors_.outline_variant;
        p.FillRect(D2D1::RectF(x0, y0 + kBarH, x0 + content_w, y0 + kBarH + 1.0f), div);
        p.PushRoundMask(list_rect_, 0.0f);
        const float row_l = x0 + kRowInset, row_r = x0 + content_w - kRowInset;
        const float base = list_rect_.top + kListMargin - scroll_.value;

        // Selection highlight glides between rows (ii: highlightMoveDuration 100).
        const float target_y = static_cast<float>(selected_) * (kRowH + kRowGap);
        if (std::fabs(highlight_y_.target - target_y) > 0.1f) highlight_y_.SetTarget(target_y);
        if (!results_.empty()) {
            const bool pressed = pressed_row_ >= 0 && static_cast<size_t>(pressed_row_) == selected_;
            const ColorRgba hl = macos_mode_
                ? mac_blue.WithAlpha(pressed ? 0.98f : 0.88f)
                : (pressed ? colors_.primary_container_active : colors_.primary_container);
            p.FillRoundRect(D2D1::RectF(row_l, base + highlight_y_.value, row_r, base + highlight_y_.value + kRowH),
                            macos_mode_ ? 11.0f : iis::rounding::kNormal, hl);
        }
        for (size_t i = 0; i < results_.size(); ++i) {
            const float ry = base + static_cast<float>(i) * (kRowH + kRowGap);
            if (ry + kRowH < list_rect_.top || ry > list_rect_.bottom) continue;
            const Result& r = results_[i];
            const bool sel = i == selected_;
            const ColorRgba sel_fg = macos_mode_ ? ColorRgba{1.0f, 1.0f, 1.0f, 1.0f} : colors_.on_primary_container;
            const ColorRgba fg = sel ? sel_fg : colors_.on_layer2;
            const D2D1_RECT_F row = D2D1::RectF(row_l, ry, row_r, ry + kRowH);
            float tx = row.left + kRowPad;
            const float icy = Center(row);
            if (r.kind == Kind::App) {
                if (ID2D1Bitmap1* bmp = IconBitmap(ctx, r.target)) {
                    p.DrawBitmap(bmp, D2D1::RectF(tx, icy - kAppIcon * 0.5f, tx + kAppIcon, icy + kAppIcon * 0.5f));
                } else {
                    p.Icon(L"apps", tx + kAppIcon * 0.5f, icy, 28.0f, fg);
                }
            } else {
                p.Icon(r.symbol, tx + kAppIcon * 0.5f, icy, 30.0f, fg);
            }
            tx += kAppIcon + 10.0f;
            float right = row.right - kRowPad;
            if (sel && !r.verb.empty()) {
                const FontSpec vf = Font(iis::font_size::kSmall, 500.0f);
                const float vw = Painter::TextWidth(r.verb, vf) + 2.0f;
                p.Text(r.verb, D2D1::RectF(right - vw, row.top, right, row.bottom), fg, vf);
                right -= vw + 10.0f;
            }
            p.Text(r.type, D2D1::RectF(tx, row.top + 6.0f, right, row.top + 22.0f), sel ? sel_fg.WithAlpha(0.85f) : colors_.subtext,
                   Font(iis::font_size::kSmaller));
            p.Text(r.name, D2D1::RectF(tx, row.top + 21.0f, right, row.bottom - 5.0f), fg, Font(iis::font_size::kSmall));
        }
        p.PopLayer();
    }
    p.PopLayer();
    if (!macos_mode_) p.StrokeRoundRect(content_, rad, colors_.layer0_border, 1.0f);
    p.PopLayer();
}

} // namespace loom::shell
