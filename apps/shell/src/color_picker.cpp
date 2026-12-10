#include "color_picker.h"

#include "loom/m3e/render/painter.h"
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr UINT_PTR kHideTimer = 1;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }

ColorRgba FromRgb(uint32_t rgb) {
    return ColorRgba{((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, 1.0f};
}

bool CopyText(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (mem) {
        if (void* dst = GlobalLock(mem)) {
            memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(mem);
            ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        }
        if (!ok) GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

} // namespace

bool ColorPicker::Init(const iis::Colors& colors) {
    colors_ = colors;
    WindowOptions opts;
    opts.topmost = true;
    opts.no_activate = false;  // takes Esc
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
    (void)dpi_y;
    if (!Create(L"LoomDesktop Color Picker", 0, 0, 1, 1, dpi, opts)) return false;
    // Not in screen captures: the magnifier never samples itself.
    SetWindowDisplayAffinity(Hwnd(), WDA_EXCLUDEFROMCAPTURE);
    (void)dpi_y;
    return true;
}

void ColorPicker::Start() {
    screen_ = RECT{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                   GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                   GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    KillTimer(Hwnd(), kHideTimer);
    active_ = true;
    copied_ = false;
    SetBounds(screen_.left, screen_.top, screen_.right - screen_.left, screen_.bottom - screen_.top);
    GetCursorPos(&cursor_);
    Sample();
    ShowActivated();
    SetCursor(LoadCursorW(nullptr, IDC_CROSS));
    RequestFrame();
}

void ColorPicker::Sample() {
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kGrid;
    bi.bmiHeader.biHeight = -kGrid;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib && bits) {
        HGDIOBJ old = SelectObject(mem, dib);
        BitBlt(mem, 0, 0, kGrid, kGrid, screen, cursor_.x - kGrid / 2, cursor_.y - kGrid / 2, SRCCOPY | CAPTUREBLT);
        SelectObject(mem, old);
        const auto* px = static_cast<const uint32_t*>(bits);
        for (int i = 0; i < kGrid * kGrid; ++i) pixels_[i] = px[i] & 0x00FFFFFF;
    }
    if (dib) DeleteObject(dib);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

std::wstring ColorPicker::Hex() const {
    const uint32_t c = pixels_[(kGrid / 2) * kGrid + kGrid / 2];
    wchar_t buf[16];
    swprintf_s(buf, L"#%06X", c);
    return buf;
}

void ColorPicker::OnPointerMove(float, float) {
    if (!active_ || copied_) return;
    GetCursorPos(&cursor_);
    Sample();
    RequestFrame();
}

void ColorPicker::OnPointerUp(PointerButton button, float, float) {
    if (!active_ || copied_) return;
    Finish(button == PointerButton::Left);
}

void ColorPicker::OnKeyDown(UINT vk) {
    if (!active_) return;
    if (vk == VK_ESCAPE) Finish(false);
    else if (vk == VK_RETURN || vk == VK_SPACE) Finish(true);
}

void ColorPicker::Finish(bool copy) {
    if (!copy || !CopyText(Hwnd(), Hex())) {
        active_ = false;
        Hide();
        return;
    }
    // Shrink to a small "copied" pill beside the pointer, then go.
    copied_ = true;
    const float s = DpiScale();
    const int w = static_cast<int>(std::lround(230 * s)), h = static_cast<int>(std::lround(64 * s));
    SetBounds(cursor_.x + static_cast<int>(16 * s), cursor_.y + static_cast<int>(16 * s), w, h);
    RequestFrame();
    SetTimer(Hwnd(), kHideTimer, 1300, nullptr);
}

void ColorPicker::OnTimer(UINT_PTR id) {
    if (id != kHideTimer) return;
    KillTimer(Hwnd(), kHideTimer);
    active_ = false;
    copied_ = false;
    Hide();
}

bool ColorPicker::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT && active_ && !copied_) {
        SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        result = TRUE;
        return true;
    }
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE && active_ && !copied_) {
        // Another window took the focus (Alt+Tab, Win key): stop picking.
        active_ = false;
        Hide();
    }
    return false;
}

void ColorPicker::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    const ColorRgba color = FromRgb(pixels_[(kGrid / 2) * kGrid + kGrid / 2]);
    const std::wstring hex = Hex();
    if (copied_) {
        const D2D1_RECT_F pill = D2D1::RectF(8.0f, 8.0f, w - 8.0f, h - 8.0f);
        if (macos_mode_) {
            p.GlassPanel(pill, 24.0f, colors_.layer0, dark_, 0.88f, true);
        } else {
            p.Shadow(pill, 24.0f, ColorRgba{0, 0, 0, 0.35f});
            p.FillRoundRect(pill, 24.0f, SurfaceFill(colors_.layer0));
            p.StrokeRoundRect(pill, 24.0f, colors_.layer0_border, 1.0f);
        }
        p.FillCircle(pill.left + 26.0f, (pill.top + pill.bottom) * 0.5f, 14.0f, color);
        p.StrokeRoundRect(D2D1::RectF(pill.left + 12.0f, (pill.top + pill.bottom) * 0.5f - 14.0f, pill.left + 40.0f, (pill.top + pill.bottom) * 0.5f + 14.0f),
                          14.0f, colors_.outline_variant, 1.0f);
        p.Text(std::wstring(T(L"Copied ", L"Copiado ")) + hex, D2D1::RectF(pill.left + 50.0f, pill.top, pill.right - 12.0f, pill.bottom), colors_.on_layer0,
               Font(iis::font_size::kNormal, 600.0f));
        return;
    }
    // The magnifier, beside the pointer (flipped near the screen's edges).
    const float s = DpiScale();
    const float px = (cursor_.x - screen_.left) / s, py = (cursor_.y - screen_.top) / s;
    constexpr float kRadius = 70.0f;
    float cx = px + 30.0f + kRadius, cy = py + 30.0f + kRadius;
    if (cx + kRadius + 10.0f > w) cx = px - 30.0f - kRadius;
    if (cy + kRadius + 50.0f > h) cy = py - 30.0f - kRadius - 40.0f;
    const D2D1_RECT_F lens = D2D1::RectF(cx - kRadius, cy - kRadius, cx + kRadius, cy + kRadius);
    p.Shadow(lens, kRadius, ColorRgba{0, 0, 0, 0.45f});
    p.PushRoundMask(lens, kRadius);
    const float cell = kRadius * 2.0f / kGrid;
    for (int y = 0; y < kGrid; ++y) {
        for (int x = 0; x < kGrid; ++x) {
            p.FillRect(D2D1::RectF(lens.left + x * cell, lens.top + y * cell, lens.left + (x + 1) * cell + 0.5f, lens.top + (y + 1) * cell + 0.5f),
                       FromRgb(pixels_[y * kGrid + x]));
        }
    }
    const float c0 = lens.left + (kGrid / 2) * cell, r0 = lens.top + (kGrid / 2) * cell;
    p.StrokeRoundRect(D2D1::RectF(c0, r0, c0 + cell, r0 + cell), 2.0f, ColorRgba{1, 1, 1, 1}, 2.0f);
    p.StrokeRoundRect(D2D1::RectF(c0 - 1.5f, r0 - 1.5f, c0 + cell + 1.5f, r0 + cell + 1.5f), 3.0f, ColorRgba{0, 0, 0, 0.6f}, 1.0f);
    p.PopLayer();
    p.StrokeRoundRect(lens, kRadius, colors_.primary, 3.0f);
    // The value under it.
    const FontSpec f = Font(iis::font_size::kNormal, 700.0f);
    const float tw = Painter::TextWidth(hex, f) + 56.0f;
    const D2D1_RECT_F tag = D2D1::RectF(cx - tw * 0.5f, lens.bottom + 10.0f, cx + tw * 0.5f, lens.bottom + 44.0f);
    if (macos_mode_) {
        p.GlassPanel(tag, 17.0f, colors_.layer0, dark_, 0.88f, true);
    } else {
        p.FillRoundRect(tag, 17.0f, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(tag, 17.0f, colors_.layer0_border, 1.0f);
    }
    p.FillCircle(tag.left + 20.0f, (tag.top + tag.bottom) * 0.5f, 9.0f, color);
    p.Text(hex, D2D1::RectF(tag.left + 36.0f, tag.top, tag.right - 10.0f, tag.bottom), colors_.on_layer0, f);
}

} // namespace loom::shell
