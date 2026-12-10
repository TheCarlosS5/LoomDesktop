// SidebarRight's quick tiles (Android-style, arranged with the pencil) and the Wi-Fi /
// Bluetooth lists they open in place.
#include "sidebar_right.h"

#include "loom/core/json.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"

#include "loom/m3e/render/gpu.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <sstream>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kTileH = 56.0f;
constexpr float kTileGap = 6.0f;
constexpr float kHintH = 26.0f;
constexpr float kSectionH = 28.0f;
constexpr float kSpareH = 62.0f;
constexpr float kRowH = 52.0f;
constexpr float kOpenRowH = 50.0f;
constexpr float kHeaderH = 48.0f;
constexpr float kFooterH = 44.0f;
constexpr int kRowsPerPage = 2;     // Android QS: two rows of tiles a page
constexpr float kDotsH = 18.0f;     // the page dots under them
constexpr UINT_PTR kDetailTimer = 2;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

struct TileSpec {
    const char* id;
    bool wide;  // default size
};
// The catalog, in the order "Add" offers them. The first eight are the defaults (Windows 11 Quick Settings + essentials).
constexpr TileSpec kCatalog[] = {
    {"wifi", true}, {"bluetooth", true}, {"sound", false}, {"night_light", false},
    {"battery_saver", false}, {"airplane", false}, {"project", false}, {"dark", false},
    {"mic", false}, {"game", false}, {"cast", false}, {"hotspot", false},
    {"nearby", false}, {"accessibility", false}, {"awake", false}, {"screenshot", false},
    {"picker", false}, {"clipboard", false},
};

bool Known(const std::string& id) {
    return std::any_of(std::begin(kCatalog), std::end(kCatalog), [&](const TileSpec& t) { return id == t.id; });
}

const wchar_t* SignalIcon(int signal) {
    if (signal > 75) return L"signal_wifi_4_bar";
    if (signal > 50) return L"network_wifi_3_bar";
    if (signal > 25) return L"network_wifi_2_bar";
    return L"network_wifi_1_bar";
}

const wchar_t* DeviceIcon(sys::BluetoothKind kind) {
    switch (kind) {
        case sys::BluetoothKind::Audio: return L"headphones";
        case sys::BluetoothKind::Phone: return L"smartphone";
        case sys::BluetoothKind::Computer: return L"computer";
        case sys::BluetoothKind::Input: return L"keyboard";
        case sys::BluetoothKind::Wearable: return L"watch";
        default: return L"bluetooth";
    }
}

} // namespace

// ======================================================================================
// tiles

void SidebarRight::LoadTiles() {
    tiles_.clear();
    // One tile a line: "<id>" or "<id> wide".
    std::wistringstream in(sys::ReadTextFile(sys::LoomDataPath(L"quick-tiles.txt")));
    std::wstring line;
    bool any_line = false;
    while (std::getline(in, line)) {
        any_line = true;
        std::wistringstream words(line);
        std::wstring id, size;
        words >> id >> size;
        if (id == L"@sliders") {  // panel preferences share the file
            sliders_collapsed_ = size == L"collapsed";
            sliders_reveal_.Snap(sliders_collapsed_ ? 0.0f : 1.0f);
            continue;
        }
        const std::string key = core::ToUtf8(id);
        if (!Known(key)) continue;
        if (std::any_of(tiles_.begin(), tiles_.end(), [&](const QsTile& t) { return t.id == key; })) continue;
        tiles_.push_back({key, size == L"wide"});
    }
    if (!any_line) {
        for (size_t i = 0; i < 8; ++i) tiles_.push_back({kCatalog[i].id, kCatalog[i].wide});
    }
}

void SidebarRight::SaveTiles() const {
    std::wstring out;
    for (const QsTile& t : tiles_) out += core::FromUtf8(t.id) + (t.wide ? L" wide\n" : L"\n");
    if (sliders_collapsed_) out += L"@sliders collapsed\n";
    if (out.empty()) out = L"\n";  // an empty set stays empty (no defaults back)
    sys::WriteTextFile(sys::LoomDataPath(L"quick-tiles.txt"), out);
}

std::vector<std::string> SidebarRight::SpareTiles() const {
    std::vector<std::string> out;
    for (const TileSpec& spec : kCatalog) {
        if (std::none_of(tiles_.begin(), tiles_.end(), [&](const QsTile& t) { return t.id == spec.id; })) out.push_back(spec.id);
    }
    return out;
}

SidebarRight::TileView SidebarRight::ViewOf(const std::string& id) const {
    TileView v;
    const auto on_off = [](bool on) { return std::wstring(on ? T(L"On", L"Activado") : T(L"Off", L"Desactivado")); };
    if (id == "wifi") {
        v.icon = !radio_.wifi_on ? L"wifi_off" : network_.wifi && network_.connected ? SignalIcon(network_.signal) : L"wifi";
        v.title = L"Wi-Fi";
        v.status = !radio_.wifi_present ? T(L"Unavailable", L"No disponible")
                   : !radio_.wifi_on    ? T(L"Off", L"Desactivado")
                   : network_.wifi && !network_.ssid.empty() ? network_.ssid
                                                             : T(L"Not connected", L"Sin conexión");
        v.on = radio_.wifi_on;
        v.enabled = radio_.wifi_present;
        v.detail = true;
    } else if (id == "bluetooth") {
        v.icon = radio_.bluetooth_on ? L"bluetooth" : L"bluetooth_disabled";
        v.title = L"Bluetooth";
        v.status = !radio_.bluetooth_present ? T(L"Unavailable", L"No disponible") : on_off(radio_.bluetooth_on);
        if (radio_.bluetooth_on) {
            const auto it = std::find_if(bt_list_.devices.begin(), bt_list_.devices.end(), [](const auto& d) { return d.connected; });
            if (it != bt_list_.devices.end()) v.status = it->name;
        }
        v.on = radio_.bluetooth_on;
        v.enabled = radio_.bluetooth_present;
        v.detail = true;
    } else if (id == "sound") {
        v.icon = audio_.muted ? L"volume_off" : L"volume_up";
        v.title = T(L"Sound", L"Sonido");
        v.status = audio_.muted ? T(L"Muted", L"Silenciado") : std::to_wstring(std::lround(audio_.volume * 100.0f)) + L"%";
        v.on = !audio_.muted;
        v.enabled = audio_.has_output;
    } else if (id == "mic") {
        v.icon = audio_.mic_muted ? L"mic_off" : L"mic";
        v.title = T(L"Microphone", L"Micrófono");
        v.status = audio_.mic_muted ? T(L"Muted", L"Silenciado") : T(L"On", L"Activado");
        v.on = !audio_.mic_muted;
        v.enabled = audio_.has_input;
    } else if (id == "awake") {
        v.icon = L"coffee";
        v.title = T(L"Keep awake", L"Mantener activo");
        v.status = on_off(keep_awake_);
        v.on = keep_awake_;
    } else if (id == "dark") {
        v.icon = L"dark_mode";
        v.title = T(L"Dark mode", L"Modo oscuro");
        v.status = on_off(bar_.IsDark());
        v.on = bar_.IsDark();
    } else if (id == "game") {
        v.icon = L"sports_esports";
        v.title = T(L"Game mode", L"Modo juego");
        v.status = on_off(game_mode_);
        v.on = game_mode_;
    } else if (id == "night_light") {
        v.icon = L"nightlight";
        v.title = T(L"Night light", L"Luz nocturna");
        v.status = on_off(night_light_);
        v.on = night_light_;
    } else if (id == "battery_saver") {
        const auto& bat = bar_.Battery();
        v.icon = bat.charging ? L"battery_charging_full" : L"battery_saver";
        v.title = T(L"Battery", L"Ahorro batería");
        v.status = bat.present ? (std::to_wstring(bat.percent) + L"% · " + (bat.saver ? T(L"Saver", L"Ahorro") : (bat.plugged ? T(L"Plugged", L"Corriente") : T(L"Normal", L"Normal"))))
                               : T(L"Power settings", L"Energía");
        v.on = bat.present && bat.saver;
    } else if (id == "airplane") {
        v.icon = L"airplanemode_active";
        v.title = T(L"Airplane", L"Modo avión");
        v.status = (!radio_.wifi_on && !radio_.bluetooth_on) ? T(L"Radios off", L"Sin radios") : T(L"Settings", L"Ajustes");
        v.on = radio_.wifi_present && !radio_.wifi_on && (!radio_.bluetooth_present || !radio_.bluetooth_on);
    } else if (id == "project") {
        v.icon = L"present_to_all";
        v.title = T(L"Project", L"Proyectar");
        v.status = T(L"Displays (Win+P)", L"Pantallas (Win+P)");
    } else if (id == "cast") {
        v.icon = L"cast";
        v.title = T(L"Cast", L"Transmitir");
        v.status = T(L"Wireless display", L"Pantalla inalámbrica");
    } else if (id == "hotspot") {
        v.icon = L"wifi_tethering";
        v.title = T(L"Hotspot", L"Zona Wi-Fi");
        v.status = T(L"Mobile hotspot", L"Compartir red");
    } else if (id == "nearby") {
        v.icon = L"share";
        v.title = T(L"Nearby share", L"Compartir cerca");
        v.status = T(L"Windows share", L"Uso compartido");
    } else if (id == "accessibility") {
        v.icon = L"accessibility_new";
        v.title = T(L"Accessibility", L"Accesibilidad");
        v.status = T(L"Ease of access", L"Accesibilidad");
    } else if (id == "picker") {
        v.icon = L"colorize";
        v.title = T(L"Color picker", L"Selector de color");
        v.status = T(L"Copies #RRGGBB", L"Copia #RRGGBB");
    } else if (id == "clipboard") {
        v.icon = L"content_paste";
        v.title = T(L"Clipboard", L"Portapapeles");
        v.status = T(L"History (Win+V)", L"Historial (Win+V)");
    } else if (id == "screenshot") {
        v.icon = L"screenshot_region";
        v.title = T(L"Screenshot", L"Captura");
        v.status = T(L"Snip an area", L"Recortar área");
    }
    return v;
}

std::vector<D2D1_RECT_F> SidebarRight::LayoutTiles(const std::vector<QsTile>& tiles, float left, float top, float width, float* height) const {
    std::vector<D2D1_RECT_F> out;
    const float unit = (width - kTileGap * 3) / 4.0f;
    int col = 0, row = 0;
    for (const QsTile& t : tiles) {
        const int span = t.wide ? 2 : 1;
        if (col + span > 4) {
            col = 0;
            ++row;
        }
        const float x = left + col * (unit + kTileGap);
        const float y = top + row * (kTileH + kTileGap);
        out.push_back(D2D1::RectF(x, y, x + span * unit + (span - 1) * kTileGap, y + kTileH));
        col += span;
    }
    if (height) *height = tiles.empty() ? 0.0f : (row + 1) * kTileH + row * kTileGap;
    return out;
}

namespace {
int RowCount(float rows_height) {
    return rows_height <= 0.0f ? 0 : static_cast<int>(std::lround((rows_height + kTileGap) / (kTileH + kTileGap)));
}
} // namespace

void SidebarRight::SetTilePage(int page) {
    tile_page_ = std::clamp(page, 0, std::max(0, tile_pages_ - 1));
    tile_page_pos_.SetTarget(static_cast<float>(tile_page_));
    RequestFrame();
}

float SidebarRight::TogglesHeight(float width) const {
    float rows = 0.0f;
    LayoutTiles(tiles_, 0.0f, 0.0f, width - kTileGap * 2, &rows);
    if (!edit_mode_ && !tiles_.empty()) {
        // Paged: at most two rows; the rest waits on the next pages (dots under them).
        const int total = RowCount(rows);
        const int shown = std::min(total, kRowsPerPage);
        return kTileGap * 2 + shown * kTileH + (shown - 1) * kTileGap + (total > kRowsPerPage ? kDotsH : 0.0f);
    }
    float h = kTileGap * 2 + rows;
    if (tiles_.empty() && !edit_mode_) h = kTileGap * 2 + 40.0f;
    if (edit_mode_) {
        const size_t spare = SpareTiles().size();
        const float cols = (width - kTileGap * 2 < 340.0f) ? 3.0f : 4.0f;
        h += kHintH + (tiles_.empty() ? 40.0f : 0.0f) + kSectionH;
        h += spare ? std::ceil(spare / cols) * (kSpareH + kTileGap) : 30.0f;
        h += kSectionH + 44.0f;  // the sticker row
    }
    return h;
}

void SidebarRight::SetEditMode(bool on) {
    edit_mode_ = on;
    tile_drag_ = -1;
    tile_dragging_ = false;
    if (on) CloseDetail();
    RequestFrame();
}

void SidebarRight::TileDragMove(float x, float y) {
    tile_pointer_ = D2D1::Point2F(x, y);
    if (!tile_dragging_) {
        if (std::hypot(x - tile_press_.x, y - tile_press_.y) < 6.0f) return;
        tile_dragging_ = true;
    }
    // Reorder when the pointer reaches the middle of another tile (not its edge, so a wide
    // tile swapping with a small one doesn't flip back and forth).
    for (size_t i = 0; i < tile_rects_.size() && i < tiles_.size(); ++i) {
        if (static_cast<int>(i) == tile_drag_) continue;
        const D2D1_RECT_F r = tile_rects_[i];
        const float ix = (r.right - r.left) * 0.2f, iy = (r.bottom - r.top) * 0.2f;
        if (Contains(Inset(r, ix, iy), x, y)) {
            const QsTile moved = tiles_[static_cast<size_t>(tile_drag_)];
            tiles_.erase(tiles_.begin() + tile_drag_);
            tiles_.insert(tiles_.begin() + static_cast<std::ptrdiff_t>(i), moved);
            tile_drag_ = static_cast<int>(i);
            break;
        }
    }
    RequestFrame();
}

void SidebarRight::ActivateTile(const std::string& id, bool right_click) {
    if (id == "wifi") {
        if (right_click) OpenDetail(Detail::Wifi);
        else radios_.ToggleWifi();
    } else if (id == "bluetooth") {
        if (right_click) OpenDetail(Detail::Bluetooth);
        else radios_.ToggleBluetooth();
    } else if (id == "sound") {
        if (right_click) {
            // Right click: the per-app mixer instead.
            if (!mixer_open_) {
                mixer_open_ = true;
                mixer_reveal_.SetTarget(1.0f);
                services_.audio.RefreshMixer(Hwnd());
                SetTimer(Hwnd(), 1, 2000, nullptr);
            }
        } else {
            services_.audio.ToggleMute();
        }
    } else if (id == "mic") {
        services_.audio.ToggleMicMute();
    } else if (id == "awake") {
        keep_awake_ = !keep_awake_;
        SetThreadExecutionState(keep_awake_ ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
    } else if (id == "dark") {
        bar_.ToggleDark();
    } else if (id == "game") {
        game_mode_ = !game_mode_;
        if (on_game_mode) on_game_mode(game_mode_);
    } else if (id == "night_light") {
        if (right_click) {
            Dismiss();
            sys::LaunchShell(L"ms-settings:nightlight");
        } else {
            ToggleNightLight();
        }
    } else if (id == "battery_saver") {
        Dismiss();
        sys::LaunchShell(L"ms-settings:powersleep");
    } else if (id == "airplane") {
        Dismiss();
        sys::LaunchShell(L"ms-settings:network-airplanemode");
    } else if (id == "project") {
        Dismiss();
        sys::LaunchShell(L"DisplaySwitch.exe");
    } else if (id == "cast") {
        Dismiss();
        sys::LaunchShell(L"ms-settings:connecteddevices");
    } else if (id == "hotspot") {
        Dismiss();
        sys::LaunchShell(L"ms-settings:network-mobilehotspot");
    } else if (id == "nearby") {
        Dismiss();
        sys::LaunchShell(L"ms-settings:crossdevice");
    } else if (id == "accessibility") {
        Dismiss();
        sys::LaunchShell(L"ms-settings:easeofaccess");
    } else if (id == "screenshot") {
        // The snip starts once the panel has slid away, so it isn't in the picture.
        Dismiss();
        SetTimer(Hwnd(), kShotTimer, 350, nullptr);
    } else if (id == "picker") {
        Dismiss();
        SetTimer(Hwnd(), kPickTimer, 350, nullptr);
    } else if (id == "clipboard") {
        Dismiss();
        SetTimer(Hwnd(), kClipTimer, 350, nullptr);
    }
    RequestFrame();
}

void SidebarRight::ToggleNightLight() {
    HDC dc = GetDC(nullptr);
    if (!dc) return;
    if (!night_light_) {
        if (!has_orig_gamma_) {
            has_orig_gamma_ = GetDeviceGammaRamp(dc, orig_gamma_) != FALSE;
        }
        WORD warm[3][256]{};
        for (int i = 0; i < 256; ++i) {
            const float base = has_orig_gamma_ ? static_cast<float>(orig_gamma_[0][i]) : static_cast<float>(i * 257);
            const float base_g = has_orig_gamma_ ? static_cast<float>(orig_gamma_[1][i]) : static_cast<float>(i * 257);
            const float base_b = has_orig_gamma_ ? static_cast<float>(orig_gamma_[2][i]) : static_cast<float>(i * 257);
            warm[0][i] = static_cast<WORD>(std::clamp(base * 1.00f, 0.0f, 65535.0f));
            warm[1][i] = static_cast<WORD>(std::clamp(base_g * 0.85f, 0.0f, 65535.0f));
            warm[2][i] = static_cast<WORD>(std::clamp(base_b * 0.66f, 0.0f, 65535.0f));
        }
        if (SetDeviceGammaRamp(dc, warm)) night_light_ = true;
    } else {
        RestoreNightLight();
    }
    ReleaseDC(nullptr, dc);
}

void SidebarRight::RestoreNightLight() {
    if (!night_light_) return;
    HDC dc = GetDC(nullptr);
    if (dc) {
        if (has_orig_gamma_) {
            SetDeviceGammaRamp(dc, orig_gamma_);
        } else {
            WORD identity[3][256]{};
            for (int i = 0; i < 256; ++i) {
                const WORD v = static_cast<WORD>(i * 257);
                identity[0][i] = identity[1][i] = identity[2][i] = v;
            }
            SetDeviceGammaRamp(dc, identity);
        }
        ReleaseDC(nullptr, dc);
    }
    night_light_ = false;
}

void SidebarRight::DrawTile(Painter& p, D2D1_RECT_F tr, const QsTile& tile, int index, bool editing) {
    const TileView v = ViewOf(tile.id);
    const float tw = tr.right - tr.left;
    const bool tight = tw < 185.0f;
    p.PushOpacity(v.enabled || editing ? 1.0f : 0.45f);
    const bool hover = !editing && IsHover(HotId::Tile, index);
    if (macos_mode_) {
        // Apple Control Center tile: frosted squircle card + vibrant iOS blue active medallion.
        const ColorRgba ios_blue = dark_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f};
        const ColorRgba card_bg = (v.on && !tile.wide)
            ? (hover ? ios_blue.Mix(ColorRgba{1, 1, 1, 1}, 0.88f) : ios_blue)
            : ColorRgba{1.0f, 1.0f, 1.0f, hover ? (dark_ ? 0.14f : 0.72f) : (dark_ ? 0.08f : 0.55f)};
        p.FillRoundRect(tr, 15.0f, card_bg);
        p.StrokeRoundRect(tr, 15.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.12f : 0.65f}, 0.9f);
        if (tile.wide) {
            const bool chevron = v.detail && !editing;
            const float ic_cx = tr.left + (tight ? 22.0f : 26.0f);
            const float ic_rad = tight ? 14.0f : 16.0f;
            const float text_left = tr.left + (tight ? 41.0f : 48.0f);
            const float chev_w = tight ? 28.0f : 34.0f;
            p.FillCircle(ic_cx, Center(tr), ic_rad, v.on ? ios_blue : ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.14f : 0.20f});
            const ColorRgba ic_fg = v.on ? ColorRgba{1.0f, 1.0f, 1.0f, 1.0f} : colors_.on_layer0;
            p.Icon(v.icon, ic_cx, Center(tr), tight ? 17.0f : 19.0f, ic_fg, v.on ? 1.0f : 0.0f);
            const float text_right = std::max(text_left + 12.0f, tr.right - (chevron ? chev_w : 8.0f));
            p.Text(v.title, D2D1::RectF(text_left, tr.top + 9.0f, text_right, Center(tr) + 1.0f), colors_.on_layer0,
                   Font(tight ? 12.0f : iis::font_size::kSmallie, 600.0f));
            p.Text(v.status, D2D1::RectF(text_left, Center(tr) - 1.0f, text_right, tr.bottom - 8.0f), colors_.subtext,
                   Font(tight ? 10.5f : iis::font_size::kSmaller));
            if (index >= 0 && (v.enabled || editing)) AddHot(tr, HotId::Tile, index);
            if (chevron && index >= 0 && v.enabled) {
                const D2D1_RECT_F more = D2D1::RectF(tr.right - chev_w, tr.top + 8.0f, tr.right - 4.0f, tr.bottom - 8.0f);
                if (IsHover(HotId::TileMore, index)) p.FillRoundRect(more, iis::rounding::kFull, colors_.on_layer0.WithAlpha(0.10f));
                p.Icon(L"chevron_right", MidX(more), Center(more), tight ? 16.0f : 18.0f, colors_.subtext);
                AddHot(more, HotId::TileMore, index);
            }
        } else {
            const ColorRgba fg = v.on ? ColorRgba{1.0f, 1.0f, 1.0f, 1.0f} : colors_.on_layer0;
            p.Icon(v.icon, MidX(tr), Center(tr), 21.0f, fg, v.on ? 1.0f : 0.0f);
            if (index >= 0 && (v.enabled || editing)) AddHot(tr, HotId::Tile, index);
        }
        p.PopLayer();
        if (editing && index >= 0) {
            const D2D1_RECT_F badge = D2D1::RectF(tr.right - 22.0f, tr.top - 4.0f, tr.right + 2.0f, tr.top + 20.0f);
            p.FillCircle(MidX(badge), Center(badge), 11.0f, IsHover(HotId::TileRemove, index) ? colors_.error.Mix(colors_.on_error, 0.85f) : colors_.error);
            p.Icon(L"remove", MidX(badge), Center(badge), 16.0f, colors_.on_error);
            AddHot(badge, HotId::TileRemove, index);
        }
        return;
    }
    const ColorRgba bg = v.on ? colors_.primary : colors_.layer2;
    const ColorRgba fg = v.on ? colors_.on_primary : colors_.on_layer2;
    p.FillRoundRect(tr, v.on ? iis::rounding::kNormal : iis::rounding::kFull, hover ? bg.Mix(fg, 0.9f) : bg);
    if (tile.wide) {
        const bool chevron = v.detail && !editing;
        const float ic_cx = tr.left + (tight ? 21.0f : 26.0f);
        const float text_left = tr.left + (tight ? 38.0f : 46.0f);
        const float chev_w = tight ? 28.0f : 34.0f;
        p.Icon(v.icon, ic_cx, Center(tr), tight ? 19.0f : 22.0f, fg, v.on ? 1.0f : 0.0f);
        const float text_right = std::max(text_left + 12.0f, tr.right - (chevron ? chev_w : 8.0f));
        p.Text(v.title, D2D1::RectF(text_left, tr.top + 8.0f, text_right, Center(tr) + 1.0f), fg,
               Font(tight ? 12.5f : iis::font_size::kSmall, 600.0f));
        p.Text(v.status, D2D1::RectF(text_left, Center(tr) - 1.0f, text_right, tr.bottom - 8.0f), fg.WithAlpha(fg.a * 0.8f),
               Font(tight ? 10.5f : iis::font_size::kSmaller));
        if (index >= 0 && (v.enabled || editing)) AddHot(tr, HotId::Tile, index);
        if (chevron && index >= 0 && v.enabled) {
            // Android: the chevron opens the tile's list (right click does too).
            const D2D1_RECT_F more = D2D1::RectF(tr.right - chev_w, tr.top + 8.0f, tr.right - 4.0f, tr.bottom - 8.0f);
            if (IsHover(HotId::TileMore, index)) p.FillRoundRect(more, iis::rounding::kFull, fg.WithAlpha(0.12f));
            p.Icon(L"chevron_right", MidX(more), Center(more), tight ? 18.0f : 20.0f, fg);
            AddHot(more, HotId::TileMore, index);
        }
    } else {
        p.Icon(v.icon, MidX(tr), Center(tr), 22.0f, fg, v.on ? 1.0f : 0.0f);
        if (index >= 0 && (v.enabled || editing)) AddHot(tr, HotId::Tile, index);
    }
    p.PopLayer();
    if (editing && index >= 0) {
        const D2D1_RECT_F badge = D2D1::RectF(tr.right - 22.0f, tr.top - 4.0f, tr.right + 2.0f, tr.top + 20.0f);
        p.FillCircle(MidX(badge), Center(badge), 11.0f, IsHover(HotId::TileRemove, index) ? colors_.error.Mix(colors_.on_error, 0.85f) : colors_.error);
        p.Icon(L"remove", MidX(badge), Center(badge), 16.0f, colors_.on_error);
        AddHot(badge, HotId::TileRemove, index);
    }
}

void SidebarRight::DrawToggles(Painter& p, D2D1_RECT_F r) {
    if (macos_mode_) {
        p.FillRoundRect(r, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, (dark_ ? 0.06f : 0.42f) * SurfaceOpacity()});
        p.StrokeRoundRect(r, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.11f : 0.58f}, 1.0f);
    } else {
        p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    }
    const float left = r.left + kTileGap, width = r.right - r.left - kTileGap * 2;
    float y = r.top + kTileGap;
    if (edit_mode_) {
        p.Text(T(L"Drag to reorder · tap to resize", L"Arrastra para ordenar · toca para cambiar el tamaño"),
               D2D1::RectF(left + 6.0f, y, r.right - 10.0f, y + kHintH - 4.0f), colors_.subtext, Font(iis::font_size::kSmaller));
        y += kHintH;
    }
    float rows = 0.0f;
    tile_rects_ = LayoutTiles(tiles_, left, y, width, &rows);
    if (!edit_mode_ && !tiles_.empty()) {
        const int total = RowCount(rows);
        tile_pages_ = std::max(1, (total + kRowsPerPage - 1) / kRowsPerPage);
        if (tile_page_ >= tile_pages_) SetTilePage(tile_pages_ - 1);
        const int shown = std::min(total, kRowsPerPage);
        const float page_h = shown * kTileH + (shown - 1) * kTileGap;
        const float slide = r.right - r.left;
        tiles_view_ = D2D1::RectF(r.left + 1.0f, y - kTileGap * 0.5f, r.right - 1.0f, y + page_h + kTileGap * 0.5f);
        p.PushRoundMask(tiles_view_, iis::rounding::kSmall);
        PushHotClip(tiles_view_);
        for (size_t i = 0; i < tiles_.size(); ++i) {
            const int row = static_cast<int>(std::lround((tile_rects_[i].top - y) / (kTileH + kTileGap)));
            const int page = row / kRowsPerPage;
            const float dx = (static_cast<float>(page) - tile_page_pos_.value) * slide;
            const float dy = -static_cast<float>(page * kRowsPerPage) * (kTileH + kTileGap);
            const D2D1_RECT_F tr = D2D1::RectF(tile_rects_[i].left + dx, tile_rects_[i].top + dy, tile_rects_[i].right + dx,
                                               tile_rects_[i].bottom + dy);
            if (tr.right < r.left || tr.left > r.right) continue;
            DrawTile(p, tr, tiles_[i], static_cast<int>(i), false);
        }
        PopHotClip();
        p.PopLayer();
        if (tile_pages_ > 1) {
            // Page dots: the current one stretches into a pill (Android 14).
            const float dot_y = y + page_h + kTileGap + 3.0f;
            float total_w = 0.0f;
            for (int i = 0; i < tile_pages_; ++i) total_w += (i == tile_page_ ? 18.0f : 7.0f) + (i ? 6.0f : 0.0f);
            float dx = MidX(r) - total_w * 0.5f;
            for (int i = 0; i < tile_pages_; ++i) {
                const float dw = i == tile_page_ ? 18.0f : 7.0f;
                const D2D1_RECT_F dot = D2D1::RectF(dx, dot_y, dx + dw, dot_y + 7.0f);
                const bool hover = IsHover(HotId::TilePage, i);
                p.FillRoundRect(dot, 3.5f, i == tile_page_ ? colors_.primary : hover ? colors_.on_layer1 : colors_.outline_variant);
                AddHot(D2D1::RectF(dot.left - 3.0f, dot.top - 6.0f, dot.right + 3.0f, dot.bottom + 6.0f), HotId::TilePage, i);
                dx += dw + 6.0f;
            }
        }
        return;
    }
    tiles_view_ = {};
    tile_pages_ = 1;
    for (size_t i = 0; i < tiles_.size(); ++i) {
        if (tile_dragging_ && static_cast<int>(i) == tile_drag_) {
            // The slot the dragged tile will land in.
            p.StrokeRoundRect(Inset(tile_rects_[i], 1.0f, 1.0f), iis::rounding::kNormal, colors_.primary.WithAlpha(0.6f), 2.0f);
            continue;
        }
        DrawTile(p, tile_rects_[i], tiles_[i], static_cast<int>(i), edit_mode_);
    }
    y += rows;
    if (tiles_.empty()) {
        p.Text(edit_mode_ ? T(L"Add tiles from below", L"Añade botones desde abajo")
                          : T(L"No tiles. Tap the pencil to add some.", L"Sin botones. Toca el lápiz para añadir."),
               D2D1::RectF(left, y, r.right - kTileGap, y + 40.0f), colors_.subtext, Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
        y += 40.0f;
    }
    if (!edit_mode_) return;

    y += kTileGap;
    p.Text(T(L"Add tiles", L"Añadir botones"), D2D1::RectF(left + 6.0f, y, r.right - 10.0f, y + kSectionH - 4.0f), colors_.on_layer1,
           Font(iis::font_size::kSmall, 600.0f));
    y += kSectionH;
    const std::vector<std::string> spare = SpareTiles();
    if (spare.empty()) {
        p.Text(T(L"Every tile is in use", L"Todos los botones están en uso"), D2D1::RectF(left + 6.0f, y, r.right - 10.0f, y + 24.0f),
               colors_.subtext, Font(iis::font_size::kSmaller));
        y += 30.0f;
    }
    const int cols = (width < 340.0f) ? 3 : 4;
    const float unit = (width - kTileGap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
    for (size_t i = 0; i < spare.size(); ++i) {
        const float x = left + static_cast<float>(i % static_cast<size_t>(cols)) * (unit + kTileGap);
        const float ty = y + static_cast<float>(i / static_cast<size_t>(cols)) * (kSpareH + kTileGap);
        const D2D1_RECT_F tr = D2D1::RectF(x, ty, x + unit, ty + kSpareH);
        const TileView v = ViewOf(spare[i]);
        const bool hover = IsHover(HotId::TileAdd, static_cast<int>(i));
        p.FillRoundRect(tr, iis::rounding::kNormal, hover ? colors_.layer2_hover : colors_.layer2);
        p.Icon(v.icon, MidX(tr), tr.top + 20.0f, 22.0f, colors_.on_layer2);
        p.Text(v.title, D2D1::RectF(tr.left + 4.0f, tr.top + 34.0f, tr.right - 4.0f, tr.bottom - 4.0f), colors_.on_layer2,
               Font(10.5f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.FillCircle(tr.right - 10.0f, tr.top + 10.0f, 8.0f, colors_.primary);
        p.Icon(L"add", tr.right - 10.0f, tr.top + 10.0f, 13.0f, colors_.on_primary);
        AddHot(tr, HotId::TileAdd, static_cast<int>(i));
    }
    if (!spare.empty()) y += std::ceil(spare.size() / static_cast<float>(cols)) * (kSpareH + kTileGap);

    // The sticker: an animated GIF that keeps the panel company.
    p.Text(T(L"Panel sticker (GIF)", L"Sticker del panel (GIF)"), D2D1::RectF(left + 6.0f, y, r.right - 10.0f, y + kSectionH - 4.0f),
           colors_.on_layer1, Font(iis::font_size::kSmall, 600.0f));
    y += kSectionH;
    const float bw = (width - kTileGap) / 2.0f;
    const D2D1_RECT_F pick = D2D1::RectF(left, y, left + bw, y + 38.0f);
    const D2D1_RECT_F clear = D2D1::RectF(left + bw + kTileGap, y, r.right - kTileGap, y + 38.0f);
    p.FillRoundRect(pick, iis::rounding::kFull, IsHover(HotId::StickerPick) ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary);
    p.Text(sticker_ ? T(L"Change GIF…", L"Cambiar GIF…") : T(L"Choose GIF…", L"Elegir GIF…"), pick, colors_.on_primary,
           Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    AddHot(pick, HotId::StickerPick);
    p.PushOpacity(sticker_ ? 1.0f : 0.45f);
    p.FillRoundRect(clear, iis::rounding::kFull, IsHover(HotId::StickerClear) ? colors_.layer2_hover : colors_.layer2);
    p.Text(T(L"Remove", L"Quitar"), clear, colors_.on_layer2, Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    p.PopLayer();
    if (sticker_) AddHot(clear, HotId::StickerClear);
}

// ======================================================================================
// sticker

void SidebarRight::LoadSticker() {
    sticker_bitmaps_.clear();
    sticker_frame_ = 0;
    const std::wstring path = sys::LoomDataPath(L"sticker.gif");
    sticker_ = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? nullptr : sys::DecodeAnimation(path, 280, 280);
    StartSticker();
    RequestFrame();
}

void SidebarRight::StartSticker() {
    if (open_ && sticker_ && sticker_->frames.size() > 1) {
        SetTimer(Hwnd(), kStickerTimer, static_cast<UINT>(sticker_->delays_ms[sticker_frame_]), nullptr);
    } else {
        KillTimer(Hwnd(), kStickerTimer);
    }
}

void SidebarRight::PickSticker() {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
    const COMDLG_FILTERSPEC types[] = {{T(L"Images", L"Imágenes"), L"*.gif;*.png;*.webp"}};
    dialog->SetFileTypes(1, types);
    dialog->SetTitle(T(L"Choose the panel's sticker", L"Elige el sticker del panel"));
    picking_ = true;
    const HRESULT hr = dialog->Show(Hwnd());
    picking_ = false;
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
        // A copy in Loom's folder: the original can move or go away.
        if (sys::DecodeAnimation(path, 64, 64, 1)) CopyFileW(path, sys::LoomDataPath(L"sticker.gif").c_str(), FALSE);
        CoTaskMemFree(path);
        LoadSticker();
    }
    SetForegroundWindow(Hwnd());
}

void SidebarRight::DrawSticker(Painter& p, D2D1_RECT_F box) {
    if (!sticker_ || sticker_->frames.empty()) return;
    const uint64_t gen = GpuContext::Get().Generation();
    if (sticker_generation_ != gen || sticker_bitmaps_.size() != sticker_->frames.size()) {
        sticker_bitmaps_.assign(sticker_->frames.size(), nullptr);
        sticker_generation_ = gen;
    }
    const size_t i = std::min(sticker_frame_, sticker_->frames.size() - 1);
    if (!sticker_bitmaps_[i]) {
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        p.Ctx()->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(sticker_->width), static_cast<UINT32>(sticker_->height)),
                              sticker_->frames[i].data(), static_cast<UINT32>(sticker_->width) * 4, props, &sticker_bitmaps_[i]);
    }
    if (!sticker_bitmaps_[i]) return;
    // Fit, keeping its shape.
    const float s = std::min((box.right - box.left) / sticker_->width, (box.bottom - box.top) / sticker_->height);
    const float w = sticker_->width * s, h = sticker_->height * s;
    p.DrawBitmap(sticker_bitmaps_[i].Get(), D2D1::RectF(MidX(box) - w * 0.5f, Center(box) - h * 0.5f, MidX(box) + w * 0.5f, Center(box) + h * 0.5f));
}

// ======================================================================================
// Wi-Fi / Bluetooth lists

void SidebarRight::OpenDetail(Detail detail) {
    if (edit_mode_) SetEditMode(false);
    detail_ = detail;
    detail_scroll_.Snap(0.0f);
    wifi_open_row_.clear();
    pw_field_.SetText(L"");
    pw_focused_ = false;
    todo_focused_ = false;
    if (detail == Detail::Wifi) wifi_.Scan();
    if (detail == Detail::Bluetooth) bluetooth_.Watch(true);
    SetTimer(Hwnd(), kDetailTimer, 1000, nullptr);
    RequestFrame();
}

void SidebarRight::CloseDetail() {
    if (detail_ == Detail::None) return;
    detail_ = Detail::None;
    KillTimer(Hwnd(), kDetailTimer);
    wifi_open_row_.clear();
    pw_field_.SetText(L"");
    pw_focused_ = false;
    RequestFrame();
}

void SidebarRight::ClickDetail(HotId id, int a, bool right_click) {
    (void)right_click;
    const bool wifi = detail_ == Detail::Wifi;
    switch (id) {
        case HotId::DetailBack:
            CloseDetail();
            return;
        case HotId::DetailSwitch:
            if (wifi) radios_.ToggleWifi();
            else radios_.ToggleBluetooth();
            break;
        case HotId::DetailRescan:
            if (wifi) wifi_.Scan();
            break;
        case HotId::DetailFooter:
            Dismiss();
            sys::LaunchShell(wifi ? L"ms-settings:network-wifi" : L"ms-settings:bluetooth");
            return;
        case HotId::DetailRow:
            if (wifi) {
                if (static_cast<size_t>(a) >= wifi_list_.networks.size()) break;
                const sys::WifiNetwork& net = wifi_list_.networks[static_cast<size_t>(a)];
                if (net.connected || net.saved) {
                    // Connected or saved: the row opens its actions (disconnect/connect, forget).
                    wifi_open_row_ = wifi_open_row_ == net.ssid ? std::wstring() : net.ssid;
                } else if (net.enterprise) {
                    // 802.1X sign-in (user + certificate) only Windows' own UI can do.
                    Dismiss();
                    sys::LaunchShell(L"ms-settings:network-wifi");
                    return;
                } else if (!net.secured) {
                    wifi_.Connect(net.ssid);
                    wifi_open_row_.clear();
                } else {
                    const bool open = wifi_open_row_ != net.ssid;
                    wifi_open_row_ = open ? net.ssid : std::wstring();
                    pw_field_.SetText(L"");
                    pw_focused_ = open;
                }
            } else if (static_cast<size_t>(a) < bt_list_.devices.size()) {
                const sys::BluetoothDevice& d = bt_list_.devices[static_cast<size_t>(a)];
                if (d.can_connect && bt_busy_.empty()) {
                    bluetooth_.Connect(d.id, !d.connected);
                    bt_busy_ = d.id;
                    bt_busy_at_ = GetTickCount64();
                }
            }
            break;
        case HotId::DetailAction:
            if (wifi) {
                const auto it = std::find_if(wifi_list_.networks.begin(), wifi_list_.networks.end(),
                                             [&](const sys::WifiNetwork& n) { return n.ssid == wifi_open_row_; });
                if (it != wifi_list_.networks.end()) {
                    if (it->connected) wifi_.Disconnect();
                    else wifi_.Connect(it->ssid);
                }
                wifi_open_row_.clear();
            } else {
                ClickDetail(HotId::DetailRow, a, false);
            }
            break;
        case HotId::DetailAction2:
            if (wifi && !wifi_open_row_.empty()) {
                wifi_.Forget(wifi_open_row_);
                wifi_open_row_.clear();
            }
            break;
        case HotId::PwConnect: {
            std::wstring pw = pw_field_.Text();
            if (wifi && !wifi_open_row_.empty() && pw.size() >= 8) {
                wifi_.Connect(wifi_open_row_, pw);
                wifi_open_row_.clear();
                pw_focused_ = false;
            }
            SecureZeroMemory(pw.data(), pw.size() * sizeof(wchar_t));
            pw_field_.SetText(L"");
            break;
        }
        default:
            break;
    }
    RequestFrame();
}

void SidebarRight::DrawSwitch(Painter& p, D2D1_RECT_F r, bool on, bool hover) {
    if (macos_mode_) {
        const ColorRgba ios_green{0.204f, 0.780f, 0.349f, 1.0f};
        const ColorRgba off_bg = dark_ ? ColorRgba{1.0f, 1.0f, 1.0f, 0.22f} : ColorRgba{0.0f, 0.0f, 0.0f, 0.16f};
        p.FillRoundRect(r, iis::rounding::kFull, on ? (hover ? ios_green.Mix(ColorRgba{1, 1, 1, 1}, 0.9f) : ios_green) : off_bg);
        const float rad = (r.bottom - r.top) * 0.5f - 2.5f;
        const float cx = on ? (r.right - rad - 2.5f) : (r.left + rad + 2.5f);
        p.FillCircle(cx, Center(r) + 0.8f, rad, ColorRgba{0.0f, 0.0f, 0.0f, 0.18f});
        p.FillCircle(cx, Center(r), rad, ColorRgba{1.0f, 1.0f, 1.0f, 1.0f});
        return;
    }
    // M3 switch: 52x32 track; the thumb grows when on.
    if (on) {
        p.FillRoundRect(r, iis::rounding::kFull, hover ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary);
        p.FillCircle(r.right - 16.0f, Center(r), 12.0f, colors_.on_primary);
        p.Icon(L"check", r.right - 16.0f, Center(r), 16.0f, colors_.primary);
    } else {
        p.FillRoundRect(r, iis::rounding::kFull, hover ? colors_.layer2_hover : colors_.layer2);
        p.StrokeRoundRect(Inset(r, 1.0f, 1.0f), iis::rounding::kFull, colors_.subtext, 2.0f);
        p.FillCircle(r.left + 16.0f, Center(r), 8.0f, colors_.subtext);
    }
}

void SidebarRight::DrawDetail(Painter& p, D2D1_RECT_F r) {
    if (macos_mode_) {
        p.FillRoundRect(r, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, (dark_ ? 0.07f : 0.46f) * SurfaceOpacity()});
        p.StrokeRoundRect(r, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.12f : 0.62f}, 1.0f);
    } else {
        p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    }
    const bool wifi = detail_ == Detail::Wifi;

    // Header: back, title, (rescan), on/off switch.
    const D2D1_RECT_F head = D2D1::RectF(r.left + 6.0f, r.top + 6.0f, r.right - 10.0f, r.top + kHeaderH);
    const D2D1_RECT_F back = D2D1::RectF(head.left, Center(head) - 18.0f, head.left + 36.0f, Center(head) + 18.0f);
    if (IsHover(HotId::DetailBack)) p.FillRoundRect(back, iis::rounding::kFull, colors_.layer1_hover);
    p.Icon(L"arrow_back", MidX(back), Center(back), 22.0f, colors_.on_layer1);
    AddHot(back, HotId::DetailBack);
    p.Text(wifi ? L"Wi-Fi" : L"Bluetooth", D2D1::RectF(back.right + 8.0f, head.top, head.right - 120.0f, head.bottom), colors_.on_layer1,
           Font(iis::font_size::kLarge, 600.0f));
    const bool on = wifi ? radio_.wifi_on : radio_.bluetooth_on;
    const bool present = wifi ? radio_.wifi_present : radio_.bluetooth_present;
    const D2D1_RECT_F sw = D2D1::RectF(head.right - 52.0f, Center(head) - 16.0f, head.right, Center(head) + 16.0f);
    if (present) {
        DrawSwitch(p, sw, on, IsHover(HotId::DetailSwitch));
        AddHot(sw, HotId::DetailSwitch);
    }
    if (wifi && on) {
        const D2D1_RECT_F rescan = D2D1::RectF(sw.left - 46.0f, Center(head) - 18.0f, sw.left - 10.0f, Center(head) + 18.0f);
        if (IsHover(HotId::DetailRescan)) p.FillRoundRect(rescan, iis::rounding::kFull, colors_.layer1_hover);
        p.Icon(L"refresh", MidX(rescan), Center(rescan), 22.0f, wifi_list_.scanning ? colors_.primary : colors_.on_layer1);
        AddHot(rescan, HotId::DetailRescan);
    }

    // Footer: Windows' page for what Loom doesn't do (pairing, advanced options).
    const D2D1_RECT_F foot = D2D1::RectF(r.left + 6.0f, r.bottom - kFooterH, r.right - 6.0f, r.bottom - 6.0f);
    if (IsHover(HotId::DetailFooter)) p.FillRoundRect(foot, iis::rounding::kSmall, colors_.layer1_hover);
    p.Icon(wifi ? L"settings" : L"add", foot.left + 22.0f, Center(foot), 20.0f, colors_.primary);
    p.Text(wifi ? T(L"More Wi-Fi settings", L"Más opciones de Wi-Fi") : T(L"Pair a new device", L"Vincular un dispositivo nuevo"),
           D2D1::RectF(foot.left + 42.0f, foot.top, foot.right, foot.bottom), colors_.primary, Font(iis::font_size::kSmall, 600.0f));
    AddHot(foot, HotId::DetailFooter);

    const D2D1_RECT_F body = D2D1::RectF(r.left + 6.0f, head.bottom + 4.0f, r.right - 6.0f, foot.top - 4.0f);
    detail_body_ = body;
    if (body.bottom - body.top < 20.0f) return;
    p.PushRoundMask(body, iis::rounding::kSmall);
    PushHotClip(body);
    const float top = body.top - detail_scroll_.value;
    float y = top;
    if (wifi) DrawWifiList(p, body, y);
    else DrawBluetoothList(p, body, y);
    detail_overflow_ = std::max(0.0f, (y - top) - (body.bottom - body.top));
    if (detail_scroll_.target > detail_overflow_) detail_scroll_.SetTarget(detail_overflow_);
    PopHotClip();
    p.PopLayer();
}

void SidebarRight::DrawWifiList(Painter& p, D2D1_RECT_F body, float& y) {
    const auto message = [&](const wchar_t* icon, const std::wstring& text) {
        p.Icon(icon, MidX(body), body.top + 50.0f, 36.0f, colors_.subtext);
        p.Text(text, D2D1::RectF(body.left, body.top + 76.0f, body.right, body.top + 100.0f), colors_.subtext, Font(iis::font_size::kSmall),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        y = body.top + 110.0f;
    };
    if (!radio_.wifi_present) return message(L"wifi_off", T(L"No Wi-Fi adapter", L"No hay adaptador Wi-Fi"));
    if (!radio_.wifi_on) return message(L"wifi_off", T(L"Wi-Fi is off", L"El Wi-Fi está desactivado"));
    if (wifi_list_.networks.empty()) {
        return message(L"wifi_find", wifi_list_.scanning || !wifi_list_.available ? T(L"Looking for networks…", L"Buscando redes…")
                                                                                  : T(L"No networks found", L"No se encontraron redes"));
    }
    const auto pill = [&](D2D1_RECT_F b, const wchar_t* text, HotId id, bool filled) {
        const bool hover = IsHover(id);
        if (filled) p.FillRoundRect(b, iis::rounding::kFull, hover ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary);
        else {
            p.FillRoundRect(b, iis::rounding::kFull, hover ? colors_.layer2_hover : colors_.layer2);
        }
        p.Text(text, b, filled ? colors_.on_primary : colors_.on_layer2, Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(b, id);
    };
    for (size_t i = 0; i < wifi_list_.networks.size(); ++i) {
        const sys::WifiNetwork& n = wifi_list_.networks[i];
        const bool open_row = n.ssid == wifi_open_row_;
        const float h = kRowH + (open_row ? kOpenRowH : 0.0f);
        const D2D1_RECT_F card = D2D1::RectF(body.left, y, body.right, y + h);
        const D2D1_RECT_F row = D2D1::RectF(body.left, y, body.right, y + kRowH);
        if (n.connected) p.FillRoundRect(card, iis::rounding::kSmall, colors_.secondary_container);
        else if (open_row) p.FillRoundRect(card, iis::rounding::kSmall, colors_.layer2);
        else if (IsHover(HotId::DetailRow, static_cast<int>(i))) p.FillRoundRect(row, iis::rounding::kSmall, colors_.layer1_hover);
        const ColorRgba fg = n.connected ? colors_.on_secondary_container : colors_.on_layer1;
        p.Icon(SignalIcon(n.signal), row.left + 24.0f, Center(row), 22.0f, fg, n.connected ? 1.0f : 0.0f);
        p.Text(n.ssid, D2D1::RectF(row.left + 48.0f, row.top + 7.0f, row.right - 40.0f, Center(row) + 2.0f), fg,
               Font(iis::font_size::kSmall, n.connected ? 700.0f : 500.0f));
        std::wstring status;
        ColorRgba status_color = n.connected ? fg.WithAlpha(fg.a * 0.8f) : colors_.subtext;
        if (n.ssid == wifi_list_.connecting) status = T(L"Connecting…", L"Conectando…");
        else if (n.connected) status = T(L"Connected", L"Conectado");
        else if (n.ssid == wifi_list_.failed) {
            status = T(L"Couldn't connect", L"No se pudo conectar");
            status_color = colors_.error;
        } else if (n.saved) status = T(L"Saved", L"Guardada");
        else if (n.enterprise) status = T(L"Needs Windows sign-in", L"Requiere inicio de sesión de Windows");
        else status = n.secured ? T(L"Secured", L"Segura") : T(L"Open", L"Abierta");
        p.Text(status, D2D1::RectF(row.left + 48.0f, Center(row), row.right - 40.0f, row.bottom - 6.0f), status_color,
               Font(iis::font_size::kSmaller));
        if (n.secured) p.Icon(L"lock", row.right - 22.0f, Center(row), 16.0f, n.connected ? fg : colors_.subtext);
        AddHot(row, HotId::DetailRow, static_cast<int>(i));

        if (open_row) {
            const D2D1_RECT_F act = D2D1::RectF(card.left + 10.0f, row.bottom, card.right - 10.0f, card.bottom - 10.0f);
            if (n.connected || n.saved) {
                const float bw = (act.right - act.left - 8.0f) / 2.0f;
                pill(D2D1::RectF(act.left, act.top, act.left + bw, act.bottom),
                     n.connected ? T(L"Disconnect", L"Desconectar") : T(L"Connect", L"Conectar"), HotId::DetailAction, !n.connected);
                pill(D2D1::RectF(act.right - bw, act.top, act.right, act.bottom), T(L"Forget", L"Olvidar"), HotId::DetailAction2, false);
            } else {
                // A new secured network: its password, then Connect (Enter works too).
                const D2D1_RECT_F field = D2D1::RectF(act.left, act.top, act.right - 104.0f, act.bottom);
                p.FillRoundRect(field, iis::rounding::kSmall, colors_.layer1);
                p.StrokeRoundRect(field, iis::rounding::kSmall, pw_focused_ ? colors_.primary : colors_.outline_variant, pw_focused_ ? 2.0f : 1.0f);
                pw_rect_ = D2D1::RectF(field.left + 10.0f, field.top + 8.0f, field.right - 8.0f, field.bottom - 8.0f);
                AddHot(field, HotId::PwField);
                pw_field_.Render(p, pw_rect_, colors_.on_layer1, colors_.subtext, colors_.primary.WithAlpha(0.35f), colors_.primary,
                                 T(L"Password", L"Contraseña"), pw_focused_);
                const bool ready = pw_field_.Text().size() >= 8;  // WPA passphrases are 8..63 characters
                p.PushOpacity(ready ? 1.0f : 0.5f);
                pill(D2D1::RectF(act.right - 96.0f, act.top, act.right, act.bottom), T(L"Connect", L"Conectar"), HotId::PwConnect, true);
                p.PopLayer();
            }
        }
        y += h + 4.0f;
    }
}

void SidebarRight::DrawBluetoothList(Painter& p, D2D1_RECT_F body, float& y) {
    const auto message = [&](const wchar_t* icon, const std::wstring& text) {
        p.Icon(icon, MidX(body), body.top + 50.0f, 36.0f, colors_.subtext);
        p.Text(text, D2D1::RectF(body.left, body.top + 76.0f, body.right, body.top + 100.0f), colors_.subtext, Font(iis::font_size::kSmall),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        y = body.top + 110.0f;
    };
    if (!radio_.bluetooth_present) return message(L"bluetooth_disabled", T(L"No Bluetooth adapter", L"No hay Bluetooth"));
    if (!radio_.bluetooth_on) return message(L"bluetooth_disabled", T(L"Bluetooth is off", L"El Bluetooth está desactivado"));
    if (!bt_list_.loaded) return message(L"bluetooth_searching", T(L"Loading devices…", L"Cargando dispositivos…"));
    if (bt_list_.devices.empty()) return message(L"bluetooth", T(L"No paired devices", L"No hay dispositivos vinculados"));

    for (size_t i = 0; i < bt_list_.devices.size(); ++i) {
        const sys::BluetoothDevice& d = bt_list_.devices[i];
        const D2D1_RECT_F row = D2D1::RectF(body.left, y, body.right, y + kRowH);
        if (d.connected) p.FillRoundRect(row, iis::rounding::kSmall, colors_.secondary_container);
        else if (d.can_connect && IsHover(HotId::DetailRow, static_cast<int>(i))) p.FillRoundRect(row, iis::rounding::kSmall, colors_.layer1_hover);
        const ColorRgba fg = d.connected ? colors_.on_secondary_container : colors_.on_layer1;
        p.Icon(DeviceIcon(d.kind), row.left + 24.0f, Center(row), 22.0f, fg, d.connected ? 1.0f : 0.0f);
        const bool narrow_list = (body.right - body.left) < 340.0f;
        const float btn_w = narrow_list ? 92.0f : 102.0f;
        const float text_right = row.right - (d.can_connect ? (btn_w + 18.0f) : 10.0f);
        p.Text(d.name, D2D1::RectF(row.left + 48.0f, row.top + 7.0f, text_right, Center(row) + 2.0f), fg,
               Font(iis::font_size::kSmall, d.connected ? 700.0f : 500.0f));
        const bool busy = bt_busy_ == d.id;
        const std::wstring status = busy ? (d.connected ? T(L"Disconnecting…", L"Desconectando…") : T(L"Connecting…", L"Conectando…"))
                                    : d.connected ? T(L"Connected", L"Conectado")
                                                  : T(L"Paired", L"Vinculado");
        p.Text(status, D2D1::RectF(row.left + 48.0f, Center(row), text_right, row.bottom - 6.0f),
               d.connected ? fg.WithAlpha(fg.a * 0.8f) : colors_.subtext, Font(iis::font_size::kSmaller));
        if (d.can_connect) {
            AddHot(row, HotId::DetailRow, static_cast<int>(i));
            const D2D1_RECT_F b = D2D1::RectF(row.right - btn_w - 8.0f, row.top + 10.0f, row.right - 8.0f, row.bottom - 10.0f);
            const bool hover = IsHover(HotId::DetailAction, static_cast<int>(i));
            p.PushOpacity(busy ? 0.5f : 1.0f);
            if (d.connected) p.FillRoundRect(b, iis::rounding::kFull, hover ? colors_.layer2_hover : colors_.layer2);
            else p.FillRoundRect(b, iis::rounding::kFull, hover ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary);
            p.Text(d.connected ? T(L"Disconnect", L"Desconectar") : T(L"Connect", L"Conectar"), b,
                   d.connected ? colors_.on_layer2 : colors_.on_primary, Font(iis::font_size::kSmaller, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            p.PopLayer();
            AddHot(b, HotId::DetailAction, static_cast<int>(i));
        }
        y += kRowH + 4.0f;
    }
}

} // namespace loom::shell
