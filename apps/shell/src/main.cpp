#include "loom/core/crash.h"
#include "loom/core/log.h"
#include "loom/m3e/layout/yoga_node.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/tokens/palette.h"
#include "loom/m3e/tokens/shapes.h"
#include "loom/m3e/widgets/primitives.h"
#include "loom/sys/display.h"
#include "loom/sys/wallpaper.h"

#include <windows.h>
#include <objbase.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace loom::m3e;

constexpr UINT_PTR kClockTimerId = 1;

std::wstring FormatClockText() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[32]{};
    std::swprintf(buf, 32, L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
    return buf;
}

class PixelTopBarWindow final : public DCompWindow {
public:
    PixelTopBarWindow(uint32_t seed_argb)
        : seed_argb_(seed_argb),
          scheme_(GenerateColorScheme(seed_argb_, true, SchemeVariant::Expressive)) {
        pills_.emplace_back(L"Dark", true);
        pills_.emplace_back(L"Wi-Fi", true);
        pills_.emplace_back(L"Focus", false);
        pills_.emplace_back(L"M3E", true);
        exit_pill_ = ExpressiveTogglePill(L"Exit", false);
        clock_text_ = FormatClockText();
    }

protected:
    void OnCreated() override {
        SetTimer(Hwnd(), kClockTimerId, 1000, nullptr);
        Relayout(LogicalWidth(), LogicalHeight());
    }

    bool OnTick(float dt) override {
        bool active = false;
        for (auto& pill : pills_) {
            active |= pill.Step(dt);
        }
        active |= exit_pill_.Step(dt);
        active |= slider_.Step(dt);
        return active;
    }

    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override {
        if (std::fabs(width_dip - last_w_) > 0.5f || std::fabs(height_dip - last_h_) > 0.5f) {
            Relayout(width_dip, height_dip);
        }

        // Outer translucent Pixel M3E floating bar pill
        const D2D1_RECT_F bar_rect = D2D1::RectF(1.0f, 1.0f, width_dip - 1.0f, height_dip - 1.0f);
        DrawSurface(
            ctx,
            bar_rect,
            shapes::kExtraLarge,
            scheme_.surface_container_low.WithAlpha(0.92f),
            scheme_.outline_variant.WithAlpha(0.45f),
            1.0f);

        // Brand badge
        DrawSurface(ctx, brand_rect_, 15.0f, scheme_.tertiary_container);
        DrawTextLabel(
            ctx, DWriteFactory(), L"Loom M3E", brand_rect_,
            scheme_.on_tertiary_container, 12.0f, DWRITE_FONT_WEIGHT_BOLD);

        // Interactive M3E Expressive pills
        for (const auto& pill : pills_) {
            pill.Render(ctx, DWriteFactory(), scheme_);
        }

        // Center clock pill
        DrawSurface(ctx, clock_rect_, 15.0f, scheme_.surface_container_high);
        DrawTextLabel(
            ctx, DWriteFactory(), clock_text_, clock_rect_,
            scheme_.on_surface, 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD);

        // Thick M3E slider + Exit pill
        slider_.Render(ctx, scheme_);
        exit_pill_.Render(ctx, DWriteFactory(), scheme_);
    }

    void OnPointerMove(float x, float y) override {
        if (slider_.IsDragging()) {
            slider_.OnPointerMove(x);
            RequestFrame();
            return;
        }
        for (auto& pill : pills_) {
            pill.SetHovered(pill.HitTest(x, y));
        }
        exit_pill_.SetHovered(exit_pill_.HitTest(x, y));
        RequestFrame();
    }

    void OnPointerLeave() override {
        for (auto& pill : pills_) {
            pill.SetHovered(false);
            pill.SetPressed(false);
        }
        exit_pill_.SetHovered(false);
        exit_pill_.SetPressed(false);
        RequestFrame();
    }

    void OnPointerDown(float x, float y) override {
        if (slider_.HitTest(x, y)) {
            slider_.OnPointerDown(x);
            RequestFrame();
            return;
        }
        for (auto& pill : pills_) {
            if (pill.HitTest(x, y)) {
                pill.SetPressed(true);
            }
        }
        if (exit_pill_.HitTest(x, y)) {
            exit_pill_.SetPressed(true);
        }
        RequestFrame();
    }

    void OnPointerUp(float x, float y) override {
        if (slider_.IsDragging()) {
            slider_.OnPointerUp();
            RequestFrame();
            return;
        }

        for (size_t i = 0; i < pills_.size(); ++i) {
            auto& pill = pills_[i];
            const bool inside = pill.HitTest(x, y);
            pill.SetPressed(false);
            if (inside) {
                const bool checked = pill.Toggle();
                if (i == 0) {
                    // Toggle Dark / Light M3E palette live!
                    is_dark_ = checked;
                    pill.SetLabel(is_dark_ ? L"Dark" : L"Light");
                    scheme_ = GenerateColorScheme(seed_argb_, is_dark_, variant_);
                } else if (i == 3) {
                    variant_ = checked ? SchemeVariant::Expressive : SchemeVariant::TonalSpot;
                    pill.SetLabel(checked ? L"M3E" : L"Tonal");
                    scheme_ = GenerateColorScheme(seed_argb_, is_dark_, variant_);
                }
            }
        }

        const bool exit_hit = exit_pill_.HitTest(x, y);
        exit_pill_.SetPressed(false);
        if (exit_hit) {
            Close();
            return;
        }
        RequestFrame();
    }

    void OnKeyDown(UINT vk) override {
        if (vk == VK_ESCAPE) {
            Close();
        }
    }

    void OnTimer(UINT_PTR id) override {
        if (id == kClockTimerId) {
            clock_text_ = FormatClockText();
            RequestFrame();
        }
    }

private:
    void Relayout(float width_dip, float height_dip) {
        last_w_ = width_dip;
        last_h_ = height_dip;

        YogaNode root;
        root.Width(width_dip)
            .Height(height_dip)
            .FlexDirection(YGFlexDirectionRow)
            .AlignItems(YGAlignCenter)
            .Padding(YGEdgeHorizontal, 10.0f)
            .Gap(YGGutterColumn, 8.0f);

        YogaNode brand;
        brand.Width(86.0f).Height(30.0f);
        root.AddChild(brand);

        std::vector<YogaNode> pill_nodes;
        pill_nodes.reserve(pills_.size());
        for (size_t i = 0; i < pills_.size(); ++i) {
            pill_nodes.emplace_back();
            pill_nodes.back().Width(64.0f).Height(30.0f);
            root.AddChild(pill_nodes.back());
        }

        YogaNode left_spacer;
        left_spacer.FlexGrow(1.0f).Height(1.0f);
        root.AddChild(left_spacer);

        YogaNode clock_node;
        clock_node.Width(88.0f).Height(30.0f);
        root.AddChild(clock_node);

        YogaNode right_spacer;
        right_spacer.FlexGrow(1.0f).Height(1.0f);
        root.AddChild(right_spacer);

        YogaNode slider_node;
        slider_node.Width(130.0f).Height(30.0f);
        root.AddChild(slider_node);

        YogaNode exit_node;
        exit_node.Width(58.0f).Height(30.0f);
        root.AddChild(exit_node);

        root.CalculateLayout(width_dip, height_dip);

        brand_rect_ = brand.Bounds();
        for (size_t i = 0; i < pills_.size(); ++i) {
            pills_[i].SetBounds(pill_nodes[i].Bounds());
        }
        clock_rect_ = clock_node.Bounds();
        slider_.SetBounds(slider_node.Bounds());
        exit_pill_.SetBounds(exit_node.Bounds());
    }

    uint32_t seed_argb_ = 0xFF6750A4;
    bool is_dark_ = true;
    SchemeVariant variant_ = SchemeVariant::Expressive;
    ColorScheme scheme_;

    float last_w_ = 0.0f;
    float last_h_ = 0.0f;
    D2D1_RECT_F brand_rect_{};
    D2D1_RECT_F clock_rect_{};
    std::vector<ExpressiveTogglePill> pills_;
    ExpressiveSlider slider_{0.72f};
    ExpressiveTogglePill exit_pill_;
    std::wstring clock_text_;
};

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    loom::core::InitLogger(L"loom-shell");
    loom::core::InstallCrashHandler(L"loom-shell");
    loom::core::LogInfo(L"loom-shell starting (Phase 1 M3E DirectComposition prototype)");

    const auto monitor = loom::sys::GetPrimaryMonitor();
    const float scale = monitor.ScaleFactor();

    const std::wstring wallpaper = loom::sys::GetCurrentWallpaperPath();
    const uint32_t seed = loom::sys::ExtractWallpaperSeedArgb(wallpaper, 0xFF6750A4);

    const int margin_x = static_cast<int>(16.0f * scale);
    const int margin_y = static_cast<int>(10.0f * scale);
    const int bar_h = static_cast<int>(44.0f * scale);
    const int mon_w = monitor.bounds.right - monitor.bounds.left;
    const int bar_w = (mon_w > margin_x * 2 + 400) ? (mon_w - margin_x * 2) : mon_w;

    PixelTopBarWindow bar(seed);
    if (!bar.Create(
            L"LoomDesktop TopBar",
            monitor.bounds.left + margin_x,
            monitor.bounds.top + margin_y,
            bar_w,
            bar_h,
            monitor.dpi)) {
        loom::core::LogError(L"Failed to create PixelTopBarWindow");
        CoUninitialize();
        return 1;
    }

    bar.Show();
    const int code = bar.RunMessageLoop();

    CoUninitialize();
    return code;
}
